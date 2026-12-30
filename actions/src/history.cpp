#include "history.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <set>
#include <sstream>
#include <windows.h>

namespace ace::actions {
namespace fs = std::filesystem;
namespace {
std::uint64_t mix(std::uint64_t x) { x += 0x9E3779B97F4A7C15ull; x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull; return x ^ (x >> 31); }
std::string hex(std::uint64_t v, int digits) { char b[20]; std::snprintf(b, sizeof b, "%0*llx", digits, static_cast<unsigned long long>(v)); return b; }
std::uint32_t sum(std::string_view s) { std::uint32_t h = 2166136261u; for (const unsigned char c : s) h = (h ^ c) * 16777619u; return h; }
template <class T> bool number(const std::string& w, T& v, int base)
{
    const auto r = std::from_chars(w.data(), w.data() + w.size(), v, base);
    return r.ec == std::errc{} && r.ptr == w.data() + w.size();
}

// A virus scanner or a search index may hold a new file for a moment, and then it can't be moved. That is no full disk: try again
constexpr int kPatient = 36, kLeaving = 21; // 7 seconds, and 2.8 when Ace is closing: the game waits for it then. 2.8 was not always enough on a busy PC
thread_local int most_tries = kPatient;
template <class F> bool patient(F f)
{
    for (int tries = 0;; ++tries) {
        if (f()) return true;
        if (tries >= most_tries) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(20 + 10 * tries)); // on the disk's own thread: the game does not wait
    }
}
bool keep_look(const fs::path& file, const live::LookCopy& look) { return patient([&] { return live::save_look(file, look); }); }
// a small text with a checksum, written beside the old one, read back, then moved into place
bool save_text(const fs::path& file, const std::string& t)
{
    return patient([&] { try {
        fs::path beside = file;
        beside += ".new";
        const std::string all = t + "end " + hex(sum(t), 8) + "\n";
        { std::ofstream out(beside, std::ios::binary | std::ios::trunc); out << all; out.flush(); if (!out) return false; }
        { std::ifstream in(beside, std::ios::binary); if (std::string((std::istreambuf_iterator<char>(in)), {}) != all) return false; }
        fs::rename(beside, file);
        return true;
    } catch (...) { return false; } });
}
// what the computer still has in memory is lost in a power cut: this waits until it is on the disk
void to_disk(const fs::path& file)
{
    const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    FlushFileBuffers(h);
    CloseHandle(h);
}
std::optional<std::string> load_text(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string all((std::istreambuf_iterator<char>(in)), {});
    const auto end = all.rfind("end ");
    if (end == std::string::npos || all.substr(end) != "end " + hex(sum(std::string_view(all).substr(0, end)), 8) + "\n") return std::nullopt;
    all.resize(end);
    return all;
}
std::string one_line(std::string s) { for (char& c : s) if (static_cast<unsigned char>(c) < 32) c = ' '; return s; }
const char* word(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
bool who_from(const std::string& w, Who& who) { who = w == "jason" ? Who::Jason : Who::Lucia; return w == "lucia" || w == "jason"; }
} // namespace

bool holds(const KitList& l, std::uint32_t kit) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); }
bool holds(const std::vector<std::uint32_t>& l, std::uint32_t kit) { return std::find(l.begin(), l.end(), kit) != l.end(); }

std::uint64_t print_of(const KitList& l)
{
    std::uint64_t h = l.size();
    for (const Kit k : l) h += mix(std::uint64_t{k.state} << 32 | k.id);
    return h;
}
std::uint64_t print_of(const State& s)
{
    std::uint64_t h = mix(static_cast<std::uint64_t>(s.who) + 1);
    for (const auto& r : s.records) h += mix(mix(r.slot) ^ (r.readable ? print_of(r.kits) : 0)); // no list and an empty one look the same after a load
    for (std::size_t i = 0; i < s.places.size(); ++i) h = mix(h ^ s.places[i]);
    return mix(h ^ (std::uint64_t{s.active} << 32 | s.last));
}
bool same_look(const State& a, const State& b)
{
    if (a.who != b.who || a.places != b.places || a.active != b.active || a.last != b.last || a.records.size() != b.records.size()) return false;
    return std::all_of(a.records.begin(), a.records.end(), [&](const auto& r) { const auto* o = b.find(r.slot); return o && print_of(o->kits) == print_of(r.kits); });
}
State with_change(State on, const State& from, const State& to)
{
    for (auto& r : on.records) {
        const auto *a = from.find(r.slot), *b = to.find(r.slot);
        if (!a || !b || print_of(a->kits) == print_of(b->kits)) continue;
        if (print_of(a->kits) == print_of(r.kits)) { r.kits = b->kits; continue; }
        const auto in = [](const KitList& l, Kit k) { return std::find(l.begin(), l.end(), k) != l.end(); };
        std::erase_if(r.kits, [&](Kit k) { return holds(a->kits, k.id) && !holds(b->kits, k.id); });
        for (const Kit k : b->kits) if (!in(a->kits, k)) { std::erase_if(r.kits, [&](Kit x) { return x.id == k.id; }); r.kits.push_back(k); }
    }
    for (std::size_t i = 0; i < on.places.size(); ++i) if (const std::uint32_t k = to.places[i]; from.places[i] != k) {
        if (k) for (auto& p : on.places) if (p == k) p = 0;
        on.places[i] = k;
    }
    for (const std::uint32_t k : from.hair_rows) if (!holds(to.hair_rows, k)) std::erase(on.hair_rows, k);
    for (const std::uint32_t k : to.hair_rows) if (!holds(from.hair_rows, k) && !holds(on.hair_rows, k)) on.hair_rows.push_back(k);
    if (from.active != to.active) on.active = to.active;
    if (from.last != to.last) on.last = to.last;
    return on;
}
void Session::Step::take_in(const Step& first)
{
    State end = with_change(first.own_end(), before.state, own_end());
    if (same_look(end, after.state)) left.reset(); else left = std::move(end);
    for (const Kit k : first.after.body) if (!holds(after.body, k.id)) after.body.push_back(k);
    parent = first.parent;
    before = first.before; mine_before = first.mine_before; looked = first.looked; doubt = first.doubt; safe = first.safe;
    prints();
}
void Session::Step::prints()
{
    print_before = print_of(before.state);
    print_after = print_of(after.state);
    key = mix(print_before ^ mix(print_of(base)));
    for (const Mine& m : mine) key += mix(mix(m.r.kit) ^ (static_cast<std::uint64_t>(m.r.part) << 32 | m.r.slot));
    for (const Mine& m : mine_before) key += mix(~mix(m.r.kit));
}

// ---- the disk -----------------------------------------------------------------------------------------------------------
Session::History::History(fs::path folder, bool thread, std::function<void(const std::string&)> log) : folder_(std::move(folder)), log_(std::move(log))
{
    later([this] {
        Read r;
        try { r = read(); } catch (...) { r = {}; r.failed = true; r.last = 500'000; } // new files must not get the name of an old one
        std::lock_guard l(mutex_);
        read_ = std::move(r);
        return true;
    });
    flush_ = thread;
    if (thread) thread_ = std::thread([this] { work(); });
}
void Session::History::end()
{
    if (thread_.joinable()) {
        { std::lock_guard l(mutex_); ending_ = true; }
        wake_.notify_one();
        thread_.join();
    }
}
int Session::History::later(std::function<bool()> f)
{
    const int t = ++ticket_;
    { std::lock_guard l(mutex_); todo_.push_back({t, std::move(f)}); }
    wake_.notify_one();
    return t;
}
void Session::History::work()
{
    std::unique_lock l(mutex_);
    for (;;) {
        wake_.wait(l, [&] { return ending_ || !todo_.empty(); });
        if (todo_.empty()) return;
        auto [t, f] = std::move(todo_.front());
        todo_.pop_front();
        most_tries = ending_ ? kLeaving : kPatient;
        l.unlock();
        bool good = false;
        try { good = f(); } catch (...) {}
        l.lock();
        results_[t] = good;
        while (results_.size() > 200) results_.erase(results_.begin());
    }
}
int Session::History::done(int ticket)
{
    if (!thread_.joinable()) { // no thread: here and now
        while (!todo_.empty()) {
            auto [t, f] = std::move(todo_.front());
            todo_.pop_front();
            bool good = false;
            try { good = f(); } catch (...) {}
            results_[t] = good;
        }
    }
    std::lock_guard l(mutex_);
    const auto i = results_.find(ticket);
    return i == results_.end() ? 0 : i->second ? 1 : -1;
}
bool Session::History::ready()
{
    if (ready_) return true;
    done(0);
    std::optional<Read> r;
    { std::lock_guard l(mutex_); r.swap(read_); }
    if (!r) return false;
    for (auto& s : r->steps) steps.emplace(s.id, std::move(s));
    marks = std::move(r->marks);
    danger = std::move(r->danger);
    last = std::max(last, r->last);
    damaged = r->damaged;
    locked = r->locked;
    failed = r->failed;
    if (failed) log_("history: could not be read");
    log_("history: " + std::to_string(steps.size()) + " steps, " + std::to_string(marks.size()) + " saves seen" + (damaged ? ", " + std::to_string(damaged) + " damaged" : "") + (locked ? ", " + std::to_string(locked) + " in use by another program" : ""));
    return ready_ = true;
}

fs::path Session::History::file(int id, const char* what) const { char b[16]; std::snprintf(b, sizeof b, "%06d-", id); return folder_ / (std::string(b) + what + ".txt"); }

bool Session::History::write(const Step& s) const
{
    std::error_code e;
    fs::create_directories(folder_, e);
    if (!keep_look(file(s.id, "before"), s.before) || !keep_look(file(s.id, "after"), s.after) || !keep_look(file(s.id, "base"), {s.base, {}})) return false;
    if (s.left ? !keep_look(file(s.id, "left"), {*s.left, {}}) : fs::exists(file(s.id, "left"), e) && !fs::remove(file(s.id, "left"), e)) return false;
    std::string t = "ace-step 1\nstep " + std::to_string(s.id) + " " + std::to_string(s.parent) + " " + word(s.who) + " " + std::to_string(static_cast<int>(s.is)) + (s.saved ? " 1 " : " 0 ") + hex(s.other, 16);
    if (s.looked) t += " doubt"; // at the end of a line that older versions read too: they skip it
    for (const std::uint32_t k : s.doubt) t += " " + hex(k, 8);
    if (s.looked && !s.safe.empty()) { t += " 00000000"; for (const std::uint32_t k : s.safe) t += " " + hex(k, 8); } // versions that don't know the 0 take the rest for doubt, and only warn more
    for (const auto* l : {&s.mine_before, &s.mine}) for (const Mine& m : *l)
        t += std::string(l == &s.mine ? "\nmine " : "\nmine-before ") + hex(m.r.kit, 8) + " " + std::to_string(static_cast<int>(m.r.part)) + " " + hex(m.r.slot, 8) + " " + hex(m.version, 8) + (m.r.bare ? " 1" : " 0") + (m.anyway ? " 1" : " 0") + (m.custom ? " 1" : " 0");
    if (!save_text(file(s.id, "step"), t + "\nwhat " + one_line(s.what) + "\n")) return false; // last: without it the others do not count
    if (flush_) for (const char* w : {"before", "after", "base", "step"}) to_disk(file(s.id, w));
    return true;
}

Session::History::Read Session::History::read() const
{
    Read r;
    std::error_code e;
    std::vector<std::pair<int, std::string>> found;
    for (fs::directory_iterator i(folder_, e), none; !e && i != none; i.increment(e)) {
        const std::wstring wide = i->path().filename().native(); // string() throws at a name the code page doesn't have
        if (std::any_of(wide.begin(), wide.end(), [](wchar_t c) { return c < 32 || c > 126; })) continue; // Ace makes no such file
        std::string n;
        for (const wchar_t c : wide) n += static_cast<char>(c);
        int id = 0;
        if (n.size() < 8 || n[6] != '-' || !number(n.substr(0, 6), id, 10)) continue;
        r.last = std::max(r.last, id); // also of a damaged one: its number is never used again
        found.push_back({id, n.substr(7)});
    }
    std::sort(found.begin(), found.end());
    // Another program may hold a file for a moment at the start too, and then its step would be missing until the next start
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (const auto& [id, what] : found) for (const fs::path f = folder_ / (file(id, "").stem().string() + what); !std::ifstream(f, std::ios::binary) && fs::is_regular_file(f, e);) {
        if (std::chrono::steady_clock::now() >= until) { ++r.locked; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    { // the rest of a step or a picture whose main file is gone
        std::set<int> whole, part;
        for (const auto& [id, what] : found) (what == "step.txt" || what == "mark.txt" ? whole : part).insert(id);
        for (const int id : part) r.damaged += !whole.contains(id);
    }
    for (const auto& [id, what] : found) try {
        if (what == "mark.txt") {
            const auto t = load_text(file(id, "mark"));
            auto look = live::load_look(file(id, "seen"));
            Mark m;
            std::string a, b, c, d;
            if (t) { std::istringstream in(*t); in >> a >> b >> c >> d; }
            if (!t || !look || a != "ace-mark" || !number(b, m.step, 10) || !who_from(c, m.who) || !number(d, m.other, 16) || look->state.who != m.who) { ++r.damaged; continue; }
            { // the rest of the line is newer than version 1 of the file: older versions of Ace skip it
                std::istringstream in(*t);
                std::string x, y, z;
                in >> a >> b >> c >> d;
                while (in >> x) {
                    std::uint32_t slot = 0; Kit k{0};
                    if (x == "no-undo") m.no_undo = true;
                    else if (x == "waiting" && in >> x >> y >> z && number(x, slot, 16) && number(y, k.id, 16) && number(z, k.state, 16)) m.waiting.push_back({slot, k});
                    else if (x == "open") m.open = true;
                    else if (x == "asked") m.asked = true;
                    else if (x == "off" && in >> x && number(x, k.id, 16)) m.off.push_back(k.id);
                    else break;
                }
            }
            m.id = id;
            m.seen = std::move(look->state);
            m.print = print_of(m.seen);
            r.marks.push_back(std::move(m));
        }
        if (what != "step.txt") continue;
        const auto t = load_text(file(id, "step"));
        auto before = live::load_look(file(id, "before")), after = live::load_look(file(id, "after")), base = live::load_look(file(id, "base"));
        Step s;
        bool good = t && before && after && base;
        if (fs::exists(file(id, "left"), e)) { auto left = live::load_look(file(id, "left")); good = good && left && left->state.who == after->state.who; if (good) s.left = std::move(left->state); }
        std::istringstream in(t.value_or(""));
        std::string line;
        good = good && std::getline(in, line) && line == "ace-step 1";
        while (good && std::getline(in, line)) {
            std::istringstream w(line);
            std::string what_is;
            w >> what_is;
            if (what_is == "step") {
                std::string num, parent, who, is, saved, other;
                w >> num >> parent >> who >> is >> saved >> other;
                int state = 0;
                good = number(num, s.id, 10) && s.id == id && number(parent, s.parent, 10) && s.parent < id && who_from(who, s.who) && number(is, state, 10) && state >= 0 && state <= 3 && number(other, s.other, 16);
                s.is = static_cast<Step::Is>(state);
                s.saved = saved == "1";
                std::string more;
                if (w >> more) s.looked = more == "doubt", good = good && s.looked;
                auto* to = &s.doubt;
                for (std::uint32_t k = 0; good && w >> more;) if ((good = number(more, k, 16))) { if (k) to->push_back(k); else to = &s.safe; }
            } else if (what_is == "mine" || what_is == "mine-before") {
                std::string kit, part, slot, version, bare, anyway, custom;
                w >> kit >> part >> slot >> version >> bare >> anyway >> custom;
                Mine m;
                int p = 0;
                good = number(kit, m.r.kit, 16) && number(part, p, 10) && p >= 0 && (p < static_cast<int>(hash::Part::None) || hash::is_layer(static_cast<hash::Part>(p))) && number(slot, m.r.slot, 16) && number(version, m.version, 16);
                m.r.part = static_cast<hash::Part>(p);
                m.r.bare = bare == "1"; m.anyway = anyway == "1"; m.custom = custom == "1";
                (what_is == "mine" ? s.mine : s.mine_before).push_back(m);
            } else if (what_is == "what") s.what = line.size() > 5 ? line.substr(5) : "";
            else good = false;
        }
        if (!good || s.id != id || before->state.who != s.who || after->state.who != s.who || base->state.who != s.who) { ++r.damaged; continue; }
        s.before = std::move(*before); s.after = std::move(*after); s.base = std::move(base->state);
        s.prints();
        r.steps.push_back(std::move(s));
    } catch (...) { ++r.damaged; }
    // Two copies: one good one is enough. "Don't save" must not be forgotten without a word
    bool there = false;
    auto look = live::load_look(folder_ / "danger-look.txt");
    for (const char* name : {"danger.txt", "danger-2.txt"}) {
        there = there || fs::exists(folder_ / name, e);
        const auto t = r.danger ? std::nullopt : load_text(folder_ / name);
        if (!t) { r.damaged += !r.danger && fs::exists(folder_ / name, e); continue; }
        std::istringstream in(*t);
        std::string a, who, rows, line;
        in >> a >> who >> rows;
        Danger d;
        if (a != "ace-danger" || !who_from(who, d.who)) { ++r.damaged; continue; }
        d.on = true; d.lost_rows = rows == "1";
        std::getline(in, line); std::getline(in, d.text);
        if (look && look->state.who == d.who) d.bad = look->state;
        r.danger = std::move(d);
    }
    there = there || fs::exists(folder_ / "danger-look.txt", e);
    if (there && !r.danger) {
        Danger d;
        d.on = true;
        d.text = "Ace had a warning for a save, but its file is damaged. Load an older save if you can.";
        if (look) { d.who = look->state.who; d.bad = std::move(look->state); d.lost_rows = true; } // which save it was is still known
        else { d.unknown = true; d.blocks = false; }
        r.danger = std::move(d);
    }
    return r;
}

int Session::History::keep(Step s)
{
    s.prints();
    const Who who = s.who;
    const int t = later([this, s] { return write(s); });
    steps[s.id] = std::move(s);
    prune(who);
    return t;
}
void Session::History::set(int id, Step::Is is, bool saved)
{
    const auto i = steps.find(id);
    if (i == steps.end() || (i->second.is == is && (i->second.saved || !saved))) return;
    i->second.is = is;
    i->second.saved = i->second.saved || saved;
    keep(i->second);
}
void Session::History::drop(int id)
{
    if (!steps.erase(id)) return;
    later([this, id] { std::error_code e; for (const char* w : {"step", "before", "after", "base", "left"}) fs::remove(file(id, w), e); return true; }); // "step" first
}
int Session::History::keep_mark(Mark m, int instead)
{
    m.print = print_of(m.seen);
    // The last word counts: the same look can have been saved with an open question, and again after the answer. And the later one of two saves
    // that fit is the one that is meant, so what is saved once more gets a new number
    const Who who = m.who;
    const auto newest = std::find_if(marks.rbegin(), marks.rend(), [&](const Mark& x) { return x.who == who; });
    if (newest != marks.rend() && !instead && newest->same(m)) return newest->id;
    std::vector<int> old;
    for (const Mark& x : marks) if (x.id == instead || x.same(m)) old.push_back(x.id);
    m.id = next();
    const int id = m.id;
    later([this, m] {
        std::error_code e;
        fs::create_directories(folder_, e);
        std::string t = "ace-mark " + std::to_string(m.step) + " " + word(m.who) + " " + hex(m.other, 16) + (m.no_undo ? " no-undo" : "");
        for (const auto& [slot, k] : m.waiting) t += " waiting " + hex(slot, 8) + " " + hex(k.id, 8) + " " + hex(k.state, 8);
        if (m.open) t += " open"; // from here on: versions that don't know a word read no further
        for (const std::uint32_t k : m.off) t += " off " + hex(k, 8);
        if (m.asked) t += " asked";
        return keep_look(file(m.id, "seen"), {m.seen, {}}) && save_text(file(m.id, "mark"), t + "\n");
    });
    marks.push_back(std::move(m));
    for (const int x : old) drop_mark(x); // after the new one is there
    prune(who);
    return id;
}
void Session::History::drop_mark(int id)
{
    if (!std::erase_if(marks, [&](const Mark& m) { return m.id == id; })) return;
    later([this, id] { std::error_code e; fs::remove(file(id, "mark"), e); fs::remove(file(id, "seen"), e); return true; });
}
void Session::History::keep_danger(const Danger* d)
{
    if (!d) { danger.reset(); later([this] { std::error_code e; for (const char* n : {"danger-look.txt", "danger-2.txt", "danger.txt"}) fs::remove(folder_ / n, e); return true; }); return; }
    later([this, bad = d->bad, text = d->text, who = d->who, rows = d->lost_rows] {
        std::error_code e;
        fs::create_directories(folder_, e);
        if (bad) keep_look(folder_ / "danger-look.txt", {*bad, {}}); else fs::remove(folder_ / "danger-look.txt", e);
        const std::string t = std::string("ace-danger ") + word(who) + (rows ? " 1\n" : " 0\n") + one_line(text) + "\n";
        const bool one = save_text(folder_ / "danger.txt", t), two = save_text(folder_ / "danger-2.txt", t);
        if (flush_) for (const char* n : {"danger.txt", "danger-2.txt", "danger-look.txt"}) to_disk(folder_ / n);
        return one || two;
    });
}

// The oldest go. A save that old is then one Ace knows nothing about: it changes nothing there without being asked.
void Session::History::prune(Who who)
{
    const auto of = [&](const auto& x) { return x.who == who; };
    while (static_cast<std::size_t>(std::count_if(marks.begin(), marks.end(), of)) > kMarks) {
        const int id = std::find_if(marks.begin(), marks.end(), of)->id;
        drop_mark(id);
    }
    std::vector<int> mine;
    for (const auto& [id, s] : steps) if (s.who == who) mine.push_back(id);
    for (std::size_t i = 0; i + kSteps < mine.size(); ++i) drop(mine[i]);
}

} // namespace ace::actions
