// Ace: the plugin's entry points. Which thread does what:
//   window thread   on_key    remembers keys, opens and closes the menu
//   script thread   on_tick   Engine: actions, and holding the game's input back. Actions gets every tick, also when closed
//   render thread   on_hud    Menu: drawing, and copying finished pictures
//   own threads               mouse hook (Input), search and clipboard (Loader), letter art (Art), making the actions,
//                             and the files for Undo (actions/)
#include "log.hpp"
#include "menu.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace {
using namespace ace;
constexpr const char* kVersion = "0.1.7";

struct Settings {
    std::uint32_t key = VK_HOME;
    bool art = true;
    bool preview = true;
    bool hidden_people = false;
    bool complete_clothes = true; // also when an older ace.ini has no such line
    float art_rate = 16;
};
Settings read_settings(const std::filesystem::path& file)
{
    Settings s;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        const std::size_t eq = line.find('=');
        if (line.empty() || line[0] == ';' || line[0] == '#' || eq == std::string::npos)
            continue;
        const auto trim = [](std::string t) {
            t.erase(0, t.find_first_not_of(" \t\r"));
            t.erase(t.find_last_not_of(" \t\r") + 1);
            return t;
        };
        const std::string name = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        const long n = std::strtol(value.c_str(), nullptr, 0);
        if (name == "art") s.art = value != "off" && value != "0" && value != "no";
        else if (name == "preview") s.preview = value != "off" && value != "0" && value != "no";
        else if (name == "hidden_people") s.hidden_people = value == "on" || value == "1" || value == "yes";
        else if (name == "complete_clothes") s.complete_clothes = value == "on" || value == "1" || value == "yes";
        else if (name == "art_rate" && n >= 1 && n <= 30) s.art_rate = static_cast<float>(n);
        else if (name == "open_key" && n > 7 && n < 255) s.key = static_cast<std::uint32_t>(n);
    }
    return s;
}

struct Plugin {
    vise::Host host;
    Log file; // first in, last out: the others write into it until they end
    Settings settings;
    Input input;
    Engine engine;
    Loader loader;
    Art art;
    Menu menu{engine, loader, art, input};
    vise_handle_t tick{}, hud{}, key{};
    // render thread
    bool drawn = false;
    std::uint32_t opening = 0;  // closed and opened again between two frames is a fresh start too
    vise_draw_api_v1 table{};   // to destroy canvases when the plugin is unloaded while open
    LONGLONG last = 0;
    double sum = 0, worst = 0;
    std::uint32_t frames = 0;
};
Plugin* g = nullptr;

double seconds(LONGLONG ticks)
{
    static const double one = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / static_cast<double>(f.QuadPart); }();
    return static_cast<double>(ticks) * one;
}
LONGLONG clock_now()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
void log(const std::string& text) // into both: vise.log for whoever helps with VISE, ace.log for Ace
{
    g->host.log(VISE_LOG_INFO, "[ace] " + text);
    g->file.write(text);
}

// ---- a crash of Ace itself ----
// VISE never calls a plugin again that has crashed. Then Ace's camera would stay on, and the player would see the menu vanish without a word.
// So the crash is kept here: the camera and the controls go back, and one line says that Ace is off (say_dead). From then on Ace does nothing
// else, and nothing here touches the Engine's or the Menu's lock, because whoever crashed may still hold it. An action that was running stops
// halfway, as in any crash: then the line says not to save. A second crash after that goes on to VISE, which takes Ace out.
std::atomic<bool> g_dead{false}, g_say_dead{true};
struct Crash { std::atomic<const char*> where{""}; std::atomic<std::uint32_t> code{0}; std::atomic<void*> at{nullptr}; } g_crash;
bool g_handed_back = false; // script thread

LONG crashed(const EXCEPTION_POINTERS* e, const char* where) noexcept
{
    if (g_dead.load())
        return EXCEPTION_CONTINUE_SEARCH;
    g_crash.where = where;
    g_crash.code = e->ExceptionRecord->ExceptionCode;
    g_crash.at = e->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}
LONG crashed_in_tick(const EXCEPTION_POINTERS* e) noexcept // natives answer here: the camera goes back in this very tick
{
    __try {
        if (Actions* a = g->engine.actions())
            a->film_give_back();
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return crashed(e, "in the script tick");
}
#ifdef ACE_TEST
std::atomic<int> g_crash_at{0};
void crash_here(int where) { if (g_crash_at == where) g_crash_at = 0, *reinterpret_cast<volatile int*>(std::uintptr_t{8}) = 0; }
#else
void crash_here(int) {}
#endif
void write_crash()
{
    HMODULE module = nullptr;
    char path[MAX_PATH]{}, text[300];
    void* const at = g_crash.at;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(at), &module))
        GetModuleFileNameA(module, path, MAX_PATH - 1);
    const char* const name = std::strrchr(path, '\\');
    std::snprintf(text, sizeof text, "Ace has crashed %s: code %08X at %s+%llX%s. It does nothing more until the game is started again", g_crash.where.load(), g_crash.code.load(), name ? name + 1 : "?",
                  static_cast<unsigned long long>(static_cast<char*>(at) - reinterpret_cast<char*>(module)), g->engine.unsafe() ? ", in the middle of a change or with a warning not to save" : "");
    g->host.log(VISE_LOG_ERROR, std::string("[ace] ") + text);
    g->file.write_after_crash(text);
}
void tick(double dt)
{
    g->engine.tick(dt, g->input.open(), g->input.tick());
    crash_here(3);
    if (Actions* a = g->engine.actions())
        a->film_end_of_tick();
}
void dead_tick()
{
    Actions* const a = g->engine.actions();
    if (!g_handed_back) {
        g_handed_back = true;
        if (a)
            a->film_give_back();
        g->input.set_open(false);
        write_crash();
    }
    (void)g->input.tick(); // the controls
    if (a)
        a->film_settle();
}
// Straight into VISE's table: no lock, no memory, nothing of the Menu. It stays until the player presses the key that opens Ace
void say_dead(const vise_draw_api_v1* d)
{
    if (!d || d->size < offsetof(vise_draw_api_v1, measure_text_px) + sizeof(d->measure_text_px))
        return;
    crash_here(5);
    const bool unsafe = g->engine.unsafe();
    const float k = std::min(d->viewport_width / 1600, d->viewport_height / 900), w = 640 * k, h = 118 * k, x = (d->viewport_width - w) / 2, y = 20 * k;
    if (!(k > 0))
        return;
    if (unsafe)
        d->draw_rect(d->ctx, x, y, w, h, .706f, .059f, .125f, 1, 14 * k);
    else
        d->draw_rect(d->ctx, x, y, w, h, .047f, .016f, .024f, .92f, 14 * k);
    d->draw_rect_outline(d->ctx, x, y, w, h, 1, .55f, .58f, 1, 14 * k, std::max(1.f, 2 * k));
    const auto line = [&](float at, const char* text, float css, std::int32_t weight) {
        d->draw_text_px(d->ctx, x + 22 * k, y + at * k, {text, std::strlen(text)}, std::max(12.f, css * 1.33f * k), weight, 1, 1, 1, 1, VISE_TEXT_ALIGN_LEFT);
    };
    line(10, unsafe ? "DON'T SAVE. Ace has stopped working." : "Ace has stopped working and is off.", 20, VISE_TEXT_WEIGHT_BOLD);
    line(42, unsafe ? "Your character may be only half changed. Load your last save." : "The game goes on as normal.", 15, VISE_TEXT_WEIGHT_SEMIBOLD);
    line(65, "To use Ace again, close the game and start it again.", 15, VISE_TEXT_WEIGHT_SEMIBOLD);
    line(88, g->settings.key == VK_HOME ? "Press Home to hide this." : "Press the key that opens Ace to hide this.", 15, VISE_TEXT_WEIGHT_SEMIBOLD);
}

void key(std::uint32_t vk, std::int32_t down, std::uint32_t mods);
void hud(const vise_draw_api_v1* d);
void on_tick(void*, double dt)
{
    __try { g_dead ? dead_tick() : tick(dt); }
    __except (crashed_in_tick(GetExceptionInformation())) { g_dead = true; }
}
void on_key(void*, std::uint32_t vk, std::int32_t down, std::uint32_t mods)
{
    if (g_dead) {
        if (vk == g->settings.key && down && !(mods & VISE_KEY_MOD_REPEAT))
            g_say_dead = !g_say_dead;
        return;
    }
    __try { key(vk, down, mods); }
    __except (crashed(GetExceptionInformation(), "in a key")) { g_dead = true; }
}
void on_hud(void*, const vise_draw_api_v1* d)
{
    __try {
        if (!g_dead)
            hud(d);
        else if (g_say_dead)
            say_dead(d);
    } __except (crashed(GetExceptionInformation(), "while drawing")) { g_dead = true; }
}

void key(std::uint32_t vk, std::int32_t down, std::uint32_t mods)
{
    crash_here(2);
    if (vk == g->settings.key) {
        if (!down || mods & VISE_KEY_MOD_REPEAT)
            return;
        if (g->input.open())
            return g->input.set_open(false);
        if (!g->input.own_flags() && g->host.is_menu_open()) // two open menus would fight for the same keys
            return log("not opened: another menu is open");
        return g->input.set_open(true);
    }
    g->input.key(vk, down != 0, mods);
}

void hud(const vise_draw_api_v1* d)
{
    if (!d)
        return;
    if (!g->input.open()) {
        if (g->engine.has_notice()) // "Don't save" has to be seen with the menu closed too
            g->menu.notice(d);
        if (!g->drawn)
            return;
        g->drawn = false;
        g->art.close(d);
        char text[160];
        std::snprintf(text, sizeof text, "closed. Drawing took %.0f us a frame on average, %.0f us at most, in %u frames", g->sum / std::max(1u, g->frames) * 1e6, g->worst * 1e6, g->frames);
        return log(text);
    }
    const LONGLONG start = clock_now();
    const std::uint32_t opening = g->input.openings();
    const bool fresh = !g->drawn || opening != g->opening;
    if (fresh) {
        g->drawn = true;
        g->opening = opening;
        g->table = {};
        std::memcpy(&g->table, d, std::min<std::size_t>(d->size, sizeof g->table));
        g->art.open();
        g->sum = g->worst = 0;
        g->frames = 0;
        log("opened");
        g->last = start;
    }
    const double dt = std::min(seconds(start - g->last), .25);
    g->last = start;
    g->menu.draw(d, seconds(start), dt, fresh);
    crash_here(1);
#ifdef ACE_TEST
    if (g_crash_at == 4)
        g->engine.while_locked([] { crash_here(4); });
#endif
    const double took = seconds(clock_now() - start);
    g->sum += took;
    g->worst = std::max(g->worst, took);
    ++g->frames;
}

std::filesystem::path own_folder()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&on_tick), &self);
    wchar_t path[1024]{};
    GetModuleFileNameW(self, path, 1023);
    std::filesystem::path folder = std::filesystem::path(path).parent_path();
    return folder.filename() == L".vise-hot" ? folder.parent_path() : folder; // VISE runs a copy from there when it watches plugins
}
} // namespace

#ifdef ACE_TEST
// What the fake game cannot do from outside: move the mouse without Windows, and use a clipboard of its own.
namespace { std::string test_clipboard; bool test_clipboard_busy = false; }
extern "C" {
__declspec(dllexport) int ace_test_mouse(std::uint32_t message, int dx, int dy, int wheel) { return g->input.mouse_message(message, dx, dy, wheel, true); }
__declspec(dllexport) void ace_test_crash(int where) { g_crash_at = where; } // 1: drawing, 2: a key, 3: the tick, 4: drawing, with the Engine's lock, 5: drawing the last line
__declspec(dllexport) void ace_test_focus(int yes) { g->input.assume_focus(yes); }
__declspec(dllexport) int ace_test_blocking() { return g->input.blocking(); }
__declspec(dllexport) void ace_test_clipboard(const char* text) { test_clipboard = text; }
__declspec(dllexport) void ace_test_clipboard_busy(int yes) { test_clipboard_busy = yes != 0; } // as when another program holds it
__declspec(dllexport) const char* ace_test_copied() { return test_clipboard.c_str(); }
__declspec(dllexport) double ace_test_art(std::uint32_t* frames) { *frames = g->art.frames(); return g->art.paint_seconds(); }
__declspec(dllexport) void ace_test_time(double* average, double* worst) { *average = g->sum / std::max(1u, g->frames); *worst = g->worst; g->sum = g->worst = 0; g->frames = 0; }
__declspec(dllexport) int ace_test_dead(wchar_t dead, wchar_t next, char* out, int size) { return strcpy_s(out, static_cast<std::size_t>(size), join_dead(dead, &next, 1).c_str()); }
__declspec(dllexport) int ace_test_typed(std::uint32_t vk, std::uint32_t mods, int caps, HKL layout, char* out, int size) { wchar_t none = 0; return strcpy_s(out, static_cast<std::size_t>(size), typed(vk, mods, caps != 0, false, layout, none).c_str()); }
}
#endif

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    g = new Plugin;
    g_dead = g_handed_back = false; // Ace may have crashed and been loaded again
    g_say_dead = true;
    g->host = vise::Host(host);
    vise_status_t s = g->host.check();
    if (s == VISE_OK) {
        vise::fill_info(info, "ace", kVersion, "ace");
        const std::filesystem::path folder = own_folder();
        g->settings = read_settings(folder / "ace.ini");
        g->file.open(folder / "ace.log");
        SYSTEMTIME today;
        GetLocalTime(&today);
        char start[96];
        std::snprintf(start, sizeof start, "======== Ace %s starts, %04d-%02d-%02d ========", kVersion, today.wYear, today.wMonth, today.wDay);
        g->file.write(start);
        g->engine.start(g->host, connect_actions(host, folder, {.preview = g->settings.preview, .hidden_people = g->settings.hidden_people, .complete_clothes = g->settings.complete_clothes, .files = folder / "ace-files", .log = [file = &g->file](const std::string& t) { file->write(t); }}));
#ifdef ACE_TEST
        read_clipboard = [](std::string& text) { text = test_clipboard; return true; };
        write_clipboard = [](const std::string& text) { if (!test_clipboard_busy) test_clipboard = text; return !test_clipboard_busy; };
#endif
        // The HUD is registered now, not when the menu opens: with frame generation VISE keeps its overlay only if a plugin has one.
        s = g->host.register_hud(on_hud, nullptr, &g->hud);
        if (s == VISE_OK) s = g->host.register_key(on_key, nullptr, &g->key);
        if (s == VISE_OK) s = g->host.register_tick(on_tick, nullptr, &g->tick);
        if (s == VISE_OK) {
            g->loader.start(folder); // threads last: VISE does not call shutdown after a failed start
            g->art.start(g->settings.art, g->settings.art_rate);
            g->input.start();
            log(std::string("ready") + (kDemo ? ", DEMO build: nothing is connected to the game" : "") + (g->settings.art ? "" : ", letter art is off") + (g->settings.preview ? "" : ", the live picture is off") + (g->settings.hidden_people ? ", hidden people are allowed" : "") + (g->settings.complete_clothes ? ", complete clothes are on" : ""));
            return VISE_OK;
        }
    }
    delete g;
    g = nullptr;
    return s;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    if (!g)
        return;
    g->input.stop(); // first of all: the player gets the controls back
    if (g_dead) { // the other threads may wait for ever for a lock of the crashed one: nobody waits for them, and their code stays in memory
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&on_tick), &self);
        (void)g->host.unregister_hud(g->hud);
        (void)g->host.unregister_key(g->key);
        (void)g->host.unregister_tick(g->tick);
        g = nullptr;
        return;
    }
    if (g->drawn && g->table.destroy_canvas) // VISE has already waited for the last HUD call
        g->art.close(&g->table);
    g->art.stop();
    g->loader.stop();
    (void)g->host.unregister_hud(g->hud);
    (void)g->host.unregister_key(g->key);
    (void)g->host.unregister_tick(g->tick);
    log("ends");
    delete g;
    g = nullptr;
}
