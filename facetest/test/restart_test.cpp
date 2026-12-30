// Does a look survive "save, close the game, start it again", also when nobody repairs anything? The pretend game saves
// pieces the way the real one does: without what they take from their templates.
// ACE_OLD: only the first part, for the code from before the fix (see "story").
#include "pretend.hpp"
#include "session.hpp"
#include <atomic>
#include <fstream>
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
struct Dancer { Action action; const char* id; uint32_t head, eyes; };
constexpr Dancer kNine{Action::Nine, "s_f_y_aa_dancernine1nine_00_face5", 0xaec9b72f, 0xf64d90b8}, kStrip{Action::Strip, "s_f_x_pg_stripclubdancers_00_face10", 0xa21ba642, 0x39c2df7a};
std::string hex(uint64_t k) { char t[20]; std::snprintf(t, sizeof t, "%08llx", static_cast<unsigned long long>(k)); return t; }

// the rule from the data, on its own: not Ace's code
bool drawable(const Def& d) { for (auto& v : d.vers) if (v.shape && (!v.tex_a || !v.tex_b || !v.material)) return false; return !d.vers.empty(); }
bool layered(const Def& d) { return std::all_of(d.vers.begin(), d.vers.end(), [](auto& v) { return v.layer != 0; }); }
Def saved_def(const Saved& s, uint32_t kit) { for (auto& l : s.defs) for (auto& d : l) if (d.id == kit) return d; return {}; }

struct Rig {
    std::string name;
    World g;
    std::vector<std::string> log;
    fs::path folder;
    std::unique_ptr<Session> s;
    bool failed = false;
    explicit Rig(std::string n) : name(std::move(n)), folder(root / name)
    {
        fs::remove_all(folder); fs::create_directories(folder);
        g.real_pieces(); g.gives_back = false; g.eyes_fall = false; // only what can't be drawn gets lost
        start();
    }
    ~Rig() { s.reset(); std::error_code e; if (!failed) fs::remove_all(folder, e); }
    void start()
    {
        s.reset();
        ace::live::Options o;
        o.folder = folder; o.files = "ace-facetest"; o.build = "test"; o.hidden_people = true;
        o.log = [this](const std::string& t) { log.push_back(std::to_string(g.now) + " " + t); };
        s = std::make_unique<Session>(g, o);
    }
    void expect(bool good, const std::string& what)
    {
        ++checks;
        if (good) return;
        ++failures;
        std::lock_guard l(out);
#ifndef ACE_OLD
        if (failed) return;
#endif
        failed = true;
        std::cout << "FAILED " << name << ": " << what << "\n";
        if (s) { const View v = s->view(); std::cout << "   says: " << v.status; for (auto& x : v.lines) std::cout << " | " << x.text; std::cout << (v.banner.empty() ? "" : " | DON'T SAVE: " + v.banner) << "\n"; }
#ifndef ACE_OLD
        for (std::size_t i = log.size() > 10 ? log.size() - 10 : 0; i < log.size(); ++i) std::cout << "   | " << log[i].substr(0, 200) << "\n";
#endif
        std::ofstream f(folder / "log.txt"); for (auto& x : log) f << x << "\n";
    }
    void run(int64_t ms, int64_t step = 33) { for (const int64_t end = g.now + ms; g.now < end;) { g.step(step); if (s) s->tick(g.now); } }
    bool until(const std::function<bool()>& p, int64_t ms, int64_t step = 33) { for (const int64_t end = g.now + ms; g.now < end;) { if (p()) return true; run(step, step); } return p(); }
    void settle() { until([&] { return s->idle() && s->game().calm(); }, 120'000, 100); }
    bool logged(const std::string& t) const { return std::any_of(log.begin(), log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
    bool says(const std::string& t) const { const View v = s->view(); if (v.status.find(t) != std::string::npos || v.banner.find(t) != std::string::npos) return true; for (auto& l : v.lines) if (l.text.find(t) != std::string::npos) return true; return false; }
    bool on_body(uint32_t kit) { return std::any_of(g.body().begin(), g.body().end(), [&](Kit k) { return k.id == kit; }); }
    bool wear(Action a) { s->press(a); run(33); until([&] { return !s->job().busy() || s->job().phase() == Phase::WaitSave; }, 400'000); return s->job().phase() == Phase::WaitSave; }
    Saved save() { g.start_save(); run(3'000); return g.last_save; }
    void restart(const Saved& x, bool with_ace) { s.reset(); g.load(x, true); if (with_ace) start(); }
    void change_clothes() { g.body() = g.record(g.who, kBaseLook); for (Kit k : g.record(g.who, kWornRecord)) g.body().push_back(k); std::erase_if(g.body(), [&](Kit k) { return !g.draws(k.id); }); }
    void clean(const std::string& when) { std::string all; for (auto& m : g.mistakes) all += "\n   ! " + m; expect(g.mistakes.empty(), when + ": the game was treated wrongly" + all); }
};

// Seen in the real game: dancer on, save, close, start, look, change the outfit.
void story(const Dancer& d, bool with_ace)
{
    Rig r(std::string("story-") + (d.action == Action::Strip ? "strip" : "nine") + (with_ace ? "-with-ace" : "-nobody-repairs"));
    r.settle();
    const State first = r.g.state(Who::Lucia);
    r.expect(r.wear(d.action) && r.on_body(d.eyes), "the dancer is on, eyes too");
    const Saved saved = r.save();
    const Def eyes = saved_def(saved, d.eyes), head = saved_def(saved, d.head);
    r.expect(eyes.id && drawable(eyes) && layered(eyes), "the eyes in the save have their textures, material and layer");
    r.expect(head.id && drawable(head) && layered(head), "so has the head");
    r.expect(eyes.link == 0, "the save has no template link");
    r.restart(saved, with_ace);
    r.run(60'000);
    r.expect(r.on_body(d.head), "after the restart the head is there");
    r.expect(r.on_body(d.eyes), "after the restart the eyes are there");
    r.change_clothes();
    r.expect(r.on_body(d.eyes), "and after a change of clothes");
    if (with_ace) {
        r.expect(r.on_body(d.eyes) || !r.says("put it back"), "Ace never says that it put back what is not there");
        const Saved again = r.save();
        r.expect(drawable(saved_def(again, d.eyes)), "the next save is complete too");
        r.expect(r.wear(Action::Undo), "undo");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), first), "Lucia is back");
    }
    r.clean("story");
}

#ifndef ACE_OLD
// Minutes go by before she saves, and a template leaves the game and comes back as it was
void template_comes_back(bool in_time)
{
    Rig r(std::string("template-comes-back") + (in_time ? "" : "-while-saving"));
    r.settle();
    r.expect(r.wear(Action::Strip), "on");
    r.run(20'000);
    if (!in_time) r.g.start_save(3'000); // Ace never writes during a save: the next one is complete again
    r.g.templates_come_back();
    r.run(5'000);
    r.expect(r.logged("once more: a template had come back without them"), "it is noticed");
    const Saved x = r.save();
    r.expect(drawable(saved_def(x, kStrip.eyes)) && layered(saved_def(x, kStrip.eyes)), "the save is complete");
    r.expect(r.wear(Action::Undo), "undo");
    const int before = r.g.memory_writes;
    r.g.templates_come_back(); r.run(5'000);
    r.expect(r.g.memory_writes == before, "after Undo nobody touches the templates any more");
    r.clean("template comes back");
}
// the same save as the old Ace left it: only what the piece itself has
Saved as_before_the_fix(Saved s, const std::vector<uint32_t>& kits)
{
    for (auto& l : s.defs) for (auto& d : l) if (std::find(kits.begin(), kits.end(), d.id) != kits.end()) { Ver& v = d.vers.at(0); v.tex_a = v.tex_b = v.material = 0; v.layer = 0; }
    return s;
}
bool all_drawable(const Saved& s) { for (auto& l : s.defs) for (auto& d : l) if (d.id && !drawable(d)) return false; return true; }

// A save from before the fix is loaded. how: what gets in the way. forgets: the game lets go of the broken copy when its place
// is emptied. The program reads as if it does not after a start, so both have to end well
enum class Way { Nothing, Autosave, Switch, LoadAgain, Buttons, DressRefused, Pinned, Nobody, NoStore, Late };
void old_save(const Dancer& d, bool head_too, Way how, bool forgets)
{
    Rig r("old-save-" + hex(d.eyes) + (head_too ? "-head-" : "-") + std::to_string(static_cast<int>(how)) + (forgets ? "-forgets" : ""));
    r.g.gives_back = forgets;
    r.settle();
    const State first = r.g.state(Who::Lucia);
    r.expect(r.wear(d.action), "on");
    const Saved good = r.save();
    const State look = r.g.state(Who::Lucia);
    std::vector<uint32_t> bad{d.eyes};
    if (head_too) bad.push_back(d.head);
    const Saved broken = as_before_the_fix(good, bad);
    if (how == Way::Nobody) r.g.heads = World::Heads::Nowhere;
    if (how == Way::Nobody) r.g.never_loads = true;
    r.restart(broken, true);
    r.run(5'000);
    if (how == Way::Pinned) r.g.pinned = {bad.begin(), bad.end()};
    r.expect(!r.on_body(d.eyes), "nothing to see before the repair");
    r.expect(r.logged("NOT COMPLETE"), "it is found and named in the log");
    if (how == Way::DressRefused) r.g.break_native(n::kApply, Bad::Silent);
    if (how == Way::NoStore) r.g.break_native(n::kStore, Bad::Silent);
    r.until([&] { return r.logged("---- putting back:"); }, 60'000);
    r.expect(r.logged("---- putting back:"), "the repair starts");
    if (how == Way::Autosave) r.g.start_save(4'000);
    if (how == Way::Switch) { r.run(1'500); r.g.play(Who::Jason); r.run(6'000); r.g.play(Who::Lucia); }
    if (how == Way::LoadAgain) { r.run(400); r.g.load(broken, false); }
    if (how == Way::Buttons) { r.s->press(Action::Undo); r.run(500); r.s->press(Action::Nine); r.run(500); }
    if (how == Way::Late) { r.run(1'200); r.g.mission = true; r.run(20'000); r.g.mission = false; }
    r.run(1'000);
    r.until([&] { return r.s->idle(); }, 300'000);
    r.g.mend();
    r.expect(r.s->idle(), "it ends");
    const bool mended = r.on_body(d.eyes);
    if (how == Way::LoadAgain && forgets) { // in the same process the game kept what Ace had brought
        r.expect(mended || r.says("not complete"), "after another load: there, or said");
    } else if (!forgets || how == Way::Pinned || how == Way::Nobody || how == Way::DressRefused || how == Way::NoStore) {
        r.expect(!mended && !r.says("put it back.") && !r.says("again in full"), "it never says that the eyes are back when they are not");
        r.expect(r.says("Undo and save. Close the game and start it again. Then put the look on."), "and says what to do, all of it");
        r.expect(!r.says("complete from the start"), "and not that the look was complete");
        if (!forgets && how != Way::NoStore) r.expect(r.g.state(Who::Lucia).places == look.places, "every place is as it was in the save");
    } else {
        r.expect(r.on_body(d.eyes) && r.on_body(d.head), "the face is complete on screen");
        r.expect(r.says("again in full"), "and it says so");
        r.expect(same(r.g.state(Who::Lucia), look), "every list and place is as Ace left it");
        const Saved now = r.save();
        r.expect(all_drawable(now), "the next save is complete");
        r.restart(now, false); r.run(30'000);
        r.expect(r.on_body(d.eyes) && r.on_body(d.head), "and shows after another restart with nobody repairing");
        r.restart(now, true); r.run(1'000);
    }
    r.g.never_loads = false; r.g.heads = World::Heads::InOutfits;
    r.settle();
    // the way out that Ace names. After "load this save again" that comes first
    if (r.says("Load this save again")) { r.restart(broken, true); r.run(60'000); r.settle(); }
    r.expect(r.wear(Action::Undo), "undo");
    const Saved undone = r.save();
    r.expect(same_look(r.g.state(Who::Lucia), first), "Lucia is back");
    r.expect(all_drawable(undone), "in a save that is complete");
    // in the same game session: it works, or Ace says at once why not and what to do. Never "another face", which helps nobody
    const bool again = r.wear(d.action);
    if (!again) {
        r.expect(r.says("Close the game, start it again and put the look on.") || r.says("close the game, start it again and put the look on."), "it says that the game has to be started again");
        r.expect(same_look(r.g.state(Who::Lucia), first) && !r.on_body(d.head), "nothing was changed");
        r.g.pinned.clear();
        r.restart(undone, true); r.run(50'000); r.settle();
        r.expect(r.wear(d.action), "after a new start it goes on");
    }
    r.expect(again == mended || forgets, "with the broken copy still in the game it is refused");
    r.expect(r.on_body(d.eyes) && r.on_body(d.head), "with her eyes");
    const Saved anew = r.save();
    r.expect(all_drawable(anew), "this save is complete");
    r.restart(anew, false); r.run(30'000);
    r.expect(r.on_body(d.eyes) && r.on_body(d.head), "the face shows after the restart");
    r.clean("old save");
}

// The game saves by itself at any moment of the repair. forgets = false: no save may find the eyes in the outfits and in no
// place. true: then the piece has to be loaded first and its place is empty for a moment. Loading that save mends it
void autosave_in_repair(bool forgets, int part, int parts)
{
    for (int at = part; at < 60; at += parts) {
        Rig r("autosave-" + std::string(forgets ? "forgets-" : "") + std::to_string(at));
        r.g.gives_back = forgets;
        r.settle();
        const State first = r.g.state(Who::Lucia);
        r.wear(kStrip.action);
        const State look = r.g.state(Who::Lucia);
        r.restart(as_before_the_fix(r.save(), {kStrip.eyes}), true);
        r.until([&] { return r.logged("---- putting back:"); }, 60'000);
        const int64_t start = r.g.now;
        r.until([&] { return r.g.now - start >= at * 100; }, 60'000);
        r.g.start_save(100);
        const Saved x = r.g.last_save;
        const bool stored = std::find(x.places[0].begin(), x.places[0].end(), kStrip.eyes) != x.places[0].end();
        if (!forgets) { r.expect(stored, "the eyes are in a place, broken as they were"); r.clean("autosave"); continue; }
        r.restart(x, true); r.run(1'000); r.settle();
        r.expect(r.on_body(kStrip.eyes) || r.says("not complete"), "on her, or said");
        if (!stored) {
            r.expect(r.on_body(kStrip.eyes) && r.says("again in full") && r.s->view().banner.empty(), "a save without the eyes is mended, and it says so");
            r.expect(same(r.g.state(Who::Lucia), look), "as Ace left it");
            const Saved y = r.save();
            r.expect(all_drawable(y), "and complete in the next save");
            r.restart(y, false); r.run(30'000); r.expect(r.on_body(kStrip.eyes), "also without Ace");
            r.restart(y, true); r.run(1'000); r.settle();
        }
        r.expect(r.wear(Action::Undo) && same_look(r.g.state(Who::Lucia), first), "undo is exact");
        r.clean("autosave");
    }
}

// the same person once more over a broken save must not look like a repair
void put_on_twice()
{
    Rig r("twice");
    r.settle();
    r.wear(kStrip.action);
    const Saved broken = as_before_the_fix(r.save(), {kStrip.eyes});
    r.restart(broken, true); r.run(90'000); r.settle();
    r.s->press(Action::Strip); r.run(3'000);
    r.expect(!r.s->job().busy() && !r.on_body(kStrip.eyes) && r.says("Undo"), "that does not help, and it says what does");
    r.clean("twice");
}

// A good save is loaded after a broken one, without closing the game: the save is fine, the picture is not. Ace says that
void good_after_broken()
{
    Rig r("good-after-broken");
    r.settle();
    r.wear(kStrip.action);
    const Saved good = r.save();
    r.restart(as_before_the_fix(good, {kStrip.eyes}), true); r.run(60'000); r.settle();
    r.g.load(good, false); r.run(60'000); r.settle();
    r.expect(!r.on_body(kStrip.eyes), "the game still draws the broken copy");
    r.expect(r.says("This save is fine, but the game still uses the broken eyes from a save you loaded before. Close the game and start it again."), "and Ace says so");
    r.restart(good, true); r.run(60'000);
    r.expect(r.on_body(kStrip.eyes) && !r.says("still uses"), "after a new start they are there");
    r.clean("good after broken");
}

// Every single look into the memory, look-up and write is refused in turn, once. Then the piece is whole, or nothing changed.
void refused(char what, bool undo, std::size_t part, std::size_t parts)
{
    int most = 0;
    { Rig r(std::string("refused-count-") + what + (undo ? "-undo-" : "-") + std::to_string(part)); r.settle(); if (undo) { r.wear(Action::Strip); r.save(); }
      r.g.reads = r.g.memory_writes = r.g.lookups = 0; r.wear(undo ? Action::Undo : Action::Strip); most = what == 'r' ? r.g.reads : what == 'w' ? r.g.memory_writes : r.g.lookups; }
    if (what == 'r' || !undo) { Rig r(std::string("refused-any-") + what + std::to_string(part) + (undo ? "u" : "")); r.expect(most > 0, "there is something to refuse"); }
    for (int at = static_cast<int>(part); at < most; at += static_cast<int>(parts)) {
        Rig r(std::string("refused-") + what + (undo ? "-undo-" : "-") + std::to_string(at));
        r.settle();
        if (undo) { r.wear(Action::Strip); r.save(); }
        const State before = r.g.state(Who::Lucia);
        (what == 'r' ? r.g.fail_read : what == 'w' ? r.g.fail_write : r.g.fail_lookup) = at;
        const bool on = r.wear(undo ? Action::Undo : Action::Strip);
        r.until([&] { return !r.s->job().busy() || r.s->job().phase() == Phase::WaitSave; }, 100'000);
        r.g.fail_read = r.g.fail_write = r.g.fail_lookup = -1;
        if (on) r.expect(all_drawable(r.save()), "stored, so the save is complete");
        else {
            r.expect(r.s->job().phase() == Phase::Stopped && same_look(r.g.state(Who::Lucia), before), "stopped, and everything is as before");
            r.expect(r.says("Nothing was changed") || r.says("The old look is back"), "and says so");
            r.expect(all_drawable(r.save()), "the save is as good as before");
        }
        r.clean("refused");
    }
}

// The game's memory does not look the way Ace expects. Nothing may be filled in, and a face that can't be checked does not stay.
void odd_layouts()
{
    const auto one = [](const char* name, const std::function<void(Rig&)>& set, bool stays, const char* words) {
        Rig r(std::string("odd-") + name);
        r.settle();
        const State before = r.g.state(Who::Lucia);
        set(r);
        const bool on = r.wear(Action::Strip);
        r.until([&] { return !r.s->job().busy() || r.s->job().phase() == Phase::WaitSave; }, 100'000);
        r.expect(on == stays, stays ? "it goes on" : "it is refused");
        if (!stays) {
            r.expect(same_look(r.g.state(Who::Lucia), before), "everything is as before");
            r.expect(!r.g.wrote_into.contains(std::string(name).starts_with("place-") ? kStrip.head : kStrip.eyes), "nothing was filled into the odd piece");
            r.expect(!r.on_body(kStrip.head), "her own face is on");
        }
        r.expect(r.says(words) || r.logged(words), std::string("it says: ") + words);
        std::erase_if(r.g.mistakes, [](auto& m) { return m == "read memory that is not there"; }); // that is what the guard is for
        r.clean("odd layout");
    };
    const char* eyes = "Ace could not store the eyes completely. They would be gone after a restart. Nothing was changed.";
    const char* unsure = "stored completely. Nothing was changed.";
    one("other-build", [](Rig& r) { r.g.memory_off = true; }, false, unsure);
    one("no-template", [](Rig& r) { r.g.template_gone = {0xc850c527}; }, false, eyes);
    one("circle", [](Rig& r) { std::vector<Def> t; from_files(kStrip.eyes, Kin::Eyes, &t); t.back().link = kStrip.eyes; t.back().vers[0].tex_a = 0; r.g.odd_defs[0xc850c527] = t.back(); }, false, eyes);
    one("template-without-textures", [](Rig& r) { std::vector<Def> t; from_files(kStrip.eyes, Kin::Eyes, &t); t.back().vers[0] = {kBase, 0, 5, 0, 0, 0, 7}; r.g.odd_defs[0xc850c527] = t.back(); }, true, "small gaps"); // the game shows it like that now too
    one("version-only-in-template", [](Rig& r) { Def d = from_files(kStrip.eyes, Kin::Eyes); d.vers = {{kOther, 5, 6}}; r.g.odd_defs[kStrip.eyes] = d; }, true, "Now save the game");
    one("half-version-in-template", [](Rig& r) { // the save copies the nearest template's version as it stands, and that one has no textures of its own
        std::vector<Def> t; from_files(kStrip.eyes, Kin::Eyes, &t);
        Def top = t[1]; top.id = 0x0D0D0D0D; r.g.odd_defs[top.id] = top; t[1].link = top.id; t[1].vers[0].tex_a = t[1].vers[0].tex_b = t[1].vers[0].material = 0; r.g.odd_defs[t[1].id] = t[1]; }, true, "in a template) from 36efdec6, c850c527, 0d0d0d0d");
    one("template-moves-before-the-write", [](Rig& r) { // somebody else's outfit goes, and the game's list closes the gap
        r.g.memory_watch = [&r](char what, uint64_t, uint32_t) { if (what == 'w') r.g.catalogue_moves = true; }; }, false, eyes);
    one("too-many-versions", [](Rig& r) { Def d = from_files(kStrip.eyes, Kin::Eyes); for (uint32_t i = 0; i < 200; ++i) d.vers.push_back({0x1000 + i, 0, 0, 0, 0, 0, 1}); r.g.odd_defs[kStrip.eyes] = d; }, false, unsure);
    one("a-version-twice", [](Rig& r) { Def d = from_files(kStrip.eyes, Kin::Eyes); d.vers = {{kBase, 5, 6}, {kBase, 5, 6}}; r.g.odd_defs[kStrip.eyes] = d; }, false, unsure);
    const auto table = [](Rig& r) { ace::live::PlacesAt at; r.g.memory(at); return at; };
    one("no-characters", [=](Rig& r) { Memory::put(table(r).count, uint16_t{0}); }, false, unsure);
    one("many-characters", [=](Rig& r) { Memory::put(table(r).count, uint16_t{0xFFFF}); }, false, unsure);
    one("more-characters-than-there", [=](Rig& r) { Memory::put(table(r).count, uint16_t{900}); }, false, unsure);
    one("no-table", [=](Rig& r) { Memory::put(table(r).table, uint64_t{0}); }, false, unsure);
    one("odd-table", [=](Rig& r) { Memory::put(table(r).table, Memory::get<uint64_t>(table(r).table) + 4); }, false, unsure);
    one("she-is-not-there", [=](Rig& r) { Memory::put(Memory::get<uint64_t>(table(r).table) + 3 * 0x948, uint32_t{0xD0588190}); }, false, unsure);
    one("not-sorted", [=](Rig& r) { Memory::put(Memory::get<uint64_t>(table(r).table), uint32_t{0xE0000000}); }, false, unsure);
    // the fresh copy in the place is odd: noticed before the first write
    const auto in_place = [](std::function<void(uint64_t)> spoil) { return [spoil](Rig& r) {
        auto done = std::make_shared<bool>(false);
        r.g.memory_watch = [&r, spoil, done](char what, uint64_t, uint32_t) {
            if (*done || what != 'r') return;
            const auto& p = r.g.state(Who::Lucia).places;
            for (int i = 0; i < kPlaces; ++i) if (p[static_cast<std::size_t>(i)] == kStrip.head) { *done = true; spoil(r.g.place_address(Who::Lucia, i)); return; }
        };
    }; };
    one("place-other-template", in_place([](uint64_t at) { Memory::put(at + 4, uint32_t{0x12121212}); }), false, unsure);
    one("place-no-versions", in_place([](uint64_t at) { Memory::put(at + 0x0C, uint32_t{0}); }), false, unsure);
    one("place-count-above-room", in_place([](uint64_t at) { Memory::put(at + 0x0C, uint32_t{9}); }), false, unsure);
    one("place-odd-pointer", in_place([](uint64_t at) { Memory::put(at + 0x10, Memory::get<uint64_t>(at + 0x10) + 1); }), false, unsure);
    one("place-pointer-nowhere", in_place([](uint64_t at) { Memory::put(at + 0x10, uint64_t{0x123456780}); }), false, unsure);
    { // the catalogue moves all the time: every copy is still read as a whole
        Rig r("odd-moves"); r.g.catalogue_moves = true; r.settle();
        const State before = r.g.state(Who::Lucia);
        const bool on = r.wear(Action::Strip);
        r.until([&] { return !r.s->job().busy() || r.s->job().phase() == Phase::WaitSave; }, 100'000);
        if (on) r.expect(all_drawable(r.save()), "complete"); else r.expect(same_look(r.g.state(Who::Lucia), before), "or as before");
    }
}

// The library without the test plugin, for any character and any piece
struct Bare {
    World g;
    std::unique_ptr<ace::live::Live> live;
    std::vector<std::string> log;
    int compared = 0;
    explicit Bare(Who w) { g.real_pieces(); g.who = w; ace::live::Options o; o.log = [this](const std::string& t) { log.push_back(t); }; live = std::make_unique<ace::live::Live>(g, o); for (int i = 0; i < 100; ++i) { g.step(33); live->tick(g.now); } }
};
void check(bool good, const std::string& what) { ++checks; if (good) return; if (++failures < 30) { std::lock_guard l(out); std::cout << "FAILED " << what << "\n"; } }

// what the game itself finds for a piece, value by value, along all templates
Def full(World& g, uint32_t k)
{
    std::vector<Def> all;
    std::set<uint32_t> once;
    for (uint32_t id = k; id && once.insert(id).second;) { const uint64_t at = g.definition(id); if (!at) break; Memory m; all.push_back(m.read(at)); id = all.back().link; }
    Def d = all.at(0);
    for (auto& t : all) for (auto& v : t.vers) if (!d.find(v.id)) d.vers.push_back(v); // versions it does not have itself: the save takes them from the nearest template
    for (std::size_t i = 1; i < all.size() && !d.palette; ++i) if (all[i].palette) { d.palette = all[i].palette; std::copy_n(all[i].colours, 3, d.colours); } // 03E4ABD6
    for (auto& v : d.vers) for (std::size_t i = 1; i < all.size(); ++i) if (const Ver* t = all[i].find(v.id)) {
        if (!v.shape) v.shape = t->shape;
        if (!v.tex_a) v.tex_a = t->tex_a;
        if (!v.tex_b) v.tex_b = t->tex_b;
        if (!v.material) v.material = t->material;
        if (!v.layer) v.layer = t->layer;
    }
    return d;
}
void compare(Bare& b, Who w, uint32_t kit, const std::string& name)
{
    const Def own = [&] { Memory m; return m.read(b.g.definition(kit)); }(), want = full(b.g, kit);
    const int place = 9;
    check(b.live->store(w, place, kit), name + ": stored");
    const Def got = b.g.stored_def(w, place);
    if (!got.id && b.live->stored_piece(w, place, Kit{kit}) == Stored::Unknown) return; // the pretend game says yes and stores nothing: always there
    ++b.compared;
    check(got.vers.size() == own.vers.size() && got.link == own.link && got.id == kit, name + ": the same versions and the same template");
    for (std::size_t i = 0; i < std::min(got.vers.size(), own.vers.size()); ++i) {
        const Ver &a = got.vers[i], &o = own.vers[i], &f = want.vers[i];
        check(a.shape == f.shape && a.tex_a == f.tex_a && a.tex_b == f.tex_b && a.material == f.material && a.layer == f.layer, name + ": what the game itself would find");
        check((!o.flags || a.flags == o.flags) && a.links == o.links && a.masks == o.masks, name + ": what was there stays");
    }
    const Saved x = b.g.save(); // and the save itself: every version of the whole chain, with everything the game finds for it
    const Def &saved = x.defs[static_cast<int>(w)][static_cast<std::size_t>(place)], now = full(b.g, kit);
    check(saved.link == 0 && saved.vers.size() == want.vers.size(), name + ": every version is in the save");
    for (const Ver& f : want.vers) {
        const Ver *a = saved.find(f.id), *n = now.find(f.id);
        check(a && a->shape == f.shape && a->tex_a == f.tex_a && a->tex_b == f.tex_b && a->material == f.material && a->layer == f.layer, name + ": the save has what the game itself would find");
        check(n && n->shape == f.shape && n->tex_a == f.tex_a && n->tex_b == f.tex_b && n->material == f.material && n->layer == f.layer, name + ": the piece looks the same as before");
    }
    check(got.palette == want.palette && (!want.palette || std::equal(got.colours, got.colours + 3, want.colours)), name + ": the palette the game itself would use, with its colours");
    if (!want.palette || own.palette) check(std::equal(got.colours, got.colours + 3, own.colours), name + ": else its colours stay");
    const Stored is = b.live->stored_piece(w, place, Kit{kit});
    check(is == Stored::Whole || is == Stored::Gaps, name + ": counts as complete");
    const int writes = b.g.memory_writes;
    b.live->stored_piece(w, place, Kit{kit}); b.live->stored_fields(w, place);
    check(b.g.memory_writes == writes, name + ": looking writes nothing");
    b.live->clear(w, place);
    check(b.g.stored_def(w, place).id == 0, name + ": can be taken out");
}
void many(Who w)
{
    Bare b(w);
    std::set<uint32_t> all;
    for (auto& p : people()) if (p.who == w) for (auto* l : {&p.face, &p.hair, &p.body, &p.outfit}) for (Kit k : kits(*l)) all.insert(k.id);
    for (uint32_t k : all) { b.g.pinned = {k}; b.g.lookups = 0; const auto places = b.g.state(w).places; if (std::find(places.begin(), places.end(), k) == places.end() && !is_own(w, k) && needs_place(w, k)) compare(b, w, k, hex(k)); }
    check(b.compared > 300, "many pieces were compared: " + std::to_string(b.compared));
    for (auto& m : b.g.mistakes) check(false, m);
}
void random_chains(unsigned seed)
{
    std::mt19937_64 dice(seed);
    Bare b(seed % 2 ? Who::Lucia : Who::Jason);
    const Who w = b.g.who;
    for (int n = 0; n < 1'500; ++n) {
        b.g.odd_defs.clear();
        const uint32_t kit = 0xE0000000u + static_cast<uint32_t>(n) * 0x1003u, length = static_cast<uint32_t>(1 + dice() % 6);
        for (uint32_t i = 0; i < length; ++i) {
            Def d;
            d.id = kit + i; d.link = i + 1 < length ? kit + i + 1 : 0;
            if (dice() % 2) d.category = static_cast<uint32_t>(dice() | 1);
            if (dice() % 3 == 0) { d.palette = static_cast<uint32_t>(dice() | 1); for (auto& c : d.colours) c = static_cast<uint8_t>(dice() % 3 * 127); }
            else if (dice() % 4 == 0) for (auto& c : d.colours) c = static_cast<uint8_t>(dice());
            const uint32_t versions = !i && length > 1 && dice() % 3 == 0 ? 0 : static_cast<uint32_t>(1 + dice() % 5); // none of its own, like the dancer's eyes
            for (uint32_t v = 0; v < versions; ++v) {
                Ver x;
                x.id = v ? 0x1000 + static_cast<uint32_t>(dice() % 8) : kBase;
                if (d.find(x.id)) continue;
                const auto maybe = [&]() -> uint64_t { return dice() % 2 ? dice() | 1 : 0; };
                x.shape = i ? maybe() : dice() | 1; x.tex_a = maybe(); x.tex_b = maybe(); x.material = maybe(); x.layer = static_cast<uint32_t>(maybe()); x.flags = static_cast<uint32_t>(maybe()); x.links = static_cast<uint32_t>(dice() % 3);
                if (i + 1 == length) { x.tex_a |= 1; x.tex_b |= 1; x.material |= 1; x.layer |= 1; }
                d.vers.push_back(x);
            }
            b.g.odd_defs[d.id] = d;
        }
        b.g.pinned = {kit};
        compare(b, w, kit, "chain " + std::to_string(seed) + "/" + std::to_string(n));
    }
    for (auto& m : b.g.mistakes) check(false, m);
}
// Another save of hers while the copies of the dancer are on disk
Saved early(Saved s) // from early in the story: one outfit is still empty, another has fewer pieces
{
    s.records[0][0x2750d0b2].clear();
    s.records[0][0xa714bf1a].clear();
    KitList& l = s.records[0][kBaseLook];
    std::erase_if(l, [&](Kit k) { const Role r = role_of(Who::Lucia, k.id); return r != Role::Head && r != Role::Eyes && k.id % 3 == 0; });
    return s;
}
void other_saves()
{
    for (int how = 0; how < 4; ++how) {
        Rig r("other-save-" + std::to_string(how));
        r.settle();
        const Saved own = r.save();
        r.expect(r.wear(kStrip.action), "on");
        const Saved dancer = r.save();
        const State with_dancer = r.g.state(Who::Lucia);
        if (how == 1) { r.expect(r.wear(Action::Undo), "undo"); r.save(); }
        Saved x = early(own);
        if (how == 2) x.places[0][0] = 0x99999999; // something of its own in a place
        if (how == 2) x.defs[0][0] = from_files(0x99999999, Kin::Whole);
        if (how == 3) for (auto& [slot, l] : x.records[0]) for (Kit& k : l) if (role_of(Who::Lucia, k.id) == Role::Eyes) k.id = kNine.eyes; // eyes of somebody else, not from Ace's look
        if (how == 3) { x.places[0][3] = kNine.eyes; x.defs[0][3] = from_files(kNine.eyes, Kin::Whole); }
        r.restart(x, true); r.run(1'000); r.settle(); r.run(15'000);
        const State here = r.g.state(Who::Lucia);
        r.expect(r.s->view().banner.empty() && !r.logged("half changed look"), "a healthy save of hers is no alarm");
        r.expect(!r.logged("---- putting back:"), "and nothing is put into it");
        const int writes = r.g.writes;
        r.s->press(Action::Undo); r.run(60'000);
        r.expect(same(r.g.state(Who::Lucia), here) && r.g.writes == writes && r.says("nothing to undo"), "Undo does not write another save's look into it");
        // and the way on is open
        r.expect(r.wear(kNine.action), "another person can be put on");
        r.expect(r.on_body(kNine.eyes) && r.on_body(kNine.head), "with her eyes");
        r.expect(!r.says("Another face was on before this"), "her own face was on before");
        const Saved nine = r.save();
        r.expect(r.wear(Action::Undo), "undo there");
        r.save();
        r.expect(same_look(r.g.state(Who::Lucia), here), "that save's own look is back");
        // the save with the first dancer is still there, and Undo still knows it
        for (const Saved* back : {&dancer, &nine, &dancer}) {
            r.restart(*back, true); r.run(1'000); r.settle(); r.run(1'000);
            r.expect(r.s->view().banner.empty(), "no alarm in the save with a dancer");
            r.expect(back == &nine || same(r.g.state(Who::Lucia), with_dancer), "it is as it was saved");
            r.expect(r.wear(Action::Undo), "undo in an older save");
            State want = here;
            if (back == &dancer) want = [&] { State s = r.g.state(Who::Lucia); for (auto& rec : s.records) if (const auto i = own.records[0].find(rec.slot); i != own.records[0].end()) rec.kits = i->second; return s; }();
            r.expect(same_look(r.g.state(Who::Lucia), want), "each save gets its own look back");
            r.save();
        }
        r.clean("other saves");
    }
}
// One dancer over the other without Undo. A save with the first one can still be undone
void one_over_the_other()
{
    Rig r("one-over-the-other");
    r.settle();
    const State first = r.g.state(Who::Lucia);
    r.expect(r.wear(kStrip.action), "one");
    const Saved a = r.save();
    r.expect(r.wear(kNine.action), "the other, over her");
    const Saved b = r.save();
    for (const Saved* x : {&a, &b, &a}) {
        r.restart(*x, true); r.run(1'000); r.settle(); r.run(1'000);
        r.expect(r.wear(Action::Undo) && same_look(r.g.state(Who::Lucia), first), "Lucia is back from either save");
        r.save();
    }
    // a face nobody has a copy for: it goes on, and says what Undo will do
    for (auto& f : fs::directory_iterator(r.folder)) if (f.path().filename().string().find("lucia") != std::string::npos) fs::rename(f.path(), r.folder / ("elsewhere-" + f.path().filename().string()));
    r.restart(a, true); r.run(1'000); r.settle(); r.run(1'000);
    const State strange = r.g.state(Who::Lucia);
    r.expect(r.wear(kNine.action) && r.says("Another face was on before this. Undo goes back to that one."), "said when it is on");
    r.save();
    r.expect(r.wear(Action::Undo) && same_look(r.g.state(Who::Lucia), strange), "and so it does");
    r.clean("one over the other");
}
// The eyes fell out of the look and off her face, and the same person is put on again: they have to be on screen afterwards
void on_again_without_eyes()
{
    Rig r("on-again");
    r.settle();
    r.expect(r.wear(kStrip.action), "on");
    Saved x = r.save();
    // no files beside the plugin (another PC, or thrown away), so Ace can't mend it by itself
    r.s.reset();
    for (auto& f : fs::directory_iterator(r.folder)) fs::rename(f.path(), r.folder / ("elsewhere-" + f.path().filename().string()));
    r.g.eyes_fall = true;
    r.restart(x, true); r.run(1'000); r.settle(); r.run(1'000);
    r.expect(!r.on_body(kStrip.eyes) && r.on_body(kStrip.head), "she has no eyes now");
    r.expect(r.wear(kStrip.action), "it goes on");
    r.expect(r.on_body(kStrip.eyes), "put on again: the eyes are on screen, not only in the outfits");
}
// The outfits and places are all right, the picture is not: every text says so, none says that all is well
void not_on_screen()
{
    Rig r("not-on-screen");
    r.settle();
    r.expect(r.wear(kStrip.action), "on");
    r.save(); r.settle();
    std::erase_if(r.g.body(), [](Kit k) { return k.id == kStrip.eyes; });
    r.s->press(Action::Read); r.run(100);
    r.expect(r.says("The eyes are in the look, but not on screen.") && !r.says("The look Ace put on is complete."), "5 Read the look");
    r.s->press(Action::Strip); r.run(3'000);
    r.expect(r.says("This look is already on, but the eyes are not on screen. If you have saved, close the game and start it again."), "put on again");
    r.clean("not on screen");
}
// Lists that are not there at all (never seen in the real logs, but the native can say so)
void no_lists()
{
    Rig r("no-lists");
    r.g.lose_lists();
    r.settle();
    const State first = r.g.state(Who::Lucia);
    r.expect(r.wear(kStrip.action), "on");
    const Saved x = r.save();
    r.restart(x, true); r.run(1'000); r.settle();
    r.expect(r.on_body(kStrip.eyes) && r.s->view().banner.empty(), "there after the restart");
    r.expect(r.wear(Action::Undo) && same_look(r.g.state(Who::Lucia), first), "undo");
    r.clean("no lists");
}

// one piece, one thing about it that only its template has
void details()
{
    const uint32_t kit = 0xE1000001, top = 0xE1000002;
    const auto one = [&](const char* name, const std::function<void(Def&, Def&)>& set, const std::function<void(Bare&, const Def&, Stored)>& look, const std::function<void(Bare&)>& before = {}) {
        Bare b(Who::Lucia);
        Def d, t;
        d.id = kit; d.link = top; t.id = top;
        d.vers = {{kBase, 5, 1, 2, 3, 4, 5, 1, 1}}; t.vers = {{kBase, 5, 6, 7, 8, 9, 10, 1, 1}};
        set(d, t);
        b.g.odd_defs = {{kit, d}, {top, t}}; b.g.pinned = {kit};
        if (before) before(b);
        const bool yes = b.live->store(Who::Lucia, 9, kit);
        const Def got = b.g.stored_def(Who::Lucia, 9);
        look(b, got, yes ? b.live->stored_piece(Who::Lucia, 9, Kit{kit}) : Stored::Unknown);
        for (auto& m : b.g.mistakes) check(false, std::string(name) + ": " + m);
    };
    const auto logged = [](Bare& b, const char* t) { return std::any_of(b.log.begin(), b.log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); };
    // palettes: the piece's own colours do not matter as long as it has no palette of its own
    for (int own : {0, 255, 40}) one("palette", [&](Def& d, Def& t) { std::fill_n(d.colours, 3, static_cast<uint8_t>(own)); t.palette = 0xa7c8d8e0; t.colours[0] = 9; t.colours[1] = 0; t.colours[2] = 255; },
        [&](Bare&, const Def& got, Stored is) { check(got.palette == 0xa7c8d8e0 && got.colours[0] == 9 && got.colours[1] == 0 && got.colours[2] == 255 && is == Stored::Whole, "palette from the template, own colours " + std::to_string(own)); });
    one("own palette", [](Def& d, Def& t) { d.palette = 0xfcef23e3; t.palette = 7; t.colours[0] = 9; }, [](Bare&, const Def& got, Stored) { check(got.palette == 0xfcef23e3 && got.colours[0] == 255, "its own palette stays"); });
    one("no palette", [](Def& d, Def&) { d.colours[1] = 3; }, [](Bare&, const Def& got, Stored is) { check(!got.palette && got.colours[1] == 3 && is == Stored::Whole, "no palette anywhere: nothing to fill in"); });
    // stored by the game itself, so nobody filled anything in: Ace has to see it
    for (int what = 0; what < 3; ++what) one("not filled", [&](Def& d, Def& t) { (what == 0 ? t.palette : what == 1 ? t.category : t.number) = 77; d.category = what == 1 ? 0 : 4; }, [&](Bare& b, const Def&, Stored) {
        b.g.set_stored_def(Who::Lucia, 9, b.g.odd_defs.at(kit));
        check(b.live->stored_piece(Who::Lucia, 9, Kit{kit}) == Stored::Gaps && logged(b, what == 0 ? "palette" : what == 1 ? "category" : "number"), "a value that only the template has is a small gap " + std::to_string(what)); });
    // lists: the piece has one, but not everything the template has in it
    for (bool links : {true, false}) for (uint32_t own : {0u, 1u, 2u, 3u, 4u}) one("lists", [&](Def& d, Def& t) { (links ? d.vers[0].links : d.vers[0].masks) = own; (links ? t.vers[0].links : t.vers[0].masks) = 3; },
        [&](Bare& b, const Def& got, Stored is) { check((links ? got.vers[0].links : got.vers[0].masks) == own, "lists are never written"); check(is == (own < 3 ? Stored::Gaps : Stored::Whole) && logged(b, "of a list") == (own && own < 3), "own " + std::to_string(own) + " of 3 entries"); });
    // flags: the farthest one counts for the game. Left alone, but said
    one("flags", [](Def& d, Def& t) { d.vers[0].flags = 5; t.vers[0].flags = 7; }, [&](Bare& b, const Def& got, Stored) { check(got.vers[0].flags == 5 && logged(b, "flags in 44e21c90 are 00000005, a template has 00000007: left alone"), "other flags are left alone and logged"); });
    one("same flags", [](Def&, Def&) {}, [&](Bare& b, const Def&, Stored is) { check(is == Stored::Whole && !logged(b, "left alone"), "the same flags: no line"); });
    // the game empties the place by itself between two writes: nothing may be written into, or read from, what it let go of
    for (int at = 0; at < 5; ++at) one("emptied", [](Def& d, Def& t) { auto& v = d.vers[0]; v.tex_a = v.tex_b = v.material = 0; v.layer = 0; t.palette = 3; }, [&](Bare& b, const Def& got, Stored) { check(!got.id && !b.g.state(Who::Lucia).places[9], "the place stays empty"); },
        [&](Bare& b) { auto seen = std::make_shared<int>(0); b.g.memory_watch = [&b, seen, at](char what, uint64_t, uint32_t) { if (what == 'w' && (*seen)++ == at) b.g.empty_soon = 9; }; });
}
#endif
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    root = argv[1];
    const std::string only = argc > 2 ? argv[2] : "";
    std::vector<std::pair<std::string, std::function<void()>>> parts;
    for (const Dancer* d : {&kStrip, &kNine}) for (bool with_ace : {false, true}) parts.push_back({"story", [=] { story(*d, with_ace); }});
#ifndef ACE_OLD
    for (const Dancer* d : {&kStrip, &kNine}) for (bool head : {false, true}) for (bool forgets : {false, true}) for (int how = 0; how <= static_cast<int>(Way::Late); ++how) parts.push_back({"old-save", [=] { old_save(*d, head, static_cast<Way>(how), forgets); }});
    for (bool forgets : {false, true}) for (int i = 0; i < 6; ++i) parts.push_back({"autosave", [=] { autosave_in_repair(forgets, i, 6); }});
    parts.push_back({"good-after-broken", good_after_broken});
    parts.push_back({"details", details});
    for (bool in_time : {true, false}) parts.push_back({"template-comes-back", [=] { template_comes_back(in_time); }});
    parts.push_back({"other-saves", other_saves});
    parts.push_back({"one-over-the-other", one_over_the_other});
    parts.push_back({"on-again", on_again_without_eyes});
    parts.push_back({"not-on-screen", not_on_screen});
    parts.push_back({"no-lists", no_lists});
    parts.push_back({"twice", put_on_twice});
    parts.push_back({"odd", odd_layouts});
    for (char what : {'r', 'w', 'l'}) for (bool undo : {false, true}) for (std::size_t i = 0; i < 8; ++i) parts.push_back({std::string("refused-") + what, [=] { refused(what, undo, i, 8); }});
    parts.push_back({"many", [] { many(Who::Lucia); }}); parts.push_back({"many", [] { many(Who::Jason); }});
    for (unsigned i = 1; i <= 8; ++i) parts.push_back({"chains", [=] { random_chains(i); }});
    const unsigned threads_wanted = std::max(4u, std::thread::hardware_concurrency());
#else
    const unsigned threads_wanted = 1; // the output is for reading
#endif
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < threads_wanted; ++t) threads.emplace_back([&] {
        for (std::size_t i; (i = next++) < parts.size();) if (only.empty() || parts[i].first.starts_with(only))
            try { parts[i].second(); } catch (const std::exception& e) { std::lock_guard l(out); ++failures; std::cout << "FAILED " << parts[i].first << ": stopped with " << e.what() << std::endl; }
    });
    for (auto& t : threads) t.join();
    std::cout << parts.size() << " parts, " << checks << " checks after a restart, " << failures << " failures\n";
    return failures != 0;
}
