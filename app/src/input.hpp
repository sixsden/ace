// Mouse and keyboard while the menu is open. Why the mouse needs a hook:
// VODKA may hide the real pointer or pin it to the middle, so Ace adds up the movements and draws its own.
#pragma once

#include <vise.h>
#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ace {

struct KeyEvent {
    std::uint32_t vk = 0;    // 0 for text
    std::uint32_t mods = 0;  // VISE_KEY_MOD_*
    std::string text;        // UTF-8
};

// What a key types with a layout. Dead keys (accents) are remembered in `dead` and joined to the next letter.
std::string typed(std::uint32_t vk, std::uint32_t mods, bool caps, bool num, HKL layout, wchar_t& dead);
std::string join_dead(wchar_t dead, const wchar_t* next, int count); // for typed() and its test
std::string narrow(std::wstring_view text);
std::wstring wide(std::string_view text);

struct Mouse {
    float x = 0, y = 0;      // screen
    bool down = false, clicked = false;
    float wheel = 0;         // notches since the last frame, up is positive
};

class Input {
public:
    void start();            // starts the hook thread; the hook itself exists only while the menu is open
    void stop();             // releases everything and joins

    // Any thread
    bool open() const { return open_.load(std::memory_order_acquire); }
    void set_open(bool on);
    std::uint32_t openings() const { return openings_; } // goes up every time it is opened
    // Whether the game's input is to be held back right now: open, in front, and the menu is really being drawn.
    bool blocking() const { return blocking_.load(std::memory_order_acquire); }
    // Closed, and a key that went down while Ace was open is still down: the game must not see that press. Escape would open its own pause
    // menu, and the up arrow would answer the phone. One second at most, in case a release gets lost.
    bool lingering() const;

    // Whether VISE's "a menu is open" flag is up because of Ace.
    bool own_flags() const { return flags_on_; }

    // Window thread
    void key(std::uint32_t vk, bool down, std::uint32_t mods);

    // Render thread, once a frame while open. `fresh` starts with the pointer in the middle.
    void frame(float width, float height, bool fresh, Mouse& mouse, std::vector<KeyEvent>& keys);

    // Script thread, every tick: switches VISE's two shared flags, on edges only. Returns whether to hold the controls.
    bool tick();

    // The hook's own decision, without the hook, so that the test can use it. Returns whether the game must not see it.
    bool mouse_message(WPARAM message, int dx, int dy, int wheel, bool over_game);
    void assume_focus(int yes) { assumed_focus_ = yes; } // test only: -1 asks Windows

private:
    void run();
    bool focused() const;
    void flags(bool on);
    static LRESULT CALLBACK hook(int code, WPARAM message, LPARAM data);

    std::atomic<bool> open_{false}, blocking_{false}, flags_on_{false};
    std::atomic<std::uint64_t> last_frame_{0}, flags_wrong_since_{0}, linger_until_{0};
    std::array<std::atomic<bool>, 256> held_{}; // keys that went down while Ace had them
    std::atomic<int> held_count_{0};
    void forget_held();
    std::atomic<int> dx_{0}, dy_{0}, wheel_{0}, assumed_focus_{-1};
    std::atomic<bool> down_{false};
    std::atomic<std::uint32_t> clicks_{0}, openings_{0};
    std::uint32_t clicks_seen_ = 0;
    float x_ = 0, y_ = 0;
    std::mutex keys_mutex_;
    std::vector<KeyEvent> keys_;
    wchar_t dead_ = 0;
    std::thread thread_;
    std::atomic<DWORD> thread_id_{0};
    std::mutex flags_mutex_;
    using SetInt = void(VISE_CALL*)(std::int32_t);
    SetInt set_menu_open_ = nullptr, set_capture_ = nullptr;
    // ViceHook's list of who has the input. It clears its block of polled keys every tick and renews it at once for whoever is on top of this
    // list, so no key slips through between the clearing and Ace's own tick. 0: not in the list, and Engine::hold_input() alone has to do.
    int owner_ = 0;
};

} // namespace ace
