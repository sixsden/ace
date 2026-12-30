#include "vise.hpp"

#include <algorithm>
#include <cstring>

#include "zip.hpp"

namespace {
constexpr const wchar_t* kList = L".vise-install-manifest.json";
constexpr const wchar_t* kToolList = L".vise-manage-manifest.json";
constexpr const char* kProxy = "xinput1_4.dll";
constexpr const char* kProxyOff = "xinput1_4.dll.off";

std::string slashes(std::string s)
{
    std::ranges::replace(s, '\\', '/');
    return s;
}
std::string slashes(std::wstring_view s) { return slashes(narrow(s)); }
bool equal(std::string_view a, std::string_view b) { return lower(a) == lower(b); }
std::string leaf(std::string_view rel)
{
    const std::size_t cut = rel.rfind('/');
    return std::string(cut == rel.npos ? rel : rel.substr(cut + 1));
}
bool direct_child(std::string_view rel, std::string_view folder) // folder ends with /
{
    return rel.starts_with(folder) && rel.size() > folder.size() && rel.find('/', folder.size()) == rel.npos;
}
bool ends_with_any(std::string_view s, std::initializer_list<std::string_view> tails)
{
    return std::ranges::any_of(tails, [&](std::string_view t) { return s.ends_with(t); });
}

// What VISE's installer counts as its own files. Everything else is never touched, even if a list names it.
bool managed(std::string_view path)
{
    if (!safe_name(path))
        return false;
    const std::string r = lower(path);
    if (("/" + r + "/").find("/.data/") != std::string::npos)
        return false;
    for (const char* n : {"xinput1_4.dll", "vise_core.dll", "vicehook.dll", "vicehook.ini", "vise-bundle.json", "vise.ini", "vise.log", "mods/readme.txt", "mods/stream/readme.txt", "plugins/locales/readme.txt"})
        if (r == n)
            return true;
    return (direct_child(r, "plugins/locales/") && r.ends_with(".json"))
        || ((direct_child(r, "plugins/") || direct_child(r, "plugins/.disabled/")) && r.ends_with(".asi"))
        || (r.starts_with("plugins/kerosene/") && r.size() > 17)
        || (direct_child(r, "profiles/") && r.ends_with(".json"))
        || (direct_child(r, "tools/") && ends_with_any(r, {".py", ".ps1", ".sh", ".json"}))
        || (r.starts_with("scripts/") && ends_with_any(r, {".luau", ".png", ".wav"}));
}
bool players_own(std::string_view r) { return equal(r, "plugins/vise-menu-settings.json") || equal(r, "plugins/vise-mnk.ini"); }
bool former_community(std::string_view r) { return equal(r, "plugins/locales/ar.json") || equal(r, "plugins/locales/ko-KR.json") || equal(r, "plugins/locales/vi.json") || equal(r, "plugins/locales/zh-CN.json"); }

std::string plain_version(const std::string& v) { return v.size() > 16 || v.find_first_not_of("0123456789.") != v.npos ? std::string() : v; }

bool is_vises(const std::wstring& proxy, const ViseRecord& had) // or someone else's file of the same name?
{
    const std::string sha = disk::checksum(proxy);
    const std::string* listed = had.sha(kProxy);
    return !sha.empty() && ((listed && *listed == sha) || is_vise_xinput(disk::read(proxy)));
}

// A plugin or script the player switched off stays off; a switched off VISE too.
std::string where_now(const std::wstring& folder, const std::string& rel, const ViseRecord& had)
{
    if (disk::is_file(folder / wide(rel)))
        return rel;
    if (equal(rel, kProxy) && is_vises(folder / wide(kProxyOff), had))
        return kProxyOff;
    for (const char* f : {"plugins/", "scripts/"})
        if (direct_child(lower(rel), f))
            if (const std::string off = std::string(f) + ".disabled/" + leaf(rel); disk::is_file(folder / wide(off)))
                return off;
    return rel;
}

struct Copy { std::wstring path; int number; std::string sha; };
std::vector<Copy> copies_of(const std::wstring& file) // <name>.pre-vise.bak, .bak-2, ... the newest last
{
    std::vector<Copy> out;
    const std::wstring base = leaf_of(file) + L".pre-vise.bak";
    for (const disk::Entry& e : disk::list(parent_of(file))) {
        if (e.folder || e.link || e.name.size() < base.size() || !same(e.name.substr(0, base.size()), base))
            continue;
        const std::wstring tail = e.name.substr(base.size());
        int n = 1;
        if (!tail.empty()) {
            if (tail[0] != L'-' || tail.size() < 2 || tail.size() > 6 || tail.find_first_not_of(L"0123456789", 1) != tail.npos)
                continue;
            n = std::stoi(tail.substr(1));
        }
        out.push_back({parent_of(file) / e.name, n, disk::checksum(parent_of(file) / e.name)});
    }
    std::ranges::sort(out, {}, &Copy::number);
    return out;
}

void keep_copy(Job& job, const std::wstring& file) // like VISE: never over a different copy
{
    const std::string sha = disk::checksum(file);
    const std::vector<Copy> had = copies_of(file);
    if (std::ranges::any_of(had, [&](const Copy& c) { return c.sha == sha; }))
        return;
    std::wstring to = file + L".pre-vise.bak";
    for (int n = 2; disk::exists(to) || job.find(to); ++n)
        to = file + L".pre-vise.bak-" + std::to_wstring(n);
    job.write(to, std::make_shared<const Bytes>(disk::read(file)), "VISE");
}

void read_list(const std::wstring& folder, ViseRecord& r)
{
    const std::wstring main = folder / kList, tool = folder / kToolList;
    std::string orig = disk::checksum(folder / L"xinput1_4_orig.dll");
    const auto take_orig = [&](const Json& j) {
        const Json& o = j["preserved_xinput_orig"];
        if (const std::string s = lower(o["sha256"].str()); o["path"].str() == "xinput1_4_orig.dll" && is_sha256(s) && s == orig) {
            r.orig_sha = s;
            r.orig_action = o["action"].str() == "replaced_vise_orig" ? "replaced_vise_orig" : "preserved";
        }
    };
    if (disk::is_file(main)) {
        r.lists.push_back(main);
        Json j;
        bool ok = false;
        try {
            ok = !disk::is_link(main) && Json::parse(disk::read_text(main), j) && j["file_hashes"].is(Json::object);
        } catch (const Fail&) {
        }
        if (ok) {
            for (const Json::Member& m : j["file_hashes"].members())
                if (const std::string s = lower(m.second.str()), p = slashes(m.first); is_sha256(s) && managed(p))
                    r.files[p] = s;
            r.xinput_was_there = j["backed_up_existing_xinput"].yes();
            for (const char* m : {"kerosene", "kerosene-only", "none"})
                if (j["trainer_menu"].str() == m)
                    r.menu = m;
            constexpr std::string_view before = "VISE-Runner-Bundle-", after = "-windows-x64";
            if (const std::string& n = j["bundle_name"].str(); n.size() > before.size() + after.size() && n.starts_with(before) && n.ends_with(after))
                r.version = plain_version(n.substr(before.size(), n.size() - before.size() - after.size()));
            take_orig(j);
            r.found = true;
        } else
            r.broken = true;
    }
    if (disk::is_file(tool)) { // written by VISE's own command line tool; the newer of the two counts
        r.lists.push_back(tool);
        Json j;
        try {
            if (!disk::is_link(tool) && Json::parse(disk::read_text(tool), j) && j["schema"].str() == "vise.manage-manifest.v1" && j["platform"].str() == "windows") {
                WIN32_FILE_ATTRIBUTE_DATA a{}, b{};
                GetFileAttributesExW(main.c_str(), GetFileExInfoStandard, &a);
                GetFileAttributesExW(tool.c_str(), GetFileExInfoStandard, &b);
                const bool newer = !r.found || CompareFileTime(&b.ftLastWriteTime, &a.ftLastWriteTime) >= 0;
                for (const Json& f : j["files"].items())
                    if (const std::string s = lower(f["sha256"].str()), p = slashes(f["path"].str()); is_sha256(s) && managed(p) && (newer || !r.sha(p)))
                        r.files[p] = s;
                if (newer)
                    r.version.clear(); // this list does not say which version it put in
                if (newer || r.orig_sha.empty())
                    take_orig(j);
                r.found = true;
            }
        } catch (const Fail&) {
        }
    }
    if (r.found)
        r.broken = false;
}

// [vise] enable_overlay and [luau] max_scripts: VISE's installer sets them in a new vise.ini.
std::string first_settings(const std::string& text)
{
    std::vector<std::string> in = split_lines(text), out;
    while (!in.empty() && in.back().empty())
        in.pop_back();
    bool vise = false, luau = false;
    for (const std::string& l : in) {
        const std::string t = lower(trim(l)), key = trim(t.substr(0, t.find('=')));
        if (t.find('=') != t.npos && (key == "enable_overlay" || key == "max_scripts"))
            continue;
        out.push_back(l);
        const std::string head = trim(t.substr(0, t.find_first_of("#;")));
        if (head == "[vise]" && !vise) {
            out.push_back("enable_overlay = true");
            vise = true;
        } else if (head == "[luau]" && !luau) {
            out.push_back("max_scripts = 64");
            luau = true;
        }
    }
    if (!vise)
        out.insert(out.end(), {"", "[vise]", "enable_overlay = true"});
    if (!luau)
        out.insert(out.end(), {"", "[luau]", "max_scripts = 64"});
    std::string s;
    for (const std::string& l : out)
        s += l + "\n";
    return s;
}

// ViceHook reloads with Insert, which is also the key of VISE's menu. Returns "" when nothing has to change.
std::string hook_settings(const std::string& text)
{
    std::vector<std::string> l = split_lines(text);
    if (!l.empty() && l.back().empty())
        l.pop_back();
    bool in_keys = false;
    std::size_t head = l.size();
    for (std::size_t i = 0; i < l.size(); ++i) {
        const std::string t = lower(trim(l[i].substr(0, l[i].find_first_of("#;"))));
        if (t.starts_with('[') && t.ends_with(']')) {
            in_keys = trim(t.substr(1, t.size() - 2)) == "keys";
            if (in_keys && head == l.size())
                head = i;
        } else if (in_keys && t.starts_with("reload_key") && trim(t.substr(10)).starts_with('='))
            return {};
    }
    if (head < l.size())
        l.insert(l.begin() + static_cast<std::ptrdiff_t>(head) + 1, "reload_key=145");
    else {
        if (!l.empty() && !trim(l.back()).empty())
            l.emplace_back();
        l.insert(l.end(), {"[keys]", "reload_key=145"});
    }
    std::string s;
    for (const std::string& x : l)
        s += x + "\r\n";
    return s;
}

constexpr const char* kModsGuide =
    "Drop loose override files into subfolders matching RAGE mounts:\r\n  mods/common/data/handling.meta  ->  common:/data/handling.meta\r\n  mods/platform/data/...          ->  platform:/data/...\r\n"
    "  mods/g/common.rpf               ->  g:/common.rpf\r\n";
constexpr const char* kStreamGuide = "Drop single streaming files into this folder or a subfolder. VISE loads them without copying .rpf archives.\r\n";
}

const std::vector<ViseVersion>& vise_versions()
{
    static const std::vector<ViseVersion> all = {
        {"1.0.0", 18391995, "8ecb9fb0d1c8b4c14c22a194897b9aa0f7ee1eac204dc28f52e2dd4026109421", false},
        {"1.0.1", 18629430, "a9ae6ee1613e7694533bcde234d1968ea126f23f9d5bcb9406055f05698d5cff", false},
        {"1.1.0", 19094736, "332fa77015bf4265c0bed805743c5cc403760ab1f9b37d01b5d8a366fb8755df", true},
        {"1.2.0", 19201880, "52838d2a19b1d103f64c2664189b682c08ffa82b38c23d4b4d8aa0f9e6d97ee6", false},
        {"1.2.1", 19389362, "b874dc72a866b4664751e998f58dc87a9cf3fdd95afe233f6984e1f7f20348aa", false},
        {"1.2.2", 19569618, "06f92c6684e45f3eb51930889db33a2e8033fbecb0dd18bd5c2ab4086c249cdd", false},
    };
    return all;
}

std::string vise_address(const ViseVersion& v)
{
    return std::string("https://github.com/letilav0/VISE/releases/download/v") + v.version + "/VISE-Runner-Bundle-" + v.version + "-windows-x64.zip";
}

const std::string* ViseRecord::sha(std::string_view rel) const
{
    for (const auto& [p, s] : files)
        if (equal(p, rel))
            return &s;
    return nullptr;
}

bool is_vise_xinput(const Bytes& file)
{
    std::string s(file.begin(), file.end());
    const auto has = [](const std::string& in, std::string_view word) {
        std::string w16;
        for (const char c : word)
            (w16 += c) += '\0';
        return in.find(word) != in.npos || in.find(w16) != in.npos;
    };
    if (has(s, "VISE_XINPUT"))
        return true;
    s = lower(s);
    return has(s, "vise_xinput_") || has(s, "vise_core.dll");
}

ViseState look_at_vise(const Port& port, const AceBuild& build, const std::wstring& plugins)
{
    ViseState s;
    const std::wstring& f = port.folder;
    read_list(f, s.record);
    const bool core = disk::is_file(f / L"vise_core.dll");
    if (!core && !s.record.found && !s.record.broken)
        return s;
    Json j;
    try {
        if (disk::is_file(f / L"vise-bundle.json"))
            Json::parse(disk::read_text(f / L"vise-bundle.json"), j);
    } catch (const Fail&) {
    }
    s.version = plain_version(j["version"].str());
    if (s.version.empty())
        s.version = s.record.version;

    if (!core || !disk::is_file(f / L"ViceHook.dll")) {
        s.what = ViseState::damaged;
        s.notes.push_back("Parts of VISE are missing.");
    } else if (is_vises(f / wide(kProxy), s.record))
        s.what = ViseState::on;
    else if (where_now(f, kProxy, s.record) == kProxyOff) {
        s.what = ViseState::off;
        s.notes.push_back("VISE is switched off. To switch it on, press Open folder and rename the file xinput1_4.dll.off to xinput1_4.dll. Until then Ace does not start.");
    } else {
        s.what = ViseState::damaged;
        s.notes.push_back(disk::is_file(f / L"xinput1_4.dll") ? "Something else replaced VISE's xinput1_4.dll, so VISE does not start." : "VISE's xinput1_4.dll is missing, so VISE does not start.");
    }
    if (!s.version.empty() && compare_versions(s.version, "1.0.0") < 0 && s.what != ViseState::damaged) {
        s.what = ViseState::too_old;
        s.notes.push_back("This VISE is too old for Ace.");
    }

    // Other things that stop without VISE.
    for (const disk::Entry& e : disk::list(plugins)) {
        if (e.folder || !like(e.name, L"*.asi"))
            continue;
        const std::string rel = "plugins/" + narrow(e.name);
        const std::string sha = disk::checksum(plugins / e.name);
        if (const std::string* listed = s.record.sha(rel); listed && *listed == sha)
            continue;
        if (build.file(e.name) || like(e.name, L"vise-*"))
            continue;
        s.mods.push_back(narrow(e.name));
    }
    for (const disk::Entry& e : disk::list(f / L"scripts"))
        if (!e.folder && like(e.name, L"*.luau") && !s.record.sha("scripts/" + narrow(e.name)))
            s.mods.push_back("scripts\\" + narrow(e.name));
    for (const disk::Entry& e : disk::list(f / L"packages"))
        if (e.folder)
            s.mods.push_back("packages\\" + narrow(e.name));
    const auto loose = std::ranges::count_if(disk::list(f / L"mods\\stream"), [](const disk::Entry& e) { return e.folder || !like(e.name, L"readme.txt"); });
    if (loose)
        s.mods.push_back("what lies in mods\\stream");
    return s;
}

ViseBundle read_vise(const Bytes& zip, std::string version)
{
    const char* const strange = "This ZIP does not look like VISE.";
    const char* const next = "Take the file VISE-Runner-Bundle from VISE's official page.";
    std::vector<ZipFile> all = unzip(zip);
    ViseBundle b;
    b.version = std::move(version);
    std::string top;
    bool found = false;
    for (const ZipFile& f : all)
        if (equal(leaf(f.name), kProxy) && std::ranges::count(f.name, '/') <= 1) {
            top = f.name.substr(0, f.name.size() - std::strlen(kProxy));
            found = true;
            break;
        }
    if (!found)
        throw Fail(strange, next);
    b.name = top.empty() ? "VISE-Runner-Bundle-" + b.version + "-windows-x64" : top.substr(0, top.size() - 1);
    std::map<std::string, std::string> sums;
    for (const ZipFile& f : all)
        if (f.name == top + "SHA256SUMS.txt")
            for (const std::string& l : split_lines(std::string_view(reinterpret_cast<const char*>(f.data->data()), f.data->size()))) {
                if (trim(l).empty())
                    continue;
                if (l.size() < 67 || !is_sha256(lower(l.substr(0, 64))) || l[64] != ' ')
                    throw Fail(strange, next);
                sums[lower(slashes(l.substr(66)))] = lower(l.substr(0, 64));
            }
    if (sums.empty())
        throw Fail(strange, next);
    std::size_t listed = 0;
    for (const ZipFile& f : all) {
        if (!f.name.starts_with(top))
            continue;
        const std::string rel = f.name.substr(top.size());
        const auto s = sums.find(lower(rel));
        if (s == sums.end())
            continue; // not in VISE's own list: left out
        if (sha256(*f.data) != s->second)
            throw Fail("A file in this ZIP is damaged: " + rel, next);
        ++listed;
        b.files[rel] = f.data;
        const std::string low = lower(rel);
        if (low.starts_with("licen") || low.find("/licen") != low.npos || low.ends_with("notices.md"))
            b.licence += "--- " + rel + " ---\n\n" + std::string(f.data->begin(), f.data->end()) + "\n\n";
    }
    if (listed != sums.size())
        throw Fail("Files are missing in this ZIP.", next);
    for (const char* need : {"xinput1_4.dll", "vise_core.dll", "ViceHook.dll", "vise-bundle.json"})
        if (!b.files.contains(need))
            throw Fail(strange, next);
    return b;
}

namespace {
void fits(const ViseBundle& b)
{
    const Data& d = b.files.at("vise-bundle.json");
    Json j;
    const char* const next = "Take the version before it.";
    if (!Json::parse(std::string_view(reinterpret_cast<const char*>(d->data()), d->size()), j) || j["version"].str() != b.version)
        throw Fail("The file does not say that it is VISE " + b.version + ".", next);
    if (j["target_build"].str() != "1.0.2.1")
        throw Fail("VISE " + b.version + " is made for another version of the game.", next);
    if (const Json& abi = j["abi"]; !abi.is(Json::null) && abi.str() != "1" && !abi.str().starts_with("1."))
        throw Fail("VISE " + b.version + " loads plugins in a new way that Ace does not know.", next);
}
}

ViseBundle open_vise(const Bytes& zip, const std::vector<ViseVersion>& known)
{
    const std::string sha = sha256(zip);
    for (const ViseVersion& v : known)
        if (sha == v.sha) {
            ViseBundle b = read_vise(zip, v.version);
            if (v.online)
                fits(b);
            return b;
        }
    std::string newest;
    for (const ViseVersion& v : known)
        if (compare_versions(v.version, newest) > 0)
            newest = v.version;
    throw Fail("This is not one of the official VISE files I know. Nothing was changed.", "Take VISE-Runner-Bundle-" + newest + "-windows-x64.zip from VISE's official page. The file must be complete and not unpacked.");
}

void plan_vise_in(Job& job, const Port& port, const ViseBundle& bundle, const ViseState& state, std::vector<std::string>& says, bool back)
{
    const std::wstring& f = port.folder;
    const ViseRecord& had = state.record;
    if (!back && !state.version.empty() && compare_versions(state.version, bundle.version) > 0)
        throw Fail("VISE " + state.version + " is already here. It is newer than " + bundle.version + ", so it stays.");
    std::map<std::string, std::string> list;
    const auto data = [&](std::string_view rel) { return bundle.files.at(std::string(rel)); };
    const auto text = [](const Data& d) { return std::string(d->begin(), d->end()); };
    const auto at = [&](const std::string& rel) { return f / wide(rel); };

    // A mod loader that was there before VISE is kept twice: VISE loads it behind itself, and removing VISE brings it back.
    const std::wstring proxy = f / wide(kProxy), orig = f / L"xinput1_4_orig.dll";
    std::string orig_sha = had.orig_sha, orig_action = had.orig_action;
    const std::string new_proxy = sha256(*data(kProxy)), now_proxy = disk::checksum(proxy);
    const std::string* listed_proxy = had.sha(kProxy);
    if (!now_proxy.empty() && now_proxy != new_proxy && !(listed_proxy && *listed_proxy == now_proxy)) {
        const Bytes old = disk::read(proxy);
        if (!is_vise_xinput(old)) {
            const bool there = disk::is_file(orig), vises = there && is_vise_xinput(disk::read(orig));
            if (!there || vises) {
                job.write(orig, std::make_shared<const Bytes>(old), "VISE");
                orig_sha = now_proxy;
                orig_action = vises ? "replaced_vise_orig" : "preserved";
            }
            says.push_back("There was another xinput1_4.dll. A copy stays beside it, and it comes back when you remove VISE.");
        }
        keep_copy(job, proxy);
    }
    const bool switched_off = where_now(f, kProxy, had) == kProxyOff;
    if (const std::string s = switched_off ? disk::checksum(at(kProxyOff)) : std::string(); switched_off && s != new_proxy && !(listed_proxy && *listed_proxy == s))
        keep_copy(job, at(kProxyOff));
    const std::wstring stray = f / L"plugins\\ViceHook.dll";
    if (const std::string s = disk::checksum(stray); !s.empty() && s != sha256(*data("ViceHook.dll"))) {
        keep_copy(job, stray);
        job.remove(stray, "VISE");
    }
    for (const char* dll : {"vise_core.dll", "ViceHook.dll"}) {
        const std::string now = disk::checksum(at(dll));
        const std::string* listed = had.sha(dll);
        if (!now.empty() && now != sha256(*data(dll)) && !(listed && *listed == now))
            keep_copy(job, at(dll));
    }
    for (const char* dll : {kProxy, "vise_core.dll", "ViceHook.dll", "vise-bundle.json"}) {
        job.write(at(where_now(f, dll, had)), data(dll), "VISE");
        list[dll] = sha256(*data(dll));
    }

    const std::wstring hook = f / L"ViceHook.ini";
    if (!disk::is_file(hook)) {
        const std::string t = "[keys]\r\nreload_key=145\r\n";
        job.write(hook, t, "VISE");
        list["ViceHook.ini"] = sha256(t.data(), t.size());
    } else {
        if (const std::string t = hook_settings(disk::read_text(hook)); !t.empty())
            job.write(hook, t, "VISE");
        if (const std::string* s = had.sha("ViceHook.ini"))
            list["ViceHook.ini"] = *s;
    }
    const std::wstring ini = f / L"vise.ini";
    if (!disk::is_file(ini)) {
        const std::string t = first_settings(bundle.files.contains("vise.ini") ? text(data("vise.ini")) : "[vise]\ntick_hz = 60\ngame_tick = frame\nlog_level = info\nenable_luau_watch = true\n");
        job.write(ini, t, "VISE");
        list["vise.ini"] = sha256(t.data(), t.size());
    } else {
        says.push_back("Your vise.ini stays as it is.");
        if (const std::string* s = had.sha("vise.ini"))
            list["vise.ini"] = *s;
    }

    const bool had_menu = disk::is_file(f / L"plugins\\vise-menu.asi");
    const bool no_menu = (had.menu == "none" || had.menu == "kerosene-only") && !disk::is_file(at(where_now(f, "plugins/vise-menu.asi", had)));
    for (const auto& [rel, d] : bundle.files) {
        const std::string low = lower(rel);
        if (!managed(rel) || !(low.starts_with("profiles/") || low.starts_with("plugins/") || low.starts_with("scripts/") || low.starts_with("tools/")))
            continue;
        if (no_menu && equal(rel, "plugins/vise-menu.asi"))
            continue; // the player chose to have VISE without it
        const std::string live = where_now(f, rel, had), now = disk::checksum(at(live)), fresh = sha256(*d);
        const std::string* listed = had.sha(rel);
        if (players_own(rel) && !now.empty())
            continue;
        if (former_community(rel) && !now.empty() && now != fresh && !(listed && *listed == now))
            continue; // the player's own translation
        const bool plugin = low.starts_with("plugins/") && low.ends_with(".asi");
        if ((plugin || low.starts_with("scripts/")) && !now.empty() && now != fresh) {
            if (!listed || (plugin && now != *listed))
                keep_copy(job, at(live));
            else if (now != *listed) {
                says.push_back("Your changed " + live + " stays.");
                list[rel] = *listed;
                continue;
            }
        }
        job.write(at(live), d, "VISE");
        list[rel] = fresh;
    }
    if (had_menu && !state.usable() && !disk::is_file(f / L"plugins\\vise-menu-settings.json")) // someone who used the menu of an old VISE keeps the key F4. Since 1.0 it is Insert anyway
        job.write(f / L"plugins\\vise-menu-settings.json", "{\n  \"version\": 1,\n  \"ui\": {\n    \"toggle_vk\": 115\n  }\n}\n", "VISE");
    for (const auto& [old, moved] : {std::pair{"plugins/hello.asi", "plugins/.disabled/hello.asi"}, std::pair{"scripts/vise_trainer.luau", "scripts/examples/vise_trainer.luau"}, std::pair{"scripts/reminder.luau", "scripts/examples/reminder.luau"}})
        if (const std::string* s = had.sha(old); s && list.contains(moved) && disk::checksum(at(old)) == *s)
            job.remove(at(old), "VISE"); // starters of very old versions that moved

    job.want_folders.push_back(f / L"mods\\stream");
    for (const auto& [rel, guide] : {std::pair{"mods/README.txt", kModsGuide}, std::pair{"mods/stream/README.txt", kStreamGuide}}) {
        const std::string now = disk::checksum(at(rel));
        const std::string* listed = had.sha(rel);
        if (!now.empty() && !(back && listed && *listed == now)) {
            if (listed)
                list[rel] = *listed;
            continue;
        }
        const std::string t = bundle.files.contains(rel) ? text(data(rel)) : std::string(guide);
        job.write(at(rel), t, "VISE");
        list[rel] = sha256(t.data(), t.size());
    }
    for (const auto& [rel, sha] : had.files) { // still there from before, and not in this version
        const std::string live = where_now(f, rel, had), now = disk::checksum(at(live));
        if (now.empty() || job.find(at(rel)) || std::ranges::any_of(list, [&](const auto& l) { return equal(l.first, rel); }) || (former_community(rel) && now != sha))
            continue;
        if (back && now == sha && !lower(rel).starts_with("plugins/kerosene")) {
            job.remove(at(live), "VISE");
            for (std::wstring d = parent_of(at(live)); d.size() > f.size(); d = parent_of(d))
                job.prune.push_back(d);
            continue;
        }
        if (back && now != sha)
            says.push_back("Your changed " + live + " stays.");
        list[rel] = sha; // stays on the list, so that removing VISE finds it
    }

    // The same record VISE's own installer writes, so that VISE's tools go on working here.
    Json files = Json::list(), sums = Json::make();
    for (const auto& [rel, sha] : list) {
        files.add(rel);
        sums.set(rel, sha);
    }
    const bool copy = !copies_of(proxy).empty() || job.find(proxy + L".pre-vise.bak"), hook_copy = !copies_of(at("ViceHook.dll")).empty() || job.find(at("ViceHook.dll") + L".pre-vise.bak");
    Json j = Json::make();
    j.set("schema", "vise.installer_manifest.v1").set("installed_at_utc", now_utc()).set("bundle_name", bundle.name).set("trainer_menu", had.menu.empty() ? "vise" : had.menu).set("runner_exes", Json::list().add(narrow(port.exe)));
    j.set("backed_up_existing_xinput", copy).set("backed_up_existing_vicehook", hook_copy).set("installed_files", files).set("file_hashes", sums);
    if (!orig_sha.empty())
        j.set("preserved_xinput_orig", Json::make().set("path", "xinput1_4_orig.dll").set("sha256", orig_sha).set("action", orig_action));
    job.write(f / kList, j.dump(2) + "\n", "VISE");
    if (switched_off)
        says.push_back("VISE was switched off and stays off. To switch it on, rename xinput1_4.dll.off to xinput1_4.dll in the port's folder.");
    if (disk::is_file(f / L"mods\\ViceHook.dll"))
        says.push_back("There is a mods\\ViceHook.dll. It can get in the way of VISE. If VISE does not start, move it out of mods.");
}

void plan_vise_out(Job& job, const Port& port, const ViseState& state, const Receipt& receipt, std::vector<std::string>& says)
{
    const std::wstring& f = port.folder;
    const ViseRecord& had = state.record;
    if (state.what == ViseState::none)
        throw Fail("There is no VISE here.");
    if (!had.found)
        throw Fail(had.broken ? "VISE's list of its files is damaged, so I can't tell which files are VISE's." : "VISE has no list of its files here, so I can't tell which files are VISE's.",
            "Remove VISE with its own installer (Install-VISE.cmd). Ace alone can be removed here.");
    const auto at = [&](const std::string& rel) { return f / wide(rel); };
    std::vector<std::string> kept;
    std::vector<std::wstring> folders;
    bool proxy_stays = false, hook_stays = false;
    for (const auto& [rel, sha] : had.files) {
        if (!managed(rel) || players_own(rel))
            continue;
        const std::string live = where_now(f, rel, had), now = disk::checksum(at(live));
        if (now.empty())
            continue;
        if (now != sha) {
            if (equal(rel, kProxy))
                proxy_stays = true;
            else if (equal(rel, "ViceHook.dll"))
                hook_stays = true;
            kept.push_back(live);
            continue;
        }
        job.remove(at(live), "VISE");
        for (std::wstring d = parent_of(at(live)); d.size() > f.size(); d = parent_of(d))
            if (std::ranges::none_of(folders, [&](const std::wstring& o) { return same(o, d); }))
                folders.push_back(d);
    }
    if (disk::is_file(f / L"vise.log"))
        job.remove(f / L"vise.log", "VISE");
    for (const std::wstring& l : had.lists)
        job.remove(l, "VISE");

    // Whatever was there before VISE comes back.
    const auto bring_back = [&](const std::wstring& to, const Copy& from) {
        job.write(to, std::make_shared<const Bytes>(disk::read(from.path)), "back");
        job.remove(from.path, "back");
        says.push_back("The " + leaf(slashes(to.substr(f.size() + 1))) + " from before VISE is back.");
    };
    const auto theirs = [&](const std::wstring& file) { // a copy of an older VISE is of no use without VISE
        std::vector<Copy> c = copies_of(file);
        std::erase_if(c, [&](const Copy& x) {
            const bool vises = is_vise_xinput(disk::read(x.path));
            if (vises)
                job.remove(x.path, "VISE");
            return vises;
        });
        return c;
    };
    const std::wstring proxy = f / wide(kProxy), orig = f / L"xinput1_4_orig.dll";
    if (proxy_stays)
        says.push_back("xinput1_4.dll is not VISE's any more, so it stays. Its older copies stay too.");
    else {
        const std::vector<Copy> copies = theirs(proxy);
        std::string back;
        if (!copies.empty()) {
            // the one VISE loaded behind itself, else the newest
            const auto c = std::ranges::find_if(copies, [&](const Copy& x) { return !had.orig_sha.empty() && x.sha == had.orig_sha; });
            const Copy& pick = c != copies.end() ? *c : copies.back();
            bring_back(proxy, pick);
            back = pick.sha;
        } else if (!had.orig_sha.empty()) {
            bring_back(proxy, {orig, 0, had.orig_sha});
            back = had.orig_sha;
        }
        if (!copies.empty() && !had.orig_sha.empty() && had.orig_sha == back)
            job.remove(orig, "back"); // the same file once more
    }
    // a switched off loader of someone else that VISE's own installer replaced
    if (const std::vector<Copy> c = theirs(at(kProxyOff)); !c.empty() && !proxy_stays && (!disk::is_file(at(kProxyOff)) || where_now(f, kProxy, had) == kProxyOff))
        bring_back(at(kProxyOff), c.back());
    if (!hook_stays)
        if (const std::vector<Copy> c = theirs(at("ViceHook.dll")); !c.empty())
            bring_back(at("ViceHook.dll"), c.back());
    if (const std::wstring stray = f / L"plugins\\ViceHook.dll"; !disk::exists(stray))
        if (const std::vector<Copy> c = theirs(stray); !c.empty())
            bring_back(stray, c.back());

    if (!kept.empty()) {
        std::string l;
        for (std::size_t i = 0; i < kept.size() && i < 5; ++i)
            l += (i ? ", " : "") + kept[i];
        if (kept.size() > 5)
            l += " and " + std::to_string(kept.size() - 5) + " more";
        says.push_back("Changed since VISE was put in, so they stay: " + l + ".");
    }
    // Empty folders go. If this installer put VISE in, it knows which ones were there before.
    std::ranges::sort(folders, [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
    for (const std::wstring& d : folders)
        if (!receipt.vise_by_us || std::ranges::any_of(receipt.made, [&](const std::wstring& m) { return same(m, d); }))
            job.prune.push_back(d);
}
