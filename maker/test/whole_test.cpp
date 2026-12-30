// Clothes stored with all their lists (complete_clothes) against the pretend game: the place, the save, a load, a start without Ace, both characters,
// several pieces, every refusal, an error at every single step, a save at every single step. What has to be in a save comes from World::seen(), which
// works it out by itself. The pretend game writes down everything Ace must never do.
#include "ace/maker/whole.hpp"
#include "check.hpp"
#include "coats.hpp"
#include "text.hpp"
#include <algorithm>
#include <fstream>

using namespace coats;
using ace::maker::hex; using ace::maker::WholeCopies;
using check::expect;
using K = World::Kind;
namespace fs = std::filesystem;
namespace {
fs::path root;
const Who kBoth[]{Who::Jason, Who::Lucia};
constexpr int kAt = 7; // a free place of the save

struct Rig {
    World g;
    std::vector<std::string> log;
    std::set<uint32_t> wanted{kJacket, kCoat, kOddCoat, kOwnOdd, kFull, kAlone, kMarked, kRunning, kChild, kRest, kOnlyOdd};
    std::unique_ptr<ace::live::Live> live;
    std::unique_ptr<WholeCopies> whole;
    bool on;
    explicit Rig(bool on_ = true, Who who = Who::Jason) : on(on_)
    {
        add(g);
        g.who = who; g.whole_store = on; g.live_fills = true;
        g.round_b_save();
        start(); run(12'000);
    }
    void start()
    {
        live.reset(); whole.reset();
        ace::live::Options o;
        o.folder = root; o.files = "w"; o.build = "test"; o.log = [this](const std::string& t) { log.push_back(t); };
        live = std::make_unique<ace::live::Live>(g, o);
        if (!on) return;
        whole = std::make_unique<WholeCopies>(g, g, WholeCopies::Options{[this](const std::string& t) { log.push_back(t); }, [this](uint32_t id) { return wanted.contains(id); }, [this](uint32_t id) { return g.files.contains(id); }});
        live->store_whole_with(whole.get());
    }
    void run(int64_t ms) { for (const int64_t end = g.now + ms; g.now < end;) { g.step(100); if (live) live->tick(g.now); } }
    void load(const Saved& s, bool restart, bool with_ace = true) { if (restart) { live.reset(); whole.reset(); } g.load(s, restart); if (restart && with_ace) start(); run(12'000); }
    bool store(uint32_t id, int place = kAt, std::optional<Who> w = {}) { return live->store(w.value_or(g.who), place, id); }
    Def place(int i = kAt, std::optional<Who> w = {}) const { return g.place(w.value_or(g.who), i); }
    Def saved(int i = kAt, std::optional<Who> w = {}) { return g.save().places[static_cast<int>(w.value_or(g.who))][static_cast<std::size_t>(i)]; }
    std::map<uint32_t, uint32_t> users() const { std::map<uint32_t, uint32_t> m; for (auto& [id, d] : g.files) if (const uint32_t u = g.users(id)) m[id] = u; return m; }
    bool list_untouched() const { for (auto& [id, d] : g.files) if (const Def l = g.listed(id); l.id && l.link == d.link && !(l == d)) return false; return true; } // link: a piece out of a save has none
    bool said(const std::string& t) const { return std::any_of(log.begin(), log.end(), [&](auto& l) { return l.find(t) != std::string::npos; }); }
    std::string tail() const { std::string s; for (std::size_t i = log.size() > 9 ? log.size() - 9 : 0; i < log.size(); ++i) s += "\n   | " + log[i].substr(0, 330); return s; }
    void clean(const std::string& when, const std::string& but = {}) { std::string s; for (auto& x : g.mistakes) if (but.empty() || x.find(but) == std::string::npos) s += "\n   ! " + x; expect(s.empty(), when + ": the game was treated wrongly" + s + tail()); g.mistakes.clear(); }
};
bool same(const Def& a, const Def& b) { return in_order(a) == in_order(b); }
int with_masks(const Def& d) { return static_cast<int>(std::count_if(d.vers.begin(), d.vers.end(), [](const Ver& v) { return !v.masks.empty(); })); }

void today() // the fault, with the setting off
{
    Rig r(false);
    bring(r.g, kJacket);
    expect(r.store(kJacket) && r.place().id == kJacket, "stored");
    const Def s = r.saved(), all = r.g.seen(kJacket);
    expect(s.vers.size() == 5 && with_masks(s) == 3 && with_masks(all) == 4 && s.vers[0].id == kBaseState && s.vers[0].masks.empty() && s.vers[0].links.empty(), "the save has no masks and no links in the worn state");
    r.live->stored_piece(r.g.who, kAt, {kJacket});
    expect(!r.said("hide masks in ") && !r.said("complete clothes") && !r.said("all its lists"), "and the log is as it always was" + r.tail());
    expect(r.g.adds == 0 && r.g.helpers.empty(), "no call of the add step by Ace");
    r.clean("today");
}
void straight()
{
    for (const Who w : kBoth) for (const uint32_t id : {kJacket, kCoat, kOddCoat}) {
        const std::string t = hex(id) + (w == Who::Jason ? ", Jason" : ", Lucia");
        Rig r(true, w);
        bring(r.g, id);
        const auto before = r.users();
        const uint32_t count = r.g.count();
        const int writes = r.g.memory_writes;
        expect(r.store(id), t + ": stored" + r.tail());
        const Def want = r.g.seen(id, false);
        expect(same(r.place(), want), t + ": the place has every list" + r.tail());
        expect(r.g.memory_writes == writes + 1, t + ": one write, and no other: " + std::to_string(r.g.memory_writes - writes));
        expect(r.list_untouched(), t + ": the game's own pieces are as they were");
        expect(r.g.count() == count + 1 && r.g.helpers.size() == 1, t + ": one helper piece in the list");
        const auto is = r.live->stored_piece(w, kAt, {id});
        expect(is == ace::swap::Stored::Whole || (id == kOddCoat && is == ace::swap::Stored::Gaps), t + ": Ace's own look at it: " + std::to_string(static_cast<int>(is)) + r.tail());
        expect(r.said("with all its lists: added hide masks in ") && r.said("hide masks in 4 of 5 states, links in 5 of 5 states: complete"), t + ": and the log says so" + r.tail());
        if (id != kOddCoat) expect(same(r.saved(), r.g.seen(id)), t + ": the save has everything the game finds");
        else { Def a = in_order(r.saved()), b = in_order(r.g.seen(id)); for (Def* d : {&a, &b}) for (auto& v : d->vers) v.extras.clear(), v.marks &= static_cast<uint8_t>(~kExtrasSorted); expect(a == b, t + ": all but the unknown kind"); }
        // emptied again: the piece and its templates have the users they had, and one use of the templates stays for each piece of the helper
        const uint32_t helper = r.g.helpers.begin()->first;
        const auto stored = r.users();
        expect(stored.at(id) == before.at(id) + 1, t + ": one user more");
        r.live->clear(w, kAt);
        const auto after = r.users();
        expect(!r.place().id && after.at(id) == before.at(id), t + ": and one less");
        for (uint32_t up = r.g.files.at(id).link; up; up = r.g.files.at(up).link) expect(after.at(up) == stored.at(up) - 1 && after.at(up) >= before.at(up), t + ": the template " + hex(up));
        expect(r.g.users(helper) == 2, t + ": the helper piece stays until the game is closed");
        // on and off many times: no second helper, and the counts never fall
        for (int i = 0; i < 20; ++i) { expect(r.store(id) && same(r.place(), want), t + ": again"); r.live->clear(w, kAt); }
        expect(r.g.count() == count + 1 && r.users().at(id) == before.at(id) && r.list_untouched(), t + ": nothing piles up");
        r.run(1'000);
        r.clean(t);
    }
}
void rest_the_normal_way() // one version can't be copied: it goes into the save as today, the others whole
{
    for (const Who w : kBoth) {
        Rig r(true, w), off(false, w);
        for (Rig* x : {&r, &off}) { bring(x->g, kRest); expect(x->store(kRest), "stored" + x->tail()); }
        const Def a = in_order(r.saved()), today_ = in_order(off.saved()), all = in_order(r.g.seen(kRest));
        expect(a.vers.size() == 5 && all.vers.size() == 5 && today_.vers.size() == 5, "five versions");
        for (std::size_t i = 0; i < a.vers.size() && i < all.vers.size() && i < today_.vers.size(); ++i) expect(a.vers[i] == (a.vers[i].id == kStates[1] ? today_.vers[i] : all.vers[i]), hex(a.vers[i].id) + ": as it should be" + r.tail());
        for (auto& v : a.vers) if (v.id == kStates[1]) expect(v.layer == 0x64b4d967 && v.extras.size() == 1 && v.masks.empty(), "with its layer, its extras, and without the masks nobody could add");
        expect(r.said("STILL LOST: lists in 1 state that can't be copied") && r.said("the normal way filled in 1 more values, 1 of them in a template"), "the log says so" + r.tail());
        r.live->stored_piece(w, kAt, {kRest});
        expect(r.said("NOT COMPLETE, a save loses hide masks in 0ca9532a"), "and which" + r.tail());
        const auto save = r.g.save();
        r.load(save, true);
        expect(in_order(r.place()) == a, "after a start");
        r.clean("rest");
    }
}
void save_and_start()
{
    for (const Who w : kBoth) for (const uint32_t id : {kJacket, kCoat}) for (const bool restart : {false, true}) for (const bool ace : {true, false}) {
        const std::string t = hex(id) + (w == Who::Jason ? ", Jason" : ", Lucia") + (restart ? ", start" : ", load") + (ace ? "" : " without Ace");
        Rig r(true, w);
        bring(r.g, id);
        r.store(id);
        const Def all = r.g.seen(id);
        const auto save = r.g.save();
        r.load(save, restart, ace);
        expect(same(r.place(), all), t + ": in the place");
        if (restart) expect(same(r.g.listed(id), all), t + ": and what the game draws from is the same, also in the worn state");
        const auto again = r.g.save();
        r.load(again, true, ace);
        expect(same(r.place(), all) && same(r.g.listed(id), all), t + ": and after another save");
        if (ace) { r.live->stored_piece(w, kAt, {id}); }
        bring(r.g, id); // the game loads the real one later: the first stays, and the real templates are whole
        expect(r.g.listed(kFar).id == 0 || r.list_untouched(), t + ": the real piece comes later");
        if (r.live) r.live->clear(w, kAt); else r.g.game_empties(w, kAt);
        expect(!r.place().id && r.g.users(id) > 0, t + ": taken out of the place");
        r.clean(t);
    }
}
void several()
{
    for (const Who w : kBoth) {
        Rig r(true, w);
        const std::vector<uint32_t> all{kJacket, kCoat, kFull, kAlone, kOddCoat};
        for (const uint32_t id : all) bring(r.g, id);
        const Who other = w == Who::Jason ? Who::Lucia : Who::Jason;
        for (std::size_t i = 0; i < all.size(); ++i) expect(r.store(all[i], 6 + static_cast<int>(i)), "several: " + hex(all[i]) + r.tail());
        expect(r.store(kJacket, 8, other) && r.g.helpers.size() == 3, "the other one too, with the same helper piece");
        expect(!r.store(kJacket, 11) && !r.place(11).id, "twice for one character: the game says no, and Ace leaves it at that" );
        const auto check_all = [&](const std::string& t) {
            for (std::size_t i = 0; i < all.size(); ++i) if (all[i] != kOddCoat) expect(same(r.saved(6 + static_cast<int>(i), w), r.g.seen(all[i])), t + ": " + hex(all[i]));
            expect(same(r.saved(8, other), r.g.seen(kJacket)), t + ": the other one");
        };
        check_all("stored");
        r.g.who = other; r.run(3'000); // the player switches
        check_all("after a switch");
        r.live->clear(other, 8);
        expect(!r.place(8, other).id && r.place(6, w).id == kJacket && r.g.users(kJacket) >= 2, "taken off one, the other keeps it");
        expect(r.store(kJacket, 8, other), "and on again");
        r.load(r.g.save(), true);
        r.g.who = w; r.run(3'000);
        check_all("after a start");
        expect(r.said("nothing would be lost") && r.said("it has no template"), "those that need nothing went the normal way");
        r.clean("several");
    }
}
void refusals()
{
    struct Case { const char* what; uint32_t id; std::function<void(Rig&)> also; const char* says; };
    const Case cases[]{
        {"not wanted", kJacket, [](Rig& r) { r.wanted.clear(); }, "not one of the clothes"},
        {"no template", kAlone, {}, "it has no template"},
        {"nothing lost", kFull, {}, "nothing would be lost"},
        {"marked", kMarked, {}, "is not loaded"}, // the game never takes it into its list
        {"marked, and in the list", kMarked, [](Rig& r) { const uint64_t copy = r.g.mem.take(0x58); Def d = r.g.files.at(kMarked); d.tags.pop_back(); r.g.mem.write(copy, d); r.g.game_add(copy); r.g.mem.write(r.g.definition(kMarked), r.g.files.at(kMarked)); r.g.mem.empty(copy); r.g.mem.give(copy); }, "keeps no copy"},
        {"only what can't be copied", kOnlyOdd, {}, "only versions with extra textures of a kind"},
        {"run-time data", kRunning, {}, "while it runs"},
        {"unknown extra", kOwnOdd, {}, "doesn't know"},
        {"add step off", kJacket, [](Rig& r) { r.g.engine_ok = false; }, "taken away"},
        {"list almost full", kJacket, [](Rig& r) { r.g.grow_list(r.g.count() + 900); }, "almost full"},
        {"saving", kJacket, [](Rig& r) { r.g.start_save(); }, "the game is saving"},
        {"the add step says no", kJacket, [](Rig& r) { r.g.add_fault = World::Fault::SayNo; }, "said no"},
        {"yes, and not added", kJacket, [](Rig& r) { r.g.add_fault = World::Fault::NotAdded; }, "is not in the game's list"},
    };
    for (auto& c : cases) {
        Rig off(false), r;
        for (Rig* x : {&off, &r}) { bring(x->g, c.id); if (c.also && (x == &r || std::string(c.what) == "saving" || c.id == kMarked)) c.also(*x); }
        const bool a = off.store(c.id), b = r.store(c.id);
        expect(a == b && off.place() == r.place(), std::string(c.what) + ": the place is as without the setting" + r.tail());
        expect(r.said(c.says), std::string(c.what) + ": the log says why" + r.tail());
        expect(r.whole->dont_save().empty() && r.list_untouched() == off.list_untouched(), std::string(c.what) + ": nothing went wrong");
        r.clean(c.what, std::string(c.what) == "saving" ? "while the game was saving" : "");
    }
    for (int field = 0; field < 5; ++field) { // the helper piece in the list is not what it should be
        Rig r;
        bring(r.g, kJacket);
        r.g.add_fault = World::Fault::WrongCopy; r.g.wrong_field = field;
        expect(r.store(kJacket) && r.place().id == kJacket && r.said("the helper piece differs"), "a wrong copy " + std::to_string(field) + r.tail());
        Rig off(false); bring(off.g, kJacket); off.store(kJacket);
        expect(r.place() == off.place(), "a wrong copy: today's way");
        r.clean("wrong copy");
    }
    for (int what = 0; what < 4; ++what) { // the game stores something else
        Rig r;
        bring(r.g, kJacket);
        r.g.wrong_store = what;
        const auto before = r.users();
        const bool yes = r.store(kJacket);
        expect(r.said("the copy in the place differs") && (yes ? r.place().id == kJacket : !r.place().id), "a wrong store " + std::to_string(what) + r.tail());
        expect(r.users().at(kJacket) >= before.at(kJacket), "no user too few");
        r.g.mistakes.clear(); // today's way fills into this wrong copy as it always did
    }
    { // a place that is not empty, and one the game uses itself
        Rig r;
        bring(r.g, kJacket);
        const Def was = r.place(3);
        const auto x = r.whole->store(r.g.who, 3, kJacket), y = r.whole->store(r.g.who, 0, kJacket), z = r.whole->store(r.g.who, 22, kJacket);
        expect(x.end == WholeCopies::End::NotDone && y.end == x.end && z.end == x.end && r.place(3) == was && r.g.adds == 0, "a full place and the game's own ones: " + x.text);
        r.clean("place");
    }
}
void add_step_error()
{
    for (const bool lock : {false, true}) for (const bool second : {false, true}) {
        Rig r;
        for (const uint32_t id : {kJacket, kCoat}) bring(r.g, id);
        r.g.goes_back_after_error = true;
        r.g.fault_keeps_lock = lock;
        if (second) r.g.watch = [&, n = 0](K k, uint64_t at) mutable { if (k == K::Any && !r.g.mem.has(at, 0x58) && ++n == 2) r.g.add_fault = World::Fault::Crash; };
        else r.g.add_fault = World::Fault::Crash;
        const std::string places = r.g.snapshot().substr(0, r.g.snapshot().find("\nloaded"));
        expect(!r.store(kJacket) && !r.place().id, "an error in the add step: not stored" + r.tail());
        expect(r.whole->dont_save().find("Don't save. Close the game.") != std::string::npos && (r.whole->dont_save().find("Task Manager") != std::string::npos) == lock, "and what the player reads: " + r.whole->dont_save());
        expect(r.g.snapshot().starts_with(places), "no place was touched");
        const int adds = r.g.adds;
        r.store(kCoat, 9);
        expect(r.g.adds == adds, "never called again");
        r.g.hold_lock(false); r.g.watch = {};
        r.clean("error");
    }
}
// Every step fails once, or from there on. In the end the place is empty, or it holds the jacket as Ace or as today's way stores it. Or Ace says so
void failures(K kind, bool forever, bool silent)
{
    int steps = 0;
    { Rig r; bring(r.g, kJacket); r.g.arm(kind, 1'000'000); r.store(kJacket); steps = r.g.steps; }
    Rig today_(false); bring(today_.g, kJacket); today_.store(kJacket);
    const Def normal = today_.place();
    int whole = 0, plain = 0, none = 0, broken = 0;
    for (int n = 0; n <= steps; ++n) {
        Rig r;
        bring(r.g, kJacket);
        const auto before = r.users();
        const std::string t = "step " + std::to_string(n) + " of " + std::to_string(steps);
        r.g.arm(kind, n, forever ? 1'000'000 : 1, silent);
        const bool yes = r.store(kJacket);
        r.g.disarm();
        const Def is = r.place();
        const bool all = same(is, r.g.seen(kJacket, false)), as_today = is.id == kJacket && !all;
        whole += all; plain += as_today; none += !is.id;
        if (!r.whole->dont_save().empty()) { ++broken; expect(!yes, t + ": broken is no yes"); }
        else {
            expect(all || !is.id || as_today, t + ": something else is in the place" + r.tail());
            expect(!yes || is.id == kJacket, t + ": yes and nothing there" + r.tail());
            expect(!r.g.helpers.contains(is.id), t + ": the helper piece is left in the place" + r.tail());
        }
        if (as_today && !forever) expect(is.vers.size() == normal.vers.size() && is.vers[0].masks.empty(), t + ": as today");
        const auto after = r.users();
        for (auto& [id, u] : before) expect(after.contains(id) && after.at(id) >= u, t + ": too few users of " + hex(id) + r.tail());
        expect(r.list_untouched() || r.said("in a template"), t + ": the game's pieces are changed");
        // whatever happened: emptied and stored again it is right, if nothing was called broken
        if (r.whole->dont_save().empty()) { if (is.id) r.live->clear(r.g.who, kAt); expect(r.store(kJacket) && same(r.place(), r.g.seen(kJacket, false)), t + ": the next try" + r.tail()); r.g.step(100); r.clean(t); }
        else r.g.mistakes.clear();
    }
    std::cout << "     " << steps << " steps: whole " << whole << ", as today " << plain << ", not stored " << none << ", don't save " << broken << "\n";
    expect(broken == 0 || forever || kind != K::Write, "one failed write is no reason to close the game");
}
void save_between() // the game begins to save at every single step
{
    int steps = 0;
    { Rig r; bring(r.g, kJacket); r.g.arm(K::Any, 1'000'000); r.store(kJacket); steps = r.g.steps; }
    int helper = 0;
    for (int n = 0; n < steps; ++n) {
        Rig r;
        bring(r.g, kJacket);
        int left = n;
        bool begun = false;
        r.g.watch = [&](K, uint64_t) { if (!begun && !left--) { begun = true; r.g.start_save(); } };
        r.store(kJacket);
        r.g.watch = {};
        const std::string t = "a save at step " + std::to_string(n);
        expect(r.place().id == kJacket, t + ": stored in the end" + r.tail());
        const Def in_save = begun ? r.g.made_saves.back().places[1][kAt] : Def{};
        if (r.g.helpers.contains(in_save.id)) { ++helper; expect(r.said("Save once more"), t + ": the save has the helper piece, and the log says so" + r.tail()); }
        else expect(!in_save.id || in_save.id == kJacket, t + ": the save");
        r.run(1'000);
        r.clean(t, "while the game was saving"); // today's way stores without looking, as it does without the setting
    }
    std::cout << "     " << steps << " steps, the save has the helper piece in " << helper << "\n";
}
void list_moves_between() // another thread moves the game's list at every single step
{
    int steps = 0;
    { Rig r; bring(r.g, kJacket); r.g.arm(K::Any, 1'000'000); r.store(kJacket); steps = r.g.steps; }
    for (int n = 0; n < steps; ++n) {
        Rig r;
        bring(r.g, kJacket);
        int left = n;
        bool in = false;
        r.g.watch = [&](K, uint64_t) { if (!in && !left--) { in = true; r.g.list_moves(); } };
        expect(r.store(kJacket) && r.place().id == kJacket && r.whole->dont_save().empty(), "the list moves at step " + std::to_string(n) + r.tail());
        r.g.watch = {};
        r.clean("moves");
    }
}
void stored_before() // a jacket that an older Ace has saved without its lists
{
    for (const Who w : kBoth) {
        Rig old(false, w);
        bring(old.g, kJacket);
        old.store(kJacket);
        const auto save = old.g.save();
        Rig r(true, w);
        r.load(save, true);
        bring(r.g, kJacket); // the game keeps the first one, that of the save
        r.live->stored_piece(w, kAt, {kJacket});
        expect(r.said("MAYBE NOT COMPLETE, the main state has no hide masks and links"), "Ace sees it" + r.tail());
        r.live->clear(w, kAt);
        r.store(kJacket);
        expect(r.saved().vers[0].masks.empty() && r.said("it has no template"), "off and on again in the same start does not help" + r.tail());
        r.live->clear(w, kAt);
        r.load(r.g.save(), true);
        expect(!r.g.listed(kJacket).id, "taken off, saved, started: the old one is gone");
        bring(r.g, kJacket);
        expect(r.store(kJacket) && same(r.saved(), r.g.seen(kJacket)), "and now it is stored with everything" + r.tail());
        r.clean("stored before");
    }
}
// The real definitions, from the project's scan of the running game:
// every one goes into a place and into a save, and the save is held against the full copy Save Garage has of the same piece
std::string real_file;
int real_slice = 0, real_slices = 1;
void real()
{
    if (real_file.empty()) { std::cout << "     left out: no file with real pieces was named\n"; expect(true, ""); return; }
    std::ifstream in(real_file);
    in >> std::hex;
    std::map<uint32_t, Def> files_;
    struct Full { uint32_t state = 0; std::vector<uint32_t> links; std::vector<Mask> masks; };
    struct One { uint32_t id = 0; bool known = false; std::vector<Full> full; };
    std::vector<One> all;
    const auto num = [&] { uint64_t v = 0; in >> v; return v; };
    const auto n32 = [&] { return static_cast<uint32_t>(num()); };
    const auto tags = [&] { std::vector<Tag> l; for (uint32_t c = n32(); c--;) { Tag t{n32(), {}}; for (uint32_t k = n32(); k--;) t.values.push_back(n32()); l.push_back(t); } return l; };
    const auto links_ = [&] { std::vector<uint32_t> l; for (uint32_t c = n32(); c--;) l.push_back(n32()); return l; };
    const auto masks_ = [&] { std::vector<Mask> l; for (uint32_t c = n32(); c--;) { Mask m{n32(), {}}; for (uint32_t& x : m.data) x = n32(); l.push_back(m); } return l; };
    for (std::string what; in >> what;) {
        if (what == "P") {
            Def d;
            d.id = n32(); d.link = n32(); d.category = n32(); d.palette = n32(); d.pattern = n32();
            for (uint8_t& t : d.tints) t = static_cast<uint8_t>(n32());
            d.tags = tags();
            for (uint32_t c = n32(); c--;) {
                Ver v;
                v.id = n32(); v.color = n32(); v.shape = num(); v.tex_a = num(); v.tex_b = num(); v.material = num(); v.layer = n32(); v.own = n32();
                v.links = links_(); v.masks = masks_(); v.tags = tags();
                for (uint32_t e = n32(); e--;) { Extra x{n32(), static_cast<uint8_t>(n32()), 0, {}}; const uint64_t value = num(); if (x.kind == 1) x.values = {value}; v.extras.push_back(x); }
                v.marks = static_cast<uint8_t>((v.extras.empty() ? 0 : kExtrasSorted) | (v.masks.empty() ? 0 : kMasksSorted) | (v.tags.empty() ? 0 : kTagsSorted));
                d.vers.push_back(std::move(v));
            }
            files_[d.id] = std::move(d);
        } else {
            One o; o.id = n32(); o.known = n32() != 0;
            for (uint32_t c = n32(); c--;) { Full f; f.state = n32(); f.links = links_(); f.masks = masks_(); o.full.push_back(std::move(f)); }
            all.push_back(std::move(o));
        }
    }
    expect(all.size() > 20'000, "the file was read: " + std::to_string(all.size()));
    std::unique_ptr<Rig> r;
    std::map<std::string, int> ends;
    int in_rig = 0, compared = 0, states = 0, left_out = 0;
    for (std::size_t i = static_cast<std::size_t>(real_slice); i < all.size(); i += static_cast<std::size_t>(real_slices)) {
        const One& o = all[i];
        if (!r || ++in_rig > 150) { if (r) r->clean("real pieces"); r = std::make_unique<Rig>(); in_rig = 0; }
        World& g = r->g;
        g.allowed = {o.id}; r->wanted = {o.id}; r->log.clear();
        for (uint32_t up = o.id; up; up = files_.at(up).link) g.files[up] = files_.at(up);
        const bool was_marked = std::any_of(files_.at(o.id).tags.begin(), files_.at(o.id).tags.end(), [](const Tag& t) { return t.key == 0xa752f342; });
        if (was_marked) { ++ends["marked, the game takes no copy: left out"]; continue; }
        bring(g, o.id);
        bool ours = true; // the pretend game has a few of these numbers itself, with other content
        for (uint32_t up = o.id; up; up = files_.at(up).link) if (const Def l = g.listed(up); l.id && !(l == files_.at(up))) ours = false;
        if (!ours) { ++ends["another piece of the pretend game has this number"]; r.reset(); continue; }
        const auto x = r->whole->store(g.who, kAt, o.id);
        if (x.end != WholeCopies::End::Done) { ++ends["not done: " + x.text];
            if (x.end == WholeCopies::End::Broken) {
                const Def a = in_order(g.not_known), b = in_order(g.seen(o.id, false));
                std::string d = a.vers.size() != b.vers.size() ? "versions " + std::to_string(a.vers.size()) + " " + std::to_string(b.vers.size()) : a.tags != b.tags ? "tags" : a.palette != b.palette ? "palette" : a.tints != b.tints ? "tints" : a.category != b.category || a.pattern != b.pattern ? "category or pattern" : "";
                for (std::size_t k = 0; d.empty() && k < a.vers.size(); ++k) { const Ver &p = a.vers[k], &q = b.vers[k]; if (!(p == q)) d = hex(p.id) + (p.id != q.id ? " id" : p.color != q.color ? " color" : p.layer != q.layer ? " layer" : p.links != q.links ? " links" : p.masks != q.masks ? " masks" : p.extras != q.extras ? " extras" : p.own != q.own ? " own" : p.marks != q.marks ? " marks" : p.tags != q.tags ? " tags" : " files"); }
                r.reset(); expect(false, hex(o.id) + ": broken: " + d); continue;
            }
            expect(x.end == WholeCopies::End::NotDone && !r->place().id && r->whole->dont_save().empty(), hex(o.id) + ": refused, and the place is empty: " + x.text); continue; }
        ++ends["whole"];
        expect(same(r->place(), g.seen(o.id, false)), hex(o.id) + ": the place");
        const Def s = in_order(r->saved()), want = in_order(g.seen(o.id));
        bool good = s.vers.size() == want.vers.size();
        std::set<uint32_t> left; // the nearest template with this version has extras nobody can copy: the save holds it as that one has it
        { std::set<uint32_t> once; for (uint32_t up = o.id; up; up = files_.at(up).link) for (auto& v : files_.at(up).vers) if (once.insert(v.id).second && up != o.id && std::any_of(v.extras.begin(), v.extras.end(), [](const Extra& e) { return e.kind > 2; })) left.insert(v.id); }
        left_out += static_cast<int>(left.size());
        for (std::size_t k = 0; good && k < s.vers.size(); ++k) good = s.vers[k].id == want.vers[k].id && (left.contains(s.vers[k].id) || s.vers[k].layer == want.vers[k].layer) && (left.contains(s.vers[k].id) || (s.vers[k].masks == want.vers[k].masks && s.vers[k].links == want.vers[k].links && s.vers[k].tags == want.vers[k].tags));
        expect(good, hex(o.id) + ": the save");
        if (o.known) {
            ++compared;
            for (const Full& f : o.full) for (const Ver& v : s.vers) if (v.id == f.state && !left.contains(v.id)) {
                ++states;
                auto a = f.masks, b = v.masks;
                for (auto* l : {&a, &b}) std::sort(l->begin(), l->end(), [](const Mask& p, const Mask& q) { return p.key < q.key; });
                expect(a == b && f.links == v.links, hex(o.id) + " " + hex(f.state) + ": as in Save Garage's full copy");
            }
        }
        r->live->clear(g.who, kAt);
    }
    if (r) r->clean("real pieces");
    for (auto& [t, c] : ends) std::cout << "     " << c << " x " << t << "\n";
    std::cout << "     compared with full copies: " << compared << " pieces, " << states << " states; versions left as the template has them: " << left_out << "\n";
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    root = argv[1];
    fs::create_directories(root);
    check::Parts parts{{"today", today}, {"straight", straight}, {"rest", rest_the_normal_way}, {"save-and-start", save_and_start}, {"several", several}, {"refusals", refusals}, {"add-step-error", add_step_error},
        {"save-between", save_between}, {"list-moves", list_moves_between}, {"stored-before", stored_before}};
    for (const auto& [name, kind] : {std::pair{"native", K::Native}, {"read", K::Read}, {"write", K::Write}, {"lookup", K::Lookup}, {"any", K::Any}}) for (int how = 0; how < 4; ++how) {
        const bool forever = how & 1, silent = how & 2;
        if (silent && kind != K::Native && kind != K::Write) continue;
        parts.push_back({std::string("fail-") + name + (forever ? "-forever" : "") + (silent ? "-silent" : ""), [=] { failures(kind, forever, silent); }});
    }
    if (argc > 4) real_file = argv[3], real_slice = std::atoi(argv[4]), real_slices = 3; // folder, "real", the file, which third
    parts.push_back({"real", real});
    return check::run(parts, argc > 2 ? argv[2] : "");
}
