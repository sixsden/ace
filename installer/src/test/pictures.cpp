// Pictures of the real window, off the screen, with ports from a sandbox and made-up news.
//   pictures <scene> <percent> <out.png> <folder with ports> <port> <folder for settings> <official VISE ZIP, newest version>
//   scenes: list, port, newest, off, back, ace, ace-both, done, done-both, failed, remove, help
#define wWinMain not_started
#include "../win/main.cpp"
#undef wWinMain

namespace {
constexpr const char* kStart = R"(
const w = ms => new Promise(r => setTimeout(r, ms)), c = async t => { await w(500); [...document.querySelectorAll('button')].find(b => b.dataset.key === t || b.textContent.startsWith(t) || b.querySelector('.path')?.parentNode.title.endsWith(t))?.click() };
const hide = () => { for (const r of document.querySelectorAll('.row')) r.querySelector('.path').textContent = 'D:\\Games\\' + r.title.split('\\').pop(); for (const s of document.querySelectorAll('p.path span')) s.textContent = 'D:\\Games\\' + s.textContent.split('\\').pop() };
setInterval(hide, 100);
)";
std::string made_up(const std::string& version, std::uint64_t size)
{
    Json a = Json::make().set("name", "Ace-" + version + ".zip").set("size", static_cast<double>(size)).set("digest", "sha256:" + std::string(64, 'a')).set("state", "uploaded");
    return Json::list().add(Json::make().set("tag_name", "v" + version).set("draft", false).set("prerelease", false).set("published_at", "2027-01-04T10:00:00Z").set("assets", Json::list().add(a))).dump();
}
}

int wmain(int n, wchar_t** a)
try {
    if (n != 8 || std::wstring_view(a[4]).find(L"\\installer\\sandbox\\") == std::wstring::npos)
        return 2;
    const std::string scene = narrow(a[1]), port = narrow(a[5]);
    const int percent = _wtoi(a[2]);
    const std::wstring env = clean_path(a[6]);
    for (const auto& [k, v] : {std::pair{L"LOCALAPPDATA", L"local"}, {L"APPDATA", L"roaming"}, {L"USERPROFILE", L"user"}, {L"TEMP", L"temp"}, {L"TMP", L"temp"}}) {
        disk::make_folders(env / v);
        SetEnvironmentVariableW(k, (env / v).c_str());
    }
    SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", (L"--force-device-scale-factor=" + std::to_wstring(percent / 100.0)).c_str());
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_picture = clean_path(a[3]);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return 1;
    set_up_core();
    if (!inside(g_core.places.data, env))
        return 3;
    g_core.places.running = false;
    for (const disk::Entry& e : disk::list(clean_path(a[4])))
        g_core.places.only.push_back(clean_path(a[4]) / e.name);
    const Bytes zip = disk::read(clean_path(a[7]));
    const bool new_ace = scene.starts_with("ace") || scene == "failed" || scene == "list";
    g_core.ask = [new_ace](const std::string& address) { return new_ace && address == kAceNews ? made_up("0.2.0", 5402311) : std::string("[]"); };
    g_core.download = [&](const std::string& name, const std::string&, std::uint64_t size, const Progress& p, const std::atomic<bool>&) -> Bytes {
        p("Downloading " + name, static_cast<std::size_t>(size / 2), static_cast<std::size_t>(size));
        if (name == "Ace")
            throw Fail("Ace could not be downloaded.", "Look if the internet works and try again.");
        return zip;
    };
    if (scene == "newest" || scene == "off" || scene == "back") {
        const Port there = port_by_hand(clean_path(a[4]) / wide(port));
        if (g_core.offered(g_core.look(there)))
            g_core.run(there, {false, false, true}, {});
        if (scene == "back") // as VISE 1.2 writes it
            disk::replace_text(there.folder / L"plugins\\vise-menu-garage.json", "{\"version\": 2, \"vehicles\": []}");
    }
    const std::map<std::string, std::string> clicks = {{"list", ""}, {"port", "await c(P)"}, {"newest", "await c(P)"}, {"off", "await c(P)"}, {"back", "await c(P); await c('back')"}, {"ace", "await c(P)"}, {"ace-both", "await c(P)"}, {"done", "await c(P); await c('Update VISE')"}, {"done-both", "await c(P); await c('Update Ace and VISE')"},
        {"failed", "await c(P); await c('Update')"}, {"remove", "await c(P); await c('Take out')"}, {"help", "await c('Help')"}};
    const std::string script = "(async () => {" + std::string(kStart) + "const P = " + Json(port).dump() + ";" + clicks.at(scene) + "})()";
    std::thread t([&] {
        while (!g_window)
            Sleep(20);
        in_window([percent] { SetWindowPos(g_window, nullptr, 0, 0, 980 * percent / 100, 660 * percent / 100, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); });
        Sleep(2200);
        in_window([&] { web_run(wide(script)); });
    });
    const int r = window_program(GetModuleHandleW(nullptr));
    t.join();
    return r;
} catch (const Fail& e) {
    std::printf("stopped: %s %s\n", e.what(), e.next.c_str());
    return 1;
}
