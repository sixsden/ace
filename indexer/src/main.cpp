// Ace index: a small VISE plugin that writes down which pieces the game itself knows. It only reads: see game.hpp.
// Window and keys as in the face test.
#include <windows.h>
#include <vise.hpp>
#include <vise_game.hpp>

#include "scan.hpp"
#include "real_game.hpp"
#include <cstddef>
#include <ctime>

namespace {
using namespace ace::index;
constexpr uint32_t kKey = VK_HOME;

vise::Host g_host;
vise_handle_t g_tick{}, g_hud{}, g_key{};
std::filesystem::path g_dir;
ViseGame g_game;
Store* g_store = nullptr;
Scan* g_scan = nullptr; // both made once and never deleted: the window may still draw while the plugin goes
double g_seconds = 0;

void say(const std::string& text) // vise.log and ace-index.log beside the plugin
{
    std::ofstream out(g_dir / "ace-index.log", std::ios::app);
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    char stamp[40];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tm);
    char ms[16];
    std::snprintf(ms, sizeof ms, " %9.2f ", g_seconds);
    out << stamp << ms << text << '\n';
    g_host.log(VISE_LOG_INFO, "[ace-index] " + text.substr(0, 800));
}

// ---- input flags of VISE, shared by all plugins: written on edges only ----
using SetInt = void(VISE_CALL*)(int32_t);
SetInt g_menu_open = nullptr, g_capture = nullptr;
std::atomic<bool> g_flags{false}, g_open{false};
std::atomic<int> g_selected{0};
void set_flags(bool on)
{
    if (g_flags.exchange(on) == on) return;
    if (g_menu_open) g_menu_open(on);
    if (g_capture) g_capture(on);
}

void look_for_others() // VANTA loads people too: the two together would count each other's wardrobes
{
    static bool there = false;
    if (there) return;
    std::error_code e;
    for (const wchar_t* other : {L"vanta.asi", L"VantaTrainer.asi", L"ace.asi", L"ace-facetest.asi", L"ace-savetest.asi"}) there = there || GetModuleHandleW(other) || std::filesystem::exists(g_dir / other, e);
    if (!there) return;
    say("another plugin that loads clothes is there: nothing will be started");
    g_scan->block("VANTA or another Ace plugin is on. Close the game, take it out and start again.");
}

void on_tick(void*, double dt)
{
    const bool open = g_open.load();
    set_flags(open); // first: closing must give the keyboard back whatever else is wrong
    if (!g_scan) return;
    if (!g_host.has_natives()) return g_scan->no_answer();
    g_seconds += dt;
    if (static double next = 0; g_seconds >= next) { next = g_seconds + 1.0; look_for_others(); }
    if (open) { // the window's own keys must not move the player. The one call that is no question: it only holds for this tick
        static constexpr uint32_t controls[] = {
            vise::game::joaat32("INPUT_LOOK_LR"), vise::game::joaat32("INPUT_LOOK_UD"), vise::game::joaat32("INPUT_MOVE_LR"),
            vise::game::joaat32("INPUT_MOVE_UD"), vise::game::joaat32("INPUT_ATTACK"),  vise::game::joaat32("INPUT_FRONTEND_PAUSE"),
        };
        for (const int32_t group : {0, 2}) for (const uint32_t control : controls) {
            vise::NativeCall c{};
            if (c.push_u64(static_cast<uint32_t>(group)) && c.push_u64(control) && c.push_u64(1)) (void)g_host.invoke_native(vise::natives::PAD::DISABLE_CONTROL_ACTION, c);
        }
    }
    g_scan->tick(static_cast<int64_t>(g_seconds * 1000.0));
}

void on_key(void*, uint32_t vk, int32_t down, uint32_t mods)
{
    if (!down || !g_scan) return;
    const bool again = (mods & VISE_KEY_MOD_REPEAT) != 0;
    if (vk == kKey && !again) { g_open.store(!g_open.load()); return; }
    if (!g_open.load()) return;
    const auto menu = g_scan->view().menu;
    const int n = static_cast<int>(menu.size());
    if (!n) return;
    const int at = std::min(g_selected.load(), n - 1);
    if (vk == VK_DOWN) g_selected.store((at + 1) % n);
    else if (vk == VK_UP) g_selected.store((at + n - 1) % n);
    else if (vk == VK_RETURN && !again) {
        const Entry& e = menu[static_cast<std::size_t>(at)];
        if (e.action == Action::Close) g_open.store(false);
        else if (e.on) g_scan->press(e.action);
    }
}

std::vector<std::string> wrap(const std::string& s, std::size_t width) // whole words
{
    std::vector<std::string> out;
    std::string line;
    for (std::size_t at = 0; at < s.size();) {
        const std::size_t space = s.find(' ', at);
        const std::string word = s.substr(at, space == std::string::npos ? space : space - at);
        if (!line.empty() && line.size() + 1 + word.size() > width) { out.push_back(line); line.clear(); }
        line += (line.empty() ? "" : " ") + word;
        at = space == std::string::npos ? s.size() : space + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

struct Color { float r, g, b, a; };
constexpr Color kBg{0.035f, 0.035f, 0.04f, 0.97f}, kPanel{0.09f, 0.09f, 0.10f, 1.f}, kRed{0.86f, 0.10f, 0.14f, 1.f},
    kWhite{0.96f, 0.96f, 0.97f, 1.f}, kGrey{0.62f, 0.62f, 0.66f, 1.f}, kGreen{0.45f, 0.85f, 0.50f, 1.f}, kPink{1.f, 0.45f, 0.45f, 1.f};
void on_hud(void*, const vise_draw_api_v1* d) // render thread: draws a copy, asks the game nothing
{
    if (!d || !g_scan || d->size < offsetof(vise_draw_api_v1, draw_text_px) + sizeof(d->draw_text_px)) return;
    const bool open = g_open.load();
    const View v = g_scan->view();
    if (!open && v.banner.empty()) return;
    const auto rect = [d](float x, float y, float w, float h, Color c, float round) { d->draw_rect(d->ctx, x, y, w, h, c.r, c.g, c.b, c.a, round); };
    const auto text = [d](float x, float y, std::string_view s, float px, int32_t weight, Color c) { d->draw_text_px(d->ctx, x, y, vise::view(s), px, weight, c.r, c.g, c.b, c.a, 0); };
    if (!open) {
        rect(40.f, 24.f, 660.f, 34.f, kBg, 8.f);
        text(54.f, 32.f, v.banner, 16.f, 0, kWhite);
        return;
    }
    const float w = 760.f, x = 40.f, h = std::min(560.f, d->viewport_height - 16.f), y = std::max(8.f, (d->viewport_height - h) * 0.5f);
    rect(x, y, w, h, kBg, 10.f);
    rect(x, y, w, 3.f, kRed, 0.f);
    text(x + 24.f, y + 18.f, "ACE", 28.f, 2, kWhite);
    text(x + 92.f, y + 29.f, "index  -  it only reads, your look and your save stay as they are", 16.f, 0, kGrey);
    float at = y + 68.f;
    const int selected = std::min(g_selected.load(), static_cast<int>(v.menu.size()) - 1);
    for (int i = 0; i < static_cast<int>(v.menu.size()); ++i, at += 40.f) {
        const Entry& e = v.menu[static_cast<std::size_t>(i)];
        rect(x + 24.f, at, w - 48.f, 34.f, i == selected ? kRed : kPanel, 6.f);
        text(x + 38.f, at + 7.f, e.text, 16.f, i == selected ? 1 : 0, e.on ? kWhite : kGrey);
    }
    at += 14.f;
    for (auto& s : wrap(v.status, 72)) { text(x + 24.f, at, s, 19.f, 1, kWhite); at += 26.f; }
    for (auto& s : wrap(v.progress, 92)) { text(x + 24.f, at, s, 15.f, 0, kGrey); at += 21.f; }
    at += 8.f;
    for (auto& l : v.lines) for (auto& s : wrap(l.text, 92)) {
        if (at > y + h - 54.f) break;
        text(x + 24.f, at, s, 15.f, 0, l.mood == 2 ? kPink : l.mood == 1 ? kGreen : kWhite);
        at += 21.f;
    }
    text(x + 24.f, y + h - 30.f, "Up and Down to choose, Enter to press, Home to close. You can't move while this is open. The scan goes on when it is closed.", 12.f, 0, kGrey);
}
} // namespace

#ifdef ACE_TEST
extern "C" __declspec(dllexport) void ace_test_game(const Tables* tables, void* outfits) { g_game.use({*tables, reinterpret_cast<OutfitList>(outfits), ""}); }
#endif

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    g_host = vise::Host(host);
    if (const auto s = g_host.check(); s != VISE_OK) return s;
    vise::fill_info(info, "ace-index", "0.1.0", "ace");
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&on_tick), &self);
    wchar_t path[1024]{};
    GetModuleFileNameW(self, path, 1023);
    g_dir = std::filesystem::path(path).parent_path();
    if (const HMODULE core = GetModuleHandleW(L"vise_core.dll")) {
        g_menu_open = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_menu_open")));
        g_capture = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_input_capture")));
    }
    say("==== started ====");
    std::string why = g_game.bind(g_host);
    const Tables& t = g_game.tables();
    say(why.empty() ? "tables found: " + hex(t.residents - t.image) + " " + hex(t.pieces - t.image) + " " + hex(t.outfits - t.image) + " " + hex(t.lists - t.image) + " " + hex(t.buckets - t.image) + " " + hex(t.pool - t.image) + ", locks " + hex(t.piece_lock - t.image) + " " + hex(t.home_lock - t.image) + ", build " + g_game.build() : "NOT USABLE: " + why + ", build " + g_game.build());
#ifdef ACE_TEST
    why.clear(); // the test program has none of the game's code: it brings its own tables
#endif
    Data data = real_data();
    Limits limits;
#ifdef ACE_TEST
    if (const auto more = reinterpret_cast<void (*)(Data*, Limits*)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(nullptr), "ace_test_data")))) more(&data, &limits);
#endif
    if (!why.empty()) why = "Ace can't read this game: " + why + ". Nothing will be done.";
    g_store = new Store(g_dir / "ace-index", g_game.build());
    g_scan = new Scan(g_game, *g_store, data, limits, say, why);
    look_for_others();
    vise_status_t s = g_host.register_hud(on_hud, nullptr, &g_hud);
    if (s == VISE_OK) s = g_host.register_key(on_key, nullptr, &g_key);
    if (s == VISE_OK) s = g_host.register_tick(on_tick, nullptr, &g_tick);
    return s;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    g_open.store(false);
    set_flags(false);
    (void)g_host.unregister_hud(g_hud);
    (void)g_host.unregister_key(g_key);
    (void)g_host.unregister_tick(g_tick);
    if (g_scan) g_scan->shut();
}
