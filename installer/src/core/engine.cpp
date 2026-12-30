#include "engine.hpp"

#include <algorithm>
#include <set>

Op* Job::find(const std::wstring& path)
{
    for (Op& o : ops)
        if (same(o.path, path))
            return &o;
    return nullptr;
}

void Job::write(const std::wstring& path, Data data, std::string group)
{
    Op o;
    if (Op* old = find(path)) {
        o.before = old->before;
        ops.erase(ops.begin() + (old - ops.data()));
    } else
        o.before = disk::checksum(path);
    o.path = path;
    o.sha = sha256(*data);
    o.data = std::move(data);
    o.group = std::move(group);
    ops.push_back(std::move(o));
}

void Job::write(const std::wstring& path, std::string_view text, std::string group)
{
    write(path, std::make_shared<const Bytes>(text.begin(), text.end()), std::move(group));
}

void Job::remove(const std::wstring& path, std::string group)
{
    if (Op* old = find(path)) { // was going to be written: now it goes, or simply never comes
        if (old->before.empty()) {
            ops.erase(ops.begin() + (old - ops.data()));
            return;
        }
        old->kind = Op::remove;
        old->data.reset();
        old->sha.clear();
        old->group = std::move(group);
        return;
    }
    const std::string now = disk::checksum(path);
    if (now.empty())
        return;
    ops.push_back({Op::remove, path, nullptr, {}, now, std::move(group)});
}

bool Job::changes() const
{
    return std::ranges::any_of(ops, [](const Op& o) { return o.kind == Op::remove || o.sha != o.before; });
}

void no_links(const std::wstring& root, const std::wstring& path)
{
    if (!inside(path, root))
        throw Fail("This file is outside the port's folder: " + narrow(path));
    for (std::wstring at = path; at.size() > root.size(); at = parent_of(at))
        if (disk::is_link(at))
            throw Fail("There is a link in the port's folder: " + narrow(at), "The installer does not follow links. Replace it with a normal folder or file, then try again.");
}

namespace {

struct Line { // one op while it runs; also what pending.json holds
    bool write = false;
    std::wstring path, temp, old;
    std::string sha, before;
    DWORD attributes = INVALID_FILE_ATTRIBUTES;
};

// For tidying up: a virus scanner can hold a file for a moment, and if it never lets go, no harm is done.
template <class F> void patiently(F&& f)
{
    for (int n = 0; n < 5; ++n)
        try {
            f();
            return;
        } catch (const Fail&) {
            Sleep(60);
        }
}

std::wstring pending_file(const std::wstring& data) { return data / L"pending.json"; }

void save_pending(const std::wstring& data, const std::string& phase, const std::wstring& folder, const std::vector<Line>& lines, const std::vector<std::wstring>& made, const std::vector<std::wstring>& prune)
{
    Json j = Json::make(), files = Json::list(), folders = Json::list(), empty = Json::list();
    for (const Line& l : lines)
        files.add(Json::make().set("write", l.write).set("path", narrow(l.path)).set("temp", narrow(l.temp)).set("old", narrow(l.old)).set("sha256", l.sha).set("before", l.before));
    for (const std::wstring& m : made)
        folders.add(narrow(m));
    for (const std::wstring& p : prune)
        empty.add(narrow(p));
    j.set("schema", "ace.installer.pending.v1").set("phase", phase).set("folder", narrow(folder)).set("files", files).set("made", folders).set("prune", empty);
    disk::replace_text(pending_file(data), j.dump(1));
}

// Undoes the swap for one file. Safe to call for files that were never touched.
void put_back(const Line& l)
{
    const bool aside = !l.old.empty() && disk::exists(l.old);
    if (aside) {
        if (disk::exists(l.path)) {
            if (!l.write || disk::checksum(l.path) != l.sha)
                throw Fail("Something else wrote this file in the meantime: " + narrow(l.path), "The old one is beside it: " + narrow(leaf_of(l.old)));
            disk::remove(l.path);
        }
        disk::rename(l.old, l.path);
    } else if (l.write && l.before.empty() && disk::exists(l.path) && disk::checksum(l.path) == l.sha)
        disk::remove(l.path);
    if (!l.temp.empty())
        disk::remove(l.temp);
}

std::wstring random_tail()
{
    static LONG n = 0;
    wchar_t s[32];
    swprintf_s(s, L"%05x%03x", static_cast<unsigned>(GetTickCount64() ^ GetCurrentProcessId() * 7919u) & 0xFFFFF, static_cast<unsigned>(InterlockedIncrement(&n)) & 0xFFF);
    return s;
}

// Can the file be moved away and does nobody use it?
void test_free(const std::wstring& path)
{
    const HANDLE h = CreateFileW((L"\\\\?\\" + path).c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        disk::fail("Opening", path, GetLastError());
    CloseHandle(h);
}

std::string megabytes(std::uint64_t n) { return std::to_string((n + (1u << 20) - 1) >> 20) + " MB"; }

std::wstring file_name(const std::string& title)
{
    std::wstring out;
    for (const wchar_t c : wide(title))
        out += wcschr(L"<>:\"/\\|?*", c) || c < 32 ? L'-' : c;
    while (!out.empty() && (out.back() == L'.' || out.back() == L' '))
        out.pop_back();
    return out.substr(0, 60);
}

} // namespace

Outcome run(Job& job, const std::wstring& data, const std::function<void()>& still_closed, const Progress& progress, const std::function<void(Job&)>& add_receipt)
{
    Outcome out;
    std::vector<Line> lines;
    std::wstring backup;
    Json saved = Json::list();
    bool swapped = false;             // the swap has begun
    bool pending = false;

    const auto write_list = [&](const char* state) {
        Json j = Json::make();
        j.set("schema", "ace.installer.backup.v1").set("what", job.title).set("when", now_text()).set("state", state).set("folder", narrow(job.folder)).set("files", saved);
        disk::replace_text(backup / L"list.json", j.dump(1));
        std::string t = job.title + "\r\n" + now_text() + "\r\n" + state + "\r\n\r\nThese files were replaced or removed. The copies are in the folder \"files\".\r\n\r\n";
        for (const Json& f : saved.items())
            t += f["done"].str() + "  " + f["was"].str() + "\r\n         copy: files\\" + f["copy"].str() + "\r\n         SHA-256: " + f["sha256"].str() + "\r\n";
        disk::replace_text(backup / L"LIST.txt", t);
    };

    try {
        // 1. look
        progress("Looking at the folder", 0, 1);
        if (!disk::is_folder(job.folder))
            throw Fail("The port's folder is gone: " + narrow(job.folder), "Search again.");
        still_closed();
        std::vector<std::wstring> folders = job.want_folders;
        for (const Op& o : job.ops)
            if (o.kind == Op::write && inside(o.path, job.folder))
                folders.push_back(parent_of(o.path));
        for (const std::wstring& f : folders) {
            no_links(job.folder, f);
            std::vector<std::wstring> missing;
            for (std::wstring at = f; !disk::is_folder(at) && at.size() > job.folder.size(); at = parent_of(at))
                missing.push_back(at);
            for (auto m = missing.rbegin(); m != missing.rend(); ++m)
                if (std::ranges::none_of(job.made, [&](const std::wstring& had) { return same(had, *m); }))
                    job.made.push_back(*m);
        }
        if (add_receipt)
            add_receipt(job);
        std::erase_if(job.ops, [](const Op& o) { return o.kind == Op::write && o.sha == o.before; });
        std::uint64_t fresh = 0, copies = 0;
        for (const Op& o : job.ops) {
            const bool ours = inside(o.path, data);
            no_links(ours ? data : job.folder, o.path);
            if (disk::is_folder(o.path))
                throw Fail("There is a folder where a file should be: " + narrow(o.path), "Move that folder somewhere else, then try again.");
            if (disk::checksum(o.path) != o.before)
                throw Fail("This file changed while you were reading: " + narrow(o.path), "Search again and look at the plan once more.");
            if (!o.before.empty()) {
                test_free(o.path);
                if (!ours)
                    copies += disk::size_of(o.path);
            }
            if (o.kind == Op::write)
                fresh += o.data->size();
        }
        constexpr std::uint64_t spare = 16u << 20;
        const bool one_drive = same(job.folder.substr(0, 2), data.substr(0, 2));
        if (disk::free_space(job.folder) < fresh + spare + (one_drive ? copies : 0))
            throw Fail("There is not enough room on drive " + narrow(job.folder.substr(0, 2)) + ".", "Make " + megabytes(fresh + spare + (one_drive ? copies : 0)) + " free, then try again.");
        if (!one_drive && disk::free_space(data) < copies + spare)
            throw Fail("There is not enough room for the backup on drive " + narrow(data.substr(0, 2)) + ".", "Make " + megabytes(copies + spare) + " free, then try again.");

        // 2. copy
        disk::make_folders(data);
        const std::size_t to_copy = static_cast<std::size_t>(std::ranges::count_if(job.ops, [&](const Op& o) { return !o.before.empty() && !inside(o.path, data); }));
        if (to_copy) {
            const std::wstring base = data / L"backups" / (now_stamp() + L" " + file_name(job.title));
            backup = base;
            for (int n = 2; disk::exists(backup); ++n)
                backup = base + L" " + std::to_wstring(n);
            std::size_t n = 0;
            for (const Op& o : job.ops) {
                if (o.before.empty() || inside(o.path, data))
                    continue;
                progress("Copying the old files", n++, to_copy);
                const std::wstring rel = o.path.substr(job.folder.size() + (job.folder.back() == L'\\' ? 0 : 1)), copy = backup / L"files" / rel;
                const Bytes b = disk::read(o.path);
                if (sha256(b) != o.before)
                    throw Fail("This file changed while it was copied: " + narrow(o.path), "Try again.");
                disk::make_folders(parent_of(copy));
                disk::write_new(copy, b.data(), b.size());
                if (disk::checksum(copy) != o.before)
                    throw Fail("The backup copy is not the same as the file: " + narrow(copy), "Try again. If it happens twice, check the disk.");
                saved.add(Json::make().set("done", o.kind == Op::write ? "replaced" : "removed ").set("was", narrow(o.path)).set("copy", narrow(rel)).set("sha256", o.before).set("group", o.group));
            }
            write_list("started");
        }

        // 3. write beside
        const std::wstring tail = random_tail();
        for (const Op& o : job.ops) {
            Line l;
            l.write = o.kind == Op::write;
            l.path = o.path;
            l.sha = o.sha;
            l.before = o.before;
            if (l.write)
                l.temp = o.path + L".ace-new-" + tail;
            if (!o.before.empty()) {
                l.old = o.path + L".ace-old-" + tail;
                l.attributes = disk::attributes(o.path);
            }
            lines.push_back(std::move(l));
        }
        save_pending(data, "swap", job.folder, lines, job.made, {});
        pending = true;
        for (const std::wstring& f : job.made)
            disk::make_folders(f);
        for (const Op& o : job.ops)
            if (o.kind == Op::write && inside(o.path, data))
                disk::make_folders(parent_of(o.path));
        std::size_t n = 0;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const Line& l = lines[i];
            if (!l.write)
                continue;
            progress("Writing the new files", n++, lines.size());
            disk::write_new(l.temp, job.ops[i].data->data(), job.ops[i].data->size());
            if (disk::checksum(l.temp) != l.sha)
                throw Fail("A new file was not written correctly: " + narrow(l.path), "Try again. A virus scanner can cause this, or a bad disk.");
        }

        // 4. swap
        still_closed();
        swapped = true;
        n = 0;
        for (const Line& l : lines) {
            progress("Putting them in place", n++, lines.size());
            if (!l.old.empty())
                disk::rename(l.path, l.old);
            if (l.write) {
                disk::rename(l.temp, l.path);
                constexpr DWORD keep = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
                if (l.attributes != INVALID_FILE_ATTRIBUTES && (l.attributes & keep))
                    disk::set_attributes(l.path, (l.attributes & keep) | FILE_ATTRIBUTE_ARCHIVE);
            }
        }

        // 5. check
        n = 0;
        for (const Line& l : lines) {
            progress("Checking every file", n++, lines.size());
            if (l.write ? disk::checksum(l.path) != l.sha : disk::exists(l.path))
                throw Fail("This file is not what it should be: " + narrow(l.path), "Look if a virus scanner removed it, then try again.");
        }
        if (!backup.empty())
            write_list("done");
        save_pending(data, "tidy", job.folder, lines, job.made, job.prune); // from here on the new state counts
    } catch (const Crash&) {
        throw;
    } catch (const std::exception& e) {
        const auto* f = dynamic_cast<const Fail*>(&e);
        out.error = f ? f->what() : std::string("Something unexpected happened: ") + e.what();
        out.next = f ? f->next : "Try again.";
        for (auto l = lines.rbegin(); l != lines.rend(); ++l)
            for (int again = 0;; ++again) // a virus scanner can hold a file for a moment
                try {
                    if (swapped)
                        put_back(*l);
                    else if (!l->temp.empty())
                        disk::remove(l->temp);
                    break;
                } catch (const Crash&) {
                    throw;
                } catch (const std::exception& e2) {
                    if (again < 4) {
                        Sleep(60);
                        continue;
                    }
                    out.problems.push_back(e2.what());
                    if (swapped)
                        out.taken_back = false;
                    break;
                }
        if (swapped && !disk::is_folder(job.folder)) { // the drive went away: nothing could be put back
            out.taken_back = false;
            out.problems.push_back("The port's folder is not there any more: " + narrow(job.folder) + ". Connect the drive again and start the installer once more. It puts the old files back then.");
        }
        for (auto m = job.made.rbegin(); pending && m != job.made.rend(); ++m)
            patiently([&] { disk::remove_if_empty(*m); });
        if (out.problems.empty() && pending)
            patiently([&] { disk::remove(pending_file(data)); });
        if (!backup.empty())
            try {
                write_list(out.taken_back ? "did not work, everything was put back" : "did not work, not everything could be put back");
            } catch (const Fail&) {
            }
        out.backup = out.taken_back ? L"" : backup;
        job.made.clear();
        return out;
    }

    // Everything is in place. What is left is tidying up; a hiccup here changes nothing about the result.
    out.ok = true;
    out.backup = backup;
    for (const Line& l : lines) {
        (l.write ? out.written : out.removed)++;
        if (!l.old.empty())
            for (int again = 0;; ++again)
                try {
                    disk::remove(l.old);
                    break;
                } catch (const Fail&) {
                    if (again < 4) {
                        Sleep(60);
                        continue;
                    }
                    out.problems.push_back("An old file could not be deleted: " + narrow(l.old));
                    break;
                }
    }
    for (const std::wstring& p : job.prune)
        patiently([&] { disk::remove_if_empty(p); });
    if (out.problems.empty())
        patiently([&] { disk::remove(pending_file(data)); });
    progress("Done", 1, 1);
    return out;
}

Recovered recover(const std::wstring& data)
{
    Recovered r;
    const std::wstring file = pending_file(data);
    if (!disk::is_file(file))
        return r;
    Json j;
    const auto broken = [&] { // it was cut off while it was written: then the swap had not begun
        disk::remove(file);
        return Recovered{};
    };
    try {
        if (!Json::parse(disk::read_text(file), j) || j["schema"].str() != "ace.installer.pending.v1")
            return broken();
    } catch (const Fail&) {
        return broken();
    }
    r.found = true;
    r.folder = wide(j["folder"].str());
    const bool tidy = j["phase"].str() == "tidy";
    if (!disk::is_folder(r.folder)) {
        r.ok = false;
        r.text = "The last run was cut off, and the port's folder is not there now: " + narrow(r.folder) + "\nConnect that drive and start the installer again. If the folder is gone for good, delete this file: " + narrow(file);
        return r;
    }
    std::vector<Line> lines;
    std::string trouble;
    for (const Json& f : j["files"].items()) {
        Line l;
        l.write = f["write"].yes();
        l.path = clean_path(wide(f["path"].str()));
        l.temp = clean_path(wide(f["temp"].str()));
        l.old = clean_path(wide(f["old"].str()));
        l.sha = f["sha256"].str();
        l.before = f["before"].str();
        // Only places this program could have written itself.
        const auto fine = [&](const std::wstring& p) { return p.empty() || inside(p, r.folder) || inside(p, data); };
        if (l.path.empty() || !fine(l.path) || !fine(l.temp) || !fine(l.old) || (!l.temp.empty() && !l.temp.starts_with(l.path + L".ace-new-")) || (!l.old.empty() && !l.old.starts_with(l.path + L".ace-old-")))
            return broken();
        lines.push_back(std::move(l));
    }
    for (auto l = lines.rbegin(); l != lines.rend(); ++l)
        try {
            if (tidy)
                disk::remove(l->old);
            else
                put_back(*l);
        } catch (const Fail& e) {
            r.ok = false;
            trouble += (trouble.empty() ? "" : "\n") + std::string(e.what());
        }
    const Json& folders = tidy ? j["prune"] : j["made"];
    std::vector<std::wstring> empty;
    for (const Json& f : folders.items())
        empty.push_back(clean_path(wide(f.str())));
    if (!tidy)
        std::ranges::reverse(empty);
    for (const std::wstring& f : empty)
        if (f.size() > r.folder.size() && inside(f, r.folder))
            try {
                disk::remove_if_empty(f);
            } catch (const Fail&) {
            }
    if (r.ok) {
        disk::remove(file);
        r.text = tidy ? "The last run was cut off right at the end. It is finished now." : "The last run was cut off in the middle. Everything was put back as it was.";
    } else
        r.text = "The last run was cut off, and not everything could be put back:\n" + trouble + "\nIf the port works as it is, delete the files there that have .ace-old- in their name, then start the installer again.";
    return r;
}
