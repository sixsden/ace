#include "ace.hpp"

#include <algorithm>

namespace {
constexpr std::wstring_view kSettings = L"ace.ini", kProgram = L"ace.asi";

// Everything Ace itself is made of, in this build or in the one the receipt speaks of.
std::vector<std::wstring> ace_names(const AceBuild& build, const Receipt& receipt)
{
    std::vector<std::wstring> out;
    for (const AceFile& f : build.files)
        out.push_back(f.name);
    for (const auto& [name, sha] : receipt.ace)
        if (std::ranges::none_of(out, [&](const std::wstring& n) { return same(n, wide(name)); }))
            out.push_back(wide(name));
    return out;
}

bool ours(const AceBuild& build, const Receipt& receipt, const std::wstring& name, const std::string& sha)
{
    if (const AceFile* f = build.file(name); f && f->sha == sha)
        return true;
    if (const auto k = build.known.find(sha); k != build.known.end() && same(wide(k->second), name))
        return true;
    const auto r = receipt.ace.find(narrow(name));
    return r != receipt.ace.end() && r->second == sha;
}

void files_below(const std::wstring& folder, std::vector<std::wstring>& files, std::vector<std::wstring>& folders)
{
    for (const disk::Entry& e : disk::list(folder)) {
        if (e.link)
            throw Fail("There is a link in Ace's memory: " + narrow(folder / e.name), "Remove the link by hand, or keep Ace's memory.");
        if (e.folder)
            files_below(folder / e.name, files, folders);
        else
            files.push_back(folder / e.name);
    }
    folders.push_back(folder);
}
}

const AceFile* AceBuild::file(std::wstring_view name) const
{
    for (const AceFile& f : files)
        if (same(f.name, name))
            return &f;
    return nullptr;
}

std::wstring receipt_file(const std::wstring& data, const Port& port)
{
    const std::string key = narrow(lower(port.folder));
    return data / L"receipts" / (wide(sha256(key.data(), key.size()).substr(0, 16)) + L".json");
}

Receipt read_receipt(const std::wstring& data, const Port& port)
{
    Receipt r;
    const std::wstring file = receipt_file(data, port);
    if (!disk::is_file(file))
        return r;
    Json j;
    try {
        if (!Json::parse(disk::read_text(file), j))
            j = Json();
    } catch (const Fail&) {
    }
    r.broken = true;
    if (j["schema"].str() != "ace.installer.receipt.v1" || !same(wide(j["folder"].str()), port.folder))
        return r;
    for (const Json::Member& m : j["ace"].members()) {
        const std::string& n = m.first;
        if (!is_sha256(m.second.str()) || !lower(n).starts_with("ace") || n.find_first_of("\\/:*?\"<>|") != n.npos)
            return r; // someone changed it: don't believe any of it
        r.ace[n] = m.second.str();
    }
    for (const Json& f : j["made"].items())
        if (const std::wstring p = clean_path(wide(f.str())); p.size() > port.folder.size() && inside(p, port.folder))
            r.made.push_back(p);
    r.when = j["when"].str();
    r.label = j["label"].str();
    const auto version = [&](const char* key) { const std::string& v = j[key].str(); return v.size() < 24 && v.find_first_not_of("0123456789.") == v.npos ? v : std::string(); };
    r.version = version("version");
    r.left = version("left");
    r.vise_by_us = j["vise"].yes();
    r.vise_list = j["viseList"].str();
    r.found = true;
    r.broken = false;
    return r;
}

std::wstring plugin_folder(const Port& port)
{
    std::wstring sub = L"plugins";
    try {
        if (const std::wstring ini = port.folder / L"vise.ini"; disk::is_file(ini)) {
            std::string section = "vise";
            for (const std::string& raw : split_lines(disk::read_text(ini, 1u << 20))) {
                const std::string line = trim(raw.substr(0, raw.find_first_of("#;")));
                if (line.starts_with('[') && line.ends_with(']'))
                    section = lower(trim(line.substr(1, line.size() - 2)));
                const std::size_t eq = line.find('=');
                if (section != "vise" || eq == line.npos || lower(trim(line.substr(0, eq))) != "plugins_dir")
                    continue;
                std::string v = trim(line.substr(eq + 1));
                std::ranges::replace(v, '/', '\\');
                while (!v.empty() && v.back() == '\\')
                    v.pop_back();
                const bool bad = v.empty() || v.front() == '\\' || v.find_first_of(":*?\"<>|") != v.npos || ("\\" + v + "\\").find("\\..\\") != std::string::npos || ("\\" + v + "\\").find("\\.\\") != std::string::npos;
                if (bad)
                    throw Fail("vise.ini names a plugin folder that I don't trust: " + v, "Open vise.ini in the port's folder and set plugins_dir = plugins.");
                sub = wide(v);
            }
        }
    } catch (const Fail& e) {
        if (!e.next.empty() && std::string_view(e.what()).starts_with("vise.ini"))
            throw;
    }
    return port.folder / sub;
}

AceState look_at_ace(const Port& port, const AceBuild& build, const Receipt& receipt)
{
    AceState s;
    s.plugins = plugin_folder(port);
    std::size_t here = 0, now = 0;
    std::size_t present = 0;
    std::size_t noted = 0; // files that are still what the receipt says
    enum { gone, new_one, old_one, strange } program = gone;
    bool by_receipt = true;
    const std::vector<std::wstring> names = ace_names(build, receipt);
    for (const std::wstring& n : names) {
        std::wstring at = s.plugins / n;
        if (same(n, kProgram) && !disk::is_file(at) && disk::is_file(s.plugins / L".disabled" / n)) {
            at = s.plugins / L".disabled" / n;
            s.off = true;
        }
        const std::string sha = disk::checksum(at);
        if (sha.empty())
            continue;
        present += build.file(n) != nullptr;
        const AceFile* f = build.file(n);
        const auto note = receipt.ace.find(narrow(n));
        const bool as_noted = note != receipt.ace.end() && note->second == sha;
        noted += as_noted && !same(n, kSettings);
        const bool is_new = f && f->sha == sha, is_ours = ours(build, receipt, n, sha);
        if (same(n, kSettings)) { // never decides the version
            s.settings_changed = !is_ours;
            if (is_ours)
                ++here;
            ++now;
            continue;
        }
        ++here;
        now += is_new;
        if (!is_ours)
            s.unknown.push_back(narrow(n));
        if (same(n, kProgram))
            program = is_new ? new_one : is_ours ? old_one : strange;
        if (same(n, kProgram) && !is_new && !as_noted)
            noted = 0, by_receipt = false;
    }
    s.what = program == strange ? AceState::other
        : program == old_one    ? AceState::older
        : program == new_one    ? (now == build.files.size() ? AceState::current : present == build.files.size() && s.unknown.empty() ? AceState::older : AceState::partly)
        : here                  ? AceState::partly
                                : AceState::none;
    if (program == new_one)
        s.version = build.version;
    else if (by_receipt && noted && program != strange)
        s.version = receipt.version;
    if (program != new_one && compare_versions(s.version, build.version) > 0) {
        const auto all = static_cast<std::size_t>(std::ranges::count_if(receipt.ace, [](const auto& f) { return f.first != "ace.ini"; }));
        s.what = program == old_one && noted == all ? AceState::newer : AceState::partly;
    }
    s.by_hand = s.what != AceState::none && receipt.ace.empty();
    s.memory = disk::is_folder(s.plugins / L"ace-files") || disk::is_file(s.plugins / L"ace.log");
    for (const std::wstring& sub : {s.plugins, s.plugins / L".disabled"})
        for (const disk::Entry& e : disk::list(sub)) {
            const bool own = std::ranges::any_of(names, [&](const std::wstring& n) { return same(n, e.name); }) || same(e.name, L"ace-files") || same(e.name, L"ace.log");
            if (!own && like(e.name, L"ace-*"))
                s.others.push_back(narrow(e.name));
        }
    return s;
}

void plan_ace_in(Job& job, const Port&, const AceBuild& build, const AceState& state, const Receipt& receipt, std::vector<std::string>& says)
{
    for (const AceFile& f : build.files) {
        const std::wstring at = state.plugins / f.name;
        if (same(f.name, kSettings) && state.settings_changed) {
            says.push_back("Your settings in ace.ini stay as they are.");
            continue;
        }
        job.write(at, f.data, "Ace");
    }
    if (const std::wstring off = state.plugins / L".disabled" / kProgram; disk::is_file(off)) {
        if (ours(build, receipt, std::wstring(kProgram), disk::checksum(off)))
            job.remove(off, "Ace");
        if (state.off)
            says.push_back("Ace was switched off. Updating it switches it on again.");
    }
    for (const auto& [name, sha] : receipt.ace) // a file that the new build no longer has
        if (!build.file(wide(name)) && disk::checksum(state.plugins / wide(name)) == sha)
            job.remove(state.plugins / wide(name), "Ace");
}

void plan_ace_out(Job& job, const Port&, const AceBuild& build, const AceState& state, const Receipt& receipt, AceOut options, std::vector<std::string>& says)
{
    std::vector<std::string> kept;
    for (const std::wstring& n : ace_names(build, receipt))
        for (const std::wstring& at : {state.plugins / n, state.plugins / L".disabled" / n}) {
            if (same(parent_of(at), state.plugins / L".disabled") && !same(n, kProgram))
                continue;
            const std::string sha = disk::checksum(at);
            if (sha.empty())
                continue;
            if (ours(build, receipt, n, sha))
                job.remove(at, "Ace");
            else if (same(n, kSettings)) {
                if (options.memory)
                    job.remove(at, "memory");
                else
                    says.push_back("Your settings in ace.ini stay.");
            } else if (options.unknown)
                job.remove(at, "Ace");
            else
                kept.push_back(narrow(n));
        }
    if (!kept.empty()) {
        std::string l;
        for (const std::string& k : kept)
            l += (l.empty() ? "" : ", ") + k;
        says.push_back("Left alone, because I don't know this version: " + l + ".");
    }
    if (options.memory) {
        std::vector<std::wstring> files, folders;
        if (disk::is_folder(state.plugins / L"ace-files")) {
            if (disk::is_link(state.plugins / L"ace-files"))
                throw Fail("Ace's memory folder is a link: " + narrow(state.plugins / L"ace-files"), "Remove the link by hand, or keep Ace's memory.");
            files_below(state.plugins / L"ace-files", files, folders);
        }
        if (disk::is_file(state.plugins / L"ace.log"))
            files.push_back(state.plugins / L"ace.log");
        for (const std::wstring& f : files)
            job.remove(f, "memory");
        job.prune.insert(job.prune.end(), folders.begin(), folders.end());
    } else if (state.memory)
        says.push_back("What Ace remembered stays: the folder ace-files and ace.log.");
    if (!state.others.empty()) {
        std::string l;
        for (std::size_t i = 0; i < state.others.size() && i < 4; ++i)
            l += (i ? ", " : "") + state.others[i];
        if (state.others.size() > 4)
            l += " and " + std::to_string(state.others.size() - 4) + " more";
        says.push_back("Files of other tools stay: " + l + ".");
    }
    for (auto m = receipt.made.rbegin(); m != receipt.made.rend(); ++m)
        job.prune.push_back(*m);
}
