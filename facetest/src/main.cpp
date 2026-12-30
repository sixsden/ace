// Ace face test: a small VISE plugin for one question. Does the face of the person you pick load, show and stay?
// It never saves the game and never touches a save file.
#include <windows.h>
#include <vise.hpp>
#include <vise_game.hpp>

#include "ace/live/vise_natives.hpp"
#include "session.hpp"
#include "text.hpp"
#include <cstddef>
#include <ctime>
#include <fstream>

namespace {
using namespace ace::facetest;
constexpr uint32_t kKey = VK_HOME; // F1 to F12, Insert and Scroll Lock are taken on this PC

vise::Host g_host;
vise_handle_t g_tick{}, g_hud{}, g_key{};
std::filesystem::path g_dir;
ace::live::ViseNatives g_natives;
Session* g_session = nullptr; // made once and never deleted: see session.hpp
double g_seconds = 0;

void say(const std::string& text) // vise.log and ace-facetest.log beside the plugin
{
    std::ofstream out(g_dir / "ace-facetest.log", std::ios::app);
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    char stamp[40];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tm);
    char ms[16];
    std::snprintf(ms, sizeof ms, " %9.2f ", g_seconds);
    out << stamp << ms << text << '\n';
    for (std::size_t at = 0; at < text.size(); at += 810) g_host.log(VISE_LOG_INFO, "[ace-facetest] " + text.substr(at, 810));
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

void look_for_vanta()
{
    static bool there = false;
    if (there) return;
    std::error_code e;
    for (const wchar_t* other : {L"vanta.asi", L"VantaTrainer.asi"}) there = there || GetModuleHandleW(other) || std::filesystem::exists(g_dir / other, e);
    if (!there) return;
    say("VANTA or its trainer is loaded: nothing will be changed");
    g_session->block("VANTA is on. Close the game, take it out and start again.");
}

void on_tick(void*, double dt)
{
    const bool open = g_open.load();
    set_flags(open); // first: closing must give the keyboard back whatever else is wrong
    if (!g_session || !g_host.has_natives()) return;
    g_seconds += dt;
    if (static double next = 0; g_seconds >= next) { next = g_seconds + 1.0; look_for_vanta(); } // vanta.asi is loaded after this plugin
    if (open) {
        static constexpr uint32_t controls[] = {
            vise::game::joaat32("INPUT_LOOK_LR"), vise::game::joaat32("INPUT_LOOK_UD"), vise::game::joaat32("INPUT_MOVE_LR"),
            vise::game::joaat32("INPUT_MOVE_UD"), vise::game::joaat32("INPUT_ATTACK"),  vise::game::joaat32("INPUT_FRONTEND_PAUSE"),
        };
        for (const int32_t group : {0, 2}) for (const uint32_t control : controls) g_natives.tell(vise::natives::PAD::DISABLE_CONTROL_ACTION, group, control, true);
    }
    LARGE_INTEGER per_second, start, end;
    QueryPerformanceFrequency(&per_second);
    QueryPerformanceCounter(&start);
    g_session->tick(static_cast<int64_t>(g_seconds * 1000.0));
    QueryPerformanceCounter(&end);
    static double worst = 5.0; // only the records, or the log fills up
    if (const double ms = static_cast<double>(end.QuadPart - start.QuadPart) * 1000.0 / static_cast<double>(per_second.QuadPart); ms > worst * 1.2) {
        worst = ms;
        char text[64];
        std::snprintf(text, sizeof text, "slowest tick so far: %.1f ms", ms);
        say(text);
    }
}

void on_key(void*, uint32_t vk, int32_t down, uint32_t mods)
{
    if (!down || !g_session) return;
    const bool again = (mods & VISE_KEY_MOD_REPEAT) != 0;
    if (vk == kKey && !again) { g_open.store(!g_open.load()); return; }
    if (!g_open.load()) return;
    const auto menu = g_session->view().menu;
    const int n = static_cast<int>(menu.size());
    if (!n) return;
    const int at = std::min(g_selected.load(), n - 1);
    if (vk == VK_DOWN) g_selected.store((at + 1) % n);
    else if (vk == VK_UP) g_selected.store((at + n - 1) % n);
    else if (vk == VK_RETURN && !again) {
        const Entry& e = menu[static_cast<std::size_t>(at)];
        if (e.action == Action::Close) g_open.store(false);
        else if (e.on) g_session->press(e.action);
    }
}

struct Color { float r, g, b, a; };
constexpr Color kBg{0.035f, 0.035f, 0.04f, 0.97f}, kPanel{0.09f, 0.09f, 0.10f, 1.f}, kRed{0.86f, 0.10f, 0.14f, 1.f},
    kWhite{0.96f, 0.96f, 0.97f, 1.f}, kGrey{0.62f, 0.62f, 0.66f, 1.f}, kGreen{0.45f, 0.85f, 0.50f, 1.f}, kPink{1.f, 0.45f, 0.45f, 1.f};
void on_hud(void*, const vise_draw_api_v1* d) // render thread: draws a copy, asks the game nothing
{
    if (!d || !g_session || d->size < offsetof(vise_draw_api_v1, draw_text_px) + sizeof(d->draw_text_px)) return;
    const bool open = g_open.load();
    const View v = g_session->view();
    if (!open && v.banner.empty()) return;
    const auto rect = [d](float x, float y, float w, float h, Color c, float round) { d->draw_rect(d->ctx, x, y, w, h, c.r, c.g, c.b, c.a, round); };
    const auto text = [d](float x, float y, std::string_view s, float px, int32_t weight, Color c) { d->draw_text_px(d->ctx, x, y, vise::view(s), px, weight, c.r, c.g, c.b, c.a, 0); };
    float top = 20.f;
    if (!v.banner.empty()) { // also when the window is closed
        const auto lines = wrap(v.banner, 60);
        const float h = 74.f + 30.f * static_cast<float>(lines.size());
        rect(40.f, 24.f, 760.f, h, kRed, 10.f);
        top = 24.f + h + 8.f;
        text(64.f, 36.f, "DON'T SAVE", 34.f, 2, kWhite);
        for (std::size_t i = 0; i < lines.size(); ++i) text(64.f, 84.f + 28.f * static_cast<float>(i), lines[i], 20.f, 1, kWhite);
    }
    if (!open) return;
    const float w = 760.f, x = 40.f, y = std::max(top, (d->viewport_height - 580.f) * 0.5f), h = std::min(580.f, d->viewport_height - y - 8.f);
    rect(x, y, w, h, kBg, 10.f);
    rect(x, y, w, 3.f, kRed, 0.f);
    text(x + 24.f, y + 18.f, "ACE", 28.f, 2, kWhite);
    text(x + 92.f, y + 29.f, "face test  -  playing as " + v.who, 16.f, 0, kGrey);
    float at = y + 68.f;
    const int selected = std::min(g_selected.load(), static_cast<int>(v.menu.size()) - 1);
    for (int i = 0; i < static_cast<int>(v.menu.size()); ++i, at += 40.f) {
        const Entry& e = v.menu[static_cast<std::size_t>(i)];
        rect(x + 24.f, at, w - 48.f, 34.f, i == selected ? kRed : kPanel, 6.f);
        text(x + 38.f, at + 7.f, e.text, 16.f, i == selected ? 1 : 0, e.on ? kWhite : kGrey);
    }
    at = y + 320.f;
    for (auto& s : wrap(v.status, 78)) { text(x + 24.f, at, s, 18.f, 1, kWhite); at += 25.f; }
    if (!v.progress.empty()) { text(x + 24.f, at, v.progress, 15.f, 0, kGrey); at += 23.f; }
    at += 5.f;
    for (auto& l : v.lines) for (auto& s : wrap(l.text, 95)) {
        if (at > y + h - 54.f) break;
        text(x + 24.f, at, s, 15.f, 0, l.mood == 2 ? kPink : l.mood == 1 ? kGreen : kWhite);
        at += 21.f;
    }
    text(x + 24.f, y + h - 30.f, "Up and Down to choose, Enter to press, Home to close. You can't move or pause while this is open.", 13.f, 0, kGrey);
}

#ifdef ACE_TEST
CheckLimits g_check_limits{10'000, 60'000, 15'000, 90'000, 15'000, 3, 400, 2, 40}; // outfit 3 brings the first face in the pretend game: hidden people get their turn too
#else
CheckLimits g_check_limits{};
#endif
} // namespace

#ifdef ACE_TEST
extern "C" __declspec(dllexport) void ace_test_outfits(void* fn) { g_natives.use_outfit_list(reinterpret_cast<ace::live::ViseNatives::OutfitList>(fn)); }
extern "C" __declspec(dllexport) void ace_test_memory(void* table, void* count, void* lookup)
{
    const auto at = [](void* p) { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p)); };
    g_natives.use_memory({at(table), at(count)}, reinterpret_cast<ace::live::ViseNatives::Lookup>(lookup));
}
#endif

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    g_host = vise::Host(host);
    if (const auto s = g_host.check(); s != VISE_OK) return s;
    vise::fill_info(info, "ace-facetest", "0.3.0", "ace");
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
    g_natives.bind(g_host);
    say(g_natives.text() + ", build " + g_natives.build());
    say(g_natives.memory_text());
    ace::live::Options o;
    o.folder = g_dir;
    o.files = "ace-facetest";
    o.build = g_natives.build();
    o.hidden_people = true; // the README tells the player
    o.log = say;
    g_session = new Session(g_natives, std::move(o), g_check_limits);
    look_for_vanta();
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
}
