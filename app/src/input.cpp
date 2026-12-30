#include "input.hpp"

#include <algorithm>
#include <utility>

namespace ace {
namespace {
Input* g_input = nullptr; // for the hook procedure, which has no user pointer
constexpr std::uint64_t kLinger = 1000;     // ms after closing at which the keys go back to the game even without a key-up
constexpr std::uint64_t kDrawnWithin = 1500; // ms without a frame after which the menu counts as not visible

// Whether `p` is over the game's window and that window is in front.
bool over_game(POINT p)
{
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    RECT client{};
    return window && process == GetCurrentProcessId() && GetClientRect(window, &client) && ScreenToClient(window, &p) && PtInRect(&client, p);
}
} // namespace

std::string narrow(std::wstring_view text)
{
    std::string out(static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}
std::wstring wide(std::string_view text)
{
    std::wstring out(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()));
    return out;
}

std::string join_dead(wchar_t dead, const wchar_t* next, int count)
{
    static constexpr struct { wchar_t dead, mark; } marks[] = {
        {L'\u00B4', L'\u0301'}, {L'\'', L'\u0301'}, {L'`', L'\u0300'}, {L'^', L'\u0302'}, {L'~', L'\u0303'}, {L'\u00A8', L'\u0308'}, {L'"', L'\u0308'},
        {L'\u00B8', L'\u0327'}, {L',', L'\u0327'}, {L'\u02C7', L'\u030C'}, {L'\u00B0', L'\u030A'}, {L'\u02DA', L'\u030A'}, {L'\u02D8', L'\u0306'}, {L'\u02D9', L'\u0307'},
        {L'\u02DD', L'\u030B'}, {L'\u02DB', L'\u0328'}, {L'\u00AF', L'\u0304'}};
    if (count == 1 && *next == L' ')
        return narrow(std::wstring_view(&dead, 1)); // accent and space give the accent itself
    for (const auto& m : marks)
        if (m.dead == dead && count == 1) {
            const wchar_t pair[2] = {*next, m.mark};
            wchar_t joined[4]{};
            if (NormalizeString(NormalizationC, pair, 2, joined, 4) == 1)
                return narrow(std::wstring_view(joined, 1));
        }
    return narrow(std::wstring(1, dead) + std::wstring(next, static_cast<std::size_t>(count)));
}
std::string typed(std::uint32_t vk, std::uint32_t mods, bool caps, bool num, HKL layout, wchar_t& dead)
{
    const bool ctrl = mods & VISE_KEY_MOD_CTRL, alt = mods & VISE_KEY_MOD_ALT;
    if (ctrl != alt) // a shortcut; both together are AltGr, which types
        return {};
    BYTE state[256]{};
    if (mods & VISE_KEY_MOD_SHIFT) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
    if (ctrl) state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_MENU] = state[VK_RMENU] = 0x80;
    if (caps) state[VK_CAPITAL] = 1;
    if (num) state[VK_NUMLOCK] = 1;
    wchar_t text[8]{};
    constexpr UINT leave_keyboard_alone = 1u << 2; // the game's own accent state stays as it is
    const int n = ToUnicodeEx(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout), state, text, 8, leave_keyboard_alone, layout);
    if (n < 0) {
        const wchar_t before = std::exchange(dead, text[0]);
        return before ? narrow(std::wstring_view(&before, 1)) : std::string{};
    }
    if (n == 0 || text[0] < 0x20 || text[0] == 0x7F)
        return {};
    if (const wchar_t before = std::exchange(dead, L'\0'))
        return join_dead(before, text, n);
    return narrow(std::wstring_view(text, static_cast<std::size_t>(n)));
}

void Input::start()
{
    if (const HMODULE core = GetModuleHandleW(L"vise_core.dll")) {
        set_menu_open_ = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_menu_open")));
        set_capture_ = reinterpret_cast<SetInt>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_set_input_capture")));
    }
    g_input = this;
    thread_ = std::thread([this] { run(); });
}
void Input::stop()
{
    open_ = false;
    blocking_ = false;
    forget_held();
    if (thread_.joinable()) {
        while (!thread_id_.load()) // its message queue has to exist before it can be told to quit
            Sleep(1);
        PostThreadMessageW(thread_id_, WM_QUIT, 0, 0);
        thread_.join();
    }
    flags(false);
    g_input = nullptr;
}
void Input::set_open(bool on)
{
    if (on) {
        last_frame_ = GetTickCount64(); // drawing starts with the next frame
        std::lock_guard lock(keys_mutex_);
        keys_.clear();
        dead_ = 0;
        ++openings_;
        forget_held();
    }
    down_ = false;
    linger_until_ = on ? 0 : GetTickCount64() + kLinger;
    open_.store(on, std::memory_order_release);
    blocking_ = on && focused(); // at once: the next key may come before the other thread has noticed
    if (const DWORD id = thread_id_)
        PostThreadMessageW(id, WM_APP, 0, 0);
}
void Input::forget_held()
{
    for (auto& k : held_) k = false;
    held_count_ = 0;
}
bool Input::lingering() const { return held_count_ > 0 && GetTickCount64() < linger_until_ && focused(); }
bool Input::focused() const
{
    if (const int assumed = assumed_focus_; assumed >= 0)
        return assumed != 0;
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

// The hook lives on this thread, and only while it is needed: a mouse hook costs a little on every movement.
void Input::run()
{
    MSG message{};
    PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // creates the queue
    thread_id_ = GetCurrentThreadId();
    HHOOK hooked = nullptr;
    UINT_PTR timer = 0;
    BOOL more = 1;
    while (more > 0) {
        const bool visible = GetTickCount64() - last_frame_ < kDrawnWithin;
        const bool want = open() && focused() && visible;
        blocking_.store(want, std::memory_order_release);
        if (!want)
            down_ = false;
        if (want && !hooked && assumed_focus_ < 0)
            hooked = SetWindowsHookExW(WH_MOUSE_LL, hook, GetModuleHandleW(nullptr), 0);
        if (!want && hooked) {
            UnhookWindowsHookEx(hooked);
            hooked = nullptr;
        }
        // The script tick switches the shared flags. When it has stopped (a crash in a callback, a loading screen)
        // nobody would switch them off again, so this thread does it.
        if (flags_on_ && !want && !lingering()) {
            const std::uint64_t now = GetTickCount64();
            if (!flags_wrong_since_)
                flags_wrong_since_ = now;
            else if (now - flags_wrong_since_ > 300)
                flags(false);
        } else {
            flags_wrong_since_ = 0;
        }
        const bool watch = open() || flags_on_;
        if (watch && !timer)
            timer = SetTimer(nullptr, 0, 100, nullptr);
        if (!watch && timer) {
            KillTimer(nullptr, timer);
            timer = 0;
        }
        more = GetMessageW(&message, nullptr, 0, 0); // hook calls arrive in here
    }
    if (hooked)
        UnhookWindowsHookEx(hooked);
    if (timer)
        KillTimer(nullptr, timer);
}
LRESULT CALLBACK Input::hook(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && g_input && g_input->blocking()) {
        const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
        POINT now{};
        if (GetCursorPos(&now) && g_input->mouse_message(message, m->pt.x - now.x, m->pt.y - now.y, static_cast<short>(HIWORD(m->mouseData)), over_game(now)))
            return 1;
    }
    return CallNextHookEx(nullptr, code, message, data);
}
bool Input::mouse_message(WPARAM message, int dx, int dy, int wheel, bool over)
{
    if (message == WM_LBUTTONUP)
        down_ = false;
    if (!blocking() || !over)
        return false;
    switch (message) {
    case WM_MOUSEMOVE: // the hook's point is where the pointer would have gone
        dx_ += dx;
        dy_ += dy;
        return true;
    case WM_LBUTTONDOWN:
        down_ = true;
        ++clicks_;
        return true;
    case WM_MOUSEWHEEL:
        wheel_ += wheel;
        return true;
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
    case WM_MOUSEHWHEEL:
        return true;
    default:
        return false; // releases always reach the game, so that no button sticks
    }
}

void Input::key(std::uint32_t vk, bool down, std::uint32_t mods)
{
    if (vk < held_.size()) {
        if (!down) {
            if (held_[vk].exchange(false)) --held_count_;
        } else if (blocking() && !held_[vk].exchange(true)) {
            ++held_count_;
        }
    }
    if (!down || !open() || !blocking()) // what Ace can't keep from the game it doesn't take either: one press must not do two things
        return;
    const std::string text = typed(vk, mods, GetKeyState(VK_CAPITAL) & 1, GetKeyState(VK_NUMLOCK) & 1, GetKeyboardLayout(0), dead_);
    std::lock_guard lock(keys_mutex_);
    if (keys_.size() < 256)
        keys_.push_back({vk, mods, text});
}
void Input::frame(float width, float height, bool fresh, Mouse& mouse, std::vector<KeyEvent>& keys)
{
    last_frame_ = GetTickCount64();
    if (fresh) {
        x_ = width * .5f;
        y_ = height * .5f;
        dx_ = dy_ = wheel_ = 0;
        clicks_seen_ = clicks_;
    }
    float scale_x = 1, scale_y = 1; // the overlay may be laid out in other units than the window's pixels
    if (assumed_focus_ < 0) {
        RECT client{};
        if (const HWND window = GetForegroundWindow(); window && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) {
            scale_x = width / static_cast<float>(client.right);
            scale_y = height / static_cast<float>(client.bottom);
        }
    }
    x_ = std::clamp(x_ + static_cast<float>(dx_.exchange(0)) * scale_x, 0.f, width - 1);
    y_ = std::clamp(y_ + static_cast<float>(dy_.exchange(0)) * scale_y, 0.f, height - 1);
    const std::uint32_t clicks = clicks_;
    mouse = {x_, y_, down_, clicks != clicks_seen_, static_cast<float>(wheel_.exchange(0)) / WHEEL_DELTA};
    clicks_seen_ = clicks;
    std::lock_guard lock(keys_mutex_);
    keys.swap(keys_);
    keys_.clear();
}
bool Input::tick()
{
    const bool on = blocking() || lingering();
    if (on != flags_on_)
        flags(on);
    return on;
}
void Input::flags(bool on)
{
    std::lock_guard lock(flags_mutex_);
    if (flags_on_.exchange(on) == on)
        return;
    if (set_menu_open_) set_menu_open_(on);
    if (set_capture_) set_capture_(on);
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll"); // it may be missing, or older than these functions
    const auto find = [&](const char* name) { return hook ? reinterpret_cast<void*>(GetProcAddress(hook, name)) : nullptr; };
    if (on) {
        using Push = int(__cdecl*)(HMODULE, const char*, std::uint32_t);
        HMODULE self = nullptr;
        if (const auto push = reinterpret_cast<Push>(find("inputOwnerPush")); push && find("inputOwnerPop")
            && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&g_input), &self))
            owner_ = push(self, "Ace", 1); // VH_BLOCK_KEYBOARD. Not the mouse: ViceHook would take Ace's own clicks away
    } else if (const int owner = std::exchange(owner_, 0)) {
        using Pop = BOOL(__cdecl*)(int);
        if (const auto pop = reinterpret_cast<Pop>(find("inputOwnerPop")))
            pop(owner);
    }
}

} // namespace ace
