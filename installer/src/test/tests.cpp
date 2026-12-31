// All tests of everything that touches files. Works only inside the sandbox folder it is given.
//   tests <dist> <dummy.exe> <known-builds.txt> <sandbox> [part]     part: basic1, basic2, news, fail1 to fail6. Several can run side by side
//   tests lists                                                      asks GitHub for the two real lists and says what was understood
//   tests do <in|out> <ace 0|1> <vise 0|1> <port folder> <data folder> <vise.zip> <version> <dist>     one job, for the comparison with VISE's own installer
//   tests fetch <address> <size>                                                              the download, against a server on this PC
//   tests states <folder with ports> <data folder> <dist> <known>                               what the window would get, as JSON
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <random>
#include <set>

#include "../core/installer.hpp"
#include "../core/net.hpp"
#include "../core/payload.hpp"
#include "../core/zip.hpp"

static int g_checks, g_bad;
static std::string g_part;
#define CHECK(x) check((x), #x, __LINE__)
static bool check(bool ok, const std::string& what, int line)
{
    ++g_checks;
    if (!ok && ++g_bad < 60)
        std::printf("  WRONG  %s  (line %d) in %s\n", what.c_str(), line, g_part.c_str());
    return ok;
}
static void part(const std::string& name)
{
    g_part = name;
    std::printf("- %s\n", name.c_str());
    std::fflush(stdout);
}

using Tree = std::map<std::string, std::string>;
static void walk(const std::wstring& at, const std::string& rel, Tree& t)
{
    for (const disk::Entry& e : disk::list(at)) {
        const std::string n = rel + narrow(e.name);
        if (e.link)
            t[n] = "link";
        else if (e.folder) {
            t[n + "/"] = "folder";
            walk(at / e.name, n + "/", t);
        } else
            t[n] = disk::checksum(at / e.name) + (disk::attributes(at / e.name) & FILE_ATTRIBUTE_READONLY ? " read-only" : "");
    }
}
static Tree tree(const std::wstring& at)
{
    Tree t;
    walk(at, "", t);
    return t;
}
static bool equal_trees(const Tree& now, const Tree& want, int line, const char* what)
{
    bool ok = true;
    for (const auto& [n, s] : want)
        if (!now.contains(n))
            ok = false, g_bad < 20 && std::printf("    missing: %s\n", n.c_str());
        else if (now.at(n) != s)
            ok = false, g_bad < 20 && std::printf("    different: %s\n", n.c_str());
    for (const auto& [n, s] : now)
        if (!want.contains(n))
            ok = false, g_bad < 20 && std::printf("    too much: %s\n", n.c_str());
    return check(ok, what, line);
}
#define SAME(now, want) equal_trees((now), (want), __LINE__, "folder as expected: " #want)

static void put(const std::wstring& path, std::string_view text)
{
    disk::make_folders(parent_of(path));
    if (disk::exists(path))
        disk::remove(path);
    disk::write_new(path, text.data(), text.size());
}
static void put(const std::wstring& path, const Bytes& b) { put(path, std::string_view(reinterpret_cast<const char*>(b.data()), b.size())); }
static void wipe(const std::wstring& at)
{
    for (const disk::Entry& e : disk::list(at)) {
        if (e.folder && !e.link)
            wipe(at / e.name);
        else if (e.folder)
            RemoveDirectoryW((at / e.name).c_str()); // a junction: only the link itself
        else
            disk::remove(at / e.name);
    }
    RemoveDirectoryW((L"\\\\?\\" + at).c_str());
}
static void copy_tree(const std::wstring& from, const std::wstring& to)
{
    disk::make_folders(to);
    for (const disk::Entry& e : disk::list(from))
        if (e.folder)
            copy_tree(from / e.name, to / e.name);
        else
            put(to / e.name, disk::read(from / e.name));
}

static std::wstring g_box, g_dummy;
static Bytes g_zip11, g_zip12, g_zip06, g_slim;
static AceBuild g_small, g_real;

static AceBuild small_build(const std::string& tag, const std::string& version = "0.1.0")
{
    AceBuild b;
    b.version = version;
    b.label = "test " + tag;
    for (const wchar_t* n : {L"ace-LICENSE.txt", L"ace-NOTICE.txt", L"ace-hash.bin", L"ace-items.bin", L"ace-patterns.bin", L"ace.asi", L"ace.ini"}) {
        const std::string t = narrow(n) + " of " + (std::wstring_view(n) == L"ace-LICENSE.txt" ? "all" : tag) + std::string(200, 'x');
        auto d = std::make_shared<const Bytes>(t.begin(), t.end());
        b.files.push_back({n, d, sha256(*d)});
    }
    return b;
}
static AceBuild known_of(AceBuild now, const AceBuild& before)
{
    for (const AceFile& f : before.files)
        now.known[f.sha] = narrow(f.name);
    return now;
}

static Installer installer(const AceBuild& build, bool zips = true)
{
    Installer i;
    i.places.data = g_box / L"data";
    i.places.running = false;
    i.places.only = {g_box / L"ports"};
    i.build = build;
    static const std::string s11 = sha256(g_zip11), s12 = sha256(g_zip12), s06 = sha256(g_zip06);
    i.versions = {{"1.1.0", g_zip11.size(), s11, true}, {"1.2.2", g_zip12.size(), s12}, {"0.6.0", g_zip06.size(), s06}};
    if (zips) {
        i.use_zip(g_zip11);
        i.use_zip(g_zip12);
        i.use_zip(g_zip06);
    }
    return i;
}

// A made-up VODKA folder.
static std::wstring make_vodka(const std::wstring& name = L"VODKA")
{
    const std::wstring f = g_box / L"ports" / name;
    if (disk::exists(f))
        wipe(f);
    put(f / L"vodka.exe", disk::read(g_dummy));
    put(f / L"vodka-launcher.exe", disk::read(g_dummy));
    put(f / L"SDL3.dll", "sdl");
    put(f / L"README.md", "vodka");
    put(f / L"licenses\\a.txt", "a");
    disk::make_folders(f / L"mods");
    return f;
}
static Port port_of(const std::wstring& f)
{
    const std::vector<Port> p = ports_in(f);
    if (p.empty())
        throw Fail("no port in " + narrow(f));
    return p[0];
}
static Result go(Installer& i, const std::wstring& f, Choice c) { return i.run(port_of(f), c, {}); }
static constexpr Choice kBoth{false, true, true}, kAce{false, true, false}, kVise{false, false, true}, kOutBoth{true, true, true}, kOutAce{true, true, false}, kOutVise{true, false, true};

static void add_ace(Tree& t, const AceBuild& b, const std::string& at = "plugins/")
{
    t["plugins/"] = "folder";
    for (const AceFile& f : b.files)
        t[at + narrow(f.name)] = f.sha;
}
static bool good(const Result& r, int line)
{
    if (!r.ok)
        std::printf("    said: %s | %s\n", r.error.c_str(), r.error_next.c_str());
    return check(r.ok && r.problems.empty(), "it worked", line);
}
#define GOOD(r) good((r), __LINE__)
static void no_leftovers(const std::wstring& f, int line)
{
    for (const auto& [n, s] : tree(f))
        if (n.find(".ace-") != std::string::npos)
            check(false, "left over: " + n, line);
    check(!disk::exists(g_box / L"data\\pending.json"), "no pending.json", line);
}

static void test_words()
{
    part("small things: names, paths, JSON");
    CHECK(like(L"vodka-launcher.exe", L"*launcher*") && !like(L"vodka.exe", L"*launcher*") && like(L"LARP.EXE", L"larp*.exe") && like(L"a", L"*") && !like(L"", L"?"));
    CHECK(inside(L"C:\\a\\b", L"c:\\A") && !inside(L"C:\\ab", L"C:\\a") && inside(L"C:\\a", L"C:\\") && inside(L"C:\\a", L"C:\\a"));
    CHECK(clean_path(L" \"C:/a/../b/\" ") == L"C:\\b" && clean_path(L"b").empty() && clean_path(L"\\b").empty() && clean_path(L"C:\\") == L"C:\\" && clean_path(L"C:b").empty());
    CHECK(parent_of(L"C:\\a") == L"C:\\" && parent_of(L"C:\\").empty() && parent_of(L"C:\\a\\b") == L"C:\\a");
    Json j;
    CHECK(Json::parse("{\"a\":[1,2.5,true,null,\"x\\u00e9\\ud83d\\ude00\\n\"],\"b\":{}}", j) && j["a"].items().size() == 5 && j["a"].items()[4].str() == "x\xC3\xA9\xF0\x9F\x98\x80\n");
    Json k;
    CHECK(Json::parse(j.dump(2), k) && k.dump() == j.dump());
    for (const char* bad : {"", "{", "[1,]", "{\"a\"}", "\"\\ud800\"", "{\"a\":1}x", "nul", "\"a\nb\"", "[[[[", "-", "{\"a\":1,}"})
        CHECK(!Json::parse(bad, j));
    CHECK(!Json::parse(std::string(100, '['), j));
    CHECK(safe_name("a/b.c") && safe_name("plugins/.disabled/x.asi"));
    for (const char* bad : {"", "/a", "a//b", "../a", "a/../b", "a/.", "C:/a", "a\\b", "a:b", "con", "a/NUL.txt", "a./b", "a /b", "com1", "a/"})
        CHECK(!safe_name(bad));
    { // the newest version Ace was tried with counts, whatever comes first in the list
        std::string newest;
        for (const ViseVersion& v : vise_versions())
            if (v.tried)
                newest = newest.empty() || compare_versions(v.version, newest) > 0 ? v.version : newest;
        CHECK(newest == "1.2.2");
        Installer i;
        i.versions = vise_versions();
        Seen s;
        s.vise.what = ViseState::on, s.vise.record.found = true;
        for (const auto& [here, back] : {std::pair{"1.1.0", ""}, {"1.2.1", ""}, {"1.2.2", ""}, {"1.3.0", "1.2.2"}}) {
            s.vise.version = here;
            const ViseVersion* v = i.way_back(s);
            CHECK((v ? v->version : "") == std::string(back));
        }
        // gone back from 1.2.2 with an installer that knew only 1.1.0 as tried: no tick by itself, but for a newer one
        s.vise.version = "1.1.0", s.receipt.left = "1.2.2";
        CHECK(!i.tick_vise(s, i.offered(s, "1.2.2")));
        i.versions.push_back({"1.3.0", 1, ""});
        CHECK(i.tick_vise(s, i.offered(s, "1.3.0")));
        s.receipt.left.clear();
        CHECK(i.tick_vise(s, i.offered(s, "1.2.2")));
        s.port.kind = "lmb", s.port.name = "LMB";
        CHECK(i.about(s, *i.offered(s, "1.2.2")) == "It repairs crashes with LMB. This is the version Ace was tried with.");
    }
    CHECK(compare_versions("1.2.0", "1.10.0") < 0 && compare_versions("1.1.0", "1.1") == 0 && compare_versions("2", "1.9.9") > 0);
}

static void test_zip()
{
    part("ZIP: the made-up VISE, and archives made to do harm");
    CHECK(read_vise(g_zip11, "1.1.0").files.size() > 60);
    CHECK(!read_vise(g_zip11, "1.1.0").licence.empty());
    const auto refused = [&](const Bytes& z) {
        try {
            unzip(z);
            return false;
        } catch (const Fail&) {
            return true;
        }
    };
    // one stored file; the name can be anything
    const auto one = [](const std::string& name, std::uint32_t attributes, bool twice = false, std::uint32_t crc_change = 0) {
        Bytes z;
        const auto u16 = [&](std::uint32_t v) { z.push_back(static_cast<std::uint8_t>(v)), z.push_back(static_cast<std::uint8_t>(v >> 8)); };
        const auto u32 = [&](std::uint32_t v) { u16(v & 0xFFFF), u16(v >> 16); };
        const std::uint32_t crc = 0xE8B7BE43 ^ crc_change; // of "a"
        const int n = twice ? 2 : 1;
        std::vector<std::uint32_t> at;
        for (int i = 0; i < n; ++i) {
            at.push_back(static_cast<std::uint32_t>(z.size()));
            u32(0x04034b50), u16(20), u16(0), u16(0), u32(0), u32(crc), u32(1), u32(1), u16(static_cast<std::uint32_t>(name.size())), u16(0);
            z.insert(z.end(), name.begin(), name.end());
            z.push_back('a');
        }
        const auto dir = static_cast<std::uint32_t>(z.size());
        for (int i = 0; i < n; ++i) {
            u32(0x02014b50), u16(3 << 8 | 20), u16(20), u16(0), u16(0), u32(0), u32(crc), u32(1), u32(1), u16(static_cast<std::uint32_t>(name.size())), u16(0), u16(0), u16(0), u16(0), u32(attributes), u32(at[static_cast<std::size_t>(i)]);
            z.insert(z.end(), name.begin(), name.end());
        }
        const auto end = static_cast<std::uint32_t>(z.size());
        u32(0x06054b50), u16(0), u16(0), u16(static_cast<std::uint32_t>(n)), u16(static_cast<std::uint32_t>(n)), u32(end - dir), u32(dir), u16(0);
        return z;
    };
    CHECK(!refused(one("a.txt", 0100644u << 16)));
    for (const char* bad : {"../a.txt", "a/../../b", "C:/a", "/a", "\\\\server\\a", "a\\..\\b", "nul", "a:b"})
        CHECK(refused(one(bad, 0100644u << 16)));
    CHECK(refused(one("a", 0120777u << 16)));      // a link
    CHECK(refused(one("a", 0100644u << 16, true))); // twice the same name
    CHECK(refused(one("a", 0100644u << 16, false, 1)));
    CHECK(refused({}) && refused(Bytes(100)));
    std::mt19937 dice(66);
    int still_fine = 0;
    for (int n = 0; n < 400; ++n) { // broken in random places: never a crash, and never wrong content that passes
        Bytes z = g_zip06;
        if (n % 4 == 0)
            z.resize(dice() % z.size());
        else
            for (int k = 0; k < 1 + n % 5; ++k)
                z[dice() % z.size()] ^= static_cast<std::uint8_t>(1 + dice() % 255);
        try {
            const ViseBundle b = read_vise(z, "0.6.0");
            const ViseBundle right = read_vise(g_zip06, "0.6.0");
            for (const auto& [name, d] : b.files)
                CHECK(right.files.contains(name) && *right.files.at(name) == *d);
            ++still_fine;
        } catch (const Fail&) {
        }
    }
    std::printf("  400 broken archives, %d were still readable and had the right content\n", still_fine);
    Installer i = installer(g_small, false);
    try {
        Bytes z = g_zip11;
        z.push_back(0);
        i.use_zip(z);
        CHECK(false);
    } catch (const Fail& f) {
        CHECK(std::string(f.what()).find("not one of the official") != std::string::npos);
    }
}

static void test_ports()
{
    part("finding ports");
    const std::wstring base = g_box / L"find";
    if (disk::exists(base))
        wipe(base);
    const Bytes exe = disk::read(g_dummy);
    struct Want { std::wstring folder; std::vector<std::wstring> files; std::string name; std::wstring sub; };
    const std::vector<Want> all = {
        {L"VODKA", {L"vodka.exe", L"vodka-launcher.exe"}, "VODKA", L""},
        {L"vodka-rdna", {L"vodka.exe"}, "VODKA-RDNA", L""},
        {L"continued", {L"vodka-continued.exe", L"vodka-continued-launcher.exe"}, "Vodka Continued", L""},
        {L"tequila", {L"tequila.exe", L"tequila-launcher.exe", L"native\\tequila-native.exe"}, "Tequila", L""},
        {L"larp-more-better", {L"larp-launcher.exe", L"larp.exe"}, "Larp More Better", L""},
        {L"larp-more-better-old", {L"larp-launcher.exe", L"bin\\larp.exe"}, "Larp More Better", L"bin"},
        {L"CNF Larp 3", {L"bin\\larp.exe"}, "CNF-Larp", L"bin"},
        {L"LarpCity", {L"bin\\larp.exe"}, "LarpCity", L"bin"},
        {L"some larp", {L"Larp\\bin\\larp.exe"}, "LARP", L"Larp\\bin"},
        {L"gimzzy", {L"COPYRIGHT-GIMZZY.txt", L"bin\\larp.exe"}, "GIMZZY", L"bin"},
        {L"band aid", {L"Bandaid.exe", L"bin\\larp.exe"}, "Bandaid", L"bin"},
        {L"slop", {L"LARPSLOP\\larp.exe"}, "LARPSLOP", L"LARPSLOP"},
        {L"nerr", {L"Nerr Launcher.exe", L"runtime\\bin\\larp.exe"}, "Nerr", L"runtime\\bin"},
        {L"VIctory", {L"victory.exe"}, "VIctory", L""},
        {L"revic", {L"revictory.exe"}, "ReVIctory", L""},
        {L"fox", {L"Foxhound.exe", L"victory.exe"}, "Foxhound", L""},
        {L"ocean drive", {L"OceanDrive.exe", L"victory.exe"}, "Ocean Drive", L""},
        {L"amd", {L"victory-amd.exe"}, "VIctory AMD", L""},
        {L"darner plain", {L"darner.exe"}, "Darner", L""},
        {L"darner native", {L"darner.exe", L"native\\xinput1_4.dll"}, "Darner", L"native"},
        {L"darner off", {L"darner.exe", L"native\\xinput1_4.dll.off"}, "Darner", L"native"},
        {L"mini", {L"MiniXS.exe"}, "MiniXS", L""},
        {L"shad", {L"Shadder.exe", L"engine\\shadder-v10-engine.exe"}, "SHADDER", L"engine"},
        {L"coroq", {L"coroq-desktop.exe"}, "Coroq", L""},
        {L"jaxe", {L"jaxe.exe"}, "JAXE", L""},
        {L"Spi\x00EB" L"le \x0416 (alt) & neu", {L"vodka.exe"}, "VODKA", L""},
    };
    const std::wstring shelf = base / L"shelf";
    for (const Want& w : all)
        for (const std::wstring& f : w.files)
            put(shelf / w.folder / f, f.ends_with(L".exe") ? std::string_view(reinterpret_cast<const char*>(exe.data()), exe.size()) : std::string_view("x"));
    put(shelf / L"the game\\game_scarlett_master.exe", "game");
    put(shelf / L"the game\\common.rpf", "game");
    put(shelf / L"nothing\\readme.txt", "x");
    put(shelf / L"setup only\\vodka-setup.exe", "x");
    put(shelf / L"unknown\\hoopla.exe", exe);
    put(shelf / L"other program\\editor.exe", "no port at all");
    for (const Want& w : all) {
        const std::vector<Port> p = ports_in(shelf / w.folder);
        if (!CHECK(p.size() == 1))
            continue;
        const std::wstring want = w.sub.empty() ? shelf / w.folder : shelf / w.folder / w.sub;
        check(p[0].name == w.name, "name of " + narrow(w.folder) + " is " + p[0].name, __LINE__);
        check(same(p[0].folder, want), "folder of " + narrow(w.folder) + " is " + narrow(p[0].folder), __LINE__);
        CHECK(p[0].tested == (w.name == "VODKA"));
        CHECK(p[0].supported == (w.name != "Coroq"));
    }
    CHECK(ports_in(shelf / L"the game").empty() && ports_in(shelf / L"nothing").empty() && ports_in(shelf / L"setup only").empty() && ports_in(shelf / L"unknown").empty());
    CHECK(port_by_hand(shelf / L"unknown").kind == "unknown");
    CHECK(port_by_hand(shelf / L"VODKA\\vodka.exe").name == "VODKA"); // the program itself was picked
    CHECK(port_by_hand(shelf / L"CNF Larp 3\\bin").name == "CNF-Larp");
    for (const wchar_t* n : {L"the game", L"nothing", L"other program", L"not there"})
        try {
            port_by_hand(shelf / n);
            CHECK(false);
        } catch (const Fail& f) {
            CHECK(!f.next.empty() && (std::wstring_view(n) != L"the game" || std::string(f.what()).find("game itself") != std::string::npos));
        }

    // Tequila 1.0.0 as its ZIP unpacks. A native start makes a second tequila.exe in native: that is still the same port.
    const std::wstring teq = base / L"tequila-win64";
    for (const wchar_t* f : {L"tequila.exe", L"tequila-launcher.exe", L"native\\tequila-native.exe"})
        put(teq / f, exe);
    put(teq / L"native\\tequila_native.dll", "x");
    for (const bool made : {false, true}) {
        if (made)
            put(teq / L"native\\tequila.exe", exe);
        for (const std::wstring& f : {teq, teq / L"native"}) {
            const std::vector<Port> q = ports_in(f);
            CHECK(q.size() == 1 && q[0].name == "Tequila" && same(q[0].folder, teq) && same(q[0].root, teq) && same(q[0].exe, L"tequila.exe") && q[0].notes.empty());
        }
        CHECK(same(port_by_hand(teq / L"native").folder, teq));
    }
    CHECK(same(port_by_hand(teq / L"native\\tequila.exe").folder, teq));
    {
        Places t;
        t.data = base / L"teq data";
        t.local = base / L"teq local";
        t.roaming = base / L"teq roaming";
        t.user = base / L"teq user";
        t.running = false;
        for (const wchar_t* at : {L"tequila.exe", L"native\\tequila.exe"}) { // as its launcher writes it down
            put(t.roaming / L"app.tequila.launcher\\launcher-config.json",
                Json::make().set("paths", Json::make().set("gameDir", narrow(shelf / L"the game")).set("larpExe", narrow(teq / at))).dump());
            const std::vector<Port> q = find_ports(t);
            CHECK(q.size() == 1 && same(q[0].folder, teq) && q[0].found_by == "Tequila's settings");
        }
        t.shelves = {teq}; // the folder itself and native as its child: found once
        CHECK(find_ports(t).size() == 1);
    }
    put(teq / L"native\\vise_core.dll", "x"); // Tequila's own switch puts VISE in both folders
    CHECK(ports_in(teq)[0].notes.empty());
    put(teq / L"native\\xinput1_4.dll", "x");
    CHECK(ports_in(teq)[0].notes.size() == 1 && ports_in(teq)[0].supported && same(ports_in(teq / L"native")[0].folder, teq));

    // launchers' own settings, Bogdy's versions, one place found in several ways, folders added by hand, a junction
    Places p;
    p.data = base / L"data";
    p.local = base / L"local";
    p.roaming = base / L"roaming";
    p.user = base / L"user";
    p.running = false;
    p.shelves = {shelf, base / L"not there"};
    const auto config = [&](const std::wstring& file, const std::wstring& path) { put(file, Json::make().set("paths", Json::make().set("larpExe", narrow(path))).dump()); };
    put(base / L"far away\\VODKA\\vodka.exe", exe);
    config(p.roaming / L"app.skuza.vodka\\launcher-config.json", base / L"far away\\VODKA\\vodka.exe");
    put(base / L"far away\\second\\vodka.exe", exe);
    config(p.roaming / L"app.vglalala.vodka-rdna\\launcher-config.json", base / L"far away\\second\\vodka.exe");
    put(p.roaming / L"app.tequila.launcher\\launcher-config.json", "{ broken");
    put(p.local / L"VIctoryBogdy\\launcher\\config.json", "{\"selected\":\"v2\"}");
    put(p.local / L"VIctoryBogdy\\launcher\\versions\\v1\\victory-amd.exe", exe);
    put(p.local / L"VIctoryBogdy\\launcher\\versions\\v2\\victory-amd.exe", exe);
    put(base / L"americas\\darner.exe", exe);
    put(p.local / L"AmericasLauncher\\config.json", Json::make().set("DarnerFolder", narrow(base / L"americas")).set("LinkedRunners", Json::make().set("mine", narrow(shelf / L"VODKA\\vodka.exe"))).dump());
    remember_folder(p, shelf / L"unknown", true);
    remember_folder(p, base / L"gone", true);
    _wsystem((L"mklink /J \"" + (shelf / L"linked") + L"\" \"" + (shelf / L"VODKA") + L"\" >nul").c_str());
    const std::vector<Port> found = find_ports(p);
    const auto has = [&](const std::wstring& folder, const std::string& name) { return std::ranges::count_if(found, [&](const Port& q) { return same(q.folder, folder) && q.name == name; }) == 1; };
    CHECK(has(base / L"far away\\VODKA", "VODKA") && has(base / L"far away\\second", "VODKA-RDNA"));
    CHECK(has(p.local / L"VIctoryBogdy\\launcher\\versions\\v1", "VIctory Bogdy v1") && has(p.local / L"VIctoryBogdy\\launcher\\versions\\v2", "VIctory Bogdy v2"));
    CHECK(has(base / L"americas", "Darner") && has(shelf / L"unknown", "hoopla") && has(shelf / L"VODKA", "VODKA"));
    CHECK(found.size() == all.size() + 6);
    std::set<std::wstring> folders;
    for (const Port& q : found)
        folders.insert(lower(q.folder));
    CHECK(folders.size() == found.size());
    remember_folder(p, shelf / L"unknown", false);
    CHECK(find_ports(p).size() == found.size() - 1);
    // a port that is only a download in the Downloads folder itself
    Places d = p;
    d.shelves = {base / L"downloads"};
    put(base / L"downloads\\vodka.exe", "some setup with a wrong name");
    CHECK(std::ranges::none_of(find_ports(d), [&](const Port& q) { return same(q.folder, base / L"downloads"); }));
    wipe(base);
}

static void test_round_trips()
{
    part("in and out again, every combination, folder compared each time");
    Installer i = installer(g_small);
    const std::wstring f = make_vodka();
    const Tree clean = tree(f);

    GOOD(go(i, f, kAce)); // Ace without VISE: allowed, and said
    Tree want = clean;
    add_ace(want, g_small);
    SAME(tree(f), want);
    CHECK(i.look(port_of(f)).ace.what == AceState::current && !i.look(port_of(f)).ace.by_hand);
    CHECK(i.plan(i.look(port_of(f)), kAce).warns.size() == 1);
    {
        const Result again = go(i, f, kAce);
        CHECK(again.ok && again.nothing);
        SAME(tree(f), want);
    }
    GOOD(go(i, f, kOutAce));
    SAME(tree(f), clean);
    {
        const Result again = go(i, f, kOutAce);
        CHECK(again.ok && again.nothing);
        SAME(tree(f), clean);
    }
    CHECK(disk::list(g_box / L"data\\receipts").empty());

    GOOD(go(i, f, kBoth));
    const Tree both = tree(f);
    CHECK(both.contains("xinput1_4.dll") && both.contains("vise_core.dll") && both.contains("plugins/ace.asi") && both.contains("mods/stream/README.txt") && !both.contains("mods/textures/README.txt") && !both.contains("Install-VISE.cmd"));
    {
        const Seen s = i.look(port_of(f));
        CHECK(s.vise.what == ViseState::on && s.vise.version == "1.2.2" && s.vise.mods.empty() && s.ace.what == AceState::current && s.receipt.vise_by_us);
        try {
            i.plan(s, kBoth);
            CHECK(false);
        } catch (const Fail&) { // the newest VISE is there already
        }
    }
    GOOD(go(i, f, kOutBoth));
    SAME(tree(f), clean);

    GOOD(go(i, f, kVise));
    GOOD(go(i, f, kAce));
    SAME(tree(f), both.size() ? tree(f) : both);
    for (const auto& [n, s] : tree(f))
        if (n != ".vise-install-manifest.json")
            CHECK(both.contains(n) && both.at(n) == s);
    GOOD(go(i, f, kOutAce));
    CHECK(i.look(port_of(f)).vise.what == ViseState::on && !disk::exists(f / L"plugins\\ace.asi"));
    GOOD(go(i, f, kOutVise));
    SAME(tree(f), clean);
    GOOD(go(i, f, kVise));
    GOOD(go(i, f, kOutVise));
    SAME(tree(f), clean);
    no_leftovers(f, __LINE__);

    part("a mod loader was there before VISE");
    put(f / L"xinput1_4.dll", "another loader");
    put(f / L"ViceHook.dll", "another hook");
    put(f / L"plugins\\ViceHook.dll", "a third one");
    put(f / L"plugins\\someone.asi", "a mod");
    put(f / L"ViceHook.ini", "[keys]\r\nmenu=3\r\n");
    put(f / L"vise.ini", "[vise]\nmine = 1\n");
    const Tree loader = tree(f);
    GOOD(go(i, f, kBoth));
    CHECK(disk::read_text(f / L"xinput1_4_orig.dll") == "another loader" && disk::read_text(f / L"xinput1_4.dll.pre-vise.bak") == "another loader" && !disk::exists(f / L"plugins\\ViceHook.dll"));
    CHECK(disk::read_text(f / L"ViceHook.ini") == "[keys]\r\nreload_key=145\r\nmenu=3\r\n" && disk::read_text(f / L"vise.ini") == "[vise]\nmine = 1\n");
    CHECK(i.look(port_of(f)).vise.mods == std::vector<std::string>{"someone.asi"});
    CHECK(i.plan(i.look(port_of(f)), kOutBoth).warns.size() == 2);
    GOOD(go(i, f, kOutBoth));
    Tree after = loader;
    after["ViceHook.ini"] = tree(f)["ViceHook.ini"]; // the added line stays: the file is the player's, VISE leaves it too
    SAME(tree(f), after);

    part("VISE's own proxy was replaced by someone else");
    make_vodka();
    put(f / L"xinput1_4.dll", "another loader");
    GOOD(go(i, f, kBoth));
    put(f / L"xinput1_4.dll", "a newer loader");
    CHECK(i.look(port_of(f)).vise.what == ViseState::damaged);
    GOOD(go(i, f, kOutBoth));
    CHECK(disk::read_text(f / L"xinput1_4.dll") == "a newer loader" && disk::read_text(f / L"xinput1_4.dll.pre-vise.bak") == "another loader" && disk::exists(f / L"xinput1_4_orig.dll") && !disk::exists(f / L"vise_core.dll"));

    part("VISE switched off, a plugin switched off, changed files");
    make_vodka();
    GOOD(go(i, f, kBoth));
    disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off");
    disk::rename(f / L"plugins\\vise-mnk.asi", f / L"plugins\\.disabled\\vise-mnk.asi");
    put(f / L"scripts\\examples\\chaos_guns.luau", "mine");
    put(f / L"plugins\\vise-menu-settings.json", "{}");
    put(f / L"vise.log", "log");
    CHECK(i.look(port_of(f)).vise.what == ViseState::off);
    {
        const Result r = go(i, f, kOutBoth);
        GOOD(r);
        Tree w = clean;
        w["scripts/"] = w["scripts/examples/"] = w["plugins/"] = "folder";
        w["scripts/examples/chaos_guns.luau"] = sha256("mine", 4);
        w["plugins/vise-menu-settings.json"] = sha256("{}", 2);
        SAME(tree(f), w);
        CHECK(std::ranges::any_of(r.stays, [](const std::string& s) { return s.find("chaos_guns.luau") != s.npos; }));
    }

    part("VISE without a list, with a broken list, too old, newer, damaged");
    make_vodka();
    GOOD(go(i, f, kBoth));
    const std::string list = disk::read_text(f / L".vise-install-manifest.json");
    for (const bool broken : {true, false}) {
        if (broken)
            put(f / L".vise-install-manifest.json", list.substr(0, list.size() / 2));
        else
            disk::remove(f / L".vise-install-manifest.json");
        const Tree now = tree(f);
        const Result r = go(i, f, kOutBoth);
        CHECK(!r.ok && r.taken_back && r.error_next.find("Install-VISE.cmd") != std::string::npos);
        SAME(tree(f), now);
    }
    put(f / L".vise-install-manifest.json", list);
    put(f / L"vise-bundle.json", "{\"version\":\"1.3.0\"}");
    try {
        i.plan(i.look(port_of(f)), kVise);
        CHECK(false);
    } catch (const Fail&) {
    }
    disk::remove(f / L"vise_core.dll");
    try { // damaged and newer than anything known: no silent downgrade
        i.plan(i.look(port_of(f)), kVise);
        CHECK(false);
    } catch (const Fail& e) {
        CHECK(std::string(e.what()).find("1.3.0") != std::string::npos);
    }
    put(f / L"vise-bundle.json", "{\"version\":\"1.1.0\"}");
    CHECK(i.look(port_of(f)).vise.what == ViseState::damaged);
    GOOD(go(i, f, kVise));
    CHECK(i.look(port_of(f)).vise.what == ViseState::on);
    make_vodka();
    { // an old VISE, put in with the same code
        Installer old = installer(g_small);
        Job job;
        std::vector<std::string> says;
        const Port p = port_of(f);
        job.folder = p.folder;
        job.title = "old VISE";
        plan_vise_in(job, p, read_vise(g_zip06, "0.6.0"), old.look(p).vise, says);
        CHECK(run(job, old.places.data, [] {}, {}).ok);
        CHECK(i.look(p).vise.what == ViseState::too_old);
        GOOD(go(i, f, kBoth));
        const Seen s = i.look(p);
        CHECK(s.vise.what == ViseState::on && s.vise.version == "1.2.2" && !disk::exists(f / L"vise_core.dll.pre-vise.bak"));
        CHECK(disk::exists(f / L"plugins\\vise-menu-settings.json")); // keeps the key they knew
        CHECK(!s.receipt.vise_by_us);
        GOOD(go(i, f, kOutBoth));
        Tree w = clean;
        w.erase("mods/"); // put in by someone else: then VISE's own rule for empty folders counts
        w["plugins/"] = "folder";
        w["plugins/vise-menu-settings.json"] = tree(f)["plugins/vise-menu-settings.json"];
        SAME(tree(f), w);
    }
}

static void test_ace()
{
    const AceBuild old = small_build("old"), now = known_of(small_build("new"), old);
    const std::wstring f = make_vodka();
    const Tree clean = tree(f);
    {
        part("update, the player's settings, a file the new build no longer has");
        Installer first = installer(old), second = installer(now);
        GOOD(go(first, f, kBoth));
        const Tree before = tree(f);
        CHECK(second.look(port_of(f)).ace.what == AceState::older);
        CHECK(second.plan(second.look(port_of(f)), kAce).title == "Update Ace");
        put(f / L"plugins\\ace.ini", "open_key = 45");
        put(f / L"plugins\\ace-files\\ace-history\\a.txt", "memory");
        put(f / L"plugins\\ace.log", "log");
        put(f / L"plugins\\ace-facetest.log", "someone else's");
        put(f / L"plugins\\.disabled\\ace-facetest.asi", "someone else's");
        const Result r = go(second, f, kAce);
        GOOD(r);
        Tree want = before;
        add_ace(want, now);
        want["plugins/ace.ini"] = sha256("open_key = 45", 13);
        want["plugins/ace-files/"] = want["plugins/ace-files/ace-history/"] = "folder";
        want["plugins/ace-files/ace-history/a.txt"] = sha256("memory", 6);
        want["plugins/ace.log"] = sha256("log", 3);
        want["plugins/ace-facetest.log"] = want["plugins/.disabled/ace-facetest.asi"] = sha256("someone else's", 14);
        SAME(tree(f), want);
        // the copies are complete and the list is right
        Json l;
        CHECK(Json::parse(disk::read_text(r.backup / L"list.json"), l) && l["state"].str() == "done" && l["files"].items().size() == 5);
        for (const Json& x : l["files"].items())
            CHECK(disk::checksum(r.backup / L"files" / wide(x["copy"].str())) == x["sha256"].str());

        part("remove Ace, keep what it remembered; then remove that too");
        const Result out = go(second, f, kOutAce);
        GOOD(out);
        for (const AceFile& x : now.files)
            if (x.name != L"ace.ini")
                want.erase("plugins/" + narrow(x.name));
        SAME(tree(f), want);
        CHECK(std::ranges::any_of(out.stays, [](const std::string& s) { return s.find("ace-facetest.log") != s.npos; }));
        CHECK(std::ranges::any_of(out.stays, [](const std::string& s) { return s.find("stay in that save") != s.npos; }));
        GOOD(go(second, f, kAce));
        Choice all = kOutBoth;
        all.memory = true;
        GOOD(go(second, f, all));
        Tree rest = clean;
        rest["plugins/"] = rest["plugins/.disabled/"] = "folder";
        rest["plugins/ace-facetest.log"] = rest["plugins/.disabled/ace-facetest.asi"] = sha256("someone else's", 14);
        SAME(tree(f), rest);
    }
    {
        part("an Ace that was copied in by hand: same, older, unknown version, switched off, not complete");
        Installer i = installer(now);
        const auto by_hand = [&](const AceBuild& b, const std::wstring& at) {
            for (const AceFile& x : b.files)
                put(at / x.name, *x.data);
        };
        make_vodka();
        by_hand(now, f / L"plugins");
        Tree want = tree(f);
        Seen s = i.look(port_of(f));
        CHECK(s.ace.what == AceState::current && s.ace.by_hand);
        GOOD(go(i, f, kAce)); // only writes its note
        SAME(tree(f), want);
        CHECK(!i.look(port_of(f)).ace.by_hand);
        disk::remove(receipt_file(i.places.data, port_of(f)));
        GOOD(go(i, f, kOutAce));
        Tree none = clean;
        none["plugins/"] = "folder"; // was there before the installer
        SAME(tree(f), none);

        by_hand(old, f / L"plugins");
        CHECK(i.look(port_of(f)).ace.what == AceState::older);
        GOOD(go(i, f, kOutAce));
        SAME(tree(f), none);

        by_hand(small_build("nobody knows this one"), f / L"plugins");
        put(f / L"plugins\\ace.ini", *now.file(L"ace.ini")->data);
        s = i.look(port_of(f));
        CHECK(s.ace.what == AceState::other && s.ace.unknown.size() == 5);
        const Result kept = go(i, f, kOutAce);
        GOOD(kept);
        CHECK(disk::exists(f / L"plugins\\ace.asi") && !disk::exists(f / L"plugins\\ace.ini") && std::ranges::any_of(kept.stays, [](const std::string& x) { return x.starts_with("Left alone"); }));
        Choice c = kOutAce;
        c.unknown = true;
        GOOD(go(i, f, c));
        SAME(tree(f), none);

        by_hand(old, f / L"plugins");
        disk::make_folders(f / L"plugins\\.disabled");
        disk::rename(f / L"plugins\\ace.asi", f / L"plugins\\.disabled\\ace.asi");
        s = i.look(port_of(f));
        CHECK(s.ace.off && s.ace.what == AceState::older);
        GOOD(go(i, f, kAce));
        CHECK(!i.look(port_of(f)).ace.off && !disk::exists(f / L"plugins\\.disabled\\ace.asi") && i.look(port_of(f)).ace.what == AceState::current);
        disk::remove(f / L"plugins\\ace-items.bin");
        CHECK(i.look(port_of(f)).ace.what == AceState::partly);
        GOOD(go(i, f, kAce));
        CHECK(i.look(port_of(f)).ace.what == AceState::current);
        const std::string text = "an older notice"; // only one file is older: that is an update, not a repair
        i.build.known[sha256(text.data(), text.size())] = "ace-NOTICE.txt";
        put(f / L"plugins\\ace-NOTICE.txt", text);
        CHECK(i.look(port_of(f)).ace.what == AceState::older && i.look(port_of(f)).ace.unknown.empty());
        CHECK(i.row(i.look(port_of(f)))["aceText"].str().ends_with(", update ready"));
        GOOD(go(i, f, kAce));
        CHECK(i.look(port_of(f)).ace.what == AceState::current);
    }
    {
        part("a broken or changed receipt");
        Installer i = installer(now);
        for (const char* text : {"", "{", "[]", "{\"schema\":\"ace.installer.receipt.v1\"}", "\xFF\xFE\x00"}) {
            make_vodka();
            GOOD(go(i, f, kBoth));
            put(receipt_file(i.places.data, port_of(f)), text);
            CHECK(i.look(port_of(f)).receipt.broken);
            GOOD(go(i, f, kOutBoth));
            Tree w = clean;
            w.erase("mods/"); // without the note nobody knows that the empty folder was there before; VISE's own removal does the same
            SAME(tree(f), w);
        }
        make_vodka();
        put(f / L"plugins\\precious.txt", "mine");
        GOOD(go(i, f, kBoth));
        const Port p = port_of(f);
        Json j;
        Json::parse(disk::read_text(receipt_file(i.places.data, p)), j);
        j.set("ace", Json::make().set("..\\README.md", disk::checksum(f / L"README.md"))); // someone wants us to delete another file
        put(receipt_file(i.places.data, p), j.dump());
        CHECK(i.look(p).receipt.broken);
        GOOD(go(i, f, kOutBoth));
        CHECK(disk::exists(f / L"README.md") && disk::exists(f / L"plugins\\precious.txt") && !disk::exists(f / L"plugins\\ace.asi"));
    }
    {
        part("read-only files, a moved plugin folder");
        Installer first = installer(old), i = installer(now);
        make_vodka();
        GOOD(go(first, f, kBoth));
        for (const auto& [n, s] : tree(f))
            if (!n.ends_with('/'))
                SetFileAttributesW((f / wide(n)).c_str(), FILE_ATTRIBUTE_READONLY);
        GOOD(go(i, f, kAce));
        CHECK(tree(f)["plugins/ace.asi"] == now.file(L"ace.asi")->sha + " read-only");
        GOOD(go(i, f, kOutBoth));
        for (const auto& [n, s] : tree(f))
            CHECK(clean.contains(n) && (n.ends_with('/') || s == clean.at(n) + " read-only"));
        CHECK(tree(f).size() == clean.size());
        make_vodka();
        put(f / L"vise.ini", "[vise]\nplugins_dir = my/plugins ; moved\n");
        GOOD(go(i, f, kBoth));
        CHECK(disk::exists(f / L"my\\plugins\\ace.asi") && !disk::exists(f / L"plugins\\ace.asi"));
        const Tree now_there = tree(f);
        for (const char* bad : {"..\\..\\x", "C:\\x", "\\x", "a\\..\\..\\b"}) {
            put(f / L"vise.ini", std::string("[vise]\nplugins_dir = ") + bad + "\n");
            const Result r = go(i, f, kAce);
            CHECK(!r.ok && r.error.starts_with("vise.ini"));
        }
        put(f / L"vise.ini", "[vise]\nplugins_dir = my/plugins ; moved\n");
        SAME(tree(f), now_there);
    }
}

// ---- made-up releases
using Files = std::map<std::string, std::string>;
static Bytes zip_of(const Files& files) // everything stored, nothing packed
{
    Bytes z, dir;
    const auto put16 = [](Bytes& b, std::size_t v) { b.push_back(static_cast<std::uint8_t>(v)), b.push_back(static_cast<std::uint8_t>(v >> 8)); };
    const auto put32 = [&](Bytes& b, std::size_t v) { put16(b, v & 0xFFFF), put16(b, v >> 16); };
    for (const auto& [name, text] : files) {
        std::uint32_t crc = ~0u;
        for (const char c : text) {
            crc ^= static_cast<std::uint8_t>(c);
            for (int k = 0; k < 8; ++k)
                crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
        }
        crc = ~crc;
        const std::size_t at = z.size();
        put32(z, 0x04034b50), put16(z, 20), put16(z, 0), put16(z, 0), put32(z, 0), put32(z, crc), put32(z, text.size()), put32(z, text.size()), put16(z, name.size()), put16(z, 0);
        z.insert(z.end(), name.begin(), name.end());
        z.insert(z.end(), text.begin(), text.end());
        put32(dir, 0x02014b50), put16(dir, 20), put16(dir, 20), put16(dir, 0), put16(dir, 0), put32(dir, 0), put32(dir, crc), put32(dir, text.size()), put32(dir, text.size()), put16(dir, name.size()), put16(dir, 0), put16(dir, 0), put16(dir, 0), put16(dir, 0), put32(dir, 0), put32(dir, at);
        dir.insert(dir.end(), name.begin(), name.end());
    }
    const std::size_t start = z.size();
    z.insert(z.end(), dir.begin(), dir.end());
    put32(z, 0x06054b50), put16(z, 0), put16(z, 0), put16(z, files.size()), put16(z, files.size()), put32(z, dir.size()), put32(z, start), put16(z, 0);
    return z;
}
static Files vise_files(const std::string& v, const std::string& says = "", const std::string& target = "1.0.2.1", const std::string& abi = ", \"abi\": \"1.1\"")
{
    Files f = {{"xinput1_4.dll", "MZ VISE_XINPUT vise_core.dll " + v}, {"vise_core.dll", "MZ core vise_core.dll " + v}, {"ViceHook.dll", "MZ hook vise_xinput_ " + v}, {"vise-bundle.json", "{\"version\": \"" + (says.empty() ? v : says) + "\", \"target_build\": \"" + target + "\"" + abi + "}"},
        {"vise.ini", "[vise]\nlog_level = info\n"}, {"plugins/vise-menu.asi", "menu " + v}, {"plugins/vise-mnk.asi", "mnk " + v}, {"plugins/.disabled/hello.asi", "hello " + v}, {"scripts/lib/vise.luau", "lib " + v}, {"scripts/examples/one.luau", "one " + v}, {"scripts/examples/two.luau", "two " + v}, {"scripts/examples/same.luau", "same"},
        {"profiles/1.0.2.1.json", "profile " + v}, {"mods/README.txt", "guide " + v}, {"tools/vise-manage.py", "tool " + v}, {"README.md", "not put in"}};
    if (v == "1.1.0")
        f["scripts/examples/only-old.luau"] = "gone in 1.2";
    else
        f["plugins/vise-new.asi"] = "new in " + v, f["scripts/examples/more/thing.luau"] = "new in " + v, f["plugins/locales/ar.json"] = "new in " + v;
    return f;
}
static Bytes vise_zip(const std::string& v, const Files& files)
{
    Files f;
    std::string sums;
    for (const auto& [n, s] : files) {
        f["VISE-Runner-Bundle-" + v + "-windows-x64/" + n] = s;
        sums += sha256(s.data(), s.size()) + "  " + n + "\n";
    }
    f["VISE-Runner-Bundle-" + v + "-windows-x64/SHA256SUMS.txt"] = sums;
    return zip_of(f);
}
static std::string plugin(const std::string& tag, unsigned machine = 0x8664, unsigned flags = 0x2022)
{
    std::string p(12000, '\0');
    const auto set = [&](std::size_t i, unsigned v) { p[i] = static_cast<char>(v), p[i + 1] = static_cast<char>(v >> 8); };
    set(0, 0x5A4D), set(0x3C, 0x80), set(0x80, 0x4550), set(0x84, machine), set(0x96, flags), set(0x98, 0x20B);
    return p + tag;
}
static Files ace_files(const std::string& tag)
{
    Files f;
    for (const AceKind& k : ace_kinds())
        f[k.name] = std::string(k.name) + " of " + tag + std::string(static_cast<std::size_t>(k.least), 'x');
    f["ace.asi"] = plugin(tag);
    return f;
}
static Json release(const std::string& tag, const std::string& file, std::uint64_t size, const std::string& sha)
{
    Json a = Json::make(), r = Json::make();
    a.set("name", file).set("size", static_cast<double>(size)).set("digest", "sha256:" + sha).set("state", "uploaded").set("browser_download_url", "https://somewhere.else/evil.zip");
    return r.set("tag_name", tag).set("draft", false).set("prerelease", false).set("published_at", "2027-01-04T10:00:00Z").set("assets", Json::list().add(a));
}
static Json vise_release(const std::string& v, std::uint64_t size = 5u << 20, const std::string& sha = std::string(64, 'a')) { return release("v" + v, "VISE-Runner-Bundle-" + v + "-windows-x64.zip", size, sha); }
static Json ace_release(const std::string& v, std::uint64_t size = 5u << 20, const std::string& sha = std::string(64, 'a')) { return release("v" + v, "Ace-" + v + ".zip", size, sha); }
static std::string list_of(const std::vector<Json>& l)
{
    Json j = Json::list();
    for (const Json& r : l)
        j.add(r);
    return j.dump();
}
static Installer with_vise(const AceBuild& build, const std::vector<std::string>& versions = {"1.1.0", "1.2.2"}, const std::wstring& data = L"data")
{
    Installer i;
    i.places.data = g_box / data;
    i.places.running = false;
    i.places.only = {g_box / L"ports"};
    i.build = build;
    i.versions.clear();
    for (const std::string& v : versions) {
        const Bytes z = vise_zip(v, vise_files(v));
        i.versions.push_back({v, z.size(), sha256(z), v == "1.1.0"});
        i.use_zip(z);
    }
    return i;
}
static Choice only(Choice c, const std::string& ace, const std::string& vise)
{
    c.ace_version = ace;
    c.vise_version = vise;
    return c;
}
static Choice back_choice()
{
    Choice c = kVise;
    c.back = true;
    return c;
}
static bool has(const std::vector<std::string>& l, const std::string& word) { return std::ranges::any_of(l, [&](const std::string& s) { return s.find(word) != s.npos; }); }
static std::string refused(Installer& i, const std::wstring& f, Choice c) // the words of the refusal, "" when there was none
{
    try {
        i.plan(i.look(port_of(f)), c);
    } catch (const Fail& e) {
        return e.what();
    }
    return {};
}
static Tree no_list(Tree t) // VISE's list has the time in it
{
    t.erase(".vise-install-manifest.json");
    return t;
}

static void test_news()
{
    part("GitHub's lists: what is believed and what is left out");
    const auto vise = [](const std::string& text) { News n; read_vise_news(text, n); return n.vise ? n.vise->version : std::string(); };
    const auto ace = [](const std::string& text) { News n; read_ace_news(text, "0.1.0", n); return n.ace ? n.ace->version : std::string(); };
    CHECK(vise(list_of({vise_release("1.3.0")})) == "1.3.0" && ace(list_of({ace_release("0.2.0")})) == "0.2.0");
    CHECK(vise(list_of({vise_release("1.2.10"), vise_release("1.3.1"), vise_release("1.3.0")})) == "1.3.1"); // in any order
    for (const std::string& bad : {std::string(), std::string("[]"), std::string("{}"), std::string("null"), std::string("[1,\"a\",null,[]]"), std::string("{\"message\":\"Not Found\"}"), std::string(5000, '['), std::string("<html>")})
        CHECK(vise(bad).empty() && ace(bad).empty());
    for (const bool is_ace : {false, true}) {
        const auto one = [&](const std::string& v) { return is_ace ? ace_release(v) : vise_release(v); };
        const auto read = [&](const Json& r) { return is_ace ? ace(list_of({r})) : vise(list_of({r})); };
        const std::string good = is_ace ? "0.9.0" : "1.9.0";
        CHECK(read(one(good)) == good);
        CHECK(read(one(good).set("draft", true)).empty() && read(one(good).set("prerelease", true)).empty() && read(one(good).set("draft", Json())).empty() && read(one(good).set("prerelease", "false")).empty());
        for (const char* v : {"2.0.0", "10.0.0", "3", "1..2", "1.2.", ".1.2", "1.2.3.4.5", "1.02.0", "0.01.0", "1.2.3-beta", "0.2.0b", "1.2.123456", "1.2/../..", "1.2.3 ", "1.2\\3", ""})
            CHECK(read(one(v)).empty());
        CHECK(read(one(good).set("tag_name", good)).empty() && read(one(good).set("tag_name", 5)).empty() && read(one(good).set("tag_name", "V" + good)).empty());
        const auto with = [&](const std::string& key, const Json& value) {
            Json r = one(good), a = r["assets"].items()[0];
            a.set(key, value);
            return r.set("assets", Json::list().add(a));
        };
        for (const char* name : {"evil.zip", "../Ace-0.9.0.zip", "Ace-0.9.0.zip.exe", "ace-0.9.0.zip", "VISE-Runner-Bundle-1.9.0-windows-x64.exe", "VISE-Linux-Runner-Bundle-1.9.0-linux-x64.tar.gz"})
            CHECK(read(with("name", name)).empty());
        for (const Json& size : {Json(0), Json(-5), Json(100), Json(1e12), Json(65.0 * (1 << 20)), Json(5242880.5), Json("5242880"), Json()})
            CHECK(read(with("size", size)).empty());
        for (const Json& digest : {Json(), Json(""), Json("sha256:"), Json("sha256:" + std::string(63, 'a')), Json("sha256:" + std::string(64, 'g')), Json("md5:" + std::string(64, 'a')), Json(std::string(64, 'a')), Json(5)})
            CHECK(read(with("digest", digest)).empty());
        CHECK(read(with("state", "new")).empty() && read(one(good).set("assets", Json::list())).empty() && read(one(good).set("assets", Json())).empty());
        Json twice = one(good);
        const Json a = twice["assets"].items()[0];
        CHECK(read(twice.set("assets", Json::list().add(a).add(a))).empty());
        const std::string whole = list_of({one(good), one(is_ace ? "0.3.0" : "1.3.0")});
        for (std::size_t n = 0; n < whole.size(); ++n) // cut anywhere
            CHECK((is_ace ? ace(whole.substr(0, n)) : vise(whole.substr(0, n))).empty());
        std::mt19937 dice(6);
        for (int n = 0; n < 3000; ++n) { // broken anywhere: whatever passes still has a right version
            std::string w = whole;
            for (int k = 0; k <= n % 4; ++k)
                w[dice() % w.size()] = static_cast<char>(dice() % 256);
            const std::string v = is_ace ? ace(w) : vise(w);
            CHECK(v.empty() || (right_version(v) && v.starts_with(is_ace ? "0." : "1.")));
        }
    }
    News day;
    read_ace_news(list_of({ace_release("0.2.0")}), "0.1.0", day);
    CHECK(day.ace && day.ace->label == "4 January 2027" && ace_address(*day.ace) == "https://github.com/sixsden/ace/releases/download/v0.2.0/Ace-0.2.0.zip");
    News big;
    read_ace_news(list_of({ace_release("0.2.0"), ace_release("1.0.0")}), "0.1.0", big); // another first number: only the page is named
    CHECK(big.ace && big.ace->version == "0.2.0" && big.ace_page == "1.0.0");

    part("asking GitHub: no internet, nothing there, nothing new, something new");
    Installer i = with_vise(g_small);
    std::vector<std::string> asked;
    std::mutex lock;
    std::string for_vise, for_ace;
    i.ask = [&](const std::string& a) { const std::lock_guard l(lock); asked.push_back(a); return a == kViseNews ? for_vise : for_ace; };
    CHECK(!i.take(i.ask_news()) && asked.size() == 2);
    for (const std::string& a : asked)
        CHECK(a == "https://api.github.com/repos/letilav0/VISE/releases?per_page=10" || a == "https://api.github.com/repos/sixsden/ace/releases?per_page=10");
    for_vise = list_of({vise_release("1.2.2"), vise_release("1.0.0")});
    for_ace = list_of({ace_release("0.1.0")});
    CHECK(!i.take(i.ask_news()) && i.versions.size() == 2 && !i.ace_online && i.newer_installer.empty()); // known, or older
    for_vise = list_of({vise_release("1.2.3")});
    for_ace = "[]";
    CHECK(i.take(i.ask_news()) && i.versions.back().version == "1.2.3" && i.versions.back().online && !i.ace_online);
    CHECK(!i.take(i.ask_news()) && i.versions.size() == 3); // the second time it is no news
    for_ace = list_of({ace_release("0.2.0")});
    CHECK(i.take(i.ask_news()) && i.ace_online && i.newer_installer == "0.2.0");
    Installer off = with_vise(g_small);
    off.ask = [](const std::string&) -> std::string { throw Fail("No answer (404)."); };
    const News none = off.ask_news();
    CHECK(!none.vise_heard && !none.ace_heard && !off.take(none) && off.versions.size() == 2);
    off.ask = nullptr;
    CHECK(!off.take(off.ask_news()));
}

static void test_update()
{
    const std::wstring f = make_vodka();
    for (const bool off : {false, true}) {
        part(std::string("VISE 1.1.0 is updated, ") + (off ? "switched off" : "switched on"));
        make_vodka();
        put(f / L"xinput1_4.dll", "the loader from before");
        put(f / L"mods\\someone.txt", "a mod");
        const Tree clean = tree(f);
        Installer i = with_vise(g_small);
        GOOD(go(i, f, only(kBoth, "", "1.1.0")));
        CHECK(i.look(port_of(f)).vise.version == "1.1.0" && disk::exists(f / L"scripts\\examples\\only-old.luau"));
        if (off)
            disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off");
        Seen s = i.look(port_of(f));
        const Json d = i.detail(s);
        CHECK(d["offer"]["version"].str() == "1.2.2" && d["viseTick"].yes() && !d["aceTick"].yes() && d["viseVerb"].str() == "Update" && d["viseUpdate"].yes() && d["back"].is(Json::null));
        CHECK(d["viseText"].str() == (off ? "VISE 1.1.0, switched off, update to 1.2.2" : "VISE 1.1.0, update to 1.2.2"));
        CHECK(d["offer"]["why"].str() == "Newest version. Ace was tried with 1.1.0; this one should load it too.");
        CHECK(i.plan(s, kVise).title == "Update VISE");
        const Result r = go(i, f, kVise);
        GOOD(r);
        CHECK(has(r.done, "VISE 1.1.0 is now 1.2.2."));
        s = i.look(port_of(f));
        CHECK(s.vise.what == (off ? ViseState::off : ViseState::on) && s.vise.version == "1.2.2" && s.receipt.vise_by_us && s.ace.what == AceState::current);
        CHECK(disk::exists(f / L"xinput1_4.dll") != off && disk::read_text(f / L"xinput1_4_orig.dll") == "the loader from before");
        CHECK(disk::exists(f / L"scripts\\examples\\only-old.luau") && s.vise.record.sha("scripts/examples/only-old.luau")); // VISE's installer leaves it too
        CHECK(!disk::exists(f / L"ViceHook.dll.pre-vise.bak") && !disk::exists(f / L"vise_core.dll.pre-vise.bak"));
        CHECK(!i.detail(s)["viseUpdate"].yes() && refused(i, f, kVise).find("already here") != std::string::npos);
        GOOD(go(i, f, kOutBoth));
        SAME(tree(f), clean);
        no_leftovers(f, __LINE__);

        part("the same with things of the player in it");
        GOOD(go(i, f, only(kBoth, "", "1.1.0")));
        if (off)
            disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off");
        const std::map<std::wstring, std::string> mine = {{L"vise.ini", "[vise]\nmine = 1\n"}, {L"plugins\\vise-menu-settings.json", "{\"mine\":1}"}, {L"scripts\\examples\\one.luau", "changed"}, {L"scripts\\my.luau", "my script"}, {L"plugins\\carry.asi", "someone's plugin"}, {L"plugins\\locales\\ar.json", "my own translation"}, {L"mods\\stream\\car.yft", "a car"}, {L"plugins\\ace.ini", "open_key = 45"},
            {L"plugins\\vise-mnk.ini", "mine"}, {L"plugins\\vise-menu-garage.json", "{\"version\":1}"}, {L"plugins\\vise-menu-propsets.json", "{}"}, {L"mods\\.vise_cache\\tables\\a.bin", "cache"}, {L"packages\\one\\a.txt", "a package"}};
        for (const auto& [n, text] : mine)
            put(f / n, text);
        disk::rename(f / L"plugins\\vise-mnk.asi", f / L"plugins\\.disabled\\vise-mnk.asi");
        const Result u = go(i, f, kVise);
        GOOD(u);
        for (const auto& [n, text] : mine)
            check(disk::read_text(f / n) == text, "stays: " + narrow(n), __LINE__);
        CHECK(has(u.stays, "vise.ini") && has(u.stays, "one.luau") && disk::read_text(f / L"scripts\\examples\\two.luau") == "two 1.2.2");
        CHECK(disk::read_text(f / L"plugins\\.disabled\\vise-mnk.asi") == "mnk 1.2.2" && !disk::exists(f / L"plugins\\vise-mnk.asi"));
        GOOD(go(i, f, kOutBoth));
        Tree want = clean;
        for (const auto& [n, text] : mine) {
            for (std::wstring p = parent_of(n); !p.empty(); p = parent_of(p)) {
                std::string folder = narrow(p) + "/";
                std::ranges::replace(folder, '\\', '/');
                want[folder] = "folder";
            }
            std::string file = narrow(n);
            std::ranges::replace(file, '\\', '/');
            want[file] = sha256(text.data(), text.size());
        }
        SAME(tree(f), want);
    }

    part("a VISE of someone else is updated: it does not become ours");
    make_vodka();
    const Tree clean = tree(f);
    Installer i = with_vise(g_small);
    GOOD(go(i, f, only(kVise, "", "1.1.0")));
    disk::remove(receipt_file(i.places.data, port_of(f)));
    GOOD(go(i, f, kVise));
    CHECK(!i.look(port_of(f)).receipt.found);
    GOOD(go(i, f, kAce));
    CHECK(!i.look(port_of(f)).receipt.vise_by_us);
    GOOD(go(i, f, kOutBoth));
    Tree want = clean;
    want.erase("mods/");
    SAME(tree(f), want);

    part("VISE without a list of files is updated, then removed");
    make_vodka();
    GOOD(go(i, f, only(kVise, "", "1.1.0")));
    disk::remove(f / L".vise-install-manifest.json");
    disk::remove(receipt_file(i.places.data, port_of(f)));
    GOOD(go(i, f, kVise));
    CHECK(i.look(port_of(f)).vise.version == "1.2.2" && i.look(port_of(f)).vise.record.found);
    GOOD(go(i, f, kOutVise));
    for (const char* n : {"xinput1_4.dll", "ViceHook.dll", "vise_core.dll", "xinput1_4.dll.pre-vise.bak", "ViceHook.dll.pre-vise.bak", ".vise-install-manifest.json"})
        check(!tree(f).contains(n), std::string("gone: ") + n, __LINE__);

    part("a menu the player left out stays out; a version that can't be told is left alone");
    make_vodka();
    GOOD(go(i, f, only(kVise, "", "1.1.0")));
    disk::remove(f / L"plugins\\vise-menu.asi");
    std::string list = disk::read_text(f / L".vise-install-manifest.json");
    list.replace(list.find("\"trainer_menu\": \"vise\""), 22, "\"trainer_menu\": \"none\"");
    put(f / L".vise-install-manifest.json", list);
    GOOD(go(i, f, kVise));
    CHECK(!disk::exists(f / L"plugins\\vise-menu.asi") && disk::read_text(f / L".vise-install-manifest.json").find("\"none\"") != std::string::npos);
    disk::remove(f / L"vise-bundle.json");
    CHECK(!i.offered(i.look(port_of(f))) && !i.detail(i.look(port_of(f)))["viseUpdate"].yes() && !refused(i, f, kVise).empty());

    part("a newer VISE that only GitHub knows: right, and wrong in every way");
    const auto fresh = [&](const Bytes& zip, const std::string& sha = "") {
        make_vodka();
        Installer n = with_vise(g_small);
        GOOD(go(n, f, only(kBoth, "", "1.1.0")));
        n.take([&] { News w; w.vise = ViseVersion{"1.3.0", zip.size(), sha.empty() ? sha256(zip) : sha, false, true}; return w; }());
        n.download = [zip](const std::string&, const std::string& a, std::uint64_t, const Progress&, const std::atomic<bool>&) {
            CHECK(a == "https://github.com/letilav0/VISE/releases/download/v1.3.0/VISE-Runner-Bundle-1.3.0-windows-x64.zip");
            return zip;
        };
        return n;
    };
    {
        Installer n = fresh(vise_zip("1.3.0", vise_files("1.3.0")));
        CHECK(n.plan(n.look(port_of(f)), kVise).fetch->version == "1.3.0");
        GOOD(go(n, f, kVise));
        CHECK(n.look(port_of(f)).vise.version == "1.3.0");
        Installer without = with_vise(g_small); // the next day, without internet
        CHECK(without.look(port_of(f)).vise.usable() && !without.detail(without.look(port_of(f)))["viseUpdate"].yes() && !refused(without, f, kVise).empty());
        CHECK(without.detail(without.look(port_of(f)))["back"]["version"].str() == "1.1.0");
        GOOD(go(without, f, kOutBoth));
    }
    const Bytes right = vise_zip("1.3.0", vise_files("1.3.0"));
    Files short_one = vise_files("1.3.0");
    short_one.erase("vise_core.dll");
    struct Bad { const char* name; Bytes zip; std::string sha; bool forgotten; };
    for (const Bad& b : {Bad{"wrong digest", right, std::string(64, 'b'), false}, Bad{"names another version", vise_zip("1.3.0", vise_files("1.3.0", "1.2.9")), "", true}, Bad{"another game", vise_zip("1.3.0", vise_files("1.3.0", "", "1.0.3.0")), "", true},
             Bad{"another plugin interface", vise_zip("1.3.0", vise_files("1.3.0", "", "1.0.2.1", ", \"abi\": \"2.0\"")), "", true}, Bad{"a file is missing", vise_zip("1.3.0", short_one), "", true}, Bad{"no ZIP", Bytes(5000, 7), "", true}}) {
        Installer n = fresh(b.zip, b.sha);
        const Tree before = tree(f);
        const Result r = go(n, f, only(kVise, "", "1.3.0"));
        check(!r.ok && r.taken_back && !r.error.empty(), std::string("refused: ") + b.name, __LINE__);
        SAME(tree(f), before);
        check(r.again != b.forgotten && n.detail(n.look(port_of(f)))["offer"]["version"].str() == (b.forgotten ? "1.2.2" : "1.3.0"), std::string("offered afterwards: ") + b.name, __LINE__);
        GOOD(go(n, f, only(kVise, "", "1.2.2")));
    }
    {
        Installer n = fresh(vise_zip("1.3.0", vise_files("1.3.0", "", "1.0.2.1", ""))); // no "abi" at all is fine
        GOOD(go(n, f, kVise));
        Installer gone = fresh(right);
        gone.download = [](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>&) -> Bytes { throw Fail("VISE could not be downloaded.", "x"); };
        const Tree before = tree(f);
        CHECK(!go(gone, f, kVise).ok);
        SAME(tree(f), before);
    }
}

static void test_back()
{
    const std::wstring f = make_vodka();
    for (const bool off : {false, true}) {
        part(std::string("going back to 1.1.0, ") + (off ? "switched off" : "switched on"));
        make_vodka();
        put(f / L"xinput1_4.dll", "the loader from before");
        const Tree clean = tree(f);
        Installer i = with_vise(g_small);
        GOOD(go(i, f, only(kBoth, "", "1.1.0")));
        CHECK(!i.way_back(i.look(port_of(f))) && !refused(i, f, back_choice()).empty());
        if (off)
            disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off");
        const Tree old = tree(f);
        GOOD(go(i, f, kOutBoth));
        for (const bool updated : {false, true}) {
            GOOD(go(i, f, only(kBoth, "", updated ? "1.1.0" : "1.2.2")));
            if (off)
                disk::rename(f / L"xinput1_4.dll", f / L"xinput1_4.dll.off");
            if (updated)
                GOOD(go(i, f, kVise));
            CHECK(i.look(port_of(f)).vise.version == "1.2.2" && i.plan(i.look(port_of(f)), back_choice()).title == "Go back to VISE 1.1.0");
            const Result r = go(i, f, back_choice());
            GOOD(r);
            CHECK(has(r.done, "VISE 1.2.2 is now 1.1.0."));
            SAME(no_list(tree(f)), no_list(old));
            const Seen s = i.look(port_of(f));
            CHECK(s.vise.what == (off ? ViseState::off : ViseState::on) && s.vise.version == "1.1.0" && s.vise.record.files.size() == vise_files("1.1.0").size() + 2 - 1);
            const Json d = i.detail(s);
            CHECK(d["viseUpdate"].yes() && !d["viseTick"].yes() && s.receipt.left == "1.2.2"); // offered, but not by itself
            Installer later = with_vise(g_small, {"1.1.0", "1.2.2", "1.2.3"});
            CHECK(later.detail(later.look(port_of(f)))["viseTick"].yes());
            GOOD(go(i, f, kOutBoth));
            SAME(tree(f), clean);
            CHECK(disk::list(g_box / L"data\\receipts").empty());
        }
    }
    part("going back with things of the player in it");
    make_vodka();
    Installer i = with_vise(g_small);
    GOOD(go(i, f, kVise));
    put(f / L"scripts\\examples\\more\\thing.luau", "changed");
    put(f / L"scripts\\examples\\one.luau", "changed too");
    put(f / L"vise.ini", "[vise]\nmine = 1\n");
    put(f / L"plugins\\carry.asi", "someone's");
    put(f / L"plugins\\Kerosene.asi", "kerosene");
    Json list;
    Json::parse(disk::read_text(f / L".vise-install-manifest.json"), list);
    Json sums = list["file_hashes"];
    list.set("file_hashes", sums.set("plugins/Kerosene.asi", sha256("kerosene", 8))); // put in by VISE's own installer
    put(f / L".vise-install-manifest.json", list.dump());
    const Result r = go(i, f, back_choice());
    GOOD(r);
    CHECK(disk::read_text(f / L"scripts\\examples\\more\\thing.luau") == "changed" && disk::read_text(f / L"scripts\\examples\\one.luau") == "changed too" && disk::read_text(f / L"vise.ini") == "[vise]\nmine = 1\n");
    CHECK(disk::exists(f / L"plugins\\carry.asi") && disk::exists(f / L"plugins\\Kerosene.asi") && !disk::exists(f / L"plugins\\vise-new.asi") && has(r.stays, "thing.luau"));
    GOOD(go(i, f, kVise)); // and forward again, when the player wants it
    CHECK(i.look(port_of(f)).vise.version == "1.2.2" && i.look(port_of(f)).receipt.left.empty());

    part("a picked ZIP");
    make_vodka();
    CHECK(i.detail(i.look(port_of(f)), "1.1.0")["offer"]["version"].str() == "1.1.0"); // nothing there yet: the player's choice counts
    GOOD(go(i, f, kVise));
    CHECK(i.detail(i.look(port_of(f)), "1.1.0")["offer"].is(Json::null) && !refused(i, f, only(kVise, "", "1.1.0")).empty()); // never older over newer
}

static void test_odd_vises()
{
    const std::wstring f = make_vodka();
    const std::wstring off = f / L"xinput1_4.dll.off", list_file = f / L".vise-install-manifest.json";

    part("a switched off loader that is not VISE's is never touched");
    for (const char* start : {"1.1.0", "1.2.2"}) {
        make_vodka();
        Installer i = with_vise(g_small);
        const Tree clean = tree(f);
        GOOD(go(i, f, only(kBoth, "", start)));
        disk::remove(f / L"xinput1_4.dll");
        put(off, "the player's loader, off");
        CHECK(i.look(port_of(f)).vise.what == ViseState::damaged && i.detail(i.look(port_of(f)))["viseTick"].yes());
        GOOD(go(i, f, kVise));
        CHECK(i.look(port_of(f)).vise.what == ViseState::on && i.look(port_of(f)).vise.version == "1.2.2" && disk::read_text(off) == "the player's loader, off");
        GOOD(go(i, f, kOutBoth));
        Tree want = clean;
        want["xinput1_4.dll.off"] = sha256("the player's loader, off", 24);
        want["plugins/"] = "folder"; // a repair writes the menu key down, as VISE's own installer does
        want["plugins/vise-menu-settings.json"] = tree(f)["plugins/vise-menu-settings.json"];
        SAME(tree(f), want);
    }
    for (const bool theirs : {false, true}) {
        part(theirs ? "VISE's own installer kept a copy of such a loader: it comes back" : "a switched off VISE that is not in the list: a copy is kept, and goes with VISE");
        make_vodka();
        Installer i = with_vise(g_small);
        const Tree clean = tree(f);
        GOOD(go(i, f, only(kVise, "", "1.1.0")));
        disk::remove(f / L"xinput1_4.dll");
        const std::string there = theirs ? vise_files("1.1.0")["xinput1_4.dll"] : "MZ VISE_XINPUT built by hand";
        put(off, there);
        if (theirs)
            put(f / L"xinput1_4.dll.off.pre-vise.bak", "loader, off");
        CHECK(i.look(port_of(f)).vise.what == ViseState::off);
        GOOD(go(i, f, kVise));
        CHECK(i.look(port_of(f)).vise.what == ViseState::off && !disk::exists(f / L"xinput1_4.dll") && disk::read_text(off) == vise_files("1.2.2")["xinput1_4.dll"]);
        CHECK(disk::read_text(f / L"xinput1_4.dll.off.pre-vise.bak") == (theirs ? "loader, off" : there));
        GOOD(go(i, f, kOutVise));
        Tree want = clean;
        if (theirs)
            want["xinput1_4.dll.off"] = sha256("loader, off", 11);
        SAME(tree(f), want);
    }

    part("a damaged VISE without vise-bundle.json: its list still names the version");
    make_vodka();
    Installer i = with_vise(g_small), old = with_vise(g_small, {"1.1.0"});
    GOOD(go(i, f, kVise));
    disk::remove(f / L"vise-bundle.json");
    disk::remove(f / L"ViceHook.dll");
    Seen s = old.look(port_of(f));
    CHECK(s.vise.what == ViseState::damaged && s.vise.version == "1.2.2" && !old.offered(s) && !old.detail(s)["viseTick"].yes() && !refused(old, f, kVise).empty() && !go(old, f, only(kVise, "", "1.1.0")).ok);
    CHECK(i.detail(i.look(port_of(f)))["viseTick"].yes());
    const std::string list = disk::read_text(list_file);
    for (const char* name : {"VISE-Runner-Bundle-9/../x-windows-x64", "VISE-Runner-Bundle--windows-x64", "VISE-Runner-Bundle-windows-x64", "VISE-Runner-Bundle-1.2.2b-windows-x64", "something", ""}) {
        Json j;
        Json::parse(list, j);
        put(list_file, j.set("bundle_name", name).dump());
        s = old.look(port_of(f));
        const Json d = old.detail(s);
        CHECK(s.vise.version.empty() && d["offer"]["version"].str() == "1.1.0" && !d["viseTick"].yes() && d["offer"]["why"].str().starts_with("The one that is here may be newer."));
        CHECK(has(old.plan(s, kVise).warns, "It may be newer than 1.1.0."));
    }
    GOOD(go(i, f, kVise)); // when the player ticks it
    CHECK(i.look(port_of(f)).vise.what == ViseState::on);

    part("going back: a newer VISE without its list, and cars saved by a newer VISE");
    CHECK(i.way_back(i.look(port_of(f))) && i.detail(i.look(port_of(f)))["noBack"].is(Json::null));
    const std::wstring cars = f / L"plugins\\vise-menu-garage.json";
    const auto warned = [&] { return has(i.plan(i.look(port_of(f)), back_choice()).warns, "Cars you saved"); };
    CHECK(!warned());
    for (const char* text : {"{\n  \"version\": 1,\n  \"vehicles\": []\n}\n", "{", "[]", "{\"version\":\"2\"}"}) {
        put(cars, text);
        CHECK(!warned());
    }
    const std::string two = "{\n  \"version\": 2,\n  \"vehicles\": []\n}\n";
    put(cars, two);
    CHECK(warned());
    const std::string whole = disk::read_text(list_file);
    disk::remove(list_file);
    s = i.look(port_of(f));
    CHECK(s.vise.what == ViseState::on && s.vise.version == "1.2.2" && !i.way_back(s) && i.detail(s)["back"].is(Json::null) && !i.detail(s)["noBack"].str().empty() && refused(i, f, back_choice()).find("no usable list") != std::string::npos);
    put(list_file, whole);
    const Result r = go(i, f, back_choice());
    GOOD(r);
    CHECK(has(r.stays, "Cars you saved") && has(r.stays, "Your settings and other mods stay.") && !has(r.stays, " goes") && disk::read_text(cars) == two);
    CHECK(i.detail(i.look(port_of(f)))["noBack"].is(Json::null));

    part("the Ace in the installer is only promised when it would go in");
    const auto inside = [&](const char* there) {
        make_vodka();
        if (*there) {
            Installer x = with_vise(small_build(there, there));
            GOOD(go(x, f, kAce));
        }
        Installer n = with_vise(known_of(g_small, small_build("0.0.9", "0.0.9")));
        News w;
        w.ace = AceRelease{"0.2.0", "", 5u << 20, std::string(64, 'a')};
        n.take(w);
        const Json d = n.detail(n.look(port_of(f)));
        CHECK(d["aceOffer"]["version"].str() == "0.2.0");
        return d["aceOffer"]["inside"].str();
    };
    CHECK(inside("") == "0.1.0" && inside("0.0.9") == "0.1.0" && inside("0.1.5").empty());
    make_vodka();
    GOOD(go(i, f, kAce));
    News w;
    w.ace = AceRelease{"0.2.0", "", 5u << 20, std::string(64, 'a')};
    w.vise = ViseVersion{"1.4.0", 5u << 20, std::string(64, 'a'), false, true};
    i.take(w);
    CHECK(i.detail(i.look(port_of(f)))["aceOffer"]["inside"].str().empty());
    CHECK(i.detail(i.look(port_of(f)))["offer"]["why"].str() == "Newer than this installer knows. Ace was tried with 1.1.0, not with this one.");

    part("VISE's list after an update: vise.ini and ViceHook.ini with their old checksums, and a menu that was left out");
    for (const char* menu : {"none", "kerosene-only", "kerosene"}) {
        make_vodka();
        Installer n = with_vise(g_small);
        GOOD(go(n, f, only(kVise, "", "1.1.0")));
        const bool with_menu = std::string_view(menu) == "kerosene";
        if (!with_menu)
            disk::remove(f / L"plugins\\vise-menu.asi");
        Json j;
        Json::parse(disk::read_text(list_file), j);
        const std::string ini = j["file_hashes"]["vise.ini"].str(), hook = j["file_hashes"]["ViceHook.ini"].str();
        put(list_file, j.set("trainer_menu", menu).dump());
        put(f / L"vise.ini", "[vise]\nmine = 1\n");
        GOOD(go(n, f, kVise));
        Json::parse(disk::read_text(list_file), j);
        CHECK(is_sha256(ini) && j["file_hashes"]["vise.ini"].str() == ini && is_sha256(hook) && j["file_hashes"]["ViceHook.ini"].str() == hook && j["trainer_menu"].str() == menu);
        CHECK(disk::exists(f / L"plugins\\vise-menu.asi") == with_menu && disk::exists(f / L"ViceHook.ini") && disk::read_text(f / L"vise.ini") == "[vise]\nmine = 1\n");
    }
}

static void test_ace_online()
{
    const std::wstring f = make_vodka();
    put(f / L"plugins\\other.asi", "x");
    const Tree clean = tree(f);
    const Files two = ace_files("0.2.0");
    const Bytes good_zip = zip_of(two);
    const auto fresh = [&](const Bytes& zip, const std::string& sha = "") {
        Installer n = with_vise(g_small);
        n.take([&] { News w; w.ace = AceRelease{"0.2.0", "4 January 2027", zip.size(), sha.empty() ? sha256(zip) : sha}; w.ace_page = "0.2.0"; return w; }());
        n.download = [zip](const std::string& name, const std::string& a, std::uint64_t, const Progress&, const std::atomic<bool>&) {
            CHECK(name == "Ace" && a == "https://github.com/sixsden/ace/releases/download/v0.2.0/Ace-0.2.0.zip");
            return zip;
        };
        return n;
    };
    part("a newer Ace from GitHub goes in, and an older installer leaves it alone");
    for (const bool before : {false, true}) {
        Installer i = with_vise(g_small);
        if (before) {
            GOOD(go(i, f, only(kBoth, "", "1.1.0")));
            put(f / L"plugins\\ace.ini", "open_key = 45");
        }
        Installer n = fresh(good_zip);
        const Json d = n.detail(n.look(port_of(f)));
        CHECK(d["aceTick"].yes() && d["aceOffer"]["online"].yes() && d["aceOffer"]["version"].str() == "0.2.0" && d["aceUpdate"].yes() == before);
        if (before)
            CHECK(d["aceText"].str() == "Ace 0.1.0, update to 0.2.0" && n.plan(n.look(port_of(f)), kBoth).title == "Update Ace and VISE");
        CHECK(n.plan(n.look(port_of(f)), kAce).fetch_ace.has_value());
        const Result r = go(n, f, kBoth);
        GOOD(r);
        CHECK(has(r.done, before ? "Ace 0.1.0 is now 0.2.0." : "Ace 0.2.0 is in."));
        for (const auto& [name, text] : two)
            CHECK(name == "ace.ini" && before ? disk::read_text(f / L"plugins\\ace.ini") == "open_key = 45" : disk::checksum(f / L"plugins" / wide(name)) == sha256(text.data(), text.size()));
        const Seen now = n.look(port_of(f));
        CHECK(now.receipt.version == "0.2.0" && now.receipt.label == "4 January 2027" && now.ace.version == "0.2.0" && !n.detail(now)["aceTick"].yes());

        const Seen s = i.look(port_of(f)); // the installer of today, without internet
        CHECK(s.ace.what == AceState::newer && s.ace.version == "0.2.0" && !i.ace_offered(s) && s.ace.unknown.empty());
        const Json old = i.detail(s);
        CHECK(old["ace"].str() == "newer" && !old["aceTick"].yes() && old["aceOffer"].is(Json::null) && old["aceText"].str() == "Ace is in");
        const Tree there = tree(f);
        CHECK(!go(i, f, kAce).ok && refused(i, f, kAce).find("newer") != std::string::npos);
        CHECK(!go(i, f, only(kAce, "0.1.0", "")).ok);
        SAME(tree(f), there);
        disk::remove(f / L"plugins\\ace-items.bin"); // damaged: still no older one
        CHECK(i.look(port_of(f)).ace.what == AceState::partly && !i.detail(i.look(port_of(f)))["aceTick"].yes() && !go(i, f, kAce).ok);
        CHECK(n.detail(n.look(port_of(f)))["aceTick"].yes());
        GOOD(go(n, f, kAce));
        CHECK(n.look(port_of(f)).ace.what == AceState::newer);
        Choice all = kOutBoth;
        all.memory = true;
        GOOD(go(i, f, all));
        SAME(tree(f), clean);
    }
    part("the file of a newer Ace is wrong in every way: the one in the installer still goes in");
    const auto changed = [&](const std::function<void(Files&)>& change) { Files x = two; change(x); return zip_of(x); };
    struct Bad { const char* name; Bytes zip; std::string sha; };
    std::vector<Bad> all = {{"wrong digest", good_zip, std::string(64, 'c')}, {"an eighth file", changed([](Files& x) { x["ace-extra.bin"] = "x"; }), ""}, {"a missing file", changed([](Files& x) { x.erase("ace-hash.bin"); }), ""},
        {"another file in its place", changed([](Files& x) { x.erase("ace-hash.bin"); x["vise_core.dll"] = std::string(5000, 'x'); }), ""}, {"in a folder", [&] { Files x; for (const auto& [n, s] : two) x["Ace/" + n] = s; return zip_of(x); }(), ""},
        {"no plugin", changed([](Files& x) { x["ace.asi"] = std::string(20000, 'x'); }), ""}, {"a 32-bit plugin", changed([](Files& x) { x["ace.asi"] = plugin("x", 0x14C); }), ""}, {"a program instead of a plugin", changed([](Files& x) { x["ace.asi"] = plugin("x", 0x8664, 0x22); }), ""},
        {"cut plugin", changed([](Files& x) { x["ace.asi"] = plugin("x").substr(0, 0x90); }), ""}, {"an empty file", changed([](Files& x) { x["ace-items.bin"] = ""; }), ""}, {"no ZIP", Bytes(600000, 1), ""}, {"cut ZIP", Bytes(good_zip.begin(), good_zip.end() - 9000), ""}};
    for (const char* trick : {"../ace-hash.bin", "..\\ace-hash.bin", "/ace-hash.bin", "C:/ace-hash.bin", "plugins/../ace-hash.bin", "ACE-HASH.BIN", "ace-hash.bin ", "ace-hash.bin:x"})
        all.push_back({trick, changed([&](Files& x) { x.erase("ace-hash.bin"); x[trick] = std::string(5000, 'x'); }), ""});
    for (const Bad& b : all) {
        Installer n = fresh(b.zip, b.sha);
        const Result r = go(n, f, only(kBoth, "0.2.0", "1.2.2"));
        check(!r.ok && r.taken_back && r.use_inside == "0.1.0" && r.error_next.find("0.1.0 is inside") != std::string::npos, std::string("refused: ") + b.name, __LINE__);
        SAME(tree(f), clean);
    }
    Installer n = fresh(good_zip);
    n.download = [](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>&) -> Bytes { throw Fail("Ace could not be downloaded.", "x"); };
    Result r = go(n, f, only(kBoth, "0.2.0", "1.2.2"));
    CHECK(!r.ok && r.use_inside == "0.1.0" && r.again);
    GOOD(go(n, f, only(kBoth, r.use_inside, "1.2.2")));
    CHECK(n.look(port_of(f)).ace.what == AceState::current);
    r = go(n, f, kAce); // an update that does not arrive: the one that is there stays
    CHECK(!r.ok && r.use_inside.empty() && r.error_next.find("stays as it is") != std::string::npos);
    n.download = [&](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>& stop) -> Bytes { const_cast<std::atomic<bool>&>(stop) = true; throw Fail("Stopped. Nothing was changed."); };
    r = go(n, f, kAce);
    CHECK(!r.ok && r.error.starts_with("Stopped") && r.use_inside.empty());
    GOOD(go(n, f, kOutBoth));
    SAME(tree(f), clean);

    part("an unknown Ace is not replaced by itself; receipts of the installer before this one");
    for (const AceFile& x : small_build("nobody knows this one").files)
        put(f / L"plugins" / x.name, *x.data);
    Installer i = with_vise(g_small);
    CHECK(!i.detail(i.look(port_of(f)))["aceTick"].yes() && i.detail(i.look(port_of(f)))["aceOffer"]["version"].str() == "0.1.0");
    GOOD(go(i, f, kAce));
    const std::wstring note = receipt_file(i.places.data, port_of(f));
    Json j, k = Json::make();
    Json::parse(disk::read_text(note), j);
    CHECK(j["version"].str() == "0.1.0");
    for (const auto& [key, value] : j.members())
        if (key != "version" && key != "left")
            k.set(key, value);
    put(note, k.dump());
    CHECK(i.look(port_of(f)).receipt.found && i.look(port_of(f)).ace.version == "0.1.0" && !i.detail(i.look(port_of(f)))["aceTick"].yes());
    GOOD(go(i, f, kVise));
    CHECK(i.look(port_of(f)).ace.what == AceState::current);
    const AceBuild next = known_of(small_build("next", "0.2.0"), g_small); // the installer of tomorrow
    Installer t2 = with_vise(next);
    CHECK(t2.look(port_of(f)).ace.what == AceState::older && t2.detail(t2.look(port_of(f)))["aceTick"].yes());
    GOOD(go(t2, f, kAce));
    CHECK(t2.look(port_of(f)).receipt.version == "0.2.0");
    for (const char* bad : {"9.9.9/..", "a", "1.2.3.4.5.6.7.8.9.10.11.12.13"}) {
        Json::parse(disk::read_text(note), j);
        put(note, j.set("version", bad).dump());
        CHECK(t2.look(port_of(f)).receipt.version.empty());
    }
}

static void test_failures(int which)
{
    static const std::string slim = sha256(g_slim);
    const AceBuild old = small_build("old"), now = known_of(small_build("new"), old);
    const std::wstring f = make_vodka(L"Spi\x00EB" L"le (alt) & neu"), keep = g_box / L"keep";
    enum Kind { once, writes, crash };
    std::size_t steps = 0, runs = 0;
    const auto slim_installer = [&](const AceBuild& b) {
        Installer i = installer(b, false);
        i.versions = {{"1.1.0", g_slim.size(), slim, true}};
        i.use_zip(g_slim);
        return i;
    };
    int number = 0;
    const auto attack = [&](const std::string& name, const std::function<void()>& prepare, Choice c, const std::function<Installer()>& maker = {}) {
        if (which && ++number != which)
            return;
        part("something fails at every single step: " + name);
        prepare();
        const Tree before = tree(f);
        if (disk::exists(keep))
            wipe(keep);
        copy_tree(f, keep);
        const std::wstring note = receipt_file(g_box / L"data", port_of(f));
        const std::string note_text = disk::is_file(note) ? disk::read_text(note) : std::string();
        const auto reset = [&] {
            wipe(f);
            copy_tree(keep, f);
            if (note_text.empty())
                disk::remove(note);
            else
                put(note, note_text);
        };
        Installer i = maker ? maker() : slim_installer(now);
        GOOD(go(i, f, c));
        const Tree done = tree(f);
        for (const Kind kind : {once, writes, crash}) {
            bool finished = false;
            for (int at = 0; !finished && at < 5000; ++at) {
                reset();
                int n = 0;
                bool hit = false;
                disk::before_step = [&](disk::Step s, const std::wstring& path) {
                    const bool me = kind == writes ? (s == disk::Step::write || s == disk::Step::make_folder) && n++ >= at : n++ == at;
                    if (!me)
                        return;
                    hit = true;
                    if (kind == crash)
                        throw Crash{};
                    disk::fail("Writing", path, kind == writes ? ERROR_DISK_FULL : ERROR_ACCESS_DENIED);
                };
                Result r;
                bool died = false;
                try {
                    r = go(i, f, c);
                } catch (const Crash&) {
                    died = true;
                }
                disk::before_step = nullptr;
                finished = !hit;
                CHECK(hit || r.ok); // nothing was broken in this run, so it has to work
                if (!hit && !r.ok)
                    std::printf("  failed by itself at %d: %s\n", at, r.error.c_str());
                ++runs;
                if (died) {
                    const Recovered back = recover(i.places.data);
                    CHECK(back.ok);
                    const Tree t = tree(f);
                    if (t != before && t != done) // VISE's list has the time in it: compare without
                        for (const auto& [n2, s2] : t)
                            CHECK(n2.find(".ace-") == std::string::npos && (n2 == ".vise-install-manifest.json" || (done.contains(n2) && done.at(n2) == s2)));
                } else if (!r.ok) {
                    CHECK(r.taken_back && r.problems.empty() && !r.error.empty());
                    SAME(tree(f), before);
                } else {
                    Tree t = tree(f), d = done;
                    if (r.problems.empty()) {
                        t.erase(".vise-install-manifest.json"), d.erase(".vise-install-manifest.json");
                        SAME(t, d);
                    } else // only tidying up went wrong; the next start finishes it
                        CHECK(recover(i.places.data).ok);
                }
                no_leftovers(f, __LINE__);
                if (disk::is_folder(i.places.data / L"backups"))
                    wipe(i.places.data / L"backups");
                steps += hit;
            }
            CHECK(finished);
            std::printf("  %s: %zu runs so far\n", kind == once ? "one step refused" : kind == writes ? "disk full from some point on" : "power gone at some point", runs);
            std::fflush(stdout);
        }
    };
    attack("install both", [&] { make_vodka(L"Spi\x00EB" L"le (alt) & neu"); put(f / L"xinput1_4.dll", "another loader"); }, kBoth);
    attack("update Ace", [&] {
        make_vodka(L"Spi\x00EB" L"le (alt) & neu");
        Installer i = installer(old);
        GOOD(go(i, f, kAce));
    }, kAce);
    Choice all = kOutBoth;
    all.memory = true;
    attack("remove both and the memory", [&] {
        make_vodka(L"Spi\x00EB" L"le (alt) & neu");
        put(f / L"xinput1_4.dll", "another loader");
        Installer i = slim_installer(now);
        GOOD(go(i, f, kBoth));
        put(f / L"plugins\\ace-files\\ace-history\\a.txt", "memory");
        put(f / L"plugins\\ace.log", "log");
    }, all);
    const auto two = [&] {
        Installer i = with_vise(now);
        const Bytes zip = zip_of(ace_files("0.2.0"));
        i.ace_online = AceRelease{"0.2.0", "4 January 2027", zip.size(), sha256(zip)};
        i.download = [zip](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>&) { return zip; };
        return i;
    };
    const auto start_with = [&](const char* vise) {
        make_vodka(L"Spi\x00EB" L"le (alt) & neu");
        put(f / L"xinput1_4.dll", "another loader");
        Installer i = with_vise(now);
        GOOD(go(i, f, only(kBoth, "", vise)));
        put(f / L"scripts\\examples\\one.luau", "changed");
    };
    attack("update VISE", [&] { start_with("1.1.0"); }, kVise, two);
    attack("update Ace and VISE", [&] { start_with("1.1.0"); }, kBoth, two);
    attack("go back to VISE 1.1.0", [&] { start_with("1.2.2"); }, back_choice(), two);
    std::printf("  %zu runs, %zu of them broken on purpose\n", runs, steps);
}

static HANDLE start(const std::wstring& exe, const std::wstring& seconds = L"30")
{
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    std::wstring line = L"\"" + exe + L"\" " + seconds;
    CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}
static void end(HANDLE h)
{
    TerminateProcess(h, 0);
    WaitForSingleObject(h, 5000);
    CloseHandle(h);
}

static void test_running()
{
    part("the game or its launcher runs (a harmless stand-in), a file is in use, links, a folder that changed");
    Installer i = installer(g_small);
    const std::wstring f = make_vodka(), other = make_vodka(L"another one");
    const Tree clean = tree(f);
    for (const wchar_t* exe : {L"vodka.exe", L"vodka-launcher.exe"}) {
        const HANDLE h = start(f / exe);
        CHECK(i.look(port_of(f)).open == std::vector<std::string>{narrow(exe)});
        const Result r = go(i, f, kBoth);
        CHECK(!r.ok && r.error == narrow(exe) + " is running." && r.error_next.find(narrow(exe)) != std::string::npos);
        SAME(tree(f), clean);
        GOOD(go(i, other, kBoth)); // the same program in another folder does not matter
        GOOD(go(i, other, kOutBoth));
        CHECK(WaitForSingleObject(h, 0) == WAIT_TIMEOUT); // never closed by us
        end(h);
    }
    { // the game is started while the files are being written
        HANDLE h = nullptr;
        Progress p;
        p.tell = [&](const std::string& s, std::size_t, std::size_t) {
            if (s == "Writing the new files" && !h)
                h = start(f / L"vodka.exe");
        };
        const Result r = i.run(port_of(f), kBoth, p);
        CHECK(h && !r.ok && r.taken_back);
        end(h);
        SAME(tree(f), clean);
    }
    GOOD(go(i, f, kBoth));
    const Tree in = tree(f);
    const HANDLE held = CreateFileW((f / L"plugins\\ace.asi").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const Result r = go(i, f, kOutBoth);
    CHECK(!r.ok && r.taken_back && r.error.find("using this file") != std::string::npos);
    CloseHandle(held);
    SAME(tree(f), in);
    GOOD(go(i, f, kOutBoth));
    SAME(tree(f), clean);

    // plugins leads somewhere else
    disk::make_folders(g_box / L"elsewhere");
    _wsystem((L"mklink /J \"" + (f / L"plugins") + L"\" \"" + (g_box / L"elsewhere") + L"\" >nul").c_str());
    CHECK(disk::is_link(f / L"plugins"));
    const Result l = go(i, f, kBoth);
    CHECK(!l.ok && l.error.find("link") != std::string::npos && disk::list(g_box / L"elsewhere").empty());
    RemoveDirectoryW((f / L"plugins").c_str());
    SAME(tree(f), clean);

    // a file changes between the plan and the work
    GOOD(go(i, f, kAce));
    Plan plan = i.plan(i.look(port_of(f)), kOutAce);
    put(f / L"plugins\\ace.asi", "changed a moment ago");
    const Tree changed = tree(f);
    const Outcome o = run(plan.job, i.places.data, [] {}, {});
    CHECK(!o.ok && o.taken_back);
    SAME(tree(f), changed);

    // someone else's folder has the name of a file
    make_vodka();
    disk::make_folders(f / L"plugins\\ace.asi");
    const Tree odd = tree(f);
    CHECK(!go(i, f, kBoth).ok);
    SAME(tree(f), odd);
}

static void test_others()
{
    part("other ports: right folder, right VISE, download asked for only when needed");
    Installer i = installer(g_small);
    const Bytes exe = disk::read(g_dummy);
    struct Case { std::wstring folder, exe, plugins; const char* version; };
    for (const Case& c : {Case{L"Larp More Better", L"larp.exe", L"plugins", "1.2.2"}, Case{L"cnf-larp", L"bin\\larp.exe", L"bin\\plugins", "1.2.2"}, Case{L"MiniXS", L"MiniXS.exe", L"plugins", "1.2.2"}, Case{L"Tequila", L"tequila.exe", L"plugins", "1.2.2"}}) {
        const std::wstring f = g_box / L"ports" / c.folder;
        put(f / c.exe, exe);
        if (c.folder.starts_with(L"Larp"))
            put(f / L"larp-launcher.exe", exe);
        const Tree clean = tree(f);
        const Result r = go(i, f, kBoth);
        GOOD(r);
        CHECK(disk::exists(f / c.plugins / L"ace.asi") && disk::exists(parent_of(f / c.plugins) / L"vise_core.dll") && i.look(port_of(f)).vise.version == c.version);
        CHECK(r.next.size() == 2);
        GOOD(go(i, f, kOutBoth));
        SAME(tree(f), clean);
        wipe(f);
    }
    const std::wstring c = g_box / L"ports\\coroq";
    put(c / L"coroq-desktop.exe", exe);
    CHECK(!go(i, c, kBoth).ok);
    wipe(c);

    Installer n = installer(g_small, false);
    const std::wstring f = make_vodka();
    const Tree clean = tree(f);
    CHECK(n.plan(n.look(port_of(f)), kBoth).fetch && !n.plan(n.look(port_of(f)), kAce).fetch);
    std::string asked;
    n.download = [&](const std::string&, const std::string& a, std::uint64_t, const Progress&, const std::atomic<bool>&) { asked = a; return Bytes(10); };
    Result r = go(n, f, kBoth);
    CHECK(!r.ok && r.error.find("not the one it should be") != std::string::npos && asked == "https://github.com/letilav0/VISE/releases/download/v1.2.2/VISE-Runner-Bundle-1.2.2-windows-x64.zip");
    SAME(tree(f), clean);
    n.download = [&](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>&) -> Bytes { throw Fail("VISE could not be downloaded.", "x"); };
    CHECK(!go(n, f, kBoth).ok);
    SAME(tree(f), clean);
    n.download = [&](const std::string&, const std::string&, std::uint64_t, const Progress&, const std::atomic<bool>&) { return g_zip12; };
    GOOD(go(n, f, kBoth));
    CHECK(n.look(port_of(f)).vise.what == ViseState::on);
    GOOD(go(n, f, kOutBoth));
    SAME(tree(f), clean);
}

static void test_real()
{
    part("the real Ace files: packed, unpacked, in, out, and by hand");
    std::vector<std::pair<std::string, Bytes>> files;
    for (const AceFile& x : g_real.files)
        files.emplace_back(narrow(x.name), *x.data);
    Json info = Json::make();
    info.set("label", "x").set("preview", true);
    Bytes packed = pack(info, files);
    std::printf("  packed to %zu KB\n", packed.size() / 1024);
    AceBuild b = ace_build(unpack(packed.data(), packed.size()));
    CHECK(b.files.size() == g_real.files.size() && b.preview);
    for (std::size_t k = 0; k < b.files.size(); ++k)
        CHECK(b.files[k].sha == g_real.files[k].sha);
    for (const std::size_t at : {packed.size() / 2, packed.size() - 5, std::size_t{40}}) {
        Bytes bad = packed;
        bad[at] ^= 1;
        try {
            unpack(bad.data(), bad.size());
            CHECK(false);
        } catch (const Fail&) {
            CHECK(true);
        }
    }
    b.known = g_real.known;
    Installer i = installer(b);
    const std::wstring f = make_vodka();
    const Tree clean = tree(f);
    GOOD(go(i, f, kBoth));
    for (const AceFile& x : b.files)
        CHECK(disk::checksum(f / L"plugins" / x.name) == x.sha);
    GOOD(go(i, f, kOutBoth));
    SAME(tree(f), clean);
    const std::vector<std::wstring> saved = i.save_by_hand(g_box);
    CHECK(saved.size() == b.files.size() + 1 && disk::checksum(saved[0]) == b.files[0].sha);
    wipe(parent_of(saved[0]));
}

static AceBuild build_from(const std::wstring& dist, const std::wstring& known)
{
    AceBuild b;
    b.version = "0.1.0";
    b.label = "30 December 2026";
    for (const disk::Entry& e : disk::list(dist)) {
        auto d = std::make_shared<const Bytes>(disk::read(dist / e.name));
        b.files.push_back({e.name, d, sha256(*d)});
    }
    if (!known.empty())
        for (const std::string& l : split_lines(disk::read_text(known)))
            if (l.size() > 66 && is_sha256(l.substr(0, 64)))
                b.known[l.substr(0, 64)] = trim(l.substr(65));
    return b;
}

int wmain(int n, wchar_t** a)
try {
    SetConsoleOutputCP(CP_UTF8);
    if (n == 10 && std::wstring_view(a[1]) == L"do") {
        Installer i;
        i.places.data = clean_path(a[6]);
        const Bytes zip = disk::read(clean_path(a[7]));
        i.versions = {{narrow(a[8]), zip.size(), sha256(zip), true}};
        i.use_zip(zip);
        i.build = build_from(clean_path(a[9]), {});
        const Result r = i.run(port_by_hand(clean_path(a[5])), {std::wstring_view(a[2]) == L"out", a[3][0] == L'1', a[4][0] == L'1'}, {});
        std::puts(Installer::show(r).dump(1).c_str());
        return r.ok ? 0 : 1;
    }
    if (n == 4 && std::wstring_view(a[1]) == L"fetch") {
        fetch_allows_this_pc = true;
        const std::atomic<bool> stop = false;
        const Bytes b = fetch("VISE", narrow(a[2]), _wcstoui64(a[3], nullptr, 10), {}, stop);
        std::puts(sha256(b).c_str());
        return 0;
    }
    if (n == 3 && std::wstring_view(a[1]) == L"text") { // for fetch.py
        fetch_allows_this_pc = true;
        std::printf("%zu\n", fetch_text(narrow(a[2])).size());
        return 0;
    }
    if (n == 4 && std::wstring_view(a[1]) == L"ace-zip") { // <dist> <Ace-X.zip made by pack_ace.py>
        const Bytes zip = disk::read(clean_path(a[3]));
        const AceBuild b = open_ace(zip, {"0.1.0", "", zip.size(), sha256(zip)}, {});
        for (const AceFile& f : b.files)
            if (f.sha != disk::checksum(clean_path(a[2]) / f.name))
                return 1;
        std::printf("%zu files, all as in the folder\n", b.files.size());
        return b.files.size() != 7;
    }
    if (n == 2 && std::wstring_view(a[1]) == L"lists") {
        Installer i;
        i.build.version = "0.1.0";
        i.ask = [](const std::string& address) { return fetch_text(address); };
        const News w = i.ask_news();
        std::printf("VISE: %s, newest usable %s\nAce: %s, newest usable %s\nsomething new: %s\n", w.vise_heard ? "answered" : "no answer", w.vise ? (w.vise->version + " " + size_text(w.vise->size) + " " + w.vise->sha).c_str() : "none", w.ace_heard ? "answered" : "no answer", w.ace ? w.ace->version.c_str() : "none", i.take(w) ? "yes" : "no");
        return !w.vise_heard || !w.ace_heard;
    }
    if (n == 6 && std::wstring_view(a[1]) == L"states") {
        Installer i;
        i.places = {};
        i.places.data = clean_path(a[3]);
        i.places.only = {clean_path(a[2])};
        i.places.running = false;
        i.build = build_from(clean_path(a[4]), clean_path(a[5]));
        Json l = Json::list();
        for (const Port& p : find_ports(i.places))
            l.add(i.detail(i.look(p)));
        std::puts(l.dump(1).c_str());
        return 0;
    }
    if (n != 5 && n != 6)
        return 2;
    const std::wstring part_name = n == 6 ? a[5] : L"";
    const std::wstring dist = clean_path(a[1]), sandbox = real_path(clean_path(a[4]));
    if (sandbox.find(L"\\installer\\sandbox") == std::wstring::npos)
        return 2; // never anywhere else
    g_dummy = clean_path(a[2]);
    g_box = sandbox / (L"run" + part_name);
    if (disk::exists(g_box))
        wipe(g_box);
    g_zip11 = disk::read(sandbox / L"vise-1.1.0.zip");
    g_zip12 = disk::read(sandbox / L"vise-1.2.2.zip");
    g_zip06 = disk::read(sandbox / L"vise-0.6.0.zip");
    g_slim = disk::read(sandbox / L"vise-slim.zip");
    g_small = small_build("small");
    g_real = build_from(dist, clean_path(a[3]));
    if (part_name.empty() || part_name == L"basic1") {
        test_words();
        test_zip();
        test_ports();
        test_round_trips();
    }
    if (part_name.empty() || part_name == L"basic2") {
        test_ace();
        test_running();
        test_others();
        test_real();
    }
    if (part_name.empty() || part_name == L"news") {
        test_news();
        test_update();
        test_back();
        test_odd_vises();
        test_ace_online();
    }
    if (part_name.empty() || part_name.starts_with(L"fail"))
        test_failures(part_name.empty() ? 0 : part_name.back() - L'0');
    wipe(g_box);
    std::printf("\n%d checks, %d wrong\n", g_checks, g_bad);
    return g_bad != 0;
} catch (const Fail& f) {
    disk::before_step = nullptr;
    std::printf("stopped in %s: %s %s\n", g_part.c_str(), f.what(), f.next.c_str());
    return 1;
}
