// One pretend game with a Session on top. The pretend game is the face test's own, used where it is.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#define private public // only to let a person of the pretend game bring one more piece (wears)
#include "pretend.hpp"
#undef private
#include "ace/actions/session.hpp"

using namespace pretend;
using namespace ace::actions;
using ace::actions::Kit; using ace::actions::KitList; using ace::actions::State; using ace::actions::Who;
using ace::hash::Part;
namespace fs = std::filesystem;

inline fs::path root;
inline ace::hash::Table table;
inline ace::items::Index items_index;
inline std::mutex out;
inline std::atomic<int> failures{0}, checks{0};
inline bool kind_game = false; // true: the game forgets a broken stored copy by itself. The real one did not, so the strict one is the rule

inline bool has(const KitList& l, uint32_t k) { return std::any_of(l.begin(), l.end(), [&](Kit x) { return x.id == k; }); }
inline bool in(const std::array<uint32_t, kPlaces>& p, uint32_t k) { return std::find(p.begin(), p.end(), k) != p.end(); }
inline bool alike(const State& a, const State& b) // order inside a list may differ
{
    if (a.places != b.places || a.active != b.active || a.last != b.last) return false;
    return std::all_of(a.records.begin(), a.records.end(), [&](const Record& r) { const Record* o = b.find(r.slot); return o && same_set(o->kits, r.kits); });
}

inline std::string differs(const State& a, const State& b) // what is in a and not in b, for a failed test
{
    std::string t;
    char c[96];
    for (int i = 0; i < kPlaces; ++i) if (a.places[i] != b.places[i]) { std::snprintf(c, sizeof c, " place %d is %08x, not %08x;", i, a.places[i], b.places[i]); t += c; }
    for (auto& r : a.records) if (const Record* o = b.find(r.slot)) {
        for (Kit k : r.kits) if (std::none_of(o->kits.begin(), o->kits.end(), [&](Kit x) { return x.id == k.id && x.state == k.state; })) { std::snprintf(c, sizeof c, " %08x has %08x/%08x;", r.slot, k.id, k.state); t += c; }
        for (Kit k : o->kits) if (std::none_of(r.kits.begin(), r.kits.end(), [&](Kit x) { return x.id == k.id && x.state == k.state; })) { std::snprintf(c, sizeof c, " %08x lacks %08x/%08x;", r.slot, k.id, k.state); t += c; }
    }
    if (a.active != b.active) t += " active;";
    if (a.last != b.last) t += " last;";
    return t.substr(0, 900);
}

struct Timed final : ace::live::Natives { // how long the pretend game itself takes, to tell Ace's own time from it
    explicit Timed(World& w) : g(w) {}
    World& g;
    bool on = false;
    double ms = 0;
    template <class F> auto in(F f)
    {
        if (!on) return f();
        const auto from = std::chrono::steady_clock::now();
        auto r = f();
        ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        return r;
    }
    bool call(ace::live::Call& c) override { return in([&] { return g.call(c); }); }
    int outfits(uint64_t model, uint32_t* o, int limit) override { return in([&] { return g.outfits(model, o, limit); }); }
    ace::live::Memory memory(ace::live::PlacesAt& o) override { return in([&] { return g.memory(o); }); }
    uint64_t definition(uint32_t kit) override { return in([&] { return g.definition(kit); }); }
    bool read_memory(uint64_t at, void* to, uint32_t bytes) override { return in([&] { return g.read_memory(at, to, bytes); }); }
    bool write_memory(uint64_t at, const void* from, uint32_t bytes) override { return in([&] { return g.write_memory(at, from, bytes); }); }
};

struct Rig {
    std::string name;
    World g;
    Timed natives{g};
    std::vector<std::string> log;
    fs::path folder;
    bool failed = false, hidden = false, thread = false, watched = true;
    std::unique_ptr<Session> s;
    std::map<uint32_t, std::pair<uint64_t, uint32_t>> wears; // piece -> model, outfit
    std::array<uint32_t, kPlaces> first_places[2]{};
    std::set<uint32_t> foreign[2];
    std::set<uint32_t> by_game[2][kPlaces]; // what the game itself has written into place 0, 1 and 22
    bool keeps_hats = true;             // false: the game does not take what is worn into those places
    std::function<void(World&)> answer; // what the game changes itself, once, when somebody is dressed anew
    KitList dressed_as[2];
    bool timed = false;
    std::vector<double> times, asks;

    explicit Rig(std::string n, const std::function<void(World&)>& set = {}, bool disk_thread = false) : name(std::move(n)), folder(root / name), thread(disk_thread)
    {
        fs::remove_all(folder);
        fs::create_directories(folder);
        g.gives_back = kind_game;
        g.pinned.insert(0x66666666); // the glasses from before can always be put on again. Others: hats_test.cpp
        if (set) { set(g); g.last_save = g.save(); }
        for (int w = 0; w < 2; ++w) { first_places[w] = g.state(static_cast<Who>(w)).places; for (uint32_t k : first_places[w]) if (k) foreign[w].insert(k); }
        start();
    }
    ~Rig() { s.reset(); std::error_code e; if (!failed) fs::remove_all(folder, e); }
    void start()
    {
        s.reset();
        Options o;
        o.folder = folder; o.build = "test"; o.hidden_people = hidden; o.disk_thread = thread;
        o.log = [this](const std::string& t) { log.push_back(std::to_string(g.now) + " " + t); };
        s = std::make_unique<Session>(natives, table, &items_index, o);
    }
    void expect(bool good, const std::string& what)
    {
        ++checks;
        if (good) return;
        ++failures;
        if (failed) return;
        failed = true;
        std::lock_guard l(out);
        std::cout << "FAILED " << name << ": " << what << "\n";
        if (s) std::cout << "   says: " << s->reply().text << " | " << s->status().dont_save << "\n";
        for (std::size_t i = log.size() > 14 ? log.size() - 14 : 0; i < log.size(); ++i) std::cout << "   | " << log[i].substr(0, 170) << "\n";
        std::ofstream f(folder / "log.txt"); for (auto& x : log) f << x << "\n";
    }
    void alike_now(const State& want, const std::string& what) { const State n = now(); expect(alike(n, want), what + ":" + differs(n, want)); }
    void carry() // the extra pieces come with their person's outfit
    {
        for (auto& [kit, from] : wears) {
            const uint64_t id = ((from.first ^ (uint64_t{from.second} << 20)) | 1) & ~(uint64_t{1} << 48);
            if (const auto i = g.requests.find(id); i != g.requests.end()) i->second.kits.insert(kit);
        }
    }
    // Seen in the real game: a hat, glasses or headphones that somebody wears stand in place 0, 1 or 22,
    // whoever put them on, and in no outfit. A load takes them off, and leaves them there
    static int game_place(uint32_t k)
    {
        if (k == 0x66666666) return 1; // the glasses of the pretend game
        const auto l = table.layer(k).id;
        if (!l) if (const auto n = items_index.find(k); n >= 0) { // the list knows no layer, the game does: taken here that it is the one of the kind
            const auto q = items_index.at(static_cast<uint32_t>(n)).kind_name;
            return q == "Hats and caps" ? 0 : q == "Glasses" ? 1 : q == "Headphones" ? 22 : -1;
        }
        const int i = l == 0x9925c067 || l == 0xb8f8d0ae ? 0 : l == 0xd49a5421 || l == 0xaa762282 ? 1 : l == 0xbcc9a791 ? 22 : -1;
        const auto row = i < 0 ? -1 : items_index.find(k);
        return row >= 0 && items_index.at(static_cast<uint32_t>(row)).kind_name == "Masks" ? -1 : i;
    }
    void the_game_reacts()
    {
        const int w = static_cast<int>(g.who);
        const bool anew = !same_set(g.bodies[w], dressed_as[w]);
        dressed_as[w] = g.bodies[w];
        if (keeps_hats) for (Kit k : g.bodies[w]) if (const int i = game_place(k.id); i >= 0 && g.chars[w].places[i] != k.id && std::none_of(g.chars[w].places.begin(), g.chars[w].places.end(), [&](uint32_t p) { return p == k.id; })) {
            g.chars[w].places[i] = k.id;
            by_game[w][i].insert(k.id);
            if (g.templates) g.set_stored_def(g.who, i, g.catalogue_def(k.id)); else g.sync_places();
        }
        if (anew && answer && s && s->busy()) std::exchange(answer, {})(g);
    }
    void step(int64_t ms)
    {
        g.step(ms);
        the_game_reacts();
        if (thread) for (const auto t = std::chrono::steady_clock::now(); std::chrono::steady_clock::now() - t < std::chrono::microseconds(s->busy() ? 400 : 100);) std::this_thread::yield(); // the test's seconds are short, the disk's are not
        carry();
        natives.on = timed; natives.ms = 0;
        const auto from = std::chrono::steady_clock::now();
        s->tick(g.now);
        carry();
        if (watched) (void)s->status();
        if (!timed) return;
        const double all = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        times.push_back(all - natives.ms);
        if (times.back() > 1) std::cout << (name + ": " + std::to_string(times.back()) + " ms of Ace's own, " + std::to_string(natives.ms) + " ms in the game, " + s->reply().text + "\n");
    }
    void run(int64_t ms, int64_t each = 33) { for (const int64_t end = g.now + ms; g.now < end;) step(each); }
    bool until(const std::function<bool()>& p, int64_t ms, int64_t each = 33) { for (const int64_t end = g.now + ms; g.now < end;) { if (p()) return true; step(each); } return p(); }
    void settle() { until([&] { return s->status().ready; }, 60'000, 100); }
    How finish(int64_t ms = 400'000, int64_t each = 33) { until([&] { return !s->busy() || s->reply().how == How::Asking; }, ms, each); return s->reply().how; }
    bool does(const Reply& r, const std::string& what) // it starts, and it is done
    {
        expect(r.how == How::Working, what + ": starts, says " + r.text);
        const bool good = r.how == How::Working && finish() == How::Done;
        expect(good, what + ": is done, says " + s->reply().text);
        rules(what);
        return good;
    }
    void refuses(const Reply& r, const std::string& words, const std::string& what) { expect(r.how == How::Failed && r.text.find(words) != std::string::npos, what + ": refused, says " + r.text); }
    void save() { g.start_save(); run(3'000); }
    void load(const Saved& x, bool restart) { if (restart) { s->end_disk(); s.reset(); } g.load(x, restart); if (restart) start(); run(35'000, 66); settle(); }
    void crash(const Saved& x) { s->end_disk(); (void)s.release(); g.load(x, true); start(); run(35'000, 66); }
    Who who() const { return g.who; }
    State now() const { return g.state(g.who); }
    bool shows(uint32_t k) { return has(g.body(), k); }
    bool listed(uint32_t k) // the menu shows it as on
    {
        run(700);
        const auto& l = s->status().look[static_cast<int>(g.who)].on;
        return std::any_of(l.begin(), l.end(), [&](const On& o) { return o.entry.kit == k; });
    }
    bool logged(const std::string& t) const { return std::any_of(log.begin(), log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
    void rules(const std::string& when) // whatever happens
    {
        std::string all;
        for (auto& m : g.mistakes) all += "\n   ! " + m;
        expect(g.mistakes.empty(), when + ": the game was treated wrongly" + all);
        for (int w = 0; w < 2; ++w) {
            const State x = g.state(static_cast<Who>(w));
            // Before: these three never change. Now the game itself writes them, as the real one does. Ace still never may
            for (int i : {0, 1, 22}) expect(x.places[i] == first_places[w][i] || by_game[w][i].contains(x.places[i]), when + ": place " + std::to_string(i) + " is not Ace's");
            expect(!logged("refused: storing") && !logged("refused: clearing"), when + ": Ace did not even try to write there");
            const auto game_took = [&](uint32_t k) { for (int i : {0, 1, 22}) if (first_places[w][i] == k && !by_game[w][i].empty()) return true; return false; };
            for (const uint32_t k : foreign[w]) expect(in(x.places, k) || game_took(k), when + ": a place that was not Ace's was taken: " + std::to_string(k) + " " + (s ? s->name(static_cast<Who>(w), k) : ""));
            for (auto& r : x.records) for (Kit k : r.kits) expect(!table.is_child(k.id), when + ": a child's piece");
        }
    }
    void nothing_left(const std::string& when)
    {
        s.reset();
        expect(g.script_lists() == 0 && g.open_requests() == 0, when + ": " + std::to_string(g.script_lists()) + " lists and " + std::to_string(g.open_requests()) + " requests never let go");
        rules(when);
    }
};

// Real pieces of the item list, by character and kind, that some person in the pretend game brings and that need a place
struct Wardrobe {
    std::vector<uint32_t> shoes, watches, shirts, hair, colours, brows, beards, ink; // watches: any clothes with a place of their own. Before these were hats
    std::vector<uint32_t> caps, glasses, phones; // these the game keeps itself, in place 0, 1 and 22
};
inline Wardrobe wardrobe[2];
