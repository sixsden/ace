// Ace preview test: a small VISE plugin that films the played character the way Ace's menu will, and nothing else.
// It dresses nobody, makes nobody, saves nothing. Keys and log: preview/README.md. The preview itself: ../src.
#include <windows.h>
#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_natives.hpp>

#include "ace/live/live.hpp"
#include "ace/live/vise_natives.hpp"
#include "ace/preview/preview.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <filesystem>
#include <mutex>

namespace {
using namespace ace::preview;
namespace fs = std::filesystem;

vise::Host g_host;
vise_handle_t g_tick{}, g_hud{}, g_key{};
fs::path g_dir;                        // the plugin folder
ace::live::ViseNatives g_natives;
ace::live::Live* g_live = nullptr;     // both made once and never deleted: at the end there is no script tick any more
Preview* g_preview = nullptr;
HANDLE g_file = INVALID_HANDLE_VALUE;
double g_seconds = 0;                  // script ticks only: VISE's time steps added up. It stands still in a pause, so it is no clock for the preview

// what the keys say. Written on the window thread, read on the script tick and while drawing
std::atomic<bool> g_open{false}, g_shorter{false}, g_keep_idle{false}, g_first_person{false}, g_through{false}, g_far_cut{false}, g_unseen{false};
constexpr float kLamps[] = {1600, 600, 200, 0}, kDrift[] = {2, 4, 0};
std::atomic<int> g_lamps{0}, g_drift{0}; // places in these lists
std::atomic<int> g_view{0}, g_side{0}; // g_side: 1 = from behind, or the other hand
std::atomic<bool> g_there{false};      // B
std::atomic<std::uint64_t> g_crash_key{0};
std::atomic<bool> g_crash{false};
std::array<std::atomic<bool>, 256> g_held{};
std::atomic<std::uint64_t> g_drawn_at{0}, g_told_at{0}; // GetTickCount64: the last drawing, the last tick
std::atomic<float> g_width{1920}, g_height{1080}, g_curtain{0};
std::atomic<bool> g_bad_draw{false};   // a crash while drawing or in a key: caught here, the next tick gives the camera back

std::mutex g_lock;                     // for the two texts
std::string g_line, g_numbers;

void write_line(const char* text, std::size_t length) noexcept // no locks and no memory: also used after a crash
{
    if (g_file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[900];
    int n = std::snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d:%02d.%03d %.*s\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, static_cast<int>(std::min<std::size_t>(length, 800)), text);
    DWORD done = 0;
    if (n > 0) WriteFile(g_file, line, static_cast<DWORD>(std::min<int>(n, sizeof line - 1)), &done, nullptr);
}
void say(const std::string& text)      // ace-previewtest.log beside the plugin, and vise.log
{
    write_line(text.data(), text.size());
    g_host.log(VISE_LOG_INFO, "[ace-previewtest] " + text.substr(0, 810));
}

// The note that outlives the plugin, but not the game. Ace itself will use the same one, so either can clean up after the other
constexpr const wchar_t* kNote = L"ACE_PREVIEW";
std::string read_note()
{
    wchar_t text[128]{};
    const DWORD n = GetEnvironmentVariableW(kNote, text, 128);
    std::string out;
    for (DWORD i = 0; i < n && n < 128; ++i) out += static_cast<char>(text[i]);
    return out;
}
void write_note(const std::string& text) { SetEnvironmentVariableW(kNote, text.empty() ? nullptr : std::wstring(text.begin(), text.end()).c_str()); }

#ifdef ACE_TEST
std::atomic<std::int64_t> g_test_clock{-1};
#endif
std::int64_t steady_ms()               // the PC's own clock
{
#ifdef ACE_TEST
    if (g_test_clock.load() >= 0) return g_test_clock.load();
#endif
    LARGE_INTEGER t, per_second;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&per_second);
    return t.QuadPart / per_second.QuadPart * 1000 + t.QuadPart % per_second.QuadPart * 1000 / per_second.QuadPart;
}

// ---- input flags of VISE, shared by all plugins: written on edges only ----
using SetInt = void(VISE_CALL*)(int32_t);
SetInt g_menu_open = nullptr, g_capture = nullptr;
std::atomic<bool> g_flags{false};
void set_flags(bool on)
{
    if (g_flags.exchange(on) == on) return;
    if (g_menu_open) g_menu_open(on);
    if (g_capture) g_capture(on);
}
void hold_input()                      // Ace's own list (app/src/engine.cpp). Lasts one frame, so nothing has to be given back
{
    static constexpr auto controls = [] {
        constexpr std::string_view names[] = {
            "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_CANCEL",
            "INPUT_GAME_MENU_OPTION", "INPUT_GAME_MENU_TAB_LEFT", "INPUT_GAME_MENU_TAB_RIGHT", "INPUT_FRONTEND_UP", "INPUT_FRONTEND_DOWN", "INPUT_FRONTEND_LEFT",
            "INPUT_FRONTEND_RIGHT", "INPUT_FRONTEND_ACCEPT", "INPUT_FRONTEND_CANCEL", "INPUT_FRONTEND_X", "INPUT_FRONTEND_Y", "INPUT_PHONE", "INPUT_CELLPHONE_CANCEL",
            "INPUT_HUD_SPECIAL", "INPUT_SPECIAL_ABILITY", "INPUT_JUMP", "INPUT_SPRINT", "INPUT_ENTER", "INPUT_VEH_EXIT", "INPUT_ATTACK", "INPUT_AIM",
            "INPUT_MELEE_ATTACK_LIGHT", "INPUT_MELEE_ATTACK_HEAVY", "INPUT_RELOAD", "INPUT_OPEN_WHEEL_MENU", "INPUT_CONTEXT", "INPUT_CONTEXT_Y", "INPUT_COVER",
            "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_MOVE_UP_ONLY", "INPUT_MOVE_DOWN_ONLY", "INPUT_MOVE_LEFT_ONLY", "INPUT_MOVE_RIGHT_ONLY", "INPUT_DUCK", "INPUT_DIVE",
            "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_LOOK_BEHIND", "INPUT_NEXT_CAMERA", "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE",
            "INPUT_VEH_HORN", "INPUT_VEH_HANDBRAKE", "INPUT_VEH_ATTACK", "INPUT_VEH_AIM", "INPUT_SELECT_WEAPON", "INPUT_WEAPON_WHEEL_UD", "INPUT_WEAPON_WHEEL_LR",
            "INPUT_WEAPON_WHEEL_NEXT", "INPUT_WEAPON_WHEEL_PREV", "INPUT_SELECT_NEXT_WEAPON", "INPUT_SELECT_PREV_WEAPON", "INPUT_DRAW_WEAPON", "INPUT_ATTACK2",
            "INPUT_MELEE_ATTACK", "INPUT_MELEE_BLOCK", "INPUT_MELEE_ATTACK_ALTERNATE", "INPUT_CHARACTER_WHEEL", "INPUT_CONTEXT_SECONDARY", "INPUT_FRONTEND_PAUSE",
            "INPUT_FRONTEND_PAUSE_ALTERNATE"};
        std::array<std::uint32_t, std::size(names)> out{};
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = vise::game::joaat32(names[i]);
        return out;
    }();
    for (const std::int32_t group : {0, 2}) for (const std::uint32_t control : controls) g_natives.tell(vise::natives::PAD::DISABLE_CONTROL_ACTION, group, control, true);
    using Block = void (*)(std::uint32_t);
    static Block block = nullptr;
    if (!block) if (const HMODULE hook = GetModuleHandleW(L"ViceHook.dll")) block = reinterpret_cast<Block>(reinterpret_cast<void*>(GetProcAddress(hook, "blockGameInput")));
    if (block) block(1);               // keys that VODKA polls. Runs out by itself after the tick
}

// ---- may it run? ----
std::string g_refused;                 // script tick only. Not empty: why nothing is done here
std::string other_plugin()             // one that shares the key, the controls or the camera
{
    static constexpr const wchar_t* names[] = {L"ace.asi", L"ace-facetest.asi", L"ace-savetest.asi", L"ace-maketest.asi", L"ace-index.asi", L"vanta.asi", L"VantaTrainer.asi"};
    const auto plain = [](const std::wstring& w) { std::string s; for (const wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?'; return s; };
    std::error_code e;
    for (const wchar_t* n : names) if (GetModuleHandleW(n) || fs::exists(g_dir / n, e)) return plain(n);
    for (fs::directory_iterator it(g_dir, e), end; !e && it != end; it.increment(e)) { // an Ace plugin that is younger than this list
        std::wstring n = it->path().filename().wstring();
        std::transform(n.begin(), n.end(), n.begin(), [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
        if (n.starts_with(L"ace") && n.ends_with(L".asi") && !n.starts_with(L"ace-previewtest")) return plain(n);
    }
    return {};
}
void look_for_others()
{
    if (!g_refused.empty()) return;    // for good: until the game is started again
    const std::string other = other_plugin();
    if (other.empty()) return;
    g_refused = "This test is off, because " + other + " is there too. Close the game and turn on only the preview test.";
    say("refused: " + other + " is there too");
}

#ifdef ACE_TEST
std::atomic<int> g_focus{-1}, g_crash_at{0}; // 1: in the next drawing, 2: in the next key
#endif
bool in_front()                        // the game's window has the keyboard
{
#ifdef ACE_TEST
    if (g_focus.load() >= 0) return g_focus.load() != 0;
#endif
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

constexpr View kViews[] = {View::whole, View::upper, View::legs, View::feet, View::face, View::hands};
struct Free { float from, aspect; };
Free free_part()                        // what Ace's menu leaves free: it is drawn on a stage of 1600 x 900 in the middle
{
    const float w = std::max(g_width.load(), 1.f), h = std::max(g_height.load(), 1.f), k = std::min(w / 1600, h / 900);
    const float left = std::round((w - 1600 * k) / 2);
    return {std::min((left + (g_shorter ? 1140.f : 1240.f) * k) / w, .95f), w / h};
}

void tick(double dt)
{
    g_seconds += dt;
    const std::int64_t ms = steady_ms();
    const bool open = g_open.load() && !g_bad_draw.load();
    set_flags(open && g_refused.empty()); // first: closing must give the keyboard back whatever else is wrong
    if (!g_preview || !g_host.has_natives()) return;
    if (static double next = 0; g_seconds >= next) { next = g_seconds + 1; look_for_others(); } // others may be loaded after this one
    if (g_bad_draw.load()) if (static bool told = false; !told) { told = true; say("something crashed while drawing or in a key. The preview is off until the next start"); }

    // refused, or out after a crash: only a camera that is still on is given back
    const bool out = !g_refused.empty() || g_bad_draw.load();
    if (out && std::string_view(g_preview->numbers().state) == "off" && read_note().empty()) {
        g_curtain = 0;
        if (const std::unique_lock lock(g_lock, std::try_to_lock); lock) { g_line = g_refused; g_numbers.clear(); }
        return;
    }
    LARGE_INTEGER per_second, start, end;
    QueryPerformanceFrequency(&per_second);
    QueryPerformanceCounter(&start);

    g_live->tick(static_cast<std::int64_t>(g_seconds * 1000)); // as in Ace itself
    const bool front = in_front(), drawn = GetTickCount64() - g_drawn_at.load() < 1'500;
    if (!front) for (auto& k : g_held) k = false; // the key-up went to another window
    Now now;
    now.ms = ms;
    now.show = open && !out && front && drawn;
    now.calm = g_live->calm();
    now.loads = g_live->loads();
    now.who = g_live->played();
    now.shot = {kViews[std::clamp(g_view.load(), 0, 5)], g_view.load() == 5 ? g_side.load() ? -50.f : 50.f : g_side.load() ? 180.f : 0.f};
    const float step = static_cast<float>(std::min(dt, .1));
    const auto held = [](int more, int less) { return static_cast<float>(g_held[static_cast<std::size_t>(more)].load()) - static_cast<float>(g_held[static_cast<std::size_t>(less)].load()); };
    now.turn = held(VK_RIGHT, VK_LEFT) * 100 * step;
    now.tilt = held(VK_UP, VK_DOWN) * 35 * step;
    now.zoom = held(VK_PRIOR, VK_NEXT) * 7 * step;
    const Free part = free_part();
    now.free_from = part.from; now.aspect = part.aspect;
    now.lamps = kLamps[g_lamps.load()]; now.drift = kDrift[g_drift.load()]; now.first_person = g_first_person; now.hold_idle = g_keep_idle;
    now.through = g_through; now.far_cut = g_far_cut; now.unseen = g_unseen;
    if (static std::string before; open) { // which picture belongs to which switch
        char t[200];
        std::snprintf(t, sizeof t, "switches: lamps %.0f, slow movement %.0f, free from %.3f, idle camera %s, first person %s, through walls %s, background %s, also invisible %s", now.lamps, now.drift, now.free_from,
            now.hold_idle ? "kept away" : "as usual", now.first_person ? "yes" : "no", now.through ? "yes" : "no", now.far_cut ? "cut off" : "whole", now.unseen ? "yes" : "no");
        if (before != t) { before = t; say(before); }
    }
    if (open && !out) hold_input();

    const Shown shown = g_preview->tick(now);
    const Numbers n = g_preview->numbers();
    static std::int64_t on_at = -1;
    static bool was_on = false;
    const bool on = n.camera != 0;
    if (on && !was_on) on_at = ms;
    was_on = on;
    g_curtain = shown.curtain;
    if (g_there.exchange(false)) say(on ? "B: the picture is there " + std::to_string(ms - on_at) + " ms after the camera went on" : "B: pressed, but the camera is not on");
    if (g_crash.exchange(false)) {
        say("crash on purpose, state " + std::string(n.state));
        *reinterpret_cast<volatile int*>(std::uintptr_t{8}) = 0;
    }

    if (static int seen = -2; now.show && n.seen != seen) { seen = n.seen; say(seen < 0 ? "is she visible: no answer" : seen ? "is she visible: yes" : "is she visible: NO"); }
    static const char* told = "";
    if (now.show && std::string_view(told) != shown.line) { told = shown.line; if (*told) say(std::string("the line: ") + told); }
    QueryPerformanceCounter(&end);
    const double took = static_cast<double>(end.QuadPart - start.QuadPart) * 1000 / static_cast<double>(per_second.QuadPart);
    static double worst = 0, told_worst = .5; // only the records, or the log fills up
    worst = std::max(worst, took);
    if (took > told_worst * 1.2) { told_worst = took; char t[120]; std::snprintf(t, sizeof t, "slowest tick so far: %.2f ms, %s. The preview alone: average %.3f ms, slowest %.2f ms", took, n.state, n.average_us / 1000, n.worst_us / 1000); say(t); }
    static bool was_open = false;
    if (was_open && !now.show) { char t[160]; std::snprintf(t, sizeof t, "closed. The preview's time per tick: average %.3f ms, slowest %.2f ms. Cameras given back: %d", n.average_us / 1000, n.worst_us / 1000, n.releases); say(t); }
    was_open = now.show;

    char numbers[200]{};
    std::string line = shown.line;
    if (line.empty()) {
        const std::string_view state = n.state;
        if (state == "live") {
            const double side = n.side;
            line = std::string("Showing: ") + name_of(n.view) + (std::abs(side) < 30 ? ", from the front." : std::abs(side) > 150 ? ", from behind." : side > 0 ? ", from her left side." : ", from her right side.");
            if (now.who == ace::swap::Who::Jason) if (const auto at = line.find("her "); at != line.npos) line.replace(at, 3, "his");
            if (n.view == View::hands) line = side > 0 ? "Showing: left hand." : "Showing: right hand.";
        } else if (!g_live->calm()) line = "Waiting for the game.";
        else line = "Getting the camera ready.";
    }
    if (on) std::snprintf(numbers, sizeof numbers, "%s%s, %.1f m away, lens %.0f, %+.0f degrees, cut at %.1f m, slowest tick %.2f ms", name_of(n.view), n.tight ? " (tight)" : "", n.distance, n.lens, n.side, n.near_cut, worst);
    else std::snprintf(numbers, sizeof numbers, "legs %.2f, upright %.2f, slowest tick %.2f ms", n.legs, n.upright, worst);
    if (const std::unique_lock lock(g_lock, std::try_to_lock); lock) { g_line = std::move(line); g_numbers = numbers; } // never waits: a drawing that crashed may have kept it
}
void tick_caught(double dt)            // out of memory and the like. The next tick goes on
{
    try { tick(dt); }
    catch (const std::exception& e) { static int told = 0; if (told++ < 5) write_line(e.what(), std::strlen(e.what())); }
    g_preview ? g_preview->end_of_tick(steady_ms()) : void(); // tick() was not reached: that is closing
    g_told_at = GetTickCount64();
}
// VISE puts a plugin that crashes out of action and never ticks it again, so the camera has to go back in here, and then the crash goes on to VISE.
// But when a cutscene or another camera has the picture just then, script cameras can't be switched off yet: that would take it away.
// Only then the crash is kept here, and all the plugin does from now on is to switch them off when the other one is done.
bool g_debt = false, g_settled = false; // script tick only
LONG after_crash() noexcept            // still inside the crash: nothing was cleaned up, so no locks and no memory of this file
{
    bool owes = false;
    __try {
        if (g_preview) { g_preview->give_back(); owes = !g_debt && g_preview->owes(); }
        set_flags(false);
    } __except (EXCEPTION_EXECUTE_HANDLER) { owes = false; }
    static constexpr char gone[] = "CRASH in the tick. The camera was given back in the same tick. VISE takes the plugin out now";
    static constexpr char kept[] = "CRASH in the tick. Somebody else has the picture. The test is over, it only waits until script cameras can be switched off";
    owes ? write_line(kept, sizeof kept - 1) : write_line(gone, sizeof gone - 1);
    return owes ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}
void debt_tick() noexcept
{
    if (g_settled || !g_preview->settle_after_crash(steady_ms())) return;
    g_settled = true;
    static constexpr char text[] = "after the crash: script cameras are switched off, nothing is left to do";
    write_line(text, sizeof text - 1);
}
void on_tick(void*, double dt)
{
    __try { g_debt ? debt_tick() : tick_caught(dt); }
    __except (after_crash()) { g_debt = true; g_bad_draw = true; g_curtain = 0; }
}

void key(std::uint32_t vk, bool down, std::uint32_t mods)
{
#ifdef ACE_TEST
    if (g_crash_at.load() == 2) *reinterpret_cast<volatile int*>(std::uintptr_t{8}) = 0;
#endif
    if (vk < g_held.size()) g_held[vk] = down && g_open;
    if (!down || (mods & VISE_KEY_MOD_REPEAT)) return;
    if (vk == VK_HOME) { g_open = !g_open; g_crash_key = 0; if (!g_open) for (auto& k : g_held) k = false; return; }
    if (!g_open) return;
    if (vk >= '1' && vk <= '6') { const int v = static_cast<int>(vk - '1'); g_side = g_view == v ? !g_side : 0; g_view = v; }
    const auto turn_over = [](std::atomic<bool>& b) { b = !b; };
    switch (vk) {
    case 'L': g_lamps = (g_lamps + 1) % static_cast<int>(std::size(kLamps)); break;
    case 'D': g_drift = (g_drift + 1) % static_cast<int>(std::size(kDrift)); break;
    case 'W': turn_over(g_through); break;
    case 'C': turn_over(g_far_cut); break;
    case 'V': turn_over(g_unseen); break;
    case 'F': turn_over(g_shorter); break;
    case 'I': turn_over(g_keep_idle); break;
    case 'P': turn_over(g_first_person); break;
    case 'B': g_there = true; break;
    case 'K': { // twice within two seconds
        const std::uint64_t now = GetTickCount64(), before = g_crash_key.exchange(now);
        if (before && now - before < 2'000) g_crash = true;
        break;
    }
    default: break;
    }
}
// A crash in a key or while drawing must not reach VISE: it would take the plugin out before the next tick, and the camera would stay
void on_key(void*, std::uint32_t vk, std::int32_t down, std::uint32_t mods)
{
    if (g_bad_draw.load()) return;
    __try { key(vk, down != 0, mods); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_bad_draw = true; }
}

std::vector<std::string> wrap(const std::string& text, std::size_t most)
{
    std::vector<std::string> out;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = std::min(at + most, text.size());
        if (end < text.size()) if (const auto space = text.rfind(' ', end); space != text.npos && space > at) end = space;
        out.push_back(text.substr(at, end - at));
        at = end < text.size() && text[end] == ' ' ? end + 1 : end;
    }
    return out;
}
void draw(const vise_draw_api_v1* d)   // render thread: draws a copy, asks the game nothing
{
    if (!d || d->size < offsetof(vise_draw_api_v1, draw_rect_gradient) + sizeof(d->draw_rect_gradient) || d->size < offsetof(vise_draw_api_v1, draw_text_px) + sizeof(d->draw_text_px)) return;
    if (d->viewport_width >= 320 && d->viewport_height >= 200) { g_width = d->viewport_width; g_height = d->viewport_height; }
    g_drawn_at = GetTickCount64();
#ifdef ACE_TEST
    if (g_crash_at.load() == 1) *reinterpret_cast<volatile int*>(std::uintptr_t{8}) = 0;
#endif
    if (!g_open) return;
    const float vw = d->viewport_width, vh = d->viewport_height, k = std::min(vw / 1600, vh / 900);
    const float left = std::round((vw - 1600 * k) / 2), top = std::round((vh - 900 * k) / 2);
    // the dark: only while the ticks go on, so nobody is left in it
    const float dark = GetTickCount64() - g_told_at.load() < 500 ? g_curtain.load() : 0;
    const float solid = left + (g_shorter ? 1040.f : 1090.f) * k, clear = left + (g_shorter ? 1140.f : 1240.f) * k, shade = top + 770 * k;
    if (dark > 0) d->draw_rect(d->ctx, solid, 0, vw - solid, vh, 0, 0, 0, dark, 0);
    // Ace's menu: black, then a fade, and a little shade at the bottom. The same places as in app/src/menu.cpp
    d->draw_rect(d->ctx, 0, 0, solid, vh, 0, 0, 0, .97f, 0);
    d->draw_rect_gradient(d->ctx, solid, 0, clear - solid, vh, 0, 0, 0, .97f, 0, 0, 0, 0, VISE_GRADIENT_HORIZONTAL);
    d->draw_rect_gradient(d->ctx, solid, shade, vw - solid, vh - shade, 0, 0, 0, 0, 0, 0, 0, .8f, VISE_GRADIENT_VERTICAL);
    std::string line, numbers;
    { const std::scoped_lock lock(g_lock); line = g_line; numbers = g_numbers; } // the tick holds it for a moment only
    const auto text = [&](float x, float y, std::string_view s, float px, int weight, float grey) { d->draw_text_px(d->ctx, left + x * k, top + y * k, vise::view(s), px * k, weight, grey, grey, grey, 1, 0); };
    text(60, 60, "ACE", 44, 2, .97f);
    text(160, 80, "preview test. It only shows, it changes nothing.", 20, 0, .62f);
    float y = 170;
    for (const auto& l : wrap(line, 60)) { text(60, y, l, 32, 1, .97f); y += 42; }
    text(60, y + 6, numbers, 17, 0, .5f);
    const auto on = [](bool b) { return b ? "on" : "off"; };
    const std::string keys[][2] = {
        {"1 2 3 4 5 6", "Whole body, upper body, legs, feet, face, hand"}, {"", "The same key again: from behind, or the other hand"},
        {"Left, Right", "Turn"}, {"Up, Down", "Higher, lower"}, {"PageUp, PageDown", "Nearer, farther"},
        {"L", kLamps[g_lamps.load()] > 0 ? "Lamps: " + std::to_string(static_cast<int>(kLamps[g_lamps.load()])) : "Lamps: off"},
        {"D", std::string("Slow movement: ") + (g_drift.load() == 0 ? "a little" : g_drift.load() == 1 ? "more" : "off")},
        {"W", std::string("Look through walls: ") + on(g_through)}, {"C", std::string("Cut off the background: ") + on(g_far_cut)}, {"F", std::string("Free part: ") + (g_shorter ? "wider" : "as in Ace now")},
        {"I", std::string("Keep the game's idle camera away: ") + on(g_keep_idle)}, {"P", std::string("Also in first person: ") + on(g_first_person)},
        {"V", std::string("Also when the game calls her invisible: ") + on(g_unseen)},
        {"B", "Press it when the picture appears for the first time"}, {"K, twice", "Crash on purpose. The last step of the test"}, {"Home", "Close"}};
    y = 345;
    for (const auto& [name, what] : keys) { text(60, y, name, 20, 1, .97f); text(290, y, what, 20, 0, .7f); y += 29; }
    text(60, 830, "You can't move while this is open. Don't save during the test.", 18, 0, .5f);
}
void on_hud(void*, const vise_draw_api_v1* d)
{
    if (g_bad_draw.load()) return;
    __try { draw(d); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_bad_draw = true; }
}
} // namespace

#ifdef ACE_TEST
extern "C" __declspec(dllexport) void ace_test_focus(int on) { g_focus = on; }
extern "C" __declspec(dllexport) void ace_test_crash(int where) { g_crash_at = where; }
extern "C" __declspec(dllexport) void ace_test_clock(long long ms) { g_test_clock = ms; }
#endif

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    g_host = vise::Host(host);
    if (const auto s = g_host.check(); s != VISE_OK) return s;
    vise::fill_info(info, "ace-previewtest", "0.1.0", "ace");
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&on_tick), &self);
    wchar_t path[1024]{};
    GetModuleFileNameW(self, path, 1023);
    g_dir = fs::path(path).parent_path();
    if (g_dir.filename() == L".vise-hot") g_dir = g_dir.parent_path(); // VISE runs a copy from there when it watches plugins
    if (const HMODULE core = GetModuleHandleW(L"vise_core.dll")) {
        g_menu_open = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_menu_open")));
        g_capture = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_input_capture")));
    }
    g_file = CreateFileW((g_dir / L"ace-previewtest.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    say("==== started ====");
    g_natives.bind(g_host);
    say("game build " + g_natives.build());
    ace::live::Options live;           // only used to see who is played and when a save was loaded. It writes no file here
    live.folder = g_dir;
    live.files = "ace-previewtest";
    live.build = g_natives.build();
    live.log = say;
    g_live = new ace::live::Live(g_natives, std::move(live));
    Options o;
    o.log = say;
    o.read_note = read_note;
    o.write_note = write_note;
    o.detail = true;
    g_preview = new Preview(g_natives, std::move(o));
    look_for_others();
    vise_status_t s = g_host.register_hud(on_hud, nullptr, &g_hud);
    if (s == VISE_OK) s = g_host.register_key(on_key, nullptr, &g_key);
    if (s == VISE_OK) s = g_host.register_tick(on_tick, nullptr, &g_tick);
    return s;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    // Natives don't answer here any more. If the camera is on, the note says so, and the next Ace gives it back in its first tick
    g_open = false;
    set_flags(false);
    (void)g_host.unregister_hud(g_hud);
    (void)g_host.unregister_key(g_key);
    (void)g_host.unregister_tick(g_tick);
    say("==== stopped ====");
    if (g_file != INVALID_HANDLE_VALUE) CloseHandle(std::exchange(g_file, INVALID_HANDLE_VALUE));
}
