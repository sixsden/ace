#include "ports.hpp"

#include <algorithm>
#include <map>
#include <shlobj.h>
#include <tlhelp32.h>

#include "json.hpp"

namespace {

using List = std::vector<std::wstring>;

bool any_like(std::wstring_view name, const List& patterns)
{
    return std::ranges::any_of(patterns, [&](const std::wstring& p) { return like(name, p); });
}

// Programs that lie beside a port and are not the game program.
const List kNotTheGame = {L"*setup*", L"*install*", L"unins*", L"*crash*", L"*updat*", L"*launcher*", L"*helper*", L"*trainer*", L"vc_redist*", L"game_*", L"gta6*", L"gtavi*",
    L"*-test.exe", L"*_test.exe", L"*-debug.exe", L"*-bench.exe", L"dxc.exe", L"larp-pack.exe", L"larp-convert.exe", L"larp-baker.exe", L"larp-shader-baker.exe", L"larpgpufixer.exe",
    L"darner-native.exe", L"tequila-native*", L"make-pack.exe", L"probe.exe", L"shadermaker*", L"packtool*", L"kerosene*", L"ace-*"};

bool game_folder(const std::wstring& f)
{
    if (disk::is_file(f / L"game_scarlett_master.exe"))
        return true;
    return std::ranges::any_of(disk::list(f), [](const disk::Entry& e) { return !e.folder && like(e.name, L"*.rpf"); });
}

struct Look { // one folder, read once
    std::wstring at;
    std::vector<disk::Entry> entries;
    explicit Look(std::wstring folder) : at(std::move(folder)), entries(disk::list(at)) {}
    bool file(std::wstring_view name) const // with subfolders: a second look at the disk
    {
        if (name.find(L'\\') != name.npos)
            return disk::is_file(at / name) && !disk::is_link(at / name.substr(0, name.find(L'\\')));
        return std::ranges::any_of(entries, [&](const disk::Entry& e) { return !e.folder && same(e.name, name); });
    }
    std::wstring program(const List& patterns) const // the first game program that fits
    {
        for (const std::wstring& p : patterns)
            for (const disk::Entry& e : entries)
                if (!e.folder && like(e.name, L"*.exe") && like(e.name, p) && !any_like(e.name, kNotTheGame))
                    return e.name;
        return {};
    }
    std::wstring any(const List& patterns) const // any file
    {
        for (const std::wstring& p : patterns)
            for (const disk::Entry& e : entries)
                if (!e.folder && like(e.name, p))
                    return e.name;
        return {};
    }
};

// Does the program carry the two texts every relative of LARP, VODKA and VIctory has?
bool feels_like_a_port(const std::wstring& exe)
{
    if (disk::size_of(exe) > (600ull << 20))
        return false;
    Bytes b;
    try {
        b = disk::read(exe);
    } catch (const Fail&) {
        return false;
    }
    const std::string_view s(reinterpret_cast<const char*>(b.data()), b.size());
    const auto has = [&](std::string_view word) {
        std::string w16;
        for (const char c : word)
            (w16 += c) += '\0';
        return s.find(word) != s.npos || s.find(w16) != s.npos;
    };
    return has("xinput1_4.dll") && has("xgameruntime");
}

const char* const kUntriedEngine = "Vodka Continued can start the game from another folder. Nobody has tried if Ace loads there.";

// Ports that are one program in one folder, told apart by the program's name.
struct Simple { const wchar_t* pattern; const char* name; const char* kind; const wchar_t* sub; };
const Simple kSimple[] = {
    {L"minixs*.exe", "MiniXS", "minixs", L""},
    {L"revictory*.exe", "ReVIctory", "victory", L""},
    {L"victory-darner*.exe", "Darner", "darner", L""},
    {L"victory-amd*.exe", "VIctory AMD", "victory", L""},
    {L"victory-bogdy*.exe", "VIctory Bogdy", "victory", L""},
    {L"victory*.exe", "VIctory", "victory", L""},
    {L"leonida larp city.exe", "LarpCity", "larp", L""},
    {L"larpcity*.exe", "LarpCity", "larp", L""},
    {L"cnf*.exe", "CNF-Larp", "larp", L""},
    {L"inevitable*.exe", "CNF-Larp (Inevitable)", "larp", L""},
    {L"kittygasm*.exe", "KittyGasm", "larp", L""},
    {L"gimzzy*.exe", "GIMZZY", "larp", L""},
    {L"lmb*.exe", "Larp More Better", "lmb", L""},
    {L"larpmorebetter*.exe", "Larp More Better", "lmb", L""},
    {L"clancy.exe", "Clancy", "other", L""},
    {L"dilih*.exe", "DILIH", "other", L""},
    {L"jaxe*.exe", "JAXE", "jaxe", L""},
    {L"sousa*.exe", "Sousa", "other", L""},
    {L"justcity.exe", "JustCity", "other", L""},
    {L"kestrel-next.exe", "Kestrel Next", "other", L""},
    {L"darlinglucia.exe", "DarlingLucia", "other", L""},
    {L"revive-runtime.exe", "ReVIve", "other", L""},
    {L"thanos*.exe", "Thanos", "other", L""},
};

std::string larp_name(const std::wstring& folder) // many ports use larp.exe; the folder's name tells more
{
    for (std::wstring at = folder; !at.empty(); at = parent_of(at)) {
        const std::wstring n = leaf_of(at);
        if (any_like(n, {L"*larpcity*", L"*larp city*", L"*larp-city*"}))
            return "LarpCity";
        if (any_like(n, {L"cnf*", L"*cnf-larp*", L"*inevitable*"}))
            return "CNF-Larp";
        if (any_like(n, {L"*kittygasm*"}))
            return "KittyGasm";
        if (any_like(n, {L"*larp-amd*", L"*larp amd*"}))
            return "Larp-AMD";
        if (any_like(n, {L"*gimzzy*", L"*gimmzy*"}))
            return "GIMZZY";
        if (any_like(n, {L"*nerr*"}))
            return "Nerr";
        if (!any_like(n, {L"bin", L"larp", L"runtime", L"release"}))
            break;
    }
    return "LARP";
}

bool looks_like_lmb(const Look& f)
{
    if (!f.any({L"lmb_native.dll", L"larpmorebetter_native.dll", L"lmb_game.dll"}).empty() || !f.any({L"larp-launcher*.exe"}).empty())
        return true;
    return any_like(leaf_of(f.at), {L"lmb*", L"larpmorebetter*", L"larp-more-better*", L"larp more better*"});
}

// The port whose package folder this is. No searching in subfolders beyond the known places.
bool port_at(const Look& f, Port& p)
{
    p = Port{};
    p.root = f.at;
    const auto is = [&](std::string name, std::string kind, std::wstring sub, std::wstring exe) {
        p.name = std::move(name);
        p.kind = std::move(kind);
        p.folder = sub.empty() ? f.at : f.at / sub;
        p.exe = std::move(exe);
        return !(disk::is_link(p.folder));
    };
    const auto guess = [&] { p.notes.push_back("Where mods go in this port is only known from reading, not from trying."); };

    if (const std::wstring e = f.any({L"coroq-desktop.exe", L"kelvaroq-desktop.exe"}); !e.empty()) {
        p.supported = false;
        p.notes.push_back("This port does not load VISE the usual way. Ace can't be installed here.");
        return is(like(e, L"coroq*") ? "Coroq" : "Kelvaroq", "unsupported", L"", e);
    }
    if (const std::wstring e = f.program({L"tequila.exe", L"tequila*.exe"}); !e.empty()) {
        // The native version loads the VISE beside tequila.exe, unless native has one of its own: Tequila's own switch puts it in both.
        if (f.file(L"native\\xinput1_4.dll") && f.file(L"native\\vise_core.dll"))
            p.notes.push_back("Tequila put a second VISE in its native folder. With the Native PC renderer on, the game uses that one and does not load Ace. "
                "To use Ace there, turn VISE off in Tequila under Mods and put it in with this installer.");
        return is("Tequila", "tequila", L"", e);
    }
    if (f.file(L"vodka-continued.exe")) {
        p.notes.push_back(kUntriedEngine);
        return is("Vodka Continued", "vodka-continued", L"", L"vodka-continued.exe");
    }
    if (f.file(L"vodka.exe")) {
        if (f.at.size() && lower(leaf_of(f.at)).find(L"rdna") != std::wstring::npos)
            return is("VODKA-RDNA", "vodka-rdna", L"", L"vodka.exe");
        if (!f.any({L"vodka-continued-launcher.exe"}).empty()) {
            p.notes.push_back(kUntriedEngine);
            return is("Vodka Continued", "vodka-continued", L"", L"vodka.exe");
        }
        return is("VODKA", "vodka", L"", L"vodka.exe");
    }
    if (f.file(L"darner.exe")) {
        const bool native = disk::is_file(f.at / L"native\\xinput1_4.dll") || (disk::is_file(f.at / L"native\\xinput1_4.dll.off") && !f.file(L"xinput1_4.dll"));
        return is("Darner", "darner", native ? L"native" : L"", L"darner.exe");
    }
    if (f.file(L"Foxhound.exe") && f.file(L"victory.exe"))
        return is("Foxhound", "victory", L"", L"victory.exe");
    if (f.file(L"OceanDrive.exe") && f.file(L"victory.exe"))
        return is("Ocean Drive", "victory", L"", L"victory.exe");
    if (const std::wstring e = f.program({L"victory*.exe"}); !e.empty()) {
        const std::wstring versions = parent_of(f.at), launcher = parent_of(versions);
        if (same(leaf_of(versions), L"versions") && same(leaf_of(launcher), L"launcher") && same(leaf_of(parent_of(launcher)), L"VIctoryBogdy")) {
            p.launchers = {L"VIctory-Bogdy-Launcher.exe"};
            if (disk::is_file(f.at / L"mods\\BogdyMenu.asi"))
                p.notes.push_back("The Bogdy Menu brings its own mod loader. Turn it off in the launcher under Mods, otherwise it can get in the way of VISE.");
            return is("VIctory Bogdy " + narrow(leaf_of(f.at)), "bogdy", L"", e);
        }
    }
    if (!f.any({L"Shadder.exe"}).empty()) {
        const Look engine(f.at / L"engine");
        if (const std::wstring e = engine.any({L"shadder*-engine.exe"}); !e.empty()) {
            guess();
            return is("SHADDER", "other", L"engine", e);
        }
    }
    for (const auto& [sub, pattern, name] : {std::tuple{L"vesper", L"vesper*.exe", "Vesper"}, std::tuple{L"engine", L"aura*.exe", "Aura"}})
        if (disk::is_folder(f.at / sub))
            if (const std::wstring e = Look(f.at / sub).program({pattern}); !e.empty())
                return is(name, "other", sub, e);
    if (!f.any({L"Nerr.exe", L"Nerr Launcher.exe"}).empty() && f.file(L"runtime\\bin\\larp.exe")) {
        guess();
        return is("Nerr", "larp", L"runtime\\bin", L"larp.exe");
    }
    if (f.file(L"LARPSLOP\\larp.exe"))
        return is("LARPSLOP", "larp", L"LARPSLOP", L"larp.exe");
    if (f.file(L"larp.exe")) {
        if (looks_like_lmb(f))
            return is("Larp More Better", "lmb", L"", L"larp.exe");
        return is(larp_name(f.at), "larp", L"", L"larp.exe");
    }
    if (f.file(L"bin\\larp.exe")) {
        if (f.file(L"COPYRIGHT-GIMZZY.txt"))
            return is("GIMZZY", "larp", L"bin", L"larp.exe");
        if (f.file(L"Bandaid.exe"))
            return is("Bandaid", "larp", L"bin", L"larp.exe");
        if (f.file(L"Anachronic.exe"))
            return is("Anachronic", "other", L"bin", L"larp.exe");
        if (looks_like_lmb(f))
            return is("Larp More Better", "lmb", L"bin", L"larp.exe");
        return is(larp_name(f.at), "larp", L"bin", L"larp.exe");
    }
    if (f.file(L"Larp\\bin\\larp.exe"))
        return is(larp_name(f.at), "larp", L"Larp\\bin", L"larp.exe");
    for (const Simple& s : kSimple)
        for (const wchar_t* sub : {L"", L"bin"}) {
            if (*sub && !disk::is_folder(f.at / sub))
                continue;
            const std::wstring e = (*sub ? Look(f.at / sub) : f).program({s.pattern});
            if (!e.empty()) {
                if (std::string_view(s.kind) == "jaxe")
                    p.notes.push_back("JAXE is said to remove other mods. Ace may not stay here.");
                return is(s.name, s.kind, sub, e);
            }
        }
    return false;
}

// Tequila makes a second tequila.exe in its folder native and runs that one. It is a part of Tequila, not a port.
bool tequilas_native(const std::wstring& at)
{
    return same(leaf_of(at), L"native") && (disk::is_file(at / L"tequila-native.exe") || disk::is_file(at / L"tequila_native.dll")) && disk::is_file(parent_of(at) / L"tequila.exe");
}

// VISE itself shows the right folder, whatever the port is called.
bool port_with_vise(const Look& f, Port& p)
{
    for (const wchar_t* sub : {L"", L"bin", L"native", L"engine", L"runtime\\bin"}) {
        const std::wstring at = *sub ? f.at / sub : f.at;
        if (!disk::is_file(at / L"vise_core.dll") || disk::is_link(at))
            continue;
        const Look here(at);
        const std::wstring e = here.program({L"*.exe"});
        if (e.empty())
            continue;
        p = Port{};
        p.root = f.at;
        p.folder = at;
        p.exe = e;
        p.name = narrow(e.substr(0, e.size() - 4));
        p.kind = "unknown";
        p.notes.push_back("I don't know this port. VISE is already in this folder, so Ace goes beside it.");
        return true;
    }
    return false;
}

void finish(Port& p)
{
    p.tested = p.kind == "vodka";
    for (std::wstring* s : {&p.root, &p.folder})
        if (std::wstring r = real_path(*s); !r.empty())
            *s = r;
    if (p.kind == "vodka-continued") {
        wchar_t roaming[MAX_PATH];
        if (GetEnvironmentVariableW(L"APPDATA", roaming, MAX_PATH))
            p.also_runs_in.push_back(std::wstring(roaming) / L"app.skuza.vodka\\cache\\native");
    }
}

std::wstring known_folder(REFKNOWNFOLDERID id)
{
    PWSTR s = nullptr;
    std::wstring out;
    if (SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &s) == S_OK)
        out = s;
    CoTaskMemFree(s);
    return out;
}

std::wstring from_environment(const wchar_t* name, REFKNOWNFOLDERID id)
{
    std::wstring s(32767, 0);
    s.resize(GetEnvironmentVariableW(name, s.data(), static_cast<DWORD>(s.size())));
    s = clean_path(s);
    return s.empty() ? known_folder(id) : s;
}

Json read_json(const std::wstring& path) // null when it is not there or broken
{
    Json j;
    try {
        if (disk::is_file(path))
            Json::parse(disk::read_text(path, 4u << 20), j);
    } catch (const Fail&) {
    }
    return j;
}

const char* const kExeKeys[] = {"larpExe", "larp_exe", "vodkaExe", "vodka_exe", "exePath", "exe_path"};

} // namespace

std::vector<Port> ports_in(const std::wstring& folder)
{
    std::vector<Port> out;
    const std::wstring at = real_path(folder);
    if (at.empty() || !disk::is_folder(at))
        return out;
    if (tequilas_native(at))
        return ports_in(parent_of(at));
    const Look f(at);
    Port p;
    if (port_at(f, p) || port_with_vise(f, p)) {
        finish(p);
        out.push_back(p);
        return out;
    }
    // Bogdy's launcher keeps several versions; the chosen one counts.
    for (const std::wstring& launcher : {at, at / L"launcher"})
        if (disk::is_folder(launcher / L"versions") && (same(leaf_of(launcher), L"launcher"))) {
            const std::wstring chosen = wide(read_json(launcher / L"config.json")["selected"].str());
            const std::vector<disk::Entry> versions = disk::list(launcher / L"versions");
            for (const bool first : {true, false})
                for (const disk::Entry& v : versions)
                    if (v.folder && !v.link && same(v.name, chosen) == first && port_at(Look(launcher / L"versions" / v.name), p)) {
                        finish(p);
                        if (!chosen.empty() && !first)
                            p.notes.push_back("The launcher uses another version at the moment: " + narrow(chosen) + ".");
                        out.push_back(p);
                    }
            return out;
        }
    // Someone picked bin, plugins, mods and so on.
    static const List inner = {L"bin", L"plugins", L"mods", L"native", L"engine", L"runtime", L"scripts", L"vesper", L"LARPSLOP", L"Larp"};
    if (any_like(leaf_of(at), inner) && !parent_of(at).empty())
        return ports_in(parent_of(at));
    return out;
}

Port port_by_hand(const std::wstring& folder)
{
    const std::wstring at = real_path(folder);
    if (at.empty())
        throw Fail("This folder is not there.", "Pick the folder that holds your port's program.");
    std::wstring f = disk::is_folder(at) ? at : parent_of(at);
    if (std::vector<Port> found = ports_in(f); !found.empty()) {
        found[0].by_hand = true;
        found[0].found_by = "added by you";
        return found[0];
    }
    for (const std::wstring& here : {f, f / L"bin", f / L"native", f / L"engine", f / L"runtime\\bin"}) {
        if (!disk::is_folder(here) || disk::is_link(here))
            continue;
        std::vector<std::wstring> games;
        for (const disk::Entry& e : disk::list(here))
            if (!e.folder && like(e.name, L"*.exe") && !any_like(e.name, kNotTheGame) && feels_like_a_port(here / e.name))
                games.push_back(e.name);
        if (games.size() != 1)
            continue;
        Port p;
        p.root = f;
        p.folder = here;
        p.exe = games[0];
        p.name = narrow(p.exe.substr(0, p.exe.size() - 4));
        p.kind = "unknown";
        p.by_hand = true;
        p.found_by = "added by you";
        p.notes.push_back("I don't know this port. Its program " + narrow(p.exe) + " looks like a relative of LARP, VODKA or VIctory.");
        finish(p);
        return p;
    }
    if (game_folder(f))
        throw Fail("This is the game itself, not a port.", "Pick the folder of the program you start the game with, for example VODKA.");
    throw Fail("There is no port in this folder.", "Pick the folder that holds the port's program, for example vodka.exe or larp.exe.");
}

Places Places::of_this_pc()
{
    Places p;
    p.local = from_environment(L"LOCALAPPDATA", FOLDERID_LocalAppData);
    p.roaming = from_environment(L"APPDATA", FOLDERID_RoamingAppData);
    p.user = from_environment(L"USERPROFILE", FOLDERID_Profile);
    p.data = p.local / L"Ace\\Installer";
    for (const std::wstring& f : {known_folder(FOLDERID_Desktop), known_folder(FOLDERID_Downloads), known_folder(FOLDERID_Documents), p.user / L"Games"})
        if (!f.empty())
            p.shelves.push_back(f);
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::wstring root = {static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        if ((drives >> i & 1) && GetDriveTypeW(root.c_str()) == DRIVE_FIXED)
            for (const wchar_t* n : {L"Games", L"Emulators", L"XboxGames"})
                p.shelves.push_back(root / n);
    }
    return p;
}

std::vector<std::wstring> added_folders(const Places& p)
{
    std::vector<std::wstring> out;
    const Json j = read_json(p.data / L"folders.json"); // keep it alive: items() is a reference into it
    for (const Json& f : j["folders"].items())
        if (std::wstring s = clean_path(wide(f.str())); !s.empty())
            out.push_back(s);
    return out;
}

void remember_folder(const Places& p, const std::wstring& folder, bool keep)
{
    Json l = Json::list();
    for (const std::wstring& f : added_folders(p))
        if (!same(f, folder))
            l.add(narrow(f));
    if (keep)
        l.add(narrow(folder));
    disk::replace_text(p.data / L"folders.json", Json::make().set("schema", "ace.installer.folders.v1").set("folders", l).dump(1));
}

std::vector<Port> find_ports(const Places& p)
{
    std::vector<Port> out;
    const auto add = [&](const std::wstring& folder, const std::string& by) {
        if (folder.empty() || !disk::is_folder(folder))
            return;
        for (Port& q : ports_in(folder)) {
            if (std::ranges::any_of(out, [&](const Port& o) { return same(o.folder, q.folder); }))
                continue;
            q.found_by = by;
            q.shared_root = std::ranges::any_of(p.shelves, [&](const std::wstring& s) { return same(real_path(s), q.root); });
            if (q.shared_root && q.supported && !feels_like_a_port(q.folder / q.exe))
                continue; // Desktop or Downloads itself: more likely some download that is only called like a port
            out.push_back(std::move(q));
        }
    };
    const auto shelf = [&](const std::wstring& folder, const std::string& by) {
        add(folder, by);
        int n = 0;
        for (const disk::Entry& e : disk::list(folder))
            if (e.folder && !e.link && ++n <= 400)
                add(folder / e.name, by);
    };
    const auto by_hand = [&](const std::wstring& folder) {
        try {
            Port q = port_by_hand(folder);
            for (Port& o : out)
                if (same(o.folder, q.folder)) {
                    o.by_hand = true;
                    return;
                }
            q.shared_root = std::ranges::any_of(p.shelves, [&](const std::wstring& s) { return same(real_path(s), q.root); });
            out.push_back(std::move(q));
        } catch (const Fail&) { // gone or changed: not a port any more
        }
    };

    if (!p.only.empty()) {
        for (const std::wstring& f : p.only) {
            shelf(f, "the folder you named");
            by_hand(f);
        }
        std::ranges::stable_sort(out, [](const Port& a, const Port& b) { return a.tested > b.tested; });
        return out;
    }

    // 1. what the launchers wrote down themselves
    const std::pair<std::wstring, const char*> settings[] = {
        {p.roaming / L"app.skuza.vodka\\launcher-config.json", "VODKA's settings"},
        {p.roaming / L"app.vglalala.vodka-rdna\\launcher-config.json", "VODKA-RDNA's settings"},
        {p.roaming / L"app.tequila.launcher\\launcher-config.json", "Tequila's settings"},
        {p.roaming / L"vodka-continued\\launcher-config.json", "Vodka Continued's settings"},
    };
    for (const auto& [file, by] : settings) {
        const Json j = read_json(file);
        for (const Json* from : {&j["paths"], &j})
            for (const char* key : kExeKeys)
                if (const std::wstring exe = clean_path(wide((*from)[key].str())); !exe.empty() && disk::is_file(exe)) {
                    const std::size_t before = out.size();
                    add(parent_of(exe), by);
                    for (std::size_t i = before; i < out.size(); ++i)
                        if (out[i].kind == "vodka" && file.find(L"vodka-rdna") != std::wstring::npos) {
                            out[i].name = "VODKA-RDNA";
                            out[i].kind = "vodka-rdna";
                            out[i].tested = false;
                        }
                }
    }
    add(p.local / L"VIctoryBogdy", "the VIctory Bogdy launcher");
    for (const wchar_t* file : {L"config.json", L"config.json.bak"}) {
        const Json j = read_json(p.local / L"AmericasLauncher" / file);
        for (const Json::Member& m : j.members())
            for (const char* key : {"VodkaInstallDir", "CnfFolder", "CnfCommunityFolder", "CnfAmdFolder", "MiniXsFolder", "MiniXsLinkedDir", "DarnerFolder", "ReVIctoryFolder", "FoxHoundFolder"})
                if (m.first == key)
                    add(clean_path(wide(m.second.str())), "AmericasLauncher's settings");
        for (const Json::Member& m : j["LinkedRunners"].members()) {
            const std::wstring f = clean_path(wide(m.second.str()));
            add(disk::is_file(f) ? parent_of(f) : f, "AmericasLauncher's settings");
        }
        for (const Json& f : j["PlayerRunnerFolders"].items())
            shelf(clean_path(wide(f.str())), "AmericasLauncher's settings");
        if (const std::wstring f = clean_path(wide(j["CustomRunnersDir"].str())); !f.empty())
            shelf(f, "AmericasLauncher's settings");
    }
    for (const wchar_t* sub : {L"sources", L"releases"})
        shelf(p.local / L"AmericasLauncher" / sub, "AmericasLauncher");
    try {
        if (const std::wstring f = p.local / L"Gimzzy-Launcher\\install.txt"; disk::is_file(f))
            add(clean_path(wide(trim(split_lines(disk::read_text(f, 1u << 16)).front()))), "the GIMZZY launcher");
    } catch (const Fail&) {
    }
    for (const std::wstring& base : {p.local, p.roaming}) {
        const Json j = read_json(base / L"VIKitLauncher\\config.json");
        for (const Json::Member& m : j.members())
            if (m.first == "victory_path" || m.first == "runtime_path" || m.first == "larp_exe") {
                const std::wstring f = clean_path(wide(m.second.str()));
                add(disk::is_file(f) ? parent_of(f) : f, "VIKitLauncher's settings");
            }
    }

    // 2. programs that run right now
    if (p.running)
        for (const Running& r : running_programs()) {
            if (r.path.empty() || any_like(r.exe, kNotTheGame))
                continue;
            static const List games = {L"vodka*.exe", L"tequila*.exe", L"larp*.exe", L"victory*.exe", L"revictory*.exe", L"darner*.exe", L"minixs*.exe", L"lmb*.exe", L"cnf*.exe", L"shadder*-engine.exe", L"vesper*.exe"};
            if (any_like(r.exe, games))
                add(parent_of(r.path), "it is running");
        }

    // 3. usual folders
    for (const std::wstring& base : {p.local, p.local / L"Programs"})
        for (const wchar_t* n : {L"VODKA", L"vodka-rdna", L"vodka-continued", L"tequila", L"larp", L"larpcity", L"larp-more-better", L"lmb", L"cnf-larp", L"gimzzylarp", L"bandaid", L"nerr", L"victory", L"revictory", L"foxhound", L"oceandrive", L"darner", L"MiniXS", L"shadder"})
            add(base / n, "a usual folder");
    for (const std::wstring& s : p.shelves)
        shelf(s, "a usual folder");

    // 4. folders the player added
    for (const std::wstring& f : added_folders(p))
        by_hand(f);

    std::ranges::stable_sort(out, [](const Port& a, const Port& b) { return a.tested > b.tested; });
    return out;
}

std::vector<std::string> looked_at(const Places& p)
{
    std::vector<std::string> out;
    if (!p.only.empty()) {
        for (const std::wstring& f : p.only)
            out.push_back(narrow(f));
        return out;
    }
    for (const std::wstring& s : p.shelves)
        out.push_back(narrow(s));
    return out;
}

std::vector<Running> running_programs()
{
    std::vector<Running> out;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return out;
    PROCESSENTRY32W e{sizeof e};
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) {
        if (e.th32ProcessID == GetCurrentProcessId() || !e.th32ProcessID)
            continue;
        Running r{e.szExeFile, {}, e.th32ProcessID};
        if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) {
            wchar_t path[4096];
            DWORD n = 4096;
            if (QueryFullProcessImageNameW(h, 0, path, &n))
                r.path.assign(path, n);
            CloseHandle(h);
        }
        out.push_back(std::move(r));
    }
    CloseHandle(snap);
    return out;
}

std::vector<std::string> open_programs(const Port& port)
{
    std::vector<std::string> out;
    for (const Running& r : running_programs()) {
        bool hit = false;
        if (r.path.empty()) // Windows does not tell where it lies: the name has to do
            hit = same(r.exe, port.exe) || same(r.exe, L"game_scarlett_master.exe");
        else {
            const std::wstring at = real_path(r.path).empty() ? r.path : real_path(r.path);
            if (port.shared_root)
                hit = same(at, port.folder / port.exe) || (same(parent_of(at), port.root) && any_like(r.exe, {L"*launcher*.exe"}));
            else
                hit = inside(at, port.root) || inside(at, port.folder);
            for (const std::wstring& f : port.also_runs_in)
                hit = hit || inside(at, f);
        }
        for (const std::wstring& l : port.launchers)
            hit = hit || same(r.exe, l);
        if (hit)
            if (const std::string n = narrow(r.exe); std::ranges::find(out, n) == out.end())
                out.push_back(n);
    }
    return out;
}
