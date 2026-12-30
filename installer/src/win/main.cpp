// The window, the messages between page and core, and the command line.
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <commctrl.h>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <dwmapi.h>
#include <map>
#include <mutex>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <thread>
#include <windowsx.h>
#include <wrl/client.h>

#include "../core/net.hpp"
#include "../core/payload.hpp"
#include "web.hpp"

namespace {
constexpr UINT WM_WORK = WM_APP + 1; // something from the worker thread waits for the window's thread
HWND g_window;
Installer g_core;
Payload g_files;
std::map<std::string, Port> g_ports; // lower-case folder -> port, from the last search
std::wstring g_only;                 // /only: look at this folder and nowhere else
std::wstring g_picture;              // /picture: for the tests, the window stays off the screen
std::mutex g_lock;
std::deque<std::function<void()>> g_queue;
std::atomic<bool> g_busy = false;
Recovered g_recovered;
bool g_failed = false;
std::mutex g_core_lock;              // a picked ZIP comes from the window's thread
std::function<void(const std::string&)> g_log; // set by test/page.cpp
News g_news;                         // written once, before the worker hears of it
std::thread g_asking;                // the questions to GitHub
std::atomic<bool> g_asked = false;   // they are over

void in_window(std::function<void()> f)
{
    {
        const std::lock_guard l(g_lock);
        g_queue.push_back(std::move(f));
    }
    PostMessageW(g_window, WM_WORK, 0, 0);
}

Data resource(const wchar_t* name)
{
    const HRSRC r = FindResourceW(nullptr, name, RT_RCDATA);
    if (!r)
        return nullptr;
    const auto* p = static_cast<const std::uint8_t*>(LockResource(LoadResource(nullptr, r)));
    return std::make_shared<const Bytes>(p, p + SizeofResource(nullptr, r));
}

void set_up_core()
{
    const Data ace = resource(L"ACE");
    if (!ace)
        throw Fail("This installer is damaged.", "Get the file again.");
    g_core.build = ace_build(unpack(ace->data(), ace->size()));
    g_core.places = Places::of_this_pc();
    if (!g_only.empty()) {
        g_core.places.only = {g_only};
        g_core.places.running = false;
    }
    g_core.vise_inside = resource(L"VISE");
    g_core.ask = [](const std::string& a) { return fetch_text(a); };
    g_core.download = [](const std::string& name, const std::string& a, std::uint64_t size, const Progress& p, const std::atomic<bool>& stop) { return fetch(name, a, size, p, stop); };
}

std::vector<Port> search()
{
    std::vector<Port> ports = find_ports(g_core.places);
    g_ports.clear();
    for (const Port& p : ports)
        g_ports[lower(narrow(p.folder))] = p;
    return ports;
}

const Port& port_at(const std::string& folder)
{
    const auto it = g_ports.find(lower(folder));
    if (it == g_ports.end())
        throw Fail("This port is not in the list any more.", "Search again.");
    if (!disk::is_file(it->second.folder / it->second.exe))
        throw Fail(it->second.name + " is not there any more.", "Search again, or add its new folder.");
    return it->second;
}

Choice choice_of(const Json& j) { return {j["out"].yes(), j["ace"].yes(), j["vise"].yes(), j["memory"].yes(), j["unknown"].yes(), j["back"].yes(), j["aceVersion"].str(), j["viseVersion"].str()}; }

std::wstring settings_file() { return g_core.places.data / L"settings.json"; }
bool effects()
{
    Json j;
    try {
        return !disk::is_file(settings_file()) || !Json::parse(disk::read_text(settings_file()), j) || j["effects"].yes(true);
    } catch (const Fail&) {
        return true;
    }
}

const char* address_of(const std::string& key) // the page can only name one of these
{
    for (const auto& [k, a] : {std::pair{"vise", "https://github.com/letilav0/VISE/releases"}, {"viseHome", "https://github.com/letilav0/VISE"}, {"ace", "https://github.com/sixsden/ace/releases"}, {"aceHome", "https://github.com/sixsden/ace"}, {"garage", "https://github.com/NotHGM/save-garage"}, {"webview", "https://developer.microsoft.com/microsoft-edge/webview2/"}})
        if (key == k)
            return a;
    return nullptr;
}

void open_folder(const std::wstring& folder)
{
    if (disk::is_folder(folder))
        ShellExecuteW(g_window, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Windows' own window for choosing. "" when the player changed their mind.
std::wstring choose(bool folder, const wchar_t* title, bool program = false)
{
    Microsoft::WRL::ComPtr<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d))))
        return {};
    FILEOPENDIALOGOPTIONS o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_DONTADDTORECENT | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    d->SetTitle(title);
    if (!folder && !program) {
        const COMDLG_FILTERSPEC zip{L"ZIP", L"*.zip"};
        d->SetFileTypes(1, &zip);
    }
    Microsoft::WRL::ComPtr<IShellItem> item;
    LPWSTR p = nullptr;
    if (FAILED(d->Show(g_window)) || FAILED(d->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
        return {};
    const std::wstring r = p;
    CoTaskMemFree(p);
    return r;
}

std::pair<std::size_t, std::uint64_t> weigh(const std::wstring& at, int depth = 0)
{
    std::pair<std::size_t, std::uint64_t> r;
    if (depth < 12)
        for (const disk::Entry& e : disk::list(at))
            if (e.folder && !e.link) {
                const auto in = weigh(at / e.name, depth + 1);
                r.first += in.first, r.second += in.second;
            } else if (!e.link)
                ++r.first, r.second += disk::size_of(at / e.name);
    return r;
}

Json answer(const std::string& cmd, const Json& q) // on the worker thread
{
    const std::lock_guard core(g_core_lock);
    Json a = Json::make();
    if (cmd == "start") {
        a.set("version", g_core.build.version).set("label", g_core.build.label).set("preview", g_core.build.preview).set("effects", effects());
        if (g_recovered.found)
            a.set("recovered", g_recovered.text).set("recoveredOk", g_recovered.ok);
    } else if (cmd == "news") {
        a.set("changed", g_core.take(g_news)).set("installer", g_core.newer_installer);
    } else if (cmd == "search" || cmd == "rows") { // rows: the same ports, looked at once more
        std::vector<Port> all;
        if (cmd == "search")
            all = search();
        else
            for (const auto& [folder, p] : g_ports)
                all.push_back(p);
        Json l = Json::list();
        for (const Port& p : all)
            try {
                l.add(g_core.row(g_core.look(p)));
            } catch (const Fail& e) { // one port that can't be read must not hide the others. Opening it shows the reason
                Seen s;
                s.port = p;
                s.port.notes.push_back(std::string(e.what()) + " " + e.next);
                l.add(g_core.row(s).set("aceText", "Can't be read").set("viseText", "open it to see why"));
            }
        a.set("ports", l);
    } else if (cmd == "port")
        a = g_core.detail(g_core.look(port_at(q["folder"].str())), q["vise"].str());
    else if (cmd == "plan")
        a = Installer::show(g_core.plan(g_core.look(port_at(q["folder"].str())), choice_of(q["choice"])));
    else if (cmd == "run") {
        Progress p;
        p.tell = [last = ULONGLONG{0}, text = std::string()](const std::string& t, std::size_t n, std::size_t of) mutable {
            const ULONGLONG now = GetTickCount64();
            if (t == text && now - last < 60 && n < of)
                return;
            last = now;
            text = t;
            const std::string m = Json::make().set("progress", Json::make().set("text", t).set("n", n).set("of", of)).dump();
            in_window([m] { web_send(m); });
        };
        a = Installer::show(g_core.run(port_at(q["folder"].str()), choice_of(q["choice"]), p));
    } else if (cmd == "backups") {
        const std::wstring f = g_core.places.data / L"backups";
        const auto l = disk::list(f);
        a.set("count", static_cast<std::size_t>(std::ranges::count_if(l, [](const disk::Entry& e) { return e.folder; }))).set("size", size_text(weigh(f).second));
    } else if (cmd == "effects") {
        disk::make_folders(g_core.places.data);
        disk::replace_text(settings_file(), Json::make().set("effects", q["on"].yes()).dump());
    } else
        throw Fail("The page asked for something unknown.");
    return a;
}

void reply(const Json& id, const std::function<Json()>& f, bool to_window)
{
    Json m = Json::make();
    try {
        m.set("id", id).set("data", f());
    } catch (const Fail& e) {
        m = Json::make().set("id", id).set("error", e.what()).set("next", e.next);
    } catch (const std::exception& e) {
        m = Json::make().set("id", id).set("error", std::string("Something unexpected happened: ") + e.what()).set("next", "Try again.");
    }
    const std::string s = m.dump();
    if (to_window)
        in_window([s] { web_send(s); });
    else
        web_send(s);
}

// One thread does all work with files, one thing after the other.
std::mutex g_work_lock;
std::condition_variable g_work_ready;
std::deque<Json> g_work;
bool g_stop_worker = false;
void worker()
{
    for (;;) {
        Json q;
        {
            std::unique_lock l(g_work_lock);
            g_work_ready.wait(l, [] { return g_stop_worker || !g_work.empty(); });
            if (g_work.empty())
                return;
            q = g_work.front();
            g_work.pop_front();
        }
        const std::string cmd = q["cmd"].str();
        g_busy = cmd == "run";
        reply(q["id"], [&] { return answer(cmd, q); }, true);
        g_busy = false;
    }
}

void to_worker(const Json& q)
{
    {
        const std::lock_guard l(g_work_lock);
        g_work.push_back(q);
    }
    g_work_ready.notify_one();
}

void take_picture()
{
    web_picture(g_picture, [](bool) { PostMessageW(g_window, WM_CLOSE, 0, 0); });
}

void from_page(const std::string& text) // on the window's thread
{
    Json q;
    if (!Json::parse(text, q))
        return;
    const std::string cmd = q["cmd"].str();
    const auto now = [&](const std::function<Json()>& f) { reply(q["id"], f, false); };
    if (cmd == "log") { // only a test listens
        if (g_log)
            g_log(q["text"].str());
    } else if (cmd == "drag") {
        ReleaseCapture();
        SendMessageW(g_window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    } else if (cmd == "minimize")
        ShowWindow(g_window, SW_MINIMIZE);
    else if (cmd == "close")
        PostMessageW(g_window, WM_CLOSE, 0, 0);
    else if (cmd == "stop")
        *g_core.stop = true;
    else if (cmd == "link") {
        if (const char* a = address_of(q["key"].str()))
            ShellExecuteW(g_window, L"open", wide(a).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else if (cmd == "open") {
        const std::wstring backups = g_core.places.data / L"backups", one = clean_path(wide(q["backup"].str()));
        if (q["backups"].yes()) {
            try {
                disk::make_folders(backups);
            } catch (const Fail&) {
            }
            open_folder(backups);
        } else if (!one.empty() && inside(one, backups))
            open_folder(one);
        else if (const auto p = g_ports.find(lower(q["folder"].str())); p != g_ports.end() && !g_busy)
            open_folder(p->second.folder);
    } else if (cmd == "addFolder" || cmd == "pickZip") {
        const bool folder = cmd == "addFolder";
        const std::wstring p = choose(folder, folder ? L"The folder with the port's program in it" : L"The downloaded VISE ZIP");
        now([&] {
            Json a = Json::make();
            if (p.empty())
                return a;
            if (folder) {
                const Port port = port_by_hand(p);
                remember_folder(g_core.places, port.root, true);
                return a.set("folder", narrow(port.folder));
            }
            if (disk::size_of(p) > (64u << 20))
                throw Fail("This ZIP is too large to be VISE.", "Choose VISE-Runner-Bundle from VISE's official page.");
            const Bytes zip = disk::read(p);
            const std::lock_guard core(g_core_lock);
            return a.set("version", g_core.use_zip(zip).version);
        });
    } else if (cmd == "news") { // the answers can take seconds. Nothing waits for them
        if (!g_asking.joinable())
            g_asking = std::thread([q] {
                g_news = g_core.ask_news();
                to_worker(q);
                g_asked = true;
            });
    } else
        to_worker(q);
}

// Without WebView2 there is no page. Say so, and hand out the files so that Ace can still be put in by hand.
void without_page(const std::string& why)
{
    if (g_failed)
        return;
    g_failed = true;
    if (!g_picture.empty()) {
        std::fprintf(stderr, "no page: %s\n", why.c_str());
        DestroyWindow(g_window);
        return;
    }
    ShowWindow(g_window, SW_HIDE);
    const std::wstring text = why.empty() ? L"This window needs WebView2, a part of Windows that is missing on this PC. It is free and comes from Microsoft.\n\nYou can get it, or save Ace's files and copy them in by hand. A short text tells how."
                                          : wide(why) + L"\n\nStart the installer again. If it happens again, save Ace's files and copy them in by hand.";
    const TASKDIALOG_BUTTON buttons[] = {{101, L"Save the files"}, {102, L"Get WebView2 from Microsoft"}, {IDCANCEL, L"Close"}};
    TASKDIALOGCONFIG c{sizeof c};
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_SIZE_TO_CONTENT;
    c.pszWindowTitle = L"Ace Installer";
    c.pszMainInstruction = why.empty() ? L"One part is missing" : L"The window stopped";
    c.pszContent = text.c_str();
    c.cButtons = 3;
    c.pButtons = buttons;
    int pressed = IDCANCEL;
    TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
    if (pressed == 102)
        ShellExecuteW(nullptr, L"open", wide(address_of("webview")).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (pressed == 101)
        if (const std::wstring to = choose(true, L"Where should the files go"); !to.empty())
            try {
                open_folder(parent_of(g_core.save_by_hand(to).front()));
            } catch (const Fail& f) {
                MessageBoxW(nullptr, wide(std::string(f.what()) + "\n" + f.next).c_str(), L"Ace Installer", MB_OK);
            }
    DestroyWindow(g_window);
}

LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM a, LPARAM b)
{
    switch (m) {
    case WM_NCCALCSIZE:
        if (a)
            return 0; // no frame: the page is the whole window
        break;
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_ERASEBKGND: {
        RECT r;
        GetClientRect(w, &r);
        FillRect(reinterpret_cast<HDC>(a), &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return 1;
    }
    case WM_SIZE:
        web_fit(w);
        return 0;
    case WM_MOVE:
        web_moved();
        return 0;
    case WM_SETFOCUS:
        web_focus();
        return 0;
    case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<const RECT*>(b);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_TIMER:
        KillTimer(w, a);
        take_picture();
        return 0;
    case WM_WORK:
        for (;;) {
            std::function<void()> f;
            {
                const std::lock_guard l(g_lock);
                if (g_queue.empty())
                    return 0;
                f = std::move(g_queue.front());
                g_queue.pop_front();
            }
            f();
        }
    case WM_CLOSE:
        if (g_busy) { // never in the middle of the work
            *g_core.stop = true;
            return 0;
        }
        break;
    case WM_QUERYENDSESSION:
        return !g_busy;
    case WM_DESTROY:
        web_close();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(w, m, a, b);
}

int window_program(HINSTANCE me)
{
    const bool test = !g_picture.empty();
    const HANDLE one = CreateMutexW(nullptr, TRUE, test ? (L"Local\\AceInstallerTest" + std::to_wstring(GetCurrentProcessId())).c_str() : L"Local\\AceInstaller");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (const HWND other = FindWindowW(L"AceInstaller", nullptr); other && !test) {
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = procedure;
    c.hInstance = me;
    c.hIcon = LoadIconW(me, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpszClassName = L"AceInstaller";
    RegisterClassExW(&c);
    POINT mouse{};
    GetCursorPos(&mouse);
    MONITORINFO mi{sizeof mi};
    const HMONITOR monitor = MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY);
    GetMonitorInfoW(monitor, &mi);
    // Off the screen in the tests: no taskbar entry, never active.
    g_window = CreateWindowExW(test ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : WS_EX_APPWINDOW, L"AceInstaller", L"Ace Installer", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, test ? -20000 : mi.rcWork.left, test ? -20000 : mi.rcWork.top, 100, 100, nullptr, nullptr, me, nullptr);
    const int dpi = static_cast<int>(GetDpiForWindow(g_window));
    const int w = std::min(MulDiv(980, dpi, 96), static_cast<int>(mi.rcWork.right - mi.rcWork.left)), h = std::min(MulDiv(660, dpi, 96), static_cast<int>(mi.rcWork.bottom - mi.rcWork.top));
    const int x = test ? -20000 : (mi.rcWork.left + mi.rcWork.right - w) / 2, y = test ? -20000 : (mi.rcWork.top + mi.rcWork.bottom - h) / 2;
    SetWindowPos(g_window, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    const BOOL dark = TRUE;
    const COLORREF border = RGB(0x32, 0x2a, 0x2c);
    DwmSetWindowAttribute(g_window, 20 /* dark mode */, &dark, sizeof dark);
    DwmSetWindowAttribute(g_window, 34 /* border colour, Windows 11 */, &border, sizeof border);
    const DWORD corner = 1; // square
    DwmSetWindowAttribute(g_window, 33, &corner, sizeof corner);
    ShowWindow(g_window, test ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
    UpdateWindow(g_window);

    std::thread work;
    const std::wstring browser_data = g_core.places.data / L"window";
    try {
        const Data page = resource(L"PAGE");
        g_files = unpack(page->data(), page->size());
        disk::make_folders(browser_data);
        g_recovered = recover(g_core.places.data);
        work = std::thread(worker);
        Page p;
        p.file = [](const std::string& name) { return g_files.file(name); };
        p.message = from_page;
        p.failed = [](const std::string& why) { in_window([why] { without_page(why); }); };
        p.ready = [test] {
            if (test)
                SetTimer(g_window, 1, 6000, nullptr);
            else
                web_focus();
        };
        web_open(g_window, browser_data, std::move(p));
    } catch (const Fail& f) {
        without_page(f.what());
    }
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    {
        const std::lock_guard l(g_work_lock);
        g_stop_worker = true;
    }
    g_work_ready.notify_one();
    if (work.joinable())
        work.join();
    CloseHandle(one);
    if (g_asking.joinable() && !g_asked)
        ExitProcess(0); // still waiting for GitHub: nobody else is
    if (g_asking.joinable())
        g_asking.join();
    return 0;
}

// ---- the command line: prints, changes nothing
void say(const std::string& s)
{
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0, n = 0;
    if (GetConsoleMode(out, &mode)) {
        const std::wstring w = wide(s + "\n");
        WriteConsoleW(out, w.c_str(), static_cast<DWORD>(w.size()), &n, nullptr);
    } else {
        const std::string t = s + "\n";
        WriteFile(out, t.data(), static_cast<DWORD>(t.size()), &n, nullptr);
    }
}

constexpr const char* kUsage =
    "Ace-Installer.exe                                     opens the window\n"
    "Ace-Installer.exe /list                               prints the ports that were found\n"
    "Ace-Installer.exe /dry-run <what> \"<port folder>\"     prints what would happen\n"
    "     <what>: install-ace, install-vise, install-both, remove-ace, remove-both, go-back (to the VISE Ace was tried with)\n"
    "     an install is an update when an older one is there\n"
    "Also: /only \"<folder>\"    look in this folder and nowhere else\n"
    "      /vise-zip \"<file>\"  use this downloaded VISE\n"
    "      /json               print JSON\n"
    "      /no-internet        do not ask GitHub for new versions\n"
    "None of these change anything.";

int command(const std::vector<std::wstring>& a)
{
    bool list = false, json = false, internet = true;
    std::wstring what, folder, zip;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const std::string s = lower(narrow(a[i]));
        const auto next = [&]() -> std::wstring { return i + 1 < a.size() ? a[++i] : L""; };
        if (s == "/list")
            list = true;
        else if (s == "/json")
            json = true;
        else if (s == "/no-internet")
            internet = false;
        else if (s == "/dry-run")
            what = lower(next()), folder = next();
        else if (s == "/only")
            next(); // read before
        else if (s == "/vise-zip")
            zip = next();
        else {
            say(kUsage);
            return s == "/?" || s == "/help" ? 0 : 2;
        }
    }
    if (!list && what.empty()) {
        say(kUsage);
        return 2;
    }
    bool heard = true;
    if (internet) {
        const News n = g_core.ask_news();
        heard = n.ace_heard || n.vise_heard;
        g_core.take(n);
    }
    std::string picked;
    if (!zip.empty())
        picked = g_core.use_zip(disk::read(clean_path(zip))).version;
    if (!json && !heard)
        say("GitHub did not answer, so newer versions than the ones known here are not shown.");
    if (!json && !g_core.newer_installer.empty())
        say("A newer installer is out: " + g_core.newer_installer + ", https://github.com/sixsden/ace/releases");
    if (list) {
        const std::vector<Port> ports = search();
        Json l = Json::list();
        for (const Port& p : ports) {
            const Json r = g_core.row(g_core.look(p));
            l.add(r);
            if (json)
                continue;
            say(p.name);
            say("  folder   " + narrow(p.folder));
            say("  Ace      " + r["aceText"].str() + (p.supported && !p.tested ? " (not tested with this port yet)" : ""));
            say("  VISE     " + r["viseText"].str());
            say("  found by " + p.found_by);
            for (const Json& o : r["open"].items())
                say("  running  " + o.str());
        }
        if (json)
            say(l.dump(1));
        else if (ports.empty())
            say("No port found.");
        return 0;
    }
    Choice c;
    if (what == L"install-ace" || what == L"remove-ace")
        c = {what[0] == L'r', true, false};
    else if (what == L"install-vise")
        c = {false, false, true};
    else if (what == L"install-both" || what == L"remove-both")
        c = {what[0] == L'r', true, true};
    else if (what == L"go-back")
        c.vise = c.back = true;
    else {
        say(kUsage);
        return 2;
    }
    const Port port = port_by_hand(folder);
    const Seen seen = g_core.look(port);
    if (!c.back && !c.out && g_core.offered(seen, picked))
        c.vise_version = picked;
    if (what == L"install-both" && seen.vise.usable() && !g_core.offered(seen)) // the newest VISE is there and stays
        c.vise = false;
    if (what == L"install-both" && c.vise && seen.ace.what != AceState::other && !g_core.tick_ace(seen, g_core.ace_offered(seen))) // so is the newest Ace
        c.ace = false;
    const Plan p = g_core.plan(seen, c);
    if (json) {
        say(Installer::show(p).dump(1));
        return 0;
    }
    say(p.title + ": " + port.name + ", " + narrow(port.folder));
    for (const std::string& o : seen.open)
        say("  close first: " + o);
    for (const std::string& w : p.warns)
        say("  note     " + w);
    for (const std::string& w : p.says)
        say("           " + w);
    if (c.vise && !c.out && !c.back)
        if (const ViseVersion* v = g_core.offered(seen, c.vise_version))
            say("  VISE     " + v->version + ". " + g_core.about(seen, *v));
    if (p.fetch_ace)
        say("  download " + ace_address(*p.fetch_ace) + " (" + size_text(p.fetch_ace->size) + ")\n           and put its files in");
    if (p.fetch)
        say("  download " + vise_address(*p.fetch) + " (" + size_text(p.fetch->size) + ")\n           and put its files in");
    const Json files = Installer::show(p);
    for (const Json& f : files["files"].items()) {
        std::string verb = f["do"].str();
        verb.resize(8, ' ');
        say("  " + verb + " " + f["file"].str());
    }
    say("Only a look. Nothing was changed.");
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE me, HINSTANCE, PWSTR, int)
{
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_USER_DIRS); // no DLL from the Downloads folder beside this program
    SetErrorMode(SEM_FAILCRITICALERRORS);
    int n = 0;
    LPWSTR* v = CommandLineToArgvW(GetCommandLineW(), &n);
    std::vector<std::wstring> args(v + 1, v + n);
    LocalFree(v);
    bool window = true;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::wstring a = lower(args[i]);
        if ((a == L"/only" || a == L"/picture") && i + 1 < args.size())
            (a == L"/only" ? g_only : g_picture) = clean_path(args[++i]);
        else
            window = false;
    }
    if (!window && !GetStdHandle(STD_OUTPUT_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        const HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        SetStdHandle(STD_OUTPUT_HANDLE, out);
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return 1;
    try {
        set_up_core();
        return window ? window_program(me) : command(args);
    } catch (const Fail& f) {
        if (window && g_picture.empty())
            MessageBoxW(nullptr, wide(std::string(f.what()) + "\n" + f.next).c_str(), L"Ace Installer", MB_OK);
        else
            say(std::string(f.what()) + (f.next.empty() ? "" : "\n" + f.next));
        return 1;
    }
}
