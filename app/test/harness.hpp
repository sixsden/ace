// Drives a real plugin file with VISE's real offline Core: mouse, keyboard, the text the menu draws, and pictures.
// Used by fake_game.cpp (the menu alone) and chain_test.cpp (with a pretend game behind the natives).
#pragma once
#include <array>
#include "soft_draw.hpp"

#include <vise.hpp>
#include <vise_natives.hpp>
#include <vise_game.hpp>
#include <vise/native_registry.hpp>
#include <vise/offline_core.hpp>
#include <vise/offline_plugin.hpp>
#include <windows.h>
#include <intrin.h>
#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>

inline int failures = 0, held = 0; // held: frames in which Ace held the game's controls
inline std::set<std::pair<std::int32_t, std::uint32_t>>* last_controls = nullptr; // not null: which ones, by group and name
inline void expect(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += !ok;
}
inline std::string log_text; // of VISE and the plugins: a crash inside a callback is only written there
// A crash that VISE caught, or one that Ace caught itself (plugin.cpp). Empty: none
inline std::string crash_in_log()
{
    const std::size_t at = std::min(log_text.find("faulted"), log_text.find("Ace has crashed"));
    return at == std::string::npos ? std::string() : log_text.substr(at, 160);
}
// All that may ever stand over the character: the lines of the live picture (preview/src/preview.cpp)
inline constexpr const char* kPictureLines[] = {"The preview comes back after this scene.", "There is no preview during a mission.", "Get out of the vehicle to see the preview.", "Stand up to see the preview.",
    "Get out of the water to see the preview.", "Stand still to see the preview.", "There is no preview during a fight.", "Load your save again to see the preview.", "Switch to third person to see the preview.",
    "Another camera is on. The preview starts when it is free.", "Another camera is on. Is the picture stuck? Close this menu and open it again.", "There is no room for the camera here.",
    "The preview is off right now. The menu works as usual.", "Getting the camera ready.", "Not everything can be shown here. Step away from walls and railings.", "No better view here. Step away from walls and railings.", "Too little room here to show the upper body. Take a few steps.",
    "Too little room here to show the legs. Take a few steps.", "Too little room here to show the shoes. Take a few steps.", "Too little room here to show the face. Take a few steps.", "Too little room here to show the hands. Take a few steps."};
inline void keep_log(void*, vise_log_level_t, vise_str_view_t text) noexcept { log_text.append(text.data, text.len).push_back('\n'); }

struct Session {
    SoftDraw& soft;
    vise::core::NativeRegistry registry;
    OfflineModule module;
    vise::offline::Core core;
    vise::offline::Core::Plugin plugin;
    int (*mouse_message)(std::uint32_t, int, int, int) = nullptr;
    void (*focus)(int) = nullptr;
    int (*blocking)() = nullptr;
    void (*set_clipboard)(const char*) = nullptr;
    const char* (*copied)() = nullptr;
    double (*art)(std::uint32_t*) = nullptr;
    void (*time)(double*, double*) = nullptr;
    int (*dead)(wchar_t, wchar_t, char*, int) = nullptr;
    int (*typed)(std::uint32_t, std::uint32_t, int, HKL, char*, int) = nullptr;
    bool ok = false, started_ok = false;
    int mx = 0, my = 0;

    template <class F> void find(F& to, const char* name)
    {
        to = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(module_path.c_str()), name)));
        if (!to) ok = false;
    }
    std::wstring module_path;
    std::function<void(int)> before_tick; // the pretend game goes on by so many milliseconds
    std::function<void()> after_tick;
    Session(SoftDraw& s, const std::filesystem::path& file, const std::function<void(vise::core::NativeRegistry&)>& more = {}) : soft(s), module(file), core(keep_log, nullptr, true), plugin(core), module_path(file.wstring())
    {
        registry.register_native(vise::natives::PAD::DISABLE_CONTROL_ACTION, [](void*, vise::core::NativeCallContext& c) noexcept -> vise_status_t { ++held; if (last_controls) last_controls->insert({static_cast<std::int32_t>(c.arg_u64(0)), static_cast<std::uint32_t>(c.arg_u64(1))}); return VISE_OK; });
        if (more) more(registry);
        core.set_native_registry(&registry);
        const auto started = vise::offline::start_offline_plugin(module, plugin);
        ok = started_ok = started.error == vise::offline::PluginLoadError::none;
        if (!ok) return;
        find(mouse_message, "ace_test_mouse"), find(focus, "ace_test_focus"), find(blocking, "ace_test_blocking"), find(set_clipboard, "ace_test_clipboard");
        find(copied, "ace_test_copied"), find(art, "ace_test_art"), find(time, "ace_test_time"), find(dead, "ace_test_dead"), find(typed, "ace_test_typed");
        if (ok) focus(1); // never the real mouse hook: with an assumed focus Ace does not install it
    }
    void tick(int ms)
    {
        if (before_tick) before_tick(ms);
        core.dispatch(before_tick ? ms / 1000.0 : 1.0 / 60);
        if (after_tick) after_tick();
    }
    void frame(int wait = 0, bool tick = true)
    {
        if (tick) this->tick(1000 / 60);
        soft.begin();
        core.dispatch_hud(&soft.table);
        soft.end();
        if (wait) Sleep(static_cast<DWORD>(wait));
    }
    void frames(int n, int wait = 4) { while (n--) frame(wait); }
    float k() const { return std::min(static_cast<float>(soft.w) / 1600.f, static_cast<float>(soft.h) / 900.f); }
    bool showing()
    {
        frame();
        return soft.all_text().find("Copy outfit code") != std::string::npos; // the closed menu may show a warning
    }
    void open()
    {
        if (showing()) return;
        core.dispatch_key(VK_HOME, true);
        core.dispatch_key(VK_HOME, false);
        mx = soft.w / 2, my = soft.h / 2;
        frames(12, 8);
    }
    void close()
    {
        if (!showing()) return;
        core.dispatch_key(VK_HOME, true);
        frames(3);
    }
    void resize(int w, int h)
    {
        close();
        soft.size(w, h);
        open();
    }
    // After 1.5 real seconds without a frame Ace lets go of the mouse, and takes it back within 0.1 s once the menu is drawn again. A player's menu is
    // drawn all the time. A test on a loaded PC may take longer than that between two frames, and the next movement would get lost.
    void holds_mouse() { for (int i = 0; i < 50 && !blocking(); ++i) frame(0, false), Sleep(10); }
    void mouse_to_corner() // after the size changed: the pointer is where the plugin thinks it is again
    {
        holds_mouse();
        mouse_message(WM_MOUSEMOVE, -20000, -20000, 0);
        mx = my = 0;
        frame();
    }
    // Stage units, as in the draft's CSS
    void point(float x, float y)
    {
        const int px = static_cast<int>(std::lround((static_cast<float>(soft.w) - 1600 * k()) * .5f + x * k())), py = static_cast<int>(std::lround((static_cast<float>(soft.h) - 900 * k()) * .5f + y * k()));
        holds_mouse();
        mouse_message(WM_MOUSEMOVE, px - mx, py - my, 0);
        mx = px, my = py;
        frame();
    }
    void click(float x, float y)
    {
        point(x, y);
        mouse_message(WM_LBUTTONDOWN, 0, 0, 0);
        frame();
        mouse_message(WM_LBUTTONUP, 0, 0, 0);
        frames(4);
    }
    // Clicks a piece of text, wherever the menu put it.
    // "Clothing#2" is the second one with that text.
    bool click_text(std::string s)
    {
        frame();
        int skip = 0;
        if (s.size() > 2 && s[s.size() - 2] == '#') skip = s.back() - '1', s.resize(s.size() - 2);
        for (const auto& t : soft.texts)
            if (t.s == s && skip-- == 0) {
                const float left = (static_cast<float>(soft.w) - 1600 * k()) * .5f, top = (static_cast<float>(soft.h) - 900 * k()) * .5f;
                click((t.x + t.w * .5f - left) / k(), (t.y + t.h * .5f - top) / k());
                return true;
            }
        std::printf("     no text \"%s\"\n", s.c_str());
        return false;
    }
    bool focused(const std::string& s) // the white ring is around this text
    {
        frame();
        return std::any_of(soft.texts.begin(), soft.texts.end(), [&](const auto& t) { return t.s == s && t.x > soft.ring[0] && t.y > soft.ring[1] && t.x + t.w < soft.ring[2] && t.y + t.h < soft.ring[3]; });
    }
    bool tab_to_search() // the box at the top of a page's list
    {
        for (int i = 0; i < 70; ++i) {
            frame();
            const float left = (static_cast<float>(soft.w) - 1600 * k()) * .5f, top = (static_cast<float>(soft.h) - 900 * k()) * .5f, x = left + 300 * k(), y = top + 360 * k();
            if (soft.ring[0] < x && soft.ring[2] > x && soft.ring[1] < y && soft.ring[3] > y && soft.ring[3] - soft.ring[1] < 80 * k()) return true;
            key(VK_TAB);
        }
        return false;
    }
    bool tab_to(const std::string& s) { for (int i = 0; i < 70; ++i) { if (focused(s)) return true; key(VK_TAB); } return false; }
    // A red button with white words can be used, one with quiet words can't. The last text counts: the buttons come after the lists
    bool lit(const std::string& s)
    {
        frame();
        const auto t = std::find_if(soft.texts.rbegin(), soft.texts.rend(), [&](const auto& x) { return x.s == s; });
        return t != soft.texts.rend() && t->rgb[0] > .95f && t->rgb[1] > .95f && t->rgb[2] > .95f;
    }
    void key(std::uint32_t vk, std::uint32_t mods = 0)
    {
        if (soft.calls) holds_mouse(); // Ace takes keys only while it keeps them from the game
        core.dispatch_key(vk, true, mods);
        core.dispatch_key(vk, false, mods);
        frame(1);
    }
    void type(const char* s)
    {
        for (; *s; ++s) {
            const SHORT k2 = VkKeyScanW(static_cast<wchar_t>(*s));
            core.dispatch_key(LOBYTE(k2), true, HIBYTE(k2) & 1 ? VISE_KEY_MOD_SHIFT : 0u);
        }
        frames(4);
    }
    bool shows(const std::string& s)
    {
        frame();
        return soft.all_text().find(s) != std::string::npos;
    }
    // Waits, up to about two seconds, until the text is there.
    bool gets(const std::string& s)
    {
        for (int i = 0; i < 200; ++i)
            if (shows(s)) return true;
            else Sleep(8);
        return false;
    }
    void shot(const std::filesystem::path& file)
    {
        frames(30, 8); // the pictures and the art are made by a thread
        soft.paint = true;
        soft.begin();
        core.dispatch_hud(&soft.table);
        soft.paint = false;
        soft.end();
        if (!soft.save(file)) expect(false, "save " + file.string());
    }
    // What the panel on the right says between two heights, in stage units
    std::string panel(float from, float to)
    {
        frame();
        std::string all;
        const float left = (static_cast<float>(soft.w) - 1600 * k()) * .5f, top = (static_cast<float>(soft.h) - 900 * k()) * .5f;
        for (const auto& t : soft.texts)
            if (const float x = (t.x - left) / k(), y = (t.y + t.h * .5f - top) / k(); x >= 768 && x < 1080 && y >= from && y < to) all += (all.empty() ? "" : " ") + t.s;
        return all;
    }
    std::string about_piece() { return panel(290, 600); }  // over the red button
    std::string hash_row() { return panel(687, 722); }      // "Hash 0x4C919E47 Copy hash", empty: none
    std::string panel_hash() { const std::string row = hash_row(); const auto at = row.find("0x"); return at == std::string::npos ? std::string() : row.substr(at, 10); }
    // Two texts on one spot, a text outside the screen, or one that its box cuts off.
    int crowded(const std::string& where)
    {
        frame();
        int bad = 0;
        const auto& all = soft.texts;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const auto& a = all[i];
            const float ax0 = std::max(a.x, a.clip[0]), ax1 = std::min(a.x + a.w, a.clip[2]), ay0 = a.y + a.h * .2f, ay1 = a.y + a.h * .8f;
            if (a.s.size() > 190) continue; // a long code in its line: drawn around the caret, and the line cuts it off on purpose
            if (a.x < 0 || a.y < 0 || a.x + a.w > static_cast<float>(soft.w) + .5f || a.y + a.h > static_cast<float>(soft.h) + .5f)
                ++bad, std::printf("     %s: outside the screen: %s\n", where.c_str(), a.s.c_str());
            for (std::size_t j = i + 1; j < all.size(); ++j) {
                const auto& b = all[j];
                const float bx0 = std::max(b.x, b.clip[0]), bx1 = std::min(b.x + b.w, b.clip[2]), by0 = b.y + b.h * .2f, by1 = b.y + b.h * .8f;
                if (std::min(ax1, bx1) - std::max(ax0, bx0) > 1 && std::min(ay1, by1) - std::max(ay0, by0) > 0)
                    ++bad, std::printf("     %s: overlap: \"%s\" and \"%s\"\n", where.c_str(), a.s.c_str(), b.s.c_str());
            }
        }
        // The character's part of the screen stays free: no text right of the panels, but for one whole line of the live picture, all of it in there
        std::string over;
        bool inside = true;
        const float left = (static_cast<float>(soft.w) - 1600 * k()) * .5f;
        for (const auto& a : all)
            if ((a.x + a.w - left) / k() > 1081) over += (over.empty() ? "" : " ") + a.s, inside = inside && (a.x - left) / k() >= 1140;
        if (!over.empty() && !(inside && std::find(std::begin(kPictureLines), std::end(kPictureLines), over) != std::end(kPictureLines)))
            ++bad, std::printf("     %s: over the character: %s\n", where.c_str(), over.c_str());
        return bad;
    }
};
inline int (*fake_flags)(int*) = nullptr;
inline int flags() { int n = 0; return fake_flags(&n); }
