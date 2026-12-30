// The library and every choice of the test plugin against the pretend game. The parts run side by side.
#include "pretend.hpp"
#include "session.hpp"
#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>

using namespace pretend;
using namespace ace::facetest;
using Phase = Job::Phase;
namespace fs = std::filesystem;

namespace {
fs::path root;
std::mutex out;
std::atomic<int> failures{0}, checks{0};
constexpr const char* kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr const char* kStrip = "s_f_x_pg_stripclubdancers_00_face10";
constexpr uint32_t kNineHead = 0xaec9b72f, kNineEyes = 0xf64d90b8, kStripHead = 0xa21ba642, kStripEyes = 0x39c2df7a;

struct Rig {
    std::string name;
    World g;
    std::vector<std::string> log;
    fs::path folder;
    bool hidden = true;
    CheckLimits limits;
    std::unique_ptr<Session> s;
    explicit Rig(std::string n, bool hidden_people = true, CheckLimits l = {}) : name(std::move(n)), folder(root / name), hidden(hidden_people), limits(l)
    {
        fs::remove_all(folder);
        fs::create_directories(folder);
        g.real_pieces(); g.gives_back = false;
        g.eyes_fall = true; // this plugin was made to put them back
        start();
    }
    ~Rig() { s.reset(); std::error_code e; if (!failed) fs::remove_all(folder, e); }
    bool failed = false;
    void start() // also: the game was started again
    {
        s.reset();
        ace::live::Options o;
        o.folder = folder; o.files = "ace-facetest"; o.build = "test"; o.hidden_people = hidden;
        o.log = [this](const std::string& t) { log.push_back(std::to_string(g.now) + " " + t); };
        s = std::make_unique<Session>(g, o, limits);
    }
    void expect(bool good, const std::string& what)
    {
        ++checks;
        if (good) return;
        ++failures;
        if (failed) return; // the first one says enough
        failed = true;
        std::lock_guard l(out);
        std::cout << "FAILED " << name << ": " << what << "\n";
        if (s) std::cout << "   phase " << static_cast<int>(s->job().phase()) << ", says: " << s->view().status << "\n";
        for (std::size_t i = log.size() > 8 ? log.size() - 8 : 0; i < log.size(); ++i) std::cout << "   | " << log[i].substr(0, 150) << "\n";
        std::ofstream f(folder / "log.txt"); for (auto& x : log) f << x << "\n";
    }
    void run(int64_t ms, int64_t step = 33) { for (const int64_t end = g.now + ms; g.now < end;) { g.step(step); s->tick(g.now); } }
    bool until(const std::function<bool()>& p, int64_t ms, int64_t step = 33) { for (const int64_t end = g.now + ms; g.now < end;) { if (p()) return true; run(step, step); } return p(); }
    void settle() { until([&] { return s->idle() && s->game().calm(); }, 60'000, 100); }
    bool logged(const std::string& t) const { return std::any_of(log.begin(), log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
    bool says(const std::string& t) const { const View v = s->view(); if (v.status.find(t) != std::string::npos || v.banner.find(t) != std::string::npos) return true; for (auto& l : v.lines) if (l.text.find(t) != std::string::npos) return true; return false; }
    void press(Action a) { s->press(a); run(33); }
    bool on_body(uint32_t kit) { return std::any_of(g.body().begin(), g.body().end(), [&](Kit k) { return k.id == kit; }); }
    void clean(const std::string& when) // rules that hold whatever happens
    {
        std::string all;
        for (auto& m : g.mistakes) all += "\n   ! " + m;
        expect(g.mistakes.empty(), when + ": the game was treated wrongly" + all);
        // whatever happened and whenever the game saved: no save holds a piece that nobody can see after a restart
        for (auto& x : g.saves_made) for (auto& l : x.defs) for (auto& d : l) for (auto& v : d.vers) if (v.shape && (!v.tex_a || !v.tex_b || !v.material)) return expect(false, when + ": a save holds a piece without its textures");
        expect(g.people_there() == 0, when + ": a hidden person is still there");
    }
    void nothing_left(const std::string& when) // closes the test: every list and request that was ever made must be gone
    {
        s.reset();
        expect(g.script_lists() == 0 && g.open_requests() == 0, when + ": " + std::to_string(g.script_lists()) + " lists and " + std::to_string(g.open_requests()) + " requests never let go");
        clean(when);
    }
    bool stored() { return s->job().phase() == Phase::WaitSave; }
    bool wear(Action a) { press(a); until([&] { return !s->job().busy() || stored() || s->job().phase() == Phase::Ask; }, 400'000); return stored(); }
    void save() { g.start_save(); run(3'000); }
};

std::string hex(uint32_t k) { char t[9]; std::snprintf(t, sizeof t, "%08x", k); return t; }
const char* word(Bad b) { return b == Bad::Silent ? "silent" : b == Bad::Zero ? "0" : b == Bad::One ? "1" : "junk"; }

// ---- parts -----------------------------------------------------------------------------------------------------------
void data()
{
    Rig r("data");
    std::set<std::string> ids;
    std::set<PersonKind> kinds[2];
    for (auto& x : check_list()) {
        const Person* p = find_person(x.who, x.id);
        r.expect(p != nullptr, std::string(x.id) + " is in the people data");
        if (!p) continue;
        kinds[static_cast<int>(x.who)].insert(p->kind);
        r.expect(ids.insert(x.id).second, "twice in the list");
        r.expect(p->model_key != 0, std::string(x.id) + " has a model");
        r.expect(!head_ids(*p).empty(), std::string(x.id) + " has a head");
    }
    r.expect(ids.size() == 23, "23 people");
    r.expect(kinds[0].size() >= 4 && kinds[1].size() >= 3, "every kind is there");
    auto has = [](const char* id, uint32_t head, uint32_t eyes) {
        const auto f = kits(find_person(Who::Lucia, id)->face);
        return std::any_of(f.begin(), f.end(), [&](Kit k) { return k.id == head; }) && std::any_of(f.begin(), f.end(), [&](Kit k) { return k.id == eyes; });
    };
    r.expect(has(kNine, kNineHead, kNineEyes) && has(kStrip, kStripHead, kStripEyes), "the two dancers have the heads and eyes that were asked for");
    r.expect(!find_person(Who::Jason, kNine) && !find_person(Who::Jason, kStrip), "neither dancer fits Jason");
    r.expect(ace::live::record_slots().size() == 31, "31 outfits");
}

void check_faces(const char* name, World::Heads heads, bool hidden, const std::function<void(Rig&)>& set, const std::function<void(Rig&)>& look)
{
    Rig r(name, hidden);
    r.g.heads = heads;
    set(r);
    r.settle();
    const State l = r.g.state(Who::Lucia), j = r.g.state(Who::Jason);
    const KitList body = r.g.body();
    r.press(Action::Check);
    r.expect(r.s->check().running(), "it starts");
    r.expect(r.until([&] { return !r.s->check().running(); }, 3'600'000, 50), "it comes to an end");
    r.run(130'000, 100);
    r.clean("check faces");
    r.expect(r.g.writes == 0, "check faces writes nothing");
    r.expect(r.g.state(Who::Lucia) == l && r.g.state(Who::Jason) == j && r.g.body() == body, "nothing has changed");
    r.expect(r.g.script_lists() == 0 && r.g.open_requests() == 0, "everything is let go");
    r.expect(r.s->check().done() == 23, "everybody was looked at");
    r.expect(r.says("Nothing was changed"), "says that nothing was changed");
    look(r);
}

void put_on_and_undo(const char* name, Action action, uint32_t head, uint32_t eyes, World::Heads heads, bool new_process)
{
    Rig r(name);
    r.g.heads = heads;
    r.settle();
    const State first = r.g.state(Who::Lucia), jason = r.g.state(Who::Jason);
    const KitList body = r.g.body();
    r.expect(r.wear(action), "it is put on and stored");
    r.expect(r.says("Now save the game"), "asks for a save");
    r.expect(r.on_body(head) && r.on_body(eyes), "the face is on the body");
    r.expect(r.g.hair_rows(Who::Lucia).empty(), "the barber row is gone");
    r.save();
    r.expect(r.s->job().phase() == Phase::Done && r.says("The game has saved"), "the save is noticed");
    r.expect(same(r.g.state(Who::Lucia), r.s->job().after()), "what is there is what was planned");
    r.expect(same(r.g.state(Who::Jason), jason), "Jason is as he was");
    r.clean("put on");
    const State after = r.g.state(Who::Lucia);
    // load that save
    const int writes = r.g.writes;
    const auto saved = r.g.last_save;
    if (new_process) r.s.reset();
    r.g.load(saved, new_process);
    if (new_process) r.start();
    r.log.clear();
    r.run(60'000);
    r.expect(r.logged("a save was loaded: watching") && r.logged("second 29, Lucia"), "watches for 30 seconds by itself");
    if (!new_process) r.expect(r.g.writes == writes && r.says("complete from the start"), "nothing was lost, so nothing is written");
    else r.expect(r.g.writes > writes && r.logged("missing from what Ace left: " + hex(eyes)) && r.says("Missing after the load: eyes. Ace put it back."), "the eyes the game lost are put back, and it says so");
    r.expect(r.on_body(head) && r.on_body(eyes), "the person on screen has them too");
    const int repaired = r.g.writes;
    r.expect(same(r.g.state(Who::Lucia), after), "the look is back after the load");
    r.press(Action::Read);
    r.expect(r.g.writes == repaired && r.says("complete"), "reading changes nothing and finds the look complete");
    r.expect(r.says("Everything is in the log"), "everything could be read");
    // undo
    r.expect(r.wear(Action::Undo), "undo is stored");
    r.expect(same_set(r.g.body(), body), "the body is as it was");
    r.run(6'000);
    r.save();
    const State back = r.g.state(Who::Lucia);
    r.expect(same_look(back, first), "every outfit, place and the active outfit are as they were");
    r.expect(back.hair_rows == first.hair_rows, "the barber row is back");
    r.expect(r.s->job().phase() == Phase::Done, "the save of the undo is noticed");
    r.clean("undo");
    r.run(30'000, 100);
    r.press(Action::Undo);
    r.expect(r.says("nothing to undo"), "a second undo has nothing to do");
    r.nothing_left(name);
}

// Seen in the real game: check all faces, then put one on. The check had let go of the pieces a moment before
void after_check()
{
    for (const Action a : {Action::Nine, Action::Strip}) for (const int64_t wait : {33, 5'000, 26'000, 59'500, 70'000}) {
        Rig r("after-check-" + std::to_string(static_cast<int>(a)) + "-" + std::to_string(wait));
        r.settle();
        const State first = r.g.state(Who::Lucia);
        r.press(Action::Check);
        r.expect(r.until([&] { return r.s->idle(); }, 2'000'000, 100), "the check ends");
        r.run(wait);
        r.expect(r.wear(a), "the face goes on after the check");
        r.expect(r.on_body(a == Action::Nine ? kNineHead : kStripHead) && r.on_body(a == Action::Nine ? kNineEyes : kStripEyes), "head and eyes are there");
        r.run(20'000);
        r.expect(r.on_body(a == Action::Nine ? kNineHead : kStripHead) && r.on_body(a == Action::Nine ? kNineEyes : kStripEyes), "head and eyes stay");
        r.save();
        r.expect(r.wear(Action::Undo) && same_look(r.g.state(Who::Lucia), first), "undo");
        r.run(5'000);
        r.nothing_left("after the check");
    }
}

// Loads that lose something, one after the other, and bad moments during the repair
void lost_eyes()
{
    for (const Action a : {Action::Nine, Action::Strip}) for (int how = 0; how < 7; ++how) {
        Rig r("lost-eyes-" + std::to_string(static_cast<int>(a)) + "-" + std::to_string(how));
        const uint32_t eyes = a == Action::Nine ? kNineEyes : kStripEyes, head = a == Action::Nine ? kNineHead : kStripHead;
        r.settle();
        const State first = r.g.state(Who::Lucia);
        r.expect(r.wear(a), "put on");
        r.save();
        const State look = r.g.state(Who::Lucia);
        Saved saved = r.g.last_save;
        for (int again = 0; again < 3; ++again) { // repaired, saved again, restarted: the same every time
            r.s.reset();
            r.g.load(saved, true);
            r.start();
            if (how == 6) r.g.reread_at = -1;                                              // only one load, and all five pieces stay away
            r.until([&] { return r.logged("---- putting back:"); }, 60'000);
            r.expect(r.logged("---- putting back:"), "the repair starts");
            const int writes = r.g.writes;
            if (how == 1) r.g.start_save(6'000);                                           // an autosave right then
            if (how == 2) { r.g.who = Who::Jason; r.run(8'000); r.g.who = Who::Lucia; }     // the other character for a while
            if (how == 3) { r.run(2'500); r.g.load(saved, false); }                         // loaded again in the middle of it
            if (how == 4) { r.press(Action::Undo); r.press(Action::Strip); }                // buttons during the repair do nothing
            if (how == 5) r.g.break_native(n::kApply, Bad::Silent, 0, 1);                  // the game ignores the first try
            r.run(70'000);
            r.expect(r.g.writes > writes || how == 3, "something was written");
            r.expect(same(r.g.state(Who::Lucia), look), "every list is complete");
            r.expect(r.on_body(eyes) && r.on_body(head), "the face on screen is complete");
            r.expect(r.s->view().banner.empty() && r.s->idle(), "no alarm, and it has ended");
            if (how != 2 && how != 3) r.expect(r.says("Ace put it back."), "and says so");
            r.log.clear();
            r.save();
            saved = r.g.last_save;
        }
        r.expect(r.wear(Action::Undo), "undo after all that");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), first), "Lucia is back");
        r.run(5'000);
        r.nothing_left("lost eyes");
    }
}

// Real saves have up to 2,500 rows in each wardrobe. Everything is read in one tick, so the other one must not be walked too.
void big_wardrobe()
{
    Rig r("big-wardrobe");
    r.g.more_rows(2'450);
    r.settle();
    const State first = r.g.state(Who::Lucia);
    int64_t tick = -1; int here = 0, most = 0;
    r.g.watch = [&](uint64_t h) { if (h != n::kGetChild) return; if (tick != r.g.now) { tick = r.g.now; here = 0; } most = std::max(most, ++here); };
    r.expect(r.wear(Action::Nine), "it is put on with a full wardrobe");
    r.save();
    r.expect(r.g.hair_rows(Who::Lucia).empty() && r.s->job().phase() == Phase::Done, "the barber row goes, and the save is noticed");
    r.expect(r.wear(Action::Undo), "undo with a full wardrobe");
    r.run(6'000);
    r.save();
    r.expect(same_look(r.g.state(Who::Lucia), first) && r.g.state(Who::Lucia).hair_rows == first.hair_rows, "everything is as before");
    r.expect(most > 2'400 && most < 8'000, "at most three walks through one wardrobe in a tick, seen " + std::to_string(most));
    r.g.watch = {};
    r.clean("big wardrobe");
}

void chains()
{
    { // one dancer after the other: undo still knows the first look
        Rig r("chain");
        r.settle();
        const State first = r.g.state(Who::Lucia);
        r.expect(r.wear(Action::Nine), "the first dancer");
        r.press(Action::Strip); // while it still waits for the save
        r.expect(r.until([&] { return r.stored() && r.on_body(kStripHead); }, 200'000), "the second one, asked for during the wait");
        r.expect(!r.on_body(kNineHead), "one head only");
        r.expect(r.until([&] { return !r.s->job().busy(); }, 60'000), "the wait ends");
        r.expect(r.says("Not saved yet"), "says it is not saved");
        r.run(5'000);
        r.save();
        r.expect(r.says("The game has saved"), "a late save is noticed too");
        r.expect(r.wear(Action::Undo), "undo");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), first), "undo brings the very first look back");
        r.clean("chain");
    }
    { // Jason
        Rig r("jason");
        r.g.who = Who::Jason;
        r.settle();
        for (Action a : {Action::Nine, Action::Strip}) { r.press(a); r.expect(r.says("only fits Lucia"), "says that she only fits Lucia"); }
        r.press(Action::Undo);
        r.expect(r.says("nothing to undo") && r.g.writes == 0, "nothing to undo for Jason");
        r.clean("jason");
    }
    { // a barber row with rows under it stays
        Rig r("barber");
        r.g.hair_row(Who::Lucia).kids.push_back({9999, 0x1, 0x2, {}});
        r.settle();
        r.expect(r.wear(Action::Nine), "put on");
        r.expect(r.g.hair_rows(Who::Lucia).size() == 1 && r.logged("left alone"), "the barber row is left alone");
        r.expect(r.says("barber"), "the player is told");
        r.expect(r.s->view().banner.empty(), "no alarm");
        r.save();
        r.clean("barber");
    }
    { // a load instead of a save: the test look is gone, and so is the reason for Undo
        Rig r("load-instead");
        r.settle();
        const Saved clean = r.g.last_save;
        const State first = r.g.state(Who::Lucia);
        r.expect(r.wear(Action::Nine), "put on");
        r.g.load(clean, false);
        r.run(60'000);
        r.expect(same(r.g.state(Who::Lucia), first), "the old save is as it was");
        r.press(Action::Undo);
        r.expect(r.says("nothing to undo") || r.says("already on"), "undo sees that this save has the old look");
        r.expect(r.wear(Action::Strip), "the next look can be put on");
        r.save();
        r.expect(r.wear(Action::Undo), "and undone");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), first), "to the look from before");
        r.clean("load instead");
    }
    { // the copy on disk is damaged
        Rig r("damaged");
        r.settle();
        r.expect(r.wear(Action::Nine), "put on");
        r.save();
        { std::ofstream f(r.folder / "ace-facetest-lucia-before.txt", std::ios::app); f << "x"; }
        const int writes = r.g.writes;
        r.press(Action::Undo);
        r.expect(r.says("damaged") && r.g.writes == writes, "a damaged copy is not used");
    }
    { // another shirt after the save: Undo is exact, so it takes that back too, and says so
        Rig r("shirt");
        r.settle();
        const State first = r.g.state(Who::Lucia);
        r.expect(r.wear(Action::Nine), "put on");
        r.save();
        for (KitList* l : {&r.g.record(Who::Lucia, kWornRecord), &r.g.body()}) for (Kit& k : *l) if (k.id == 0x11111111) k.id = 0x99999999;
        r.expect(r.wear(Action::Undo), "undo");
        r.save();
        const State back = r.g.state(Who::Lucia);
        r.expect(same_look(back, first), "everything is as at first, the shirt too");
        r.expect(r.logged("Undo takes that back too") && !r.logged("Put it back anyway"), "the player is told");
        r.nothing_left("shirt");
    }
    { // the game crashes right after the write, but an autosave has caught the new look
        Rig r("crash");
        r.settle();
        const State first = r.g.state(Who::Lucia);
        bool ready = true;
        r.g.watch = [&](uint64_t h) { if (is_write(h) && h != n::kApply) for (const char* f : {"before", "after", "journal"}) ready = ready && fs::exists(r.folder / (f[0] == 'j' ? "ace-facetest-journal.txt" : std::string("ace-facetest-lucia-") + f + ".txt")); };
        r.press(Action::Nine);
        r.until([&] { return r.g.called[n::kCopyToRecord] > 0; }, 200'000);
        r.expect(ready, "everything Undo needs is on disk before the first write");
        r.g.watch = nullptr;
        r.g.start_save();
        const Saved caught = r.g.last_save;
        (void)r.s.release(); // gone without a goodbye
        r.g.load(caught, true);
        r.start();
        r.run(60'000, 66);
        r.expect(r.wear(Action::Undo), "undo after the crash");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), first), "the old look is back");
        r.clean("crash");
    }
    { // blocked beside VANTA
        Rig r("vanta");
        r.s->block("VANTA is on.");
        r.settle();
        for (Action a : {Action::Check, Action::Nine, Action::Undo}) { r.press(a); r.expect(r.says("VANTA is on"), "refuses beside VANTA"); }
        r.expect(r.g.writes == 0, "and changes nothing");
    }
    { // situations in which nothing may be done
        Rig r("situations");
        r.settle();
        auto no = [&](bool& flag, const char* text) { flag = true; r.run(100); r.press(Action::Nine); r.expect(r.says(text) && !r.s->job().busy(), text); flag = false; r.run(200); };
        no(r.g.cutscene, "cutscene"); no(r.g.mission, "mission"); no(r.g.vehicle, "vehicle"); no(r.g.dead, "on your feet"); no(r.g.vise_off, "switched a part of itself off");
        r.g.load(r.g.last_save, false);
        r.until([&] { return r.g.loading; }, 1'000); r.until([&] { return !r.g.loading; }, 10'000);
        r.run(500); r.expect(!r.s->game().ready(Who::Lucia), "not yet half a second after a load");
        r.run(1'500); r.expect(r.s->game().ready(Who::Lucia) && !r.s->game().ready(Who::Jason), "ready after two seconds, for Lucia only");
        r.expect(r.g.writes == 0, "nothing was written");
        r.clean("situations");
    }
}

// Whatever breaks, one of three things must be true: as before, as planned, or a large "Don't save".
void verdict(Rig& r, const State& before, const State& jason, bool leaks, const std::string& what, bool undo = false)
{
    const Phase p = r.s->job().phase();
    const State now = r.g.state(Who::Lucia);
    r.until([&] { return !r.s->game().busy_below(); }, 200'000, 66);
    r.expect(!r.s->job().busy() || p == Phase::Ask, what + ": it ends");
    if (p == Phase::Stopped) r.expect(same_look(now, before), what + ": stopped, so everything is as before");
    if (p == Phase::Done || p == Phase::NotSaved) r.expect(same_look(now, r.s->job().after()) || r.says("changed"), what + ": finished, so everything is as planned");
    if (p == Phase::Broken) r.expect(r.s->view().banner.find("Don't save") != std::string::npos, what + ": broken is shown large");
    if (p == Phase::Idle) r.expect(same(now, before) && r.g.writes == 0, what + ": refused, so nothing was touched");
    r.expect(same(r.g.state(Who::Jason), jason), what + ": Jason is as he was");
    if (leaks && p == Phase::Stopped && !undo && !r.says("If the character looks wrong")) r.expect(r.g.script_lists() == 0 && r.g.open_requests() == 0, what + ": nothing is kept after a stop");
    if (leaks) r.nothing_left(what); else r.clean(what);
}

std::vector<uint64_t> used_natives()
{
    Rig r("used");
    r.g.heads = World::Heads::OnlyOnPeople;
    r.settle();
    r.g.called.clear();
    r.wear(Action::Nine); r.save();
    r.wear(Action::Undo); r.save();
    r.clean("used");
    std::vector<uint64_t> v;
    for (auto& [h, c] : r.g.called) v.push_back(h);
    return v;
}

void faults(const std::vector<uint64_t>& hashes, std::size_t part, std::size_t parts, bool undo)
{
    std::size_t i = 0;
    for (uint64_t h : hashes) for (Bad how : {Bad::Silent, Bad::Zero, Bad::One, Bad::Junk}) for (int kind = 0; kind < 5; ++kind) {
        if (i++ % parts != part) continue;
        char b[80];
        std::snprintf(b, sizeof b, "%s-%016llx-%s-%d", undo ? "undo" : "wear", static_cast<unsigned long long>(h), word(how), kind);
        Rig r(b);
        r.g.heads = kind == 4 ? World::Heads::OnlyOnPeople : World::Heads::InOutfits;
        r.settle();
        const State first = r.g.state(Who::Lucia), jason = r.g.state(Who::Jason);
        State before = first;
        if (undo) { r.wear(Action::Nine); r.save(); before = r.g.state(Who::Lucia); r.run(1'000); r.g.writes = 0; }
        // for good from the start; once; for good from later on; a few in the middle
        if (kind == 0 || kind == 4) r.g.break_native(h, how);
        if (kind == 1) r.g.break_native(h, how, 0, 1);
        if (kind == 2) r.g.break_native(h, how, 40 + static_cast<int>(h % 50));
        if (kind == 3) r.g.break_native(h, how, 3 + static_cast<int>(h % 7), 2);
        r.press(undo ? Action::Undo : Action::Nine);
        r.until([&] { return r.s->job().phase() == Phase::WaitSave || !r.s->job().busy(); }, 400'000, 66);
        r.until([&] { return !r.s->job().busy(); }, 100'000, 100);
        r.g.mend();
        r.run(3'000, 66);
        r.until([&] { return !r.s->game().busy_below(); }, 200'000, 66);
        // a native that says "done" and does nothing can't be seen through when it only lets go of something
        const bool lies = how != Bad::Silent && (h == n::kReleaseList || h == n::kReleaseRequest || h == n::kNewList || h == n::kModelOutfit);
        // a reading native that answers wrong for good can't be seen through either: where nothing is stored, or whether somebody is there
        const bool good_for = kind == 0 || kind == 2 || kind == 4;
        if (good_for && how == Bad::Zero && h == n::kGetStored) continue;
        if (good_for && how != Bad::Silent && (h == n::kSpawnResult || h == n::kExists || h == n::kThread)) { r.expect(r.g.made <= 60, std::string(b) + ": few were made"); continue; }
        verdict(r, before, jason, !lies, b, undo);
    }
}

void check_faults(const std::vector<uint64_t>& hashes, std::size_t part, std::size_t parts)
{
    CheckLimits l;
    l.request = 600; l.main_outfits = l.outfits = 3'000; l.main_hidden = l.hidden = 6'000; l.main_hidden_tries = 3; l.hidden_tries = 1;
    std::size_t i = 0;
    for (uint64_t h : hashes) for (Bad how : {Bad::Silent, Bad::Zero, Bad::One, Bad::Junk}) {
        if (i++ % parts != part) continue;
        char b[80];
        std::snprintf(b, sizeof b, "check-%016llx-%s", static_cast<unsigned long long>(h), word(how));
        Rig r(b, true, l);
        r.g.heads = World::Heads::OnlyOnPeople;
        r.settle();
        const State before = r.g.state(Who::Lucia);
        r.press(Action::Check);
        r.run(1'000);
        r.g.break_native(h, how);
        r.run(60'000, 66);
        r.g.mend();
        r.press(Action::Stop);
        r.run(1'000, 66);
        r.until([&] { return !r.s->game().busy_below(); }, 200'000, 66);
        r.expect(r.g.writes == 0 && r.g.state(Who::Lucia) == before, std::string(b) + ": writes nothing");
        const bool lies = how != Bad::Silent && (h == n::kReleaseList || h == n::kReleaseRequest || h == n::kNewList || h == n::kModelOutfit);
        if (how != Bad::Silent && (h == n::kSpawnResult || h == n::kExists || h == n::kThread)) continue;
        if (!lies) r.expect(r.g.script_lists() == 0 && r.g.open_requests() == 0, std::string(b) + ": nothing leaks");
        r.clean(b);
    }
}

// something happens at every moment of a job: a save is loaded, the character changes, the game saves, the test is stopped
enum class Event { Load, Switch, Jump, Save, Stop, Clothes };
void events(Event e, const char* name, World::Heads heads, int64_t every, int64_t from, bool undo)
{
    for (int64_t at = from;; at += every) {
        Rig r(std::string(name) + "-" + std::to_string(at));
        r.g.heads = heads;
        r.settle();
        const Saved clean = r.g.last_save;
        if (undo) { r.wear(Action::Nine); r.save(); r.run(1'000); }
        const Saved now = r.g.save();
        const State before = r.g.state(Who::Lucia), jason = r.g.state(Who::Jason);
        r.g.writes = 0;
        r.press(undo ? Action::Undo : Action::Nine);
        const int64_t start = r.g.now;
        r.until([&] { return r.g.now - start >= at || r.stored(); }, at + 1);
        const bool last = r.stored();
        const std::string what = r.name;
        switch (e) {
        case Event::Load: {
            r.g.load(now, false);
            const int writes = r.g.writes;
            r.run(90'000, 66);
            r.expect(r.g.writes == writes || r.says("Missing after the load: eyes. Ace put it back."), what + ": nothing but lost eyes is written into a save that was just loaded");
            r.expect(same_look(r.g.state(Who::Lucia), before), what + ": the loaded save is as it was");
            r.expect(!r.s->job().busy() && r.s->view().banner.empty(), what + ": it has ended, without an alarm");
            r.nothing_left(what);
            break;
        }
        case Event::Switch: case Event::Jump: { // with and without the game saying that it is switching
            r.g.play(Who::Jason, e == Event::Switch);
            const int writes = r.g.writes;
            r.run(5'000);
            r.expect(r.g.writes == writes || r.s->job().phase() == Phase::PutBack, what + ": nothing is written while Jason is played");
            r.expect(same(r.g.state(Who::Jason), jason), what + ": Jason is as he was");
            r.g.play(Who::Lucia, e == Event::Switch);
            r.until([&] { return !r.s->job().busy(); }, 120'000, 66);
            if (r.s->job().phase() == Phase::Stopped) r.expect(!r.on_body(undo ? 0u : kNineHead), what + ": the old face is on the body");
            verdict(r, before, jason, true, what, undo);
            break;
        }
        case Event::Save: {
            r.g.start_save(1'000);
            r.until([&] { return !r.s->job().busy(); }, 120'000, 66);
            verdict(r, before, jason, true, what, undo);
            // the save that fell into it holds one of the two looks, never half of one
            const auto& s = r.g.saves_made.back();
            const bool old_look = s.records[0].at(kBaseLook) == now.records[0].at(kBaseLook) && s.places[0] == now.places[0];
            const bool new_look = s.records[0].at(kBaseLook) == r.g.state(Who::Lucia).find(kBaseLook)->kits;
            r.expect(old_look || new_look, what + ": the save is not half and half");
            break;
        }
        case Event::Stop: {
            r.press(Action::Stop);
            r.until([&] { return !r.s->job().busy(); }, 120'000, 66);
            verdict(r, before, jason, true, what, undo);
            break;
        }
        case Event::Clothes: { // the player changes clothes in between
            r.g.record(Who::Lucia, kWornRecord).push_back({0x99999999});
            r.until([&] { return !r.s->job().busy(); }, 120'000, 66);
            const auto& w = r.g.record(Who::Lucia, kWornRecord);
            r.expect(std::any_of(w.begin(), w.end(), [](Kit k) { return k.id == 0x99999999; }), what + ": the new clothes stay");
            r.clean(what);
            break;
        }
        }
        if (last) return;
    }
}

// Reading is all or nothing: whichever single call fails, the answer is "can't be read" or the whole truth.
void reads()
{
    Rig r("reads");
    r.settle();
    auto& l = r.s->game();
    State truth;
    r.expect(l.read_state(Who::Lucia, truth), "reads");
    r.expect(same(truth, r.g.state(Who::Lucia)) && truth.hair_rows == r.g.hair_rows(Who::Lucia), "the truth");
    const auto has = [](const std::vector<uint32_t>& v, uint32_t k) { return std::find(v.begin(), v.end(), k) != v.end(); };
    r.expect(has(truth.carried, 0x66666666) && has(truth.carried, 0x77777777) && has(truth.carried, 0x88888888), "glasses, her hat and his hat are carried");
    r.expect(has(truth.other_uses, 0x11111111) && has(truth.other_uses, 0x44444444), "every outfit of Jason counts");
    r.run(6'000); // so that the wardrobe is walked again
    r.g.called.clear();
    State s;
    l.read_state(Who::Lucia, s);
    const auto used = r.g.called;
    r.expect(used.size() >= 8, "all the reading natives");
    int told = 0;
    for (auto& [h, count] : used) for (int i = 0; i < count; ++i) {
        r.run(5'100, 1'700);
        r.g.break_native(h, Bad::Silent, i, 1);
        State x;
        const bool good = l.read_state(Who::Lucia, x);
        r.g.mend();
        told += !good;
        if (good && x != truth) { char b[64]; std::snprintf(b, sizeof b, "call %d of %016llx failed and nobody noticed", i, static_cast<unsigned long long>(h)); r.expect(false, b); }
        KitList body;
        r.g.break_native(h, Bad::Silent, i % 40, 1);
        if (l.read_body(body)) r.expect(body == r.g.body(), "a body with something missing");
        r.g.mend();
    }
    r.expect(told > 200, "failures were noticed");
    r.nothing_left("reads");
}
// single calls that a job makes only rarely
void lists()
{
    Rig r("lists");
    r.settle();
    auto& l = r.s->game();
    const KitList some{{0x12341234}, {0x56785678, 0x1e2f0834}};
    const KitList refused{{0x12341234}, {0xdeadbeef}};
    auto now = [&](uint32_t slot) { return r.g.state(Who::Lucia).find(slot)->kits; };
    // an outfit without a list takes ours over and says no: it is written, and the list is not ours any more
    r.expect(l.write_record(Who::Lucia, 0x1116fccb, some) && now(0x1116fccb) == some, "written into an outfit without a list");
    r.expect(r.g.script_lists() == 0, "no list left over");
    // the same, but nobody can say whether it was taken over: decided later
    r.g.watch = [&](uint64_t h) { if (h == n::kCopyToRecord) r.g.break_native(n::kRecordHandle, Bad::Silent, 0, 200); };
    l.write_record(Who::Lucia, 0x1d58649e, some);
    l.write_record(Who::Lucia, 0xfefd631d, some);
    r.g.watch = nullptr;
    r.run(9'000);
    r.g.mend();
    r.run(1'000);
    r.expect(now(0x1d58649e) == some && now(0xfefd631d) == some && r.g.script_lists() == 0, "an unsure list is settled later");
    // a refused piece: nothing is written, nothing is left
    r.expect(!l.write_record(Who::Lucia, 0xfefd631d, refused) && now(0xfefd631d) == some, "a refused piece stops the write");
    r.expect(l.prepare_body(refused) == 0 && l.prepare_body({}) == 0, "and the dressing");
    r.expect(r.g.script_lists() == 0, "without a list left over");
    // empty: taken out one by one
    r.expect(l.write_record(Who::Lucia, 0xfefd631d, {}) && now(0xfefd631d).empty(), "an outfit can be emptied");
    // people and places nobody may ask for
    static const Person stranger = own_look(Who::Lucia);
    r.expect(l.ask(stranger, {1, false}) == 0 && l.ask(stranger, {0, true}) == 0, "nobody outside Ace's list is ever loaded");
    r.expect(!l.store(Who::Lucia, 23, 0x12341234) && !l.store(Who::Lucia, -1, 0x12341234), "there is no place 23");
    r.g.record(Who::Jason, kBaseLook).clear();
    State s;
    r.expect(!l.read_state(Who::Lucia, s), "Jason without a look: not loaded yet, so not readable");
    r.nothing_left("lists");
}
// a saved outfit is on: its clothes are copied first
void saved_outfit()
{
    Rig r("saved-outfit");
    r.g.wear_outfit(Who::Lucia, 0xfefd631d);
    r.settle();
    const State first = r.g.state(Who::Lucia);
    r.expect(r.wear(Action::Nine), "put on");
    r.expect(r.on_body(kNineHead), "the face is there");
    r.save();
    r.expect(r.g.state(Who::Lucia).find(0xfefd631d)->kits == first.find(0xfefd631d)->kits, "the saved outfit itself is not touched");
    r.expect(r.wear(Action::Undo), "undo");
    r.save();
    r.expect(same_look(r.g.state(Who::Lucia), first), "all as before, the saved outfit is on again");
    r.nothing_left("saved outfit");
}

// From the n-th writing call on, the game does not answer any more: for a moment, for the rest of that tick, or for good.
void cut_off(bool undo, int how)
{
    for (int at = 0;; ++at) {
        const std::string what = std::string(undo ? "undo" : "wear") + "-cut-" + std::to_string(how) + "-" + std::to_string(at);
        Rig r(what);
        r.settle();
        if (undo) { r.wear(Action::Nine); r.save(); r.run(1'000); }
        const State before = r.g.state(Who::Lucia), jason = r.g.state(Who::Jason);
        const Saved kept = r.g.save();
        int writes = 0;
        bool cut = false;
        r.g.watch = [&](uint64_t h) {
            if (!is_write(h) || writes++ != at) return;
            cut = true;
            if (how == 0) r.g.break_native(h, Bad::Silent, 0, 1);
            if (how == 1) r.g.break_native(h, Bad::Zero, 0, 2);
            if (how == 2) r.g.break_native(h, Bad::Silent);
            if (how == 3) r.g.break_native(n::kGetStored, Bad::Silent);
            if (how == 4) r.g.break_native(n::kRecordHandle, Bad::Silent, 0, 40);
            if (how == 5) r.g.break_native(n::kListItem, Bad::Silent);
            if (how == 6) r.g.start_save(700); // an autosave falls right into it
        };
        r.press(undo ? Action::Undo : Action::Nine);
        r.until([&] { return !r.s->job().busy(); }, 400'000, 66);
        r.run(3'000);
        r.g.mend();
        r.run(3'000);
        if (how == 6) r.g.mistakes.clear(); // the save began in the middle of Ace's tick: nobody could have known
        if (r.s->job().phase() == Phase::Broken) {
            r.expect(r.says("Don't save"), what + ": large");
            r.g.load(kept, false);
            r.run(60'000, 66);
            r.expect(same_look(r.g.state(Who::Lucia), before) && r.s->view().banner.empty(), what + ": loading the last save mends it");
            r.nothing_left(what);
        } else verdict(r, before, jason, true, what, undo);
        if (!cut) return;
    }
}

void odd_ones()
{
    { Rig r("never-loads"); r.g.never_loads = true; r.settle(); const State b = r.g.state(Who::Lucia), j = r.g.state(Who::Jason);
      r.press(Action::Nine); r.until([&] { return !r.s->job().busy(); }, 400'000, 66); r.run(130'000, 100);
      r.expect(r.s->job().phase() == Phase::Stopped && r.says("Couldn't load") && r.g.writes == 0, "a model that never loads: says so, nothing written"); verdict(r, b, j, true, "never loads"); }
    { Rig r("nowhere"); r.g.heads = World::Heads::Nowhere; r.settle(); const State b = r.g.state(Who::Lucia), j = r.g.state(Who::Jason);
      r.press(Action::Nine); r.until([&] { return !r.s->job().busy(); }, 400'000, 66); r.run(60'000, 100);
      r.expect(r.says("Couldn't load") && r.g.writes == 0 && r.g.made > 0, "no outfit and no hidden person brings the face"); verdict(r, b, j, true, "nowhere"); }
    { Rig r("stubborn"); r.g.heads = World::Heads::OnlyOnPeople; r.g.delete_tries = 1'000'000; r.settle();
      r.wear(Action::Nine); r.run(60'000, 66); r.expect(r.g.mistakes.empty(), "a person who will not go: nothing forbidden is called" + (r.g.mistakes.empty() ? "" : ": " + r.g.mistakes[0]));
      r.expect(r.g.made == 1 && r.s->game().left_behind() == 1 && !r.s->game().hidden_allowed(), "it is counted, and no more are made"); }
    { Rig r("second-try"); r.g.heads = World::Heads::OnlyOnPeople; r.g.delete_tries = 3; r.settle();
      r.expect(r.wear(Action::Nine), "refused twice, then removed"); r.run(20'000, 66); r.clean("second try"); r.expect(r.g.deleted == r.g.made && r.s->game().left_behind() == 0, "all of them went"); }
    for (uint64_t h : {n::kExists, n::kDeletePed}) { // a call that crashes inside VISE's guard is not repeated for ever
        Rig r(h == n::kExists ? "crash-exists" : "crash-delete"); r.g.heads = World::Heads::OnlyOnPeople; r.settle(); r.press(Action::Nine);
        r.until([&] { return r.g.people_there() > 0; }, 100'000);
        const int before = r.g.called[h];
        r.g.break_native(h, Bad::Silent);
        r.until([&] { return r.g.people_there() == 0; }, 60'000, 16);
        r.expect(r.g.called[h] - before <= 3, "called " + std::to_string(r.g.called[h] - before) + " times"); r.clean("crashing call");
    }
    { // the script that made the person never has a turn again
        Rig r("thread-gone"); r.g.heads = World::Heads::OnlyOnPeople; r.settle(); r.press(Action::Nine);
        r.until([&] { return r.g.people_there() > 0; }, 100'000);
        r.g.threads = {29, 35}; r.run(60'000, 66);
        r.clean("its thread is gone"); r.expect(r.g.deleted == r.g.made && r.logged("removed without their own script"), "removed by the call that needs no owner");
    }
    { Rig r("no-people"); r.g.heads = World::Heads::OnlyOnPeople; r.g.can_make_people = false; r.settle(); r.press(Action::Nine); r.until([&] { return !r.s->job().busy(); }, 400'000, 66);
      r.expect(r.says("Couldn't load") && r.g.writes == 0, "no hidden person can be made"); r.clean("no people"); }
    { Rig r("list-off"); r.g.list_unreadable = true; r.settle(); r.expect(r.wear(Action::Nine), "outfit list unreadable: hidden people do it"); r.clean("list off"); }
    { // who only brings clothes (swap::only_wearers) is never made as a hidden person: the game is only asked for their outfits
        Rig r("only-clothes"); r.settle();
        const auto hides = [&](const Person& p) { const auto w = r.s->game().ways(p); return std::any_of(w.begin(), w.end(), [](const auto& x) { return x.hidden; }); };
        const auto known = std::find_if(people().begin(), people().end(), [](const Person& p) { return p.model_key != 0; });
        int wrong = 0;
        for (const Person& p : ace::swap::only_wearers()) wrong += hides(p) || r.s->game().ways(p).empty() || r.s->game().ask(p, {0, true}) != 0;
        r.expect(ace::swap::only_wearers().size() > 200 && !wrong && hides(*known) && r.g.made == 0, "nobody of those who only bring clothes is ever made (" + std::to_string(wrong) + " wrong)"); r.clean("only clothes");
    }
    { // a load while a hidden person is there
        for (int64_t at = 0; at < 4'000; at += 200) {
            Rig r("hidden-load-" + std::to_string(at)); r.g.heads = World::Heads::OnlyOnPeople; r.settle(); r.press(Action::Nine);
            r.until([&] { return r.g.people_there() > 0; }, 100'000); r.run(at); r.g.load(r.g.save(), false); r.run(60'000, 66); r.clean("load with a hidden person"); r.expect(r.g.writes == 0 || !r.s->job().busy(), "ended");
        }
    }
    { // the person is ready in the very moment a save is loaded: VISE still names them, but they are gone
        Rig r("ready-at-load"); r.g.heads = World::Heads::OnlyOnPeople; r.settle(); r.press(Action::Nine);
        r.until([&] { return r.g.people_there() > 0; }, 100'000);
        for (const int made = r.g.made; r.g.made == made;) r.g.step(16);
        r.g.load(r.g.save(), false); r.run(60'000, 16); r.clean("ready at the load");
    }
    { // something else disappears from the wardrobe with the barber row
        Rig r("row-lost"); r.settle();
        r.press(Action::Nine);
        r.until([&] { return r.g.hair_rows(Who::Lucia).empty(); }, 200'000);
        r.expect(r.g.hair_rows(Who::Lucia).empty(), "the barber row went");
        r.expect(r.s->view().banner.empty(), "all others are there: no alarm");
        r.clean("row");
    }
    {
        Rig r("row-eaten"); r.g.eats_row = true; r.settle();
        const Saved good = r.g.last_save;
        r.press(Action::Nine);
        r.until([&] { return !r.s->job().busy(); }, 200'000);
        r.expect(r.s->view().banner.find("Don't save") != std::string::npos, "another row went along: a large Don't save");
        r.run(60'000, 66);
        r.expect(!r.s->view().banner.empty(), "and it stays");
        const int writes = r.g.writes;
        r.press(Action::Undo); r.run(5'000); r.press(Action::Strip); r.run(5'000);
        r.expect(r.g.writes == writes && r.says("Don't save"), "nothing else can be done until a save is loaded");
        r.g.load(good, false); r.run(60'000, 66);
        r.expect(r.s->view().banner.empty(), "after loading it is gone");
        r.expect(r.wear(Action::Nine), "and the test can go on");
    }
    { // the copy
        const fs::path p = root / "copy-test.txt";
        Rig r("copy"); r.settle(); State s; KitList body;
        r.expect(r.s->game().read_state(Who::Lucia, s) && r.s->game().read_body(body), "read");
        r.expect(!s.carried.empty() && !s.other_uses.empty(), "what is carried and what Jason uses is filled in");
        s.carried.clear(); s.other_uses.clear(); // about the moment: not in the copy
        r.expect(ace::live::save_look(p, {s, body}), "written");
        const auto back = ace::live::load_look(p);
        r.expect(back && back->state == s && back->body == body, "a copy reads back exactly as it was");
        std::string text; { std::ifstream f(p, std::ios::binary); text.assign(std::istreambuf_iterator<char>(f), {}); }
        bool never = true;
        for (std::size_t i = 0; i < text.size(); i += 7) { std::string t = text; t[i] = t[i] == '1' ? '2' : '1'; if (t == text) continue; { std::ofstream f(p, std::ios::binary); f << t; } if (const auto x = ace::live::load_look(p); x && !(x->state == s && x->body == body)) never = false; }
        r.expect(never, "a changed copy is never taken for a good one");
        for (std::size_t cut = 0; cut < text.size(); cut += 31) { { std::ofstream f(p, std::ios::binary); f << text.substr(0, cut); } if (ace::live::load_look(p)) never = false; }
        r.expect(never, "a cut off copy is never taken for a good one");
        fs::remove(p);
    }
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    root = argv[1];
    const std::string only = argc > 2 ? argv[2] : "";
    const auto start = std::chrono::steady_clock::now();
    std::vector<std::pair<std::string, std::function<void()>>> parts;
    using R = Checker::Result;
    auto count_of = [](Rig& r, int w) { int c = 0; for (auto& x : r.s->check().results()) c += static_cast<int>(x.what) == w; return c; };
    parts.push_back({"data", data});
    parts.push_back({"check-outfits", [=] { check_faces("check-outfits", World::Heads::InOutfits, true, [](Rig&) {}, [=](Rig& r) {
        r.expect(count_of(r, R::Loads) == 23 && r.g.made == 0, "every face loads with an outfit, nobody is made");
        r.expect(r.logged(std::string("RESULT ") + kNine + " LOADS head with outfit"), "the log says which outfit brought the head");
        r.expect(r.logged("; heads of others:"), "and whose heads the other outfits brought"); }); }});
    parts.push_back({"check-people", [=] { check_faces("check-people", World::Heads::OnlyOnPeople, true, [](Rig&) {}, [=](Rig& r) {
        r.expect(r.g.made > 0 && r.g.deleted == r.g.made, "hidden people are made, and all of them are removed");
        r.expect(r.logged(std::string("RESULT ") + kNine + " LOADS head with hidden person"), "a hidden person brought the head"); }); }});
    parts.push_back({"check-nowhere", [=] { check_faces("check-nowhere", World::Heads::Nowhere, true, [](Rig&) {}, [=](Rig& r) { r.expect(count_of(r, R::No) == 23 && r.g.deleted == r.g.made, "no face, and it says so"); }); }});
    parts.push_back({"check-no-hidden", [=] { check_faces("check-no-hidden", World::Heads::OnlyOnPeople, false, [](Rig&) {}, [=](Rig& r) { r.expect(r.g.made == 0 && count_of(r, R::No) == 23, "hidden people off: none is made"); }); }});
    parts.push_back({"check-never", [=] { check_faces("check-never", World::Heads::InOutfits, true, [](Rig& r) { r.g.never_loads = true; }, [=](Rig& r) { r.expect(count_of(r, R::No) == 23, "nothing ever loads"); }); }});
    parts.push_back({"check-list-off", [=] { check_faces("check-list-off", World::Heads::InOutfits, true, [](Rig& r) { r.g.list_unreadable = true; }, [=](Rig& r) { r.expect(r.logged("outfits can't be read"), "the log says that the list can't be read"); }); }});
    parts.push_back({"nine", [] { put_on_and_undo("nine", Action::Nine, kNineHead, kNineEyes, World::Heads::InOutfits, true); }});
    parts.push_back({"strip", [] { put_on_and_undo("strip", Action::Strip, kStripHead, kStripEyes, World::Heads::InOutfits, true); }});
    parts.push_back({"nine-hidden", [] { put_on_and_undo("nine-hidden", Action::Nine, kNineHead, kNineEyes, World::Heads::OnlyOnPeople, true); }});
    parts.push_back({"strip-hidden", [] { put_on_and_undo("strip-hidden", Action::Strip, kStripHead, kStripEyes, World::Heads::OnlyOnPeople, false); }});
    parts.push_back({"big-wardrobe", big_wardrobe});
    parts.push_back({"after-check", after_check});
    parts.push_back({"lost-eyes", lost_eyes});
    parts.push_back({"chains", chains});
    parts.push_back({"odd", odd_ones});
    parts.push_back({"reads", reads});
    parts.push_back({"lists", lists});
    parts.push_back({"saved-outfit", saved_outfit});
    for (bool undo : {false, true}) {
        const std::string u = undo ? "undo-" : "";
        const auto add = [&](Event e, const char* n, int64_t every) { const std::string name = u + n; parts.push_back({name, [=] { events(e, name.c_str(), World::Heads::InOutfits, every, 0, undo); }}); };
        add(Event::Load, "load", 100); add(Event::Switch, "switch", 100); add(Event::Jump, "jump", 100); add(Event::Save, "save", 66); add(Event::Stop, "stop", 100); add(Event::Clothes, "clothes", 100);
    }
    parts.push_back({"switch-hidden", [] { events(Event::Switch, "switch-hidden", World::Heads::OnlyOnPeople, 1'700, 300, false); }});
    parts.push_back({"stop-hidden", [] { events(Event::Stop, "stop-hidden", World::Heads::OnlyOnPeople, 1'300, 500, false); }});
    for (int how = 0; how < 7; ++how) for (bool undo : {false, true}) parts.push_back({(undo ? "undo-cut-" : "cut-") + std::to_string(how), [=] { cut_off(undo, how); }});
    std::vector<uint64_t> hashes;
    try { hashes = used_natives(); } catch (const std::exception& e) { std::cout << "FAILED: " << e.what() << std::endl; return 1; }
    for (std::size_t i = 0; i < 12; ++i) for (bool undo : {false, true}) parts.push_back({(undo ? "undo-fault-" : "fault-") + std::to_string(i), [=] { faults(hashes, i, 12, undo); }});
    for (std::size_t i = 0; i < 6; ++i) parts.push_back({"check-fault-" + std::to_string(i), [=] { check_faults(hashes, i, 6); }});

    std::atomic<std::size_t> next{0};
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < std::max(4u, std::thread::hardware_concurrency()); ++t) threads.emplace_back([&] {
        for (std::size_t i; (i = next++) < parts.size();) if (only.empty() || parts[i].first.starts_with(only)) {
            const auto from = std::chrono::steady_clock::now();
            const int bad = failures;
            try { parts[i].second(); } catch (const std::exception& e) { std::lock_guard l(out); ++failures; std::cout << "FAILED " << parts[i].first << ": stopped with " << e.what() << std::endl; }
            std::lock_guard l(out);
            if (!only.empty() || failures != bad) std::cout << parts[i].first << ": " << std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() << " s\n";
        }
    });
    for (auto& t : threads) t.join();
    std::cout << parts.size() << " parts, " << hashes.size() << " natives broken in turn, " << checks << " checks, " << failures << " failures, "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return failures != 0;
}
