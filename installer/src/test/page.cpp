// The real page and the real core together, off the screen: ticks, questions, failed downloads, texts.
//   page <plain|news> <percent> <new folder in the sandbox> <folder with the made-up vise-*.zip> <dummy.exe>
// Every line it prints begins with "ok" or "FAIL". news: a made-up Ace 0.2.0 is offered, and its download always fails.
#define wWinMain not_started
#include "../win/main.cpp"
#undef wWinMain

namespace {
int bad = 0;
std::wstring ports;
std::map<std::string, Bytes> zips;

void put(const std::wstring& file, const std::string& text)
{
    disk::make_folders(parent_of(file));
    if (disk::exists(file))
        disk::remove(file);
    disk::write_new(file, text.data(), text.size());
}
// a port with this VISE and this Ace in it ("": none)
std::wstring make(const wchar_t* name, const std::string& vise, const std::string& ace, const Bytes& exe)
{
    const std::wstring f = ports / name;
    put(f / L"vodka.exe", std::string(exe.begin(), exe.end()));
    Installer i = g_core;
    for (const auto& [v, z] : zips)
        i.use_zip(z);
    if (!ace.empty() && ace != i.build.version) {
        i.build.version = ace;
        for (AceFile& x : i.build.files) {
            Bytes b(*x.data);
            b.push_back(' ');
            x.sha = sha256(b);
            x.data = std::make_shared<const Bytes>(std::move(b));
        }
    }
    Choice c;
    c.vise = !vise.empty(), c.ace = !ace.empty(), c.vise_version = vise;
    if (c.vise || c.ace)
        if (const Result r = i.run(port_by_hand(f), c, {}); !r.ok)
            throw Fail(r.error, r.error_next);
    return f;
}
std::string made_up(const std::string& version)
{
    Json a = Json::make().set("name", "Ace-" + version + ".zip").set("size", 5402311.0).set("digest", "sha256:" + std::string(64, 'a')).set("state", "uploaded");
    return Json::list().add(Json::make().set("tag_name", "v" + version).set("draft", false).set("prerelease", false).set("published_at", "2027-01-04T10:00:00Z").set("assets", Json::list().add(a))).dump();
}

constexpr const char* kTools = R"(
const w = ms => new Promise(r => setTimeout(r, ms)), log = t => host.post({ id: 0, cmd: 'log', text: t })
const ok = (yes, what, more = '') => log((yes ? 'ok   ' : 'FAIL ') + what + (yes ? '' : ': ' + more))
const text = () => $('page').innerText.replace(/\s+/g, ' ') + ' || ' + $('foot').innerText.replace(/\s+/g, ' '), says = (t, what) => ok(text().includes(t), what || 'says: ' + t, text()), silent = (t, what) => ok(!text().includes(t), what || 'does not say: ' + t, text())
const b = t => [...document.querySelectorAll('button')].reverse().find(b => !b.closest('[hidden]') && (b.dataset.key === t || b.textContent.startsWith(t)))
const press = async (t, ms = 700) => { const x = b(t); if (!x || x.disabled) return ok(false, 'press ' + t, x ? 'greyed out' : 'not there'); x.click(); await w(ms) }
const ticks = () => [...document.querySelectorAll('.tick')].map(t => t.dataset.key + '=' + t.getAttribute('aria-checked')).join(' '), are = (t, what) => ok(ticks() === t, what, ticks())
const port = async n => { shut(); await open(P + n); await w(700) }, red = () => $('foot').querySelector('.bad'), question = () => $('ask').hidden ? '' : $('ask').innerText.replace(/\s+/g, ' ')
addEventListener('error', e => ok(false, 'no error in the page', e.message)); addEventListener('unhandledrejection', e => ok(false, 'no error in the page', String(e.reason)))
)";
constexpr const char* kPlain = R"(
await port('new'); says('Everything is in place.')
b('Take out').click(); ok(red().disabled, 'Remove waits for its plan'); red().click(); await w(40); ok(!question(), 'no question before that', question()); await w(700)
b('vise').click(); red().click(); await w(40); ok(!question(), 'no question with an old plan', question()); await w(700)
await press('Remove Ace and VISE'); ok(question().startsWith('Remove Ace and VISE from VODKA?'), 'the question names both', question()); shut()
b('ace').click(); await w(700); b('ace').click(); await w(700); await press('memory'); are('ace=true memory=true vise=true', 'three ticks')
await press('Help'); await press('Back'); are('ace=true memory=true vise=true', 'the ticks are the same after Help')
await press('ace'); await press('Help'); await press('Back'); are('ace=false vise=true', 'an unticked one too')
await port('off'); says('Ace and VISE are up to date.'); says('rename the file xinput1_4.dll.off to xinput1_4.dll'); silent('Choose what should go in.'); ok(!$('foot').querySelector('.go'), 'no button that leads nowhere')
await port('hand'); says('only possible with VISE\'s own installer'); ok(!b('back'), 'no way back without a list')
await port('unknown'); are('ace=false vise=false', 'a VISE of an unknown version is not ticked'); says('may be newer'); await press('vise'); says('I can\'t tell which version of VISE is here.')
await port('oldoff'); await press('vise'); says('Choose what should go in.'); says('VISE is switched off.')
await port('back'); await press('back'); says('VISE 1.2.2 goes, and 1.1.0 takes its place.'); says('Cars you saved'); says('stay.')
await press('Go back to VISE 1.1.0', 3500); says('VISE 1.2.2 is now 1.1.0.'); silent('goes, and'); says('Your settings and other mods stay.'); says('Cars you saved')
await port('new'); await press('Take out'); await press('vise'); await press('Remove Ace and VISE'); [...$('ask').querySelectorAll('button')].at(-1).click(); await w(3500); says('Ace is gone.'); says('VISE is gone.')
)";
constexpr const char* kNews = R"(
await port('both'); are('ace=true vise=true', 'both updates are ticked'); silent('is in this installer'); await press('vise'); await press('Update Ace', 1800); says('Ace could not be downloaded.')
await press('Back'); are('ace=true vise=false', 'after a failed download the ticks are as the player set them'); says('Update Ace')
await port('later'); says('0.1.5 is here'); silent('0.1.0 is in this installer', 'no older Ace is promised'); await press('Update Ace', 1800); ok(!b('Use Ace'), 'and none is offered')
for (const n of ['both', 'bothoff', 'broken', 'none']) for (const path of ['D:\\Games\\VODKA', 'C:\\Users\\Somebody\\AppData\\Local\\Programs\\Ports for the game\\another folder in it\\VODKA']) {
  await port(n)
  document.querySelector('p.path span').textContent = path; await w(60)
  const z = b('I have the')?.getBoundingClientRect(), p = $('page').getBoundingClientRect(); ok(z && z.bottom <= p.bottom, `${n}, path of ${path.length} letters: the ZIP button is on the page`, `${z?.bottom} of ${p.bottom}`); log(`     ${Math.round(p.bottom - z?.bottom)} pixels are left`)
}
await port('none'); says('If Ace does not arrive, Ace 0.1.0 is in this installer.'); await press('Install Ace and VISE', 1800); ok(!!b('Use Ace 0.1.0'), 'the one inside is offered'); await press('Use Ace 0.1.0', 3500); says('Ace 0.1.0 is in.')
)";
}

int wmain(int n, wchar_t** a)
try {
    SetConsoleOutputCP(CP_UTF8);
    if (n != 6 || std::wstring_view(a[3]).find(L"\\installer\\sandbox\\") == std::wstring::npos || disk::exists(clean_path(a[3])))
        return 2;
    const bool news = std::wstring_view(a[1]) == L"news";
    const int percent = _wtoi(a[2]);
    const std::wstring box = clean_path(a[3]), env = box / L"env";
    ports = box / L"ports";
    for (const auto& [k, v] : {std::pair{L"LOCALAPPDATA", L"local"}, {L"APPDATA", L"roaming"}, {L"USERPROFILE", L"user"}, {L"TEMP", L"temp"}, {L"TMP", L"temp"}}) {
        disk::make_folders(env / v);
        SetEnvironmentVariableW(k, (env / v).c_str());
    }
    SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", (L"--force-device-scale-factor=" + std::to_wstring(percent / 100.0)).c_str());
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_picture = box / L"last.png";
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return 1;
    set_up_core();
    if (!inside(g_core.places.data, env))
        return 3;
    g_core.places.running = false;
    g_core.versions.clear();
    for (const char* v : {"1.1.0", "1.2.2"}) {
        zips[v] = disk::read(clean_path(a[4]) / (L"vise-" + wide(v) + L".zip"));
        g_core.versions.push_back({v, zips[v].size(), sha256(zips[v]), std::string(v) == "1.1.0"});
    }
    const Bytes exe = disk::read(clean_path(a[5]));
    const auto off = [](const std::wstring& f) { disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off"); };
    if (news) {
        make(L"both", "1.1.0", "0.1.0", exe);
        off(make(L"bothoff", "1.1.0", "0.1.0", exe));
        make(L"later", "1.2.2", "0.1.5", exe);
        make(L"none", "", "", exe);
        disk::remove(make(L"broken", "1.2.2", "0.1.0", exe) / L"ViceHook.dll");
    } else {
        put(make(L"new", "1.2.2", "0.1.0", exe) / L"plugins\\ace-files\\a.txt", "memory");
        off(make(L"off", "1.2.2", "0.1.0", exe));
        off(make(L"oldoff", "1.1.0", "0.1.0", exe));
        disk::remove(make(L"hand", "1.2.2", "0.1.0", exe) / L".vise-install-manifest.json");
        put(make(L"back", "1.2.2", "0.1.0", exe) / L"plugins\\vise-menu-garage.json", "{\n  \"version\": 2,\n  \"vehicles\": []\n}\n");
        const std::wstring f = make(L"unknown", "1.2.2", "0.1.0", exe);
        for (const wchar_t* gone : {L"ViceHook.dll", L"vise-bundle.json", L".vise-install-manifest.json"})
            disk::remove(f / gone);
    }
    for (const disk::Entry& e : disk::list(ports))
        g_core.places.only.push_back(ports / e.name);
    g_core.ask = [news](const std::string& address) { return news && address == kAceNews ? made_up("0.2.0") : std::string("[]"); };
    g_core.download = [](const std::string& name, const std::string&, std::uint64_t size, const Progress& p, const std::atomic<bool>&) -> Bytes {
        p("Downloading " + name, static_cast<std::size_t>(size / 2), static_cast<std::size_t>(size));
        if (name != "Ace")
            for (const auto& [v, z] : zips)
                if (z.size() == size)
                    return z;
        throw Fail(name + " could not be downloaded.", "Look if the internet works and try again.");
    };
    bool ended = false;
    g_log = [&](const std::string& t) {
        bad += t.starts_with("FAIL");
        ended = ended || t == "end";
        std::printf("%s\n", t.c_str());
        std::fflush(stdout);
    };
    const std::string script = "(async () => {" + std::string(kTools) + "const P = " + Json(narrow(ports) + "\\").dump() + "; try {" + (news ? kNews : kPlain) + "} catch (e) { ok(false, 'the test itself', String(e)) } log('end'); host.post({ id: 0, cmd: 'close' }) })()";
    std::thread t([&] {
        while (!g_window)
            Sleep(20);
        in_window([percent] { SetWindowPos(g_window, nullptr, 0, 0, 980 * percent / 100, 660 * percent / 100, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); });
        Sleep(2500);
        in_window([&] { SetTimer(g_window, 1, 90000, nullptr); web_run(wide(script)); });
    });
    window_program(GetModuleHandleW(nullptr));
    t.join();
    std::printf("%d failures%s\n", bad, ended ? "" : ", and it did not come to the end");
    return bad || !ended;
} catch (const Fail& e) {
    std::printf("stopped: %s %s\n", e.what(), e.next.c_str());
    return 1;
}
