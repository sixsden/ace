// Faults that two checkers found in the finished actions. Each part here failed before the fix.
#include "rig.hpp"
#include <atomic>
#include <chrono>
#include <thread>
#include <windows.h>

namespace {
constexpr const char* kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr uint32_t kNight = 0x1116fccb, kNightHair = 0xc9da2588, kBoxers = 0x6afb626b;
using Start = std::function<void(World&)>;
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }

// not there before the fix: these tests are also built with the old sources, to see them fail
template <class L> std::string offer_of(const L& look) { if constexpr (requires { look.offer; }) return look.offer; else return {}; }
template <class S> Reply give_back(S& s, Who w, bool yes) { if constexpr (requires { s.give_back(w, yes); }) return s.give_back(w, yes); else return {How::Failed, "no such thing", {}}; }

const Look& look_of(Rig& r, Who w) { r.run(900); return r.s->status().look[static_cast<int>(w)]; }
void off_in_game(World& g, Who w, uint32_t k, bool place) // the player takes it off without Ace
{
    for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit x) { return x.id == k; });
    std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit x) { return x.id == k; });
    if (place) for (auto& p : g.chars[static_cast<int>(w)].places) if (p == k) p = 0;
    g.sync_places();
}
// Seen in the real game after 5 of 5 loads: an outfit of the story is on and the own hair has another version, for 10 to 13 seconds
void night(World& g, Who w, bool on, bool hair)
{
    g.chars[static_cast<int>(w)].active = on ? kNight : kWornRecord;
    if (hair) for (Kit& k : g.record(w, kBaseLook)) if (role_of(w, k.id) == Role::Hair && is_own(w, k.id)) k.state = on ? kNightHair : kBaseState;
}
fs::path history_of(Rig& r) { return r.folder / "ace-history"; }
bool put_and_save(Rig& r, Who w, uint32_t kit, const char* what) { const bool good = r.does(r.s->put_on(w, r.s->pick(w, kit)), what); r.save(); return good; }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }

// ---- a repair that is interrupted while a piece is out of its place ---------------------------------------------------------
void interrupted(Who w, const Start& start, const std::string& person)
{
    for (int how = 0; how < 5; ++how) {
        Rig r(std::string("found-keeper-") + called(w) + std::to_string(how), [&](World& g) { start(g); g.real_pieces(); g.eyes_fall = false; });
        r.settle();
        r.does(r.s->become(w, person, kFace | kHair), "person");
        r.save();
        Saved s = r.g.last_save;
        uint32_t eyes = 0;
        for (auto& d : s.defs[static_cast<int>(w)]) if (d.id && role_of(w, d.id) == Role::Eyes) { eyes = d.id; for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0; }
        if (!eyes) return; // this person has none that are stored
        r.s->end_disk(); r.s.reset(); r.g.load(s, true); r.start();
        const auto stored = [&] { return in(r.g.state(w).places, eyes); };
        const bool empty = r.until([&] { return !r.g.loading && r.logged("not complete in this save") && !stored(); }, 90'000, 33);
        r.expect(empty == kind_game, "the place is only empty between two ticks when the game forgets a broken copy");
        if (!empty) { r.rules("nothing was taken out"); continue; }
        const std::string what = how == 0 ? "another plugin comes" : how == 1 ? "Ace closes" : how == 2 ? "the other character is played" : how == 3 ? "a mission of 70 seconds" : "a mission of 200 seconds";
        int silent = 0, without = 0;
        const auto watch = [&](int64_t ms, int64_t each) { for (const int64_t end = r.g.now + ms; r.g.now < end;) { r.step(each); if (!stored()) { ++without; const auto& x = r.s->status(); silent += x.wait.empty() && x.dont_save.empty(); } } };
        if (how == 0) { r.s->hold_still("Another plugin is running."); watch(30'000, 66); r.expect(stored(), what + ": the piece goes back all the same"); r.s->hold_still(""); }
        if (how == 1) { r.s->stop(); for (int i = 0; i < 1'000 && !r.s->quiet(); ++i) watch(66, 66); r.expect(r.s->quiet() && stored(), what + ": it is quiet only when the piece is back"); }
        if (how == 2) {
            r.g.play(w == Who::Lucia ? Who::Jason : Who::Lucia); watch(20'000, 66);
            r.expect(r.s->status().wait.find("Play as") != std::string::npos, what + ": says who has to be played");
            watch(200'000, 200); r.g.play(w); watch(40'000, 66);
        }
        if (how == 3 || how == 4) { r.g.mission = true; watch(how == 3 ? 70'000 : 200'000, 200); r.g.mission = false; watch(60'000, 66); }
        r.expect(stored(), what + ": the piece is stored again in the end");
        r.expect(!silent, what + ": never a word less than needed: " + std::to_string(silent) + " of " + std::to_string(without) + " ticks");
        if (how != 1) { r.run(20'000, 66); r.expect(r.s->status().dont_save.empty() && r.s->status().wait.empty(), what + ": the warning ends"); }
        r.nothing_left(what);
    }
    if (!kind_game) return;
    { // saved in that moment: the next load puts it right
        Rig r(std::string("found-gapsave-") + called(w), [&](World& g) { start(g); g.real_pieces(); g.eyes_fall = false; });
        r.settle(); r.does(r.s->become(w, person, kFace | kHair), "person"); r.save();
        const State look = r.now();
        Saved s = r.g.last_save;
        uint32_t eyes = 0;
        for (auto& d : s.defs[static_cast<int>(w)]) if (d.id && role_of(w, d.id) == Role::Eyes) { eyes = d.id; for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0; }
        r.s->end_disk(); r.s.reset(); r.g.load(s, true); r.start();
        if (!r.until([&] { return !r.g.loading && r.logged("not complete in this save") && !in(r.g.state(w).places, eyes); }, 90'000, 33)) return;
        const Saved gap = r.g.save();
        r.load(gap, true); r.run(60'000, 66);
        r.expect(in(r.now().places, eyes) && r.shows(eyes) && r.s->status().dont_save.empty(), "a save from the middle of a repair is repaired after its load:" + differs(r.now(), look));
    }
}

// ---- the game's own change after a load ------------------------------------------------------------------------------------
void at_night(Who w, const Start& start, const Wardrobe& x, const std::string& person)
{
    for (int how = 0; how < 6; ++how) { // bit 0: a person too. 0, 1: hair and outfit. 2, 3: the outfit only. 4, 5: it stays like that for longer than Ace waits
        Rig r(std::string("found-night-") + called(w) + std::to_string(how), [&](World& g) { start(g); g.record(w, kNight) = {{0x44444444}, {0x55555555}}; for (auto& c : g.chars) c.places[12] = 0; });
        r.settle();
        const bool hair = how < 2 || how > 3;
        const State first = r.now();
        if (how & 1) r.does(r.s->become(w, person, kFace | kHair), "person");
        put_and_save(r, w, x.watches[1], "watch");
        const State look = r.now();
        const Saved s = r.g.last_save;
        r.load(s, true);
        r.g.load(s, false); r.g.reread_at = -1; night(r.g, w, true, hair); // the same save once more: nothing is missing this time
        r.run(how < 4 ? 11'000 : 26'000, 33);
        night(r.g, w, false, hair);
        r.run(30'000, 66);
        r.expect(r.listed(x.watches[1]) && r.s->status().can_undo, "Ace still knows its own piece after the night outfit");
        r.alike_now(look, "nothing was changed for it");
        if (how < 4) {
            r.does(r.s->undo(w), "undo");
            if (how & 1) r.does(r.s->undo(w), "undo of the person");
            r.alike_now(first, "back to the first look");
        } else { r.does(r.s->take_off(w, x.watches[1]), "take off"); r.expect(!r.shows(x.watches[1]), "off"); }
    }
    { // saved while the game has the night clothes on: nothing of Ace's has changed
        Rig r(std::string("found-nightsave-") + called(w), [&](World& g) { start(g); g.record(w, kNight) = {{0x44444444}, {0x55555555}}; });
        r.settle(); r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "watch");
        night(r.g, w, true, true); r.run(500); r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "says saved: " + r.s->status().news_text);
    }
    { // nothing starts while the outfit of the story is on: its clothes would be copied over the own ones
        Rig r(std::string("found-early-") + called(w), [&](World& g) { start(g); g.record(w, kNight) = {{0x44444444}, {0x55555555}}; });
        r.settle(); r.save();
        const State day = r.now();
        r.s->end_disk(); r.s.reset(); r.g.load(r.g.last_save, false); r.g.reread_at = -1; night(r.g, w, true, true); r.start();
        r.run(12'000); r.expect(!r.s->status().ready, "waits for the day clothes");
        night(r.g, w, false, true); r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "watch"); r.does(r.s->undo(w), "undo");
        r.alike_now(day, "the day look is back");
    }
}

// ---- own shoes, other shoes, the own ones again ----------------------------------------------------------------------------
void own_again(Who w, const Start& start, const Wardrobe& x)
{
    const uint32_t own = x.shoes[0], other = x.shoes[1];
    for (int how = 0; how < 6; ++how) {
        Rig r(std::string("found-own-") + called(w) + std::to_string(how), start);
        r.settle();
        const State first = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, other)), "other shoes");
        r.expect(r.listed(other), "the other shoes are Ace's");
        if (how == 5) r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch too");
        r.does(r.s->put_on(w, r.s->pick(w, own)), "the own shoes again");
        r.expect(!r.listed(own), "the own shoes are not Ace's");
        if (how < 5) r.alike_now(first, "it is the first look");
        if (how == 0 || how == 4) {
            if (how == 4) { r.save(); r.load(r.g.last_save, true); }
            r.refuses(r.s->own_look(w).how == How::Working ? (r.finish(), r.s->reply()) : r.s->reply(), "own look already", "own look");
            r.alike_now(first, "the own shoes stay on");
        }
        if (how == 1) { (void)r.s->take_off(w, own); r.finish(); r.expect(r.s->reply().how == How::Failed && r.s->reply().text.find("saved outfit") == std::string::npos, "take off says what is true: " + r.s->reply().text); r.alike_now(first, "and changes nothing"); }
        if (how == 2) { r.does(r.s->undo(w), "undo"); r.expect(r.shows(other) && r.listed(other), "undo brings the other shoes, and they are Ace's again"); r.does(r.s->undo(w), "undo"); r.alike_now(first, "and then the own ones"); }
        if (how == 3) { (void)r.s->remove(w, {own}); yes(r); r.expect(r.s->reply().how == How::Done && !r.shows(own), "they can still come off on Wearing"); r.does(r.s->undo(w), "undo"); r.alike_now(first, "back on"); }
        if (how == 5) { r.does(r.s->own_look(w), "own look"); r.expect(!r.shows(x.watches[1]) && r.shows(own), "only the watch goes, the own shoes stay"); r.alike_now(first, "the first look"); }
        r.nothing_left("own again");
    }
}

// ---- taken off by the player while Ace was not there -----------------------------------------------------------------------
void taken_off(Who w, const Start& start, const Wardrobe& x)
{
    const uint32_t watch = x.watches[1];
    for (int how = 0; how < 4; ++how) { // 0: no. 1: yes. 2: its place is empty too. 3: not answered, then put on again by the player
        Rig r(std::string("found-off-") + called(w) + std::to_string(how), start, how == 1);
        r.settle();
        put_and_save(r, w, watch, "watch");
        r.s->end_disk(); r.s.reset();
        off_in_game(r.g, w, watch, how == 2);
        r.g.start_save(); r.g.step(3'000);
        const Saved s = r.g.last_save;
        const State off = r.now();
        r.g.load(s, true); r.start(); r.run(95'000, 66);
        r.alike_now(off, "the watch is not put back without being asked");
        r.expect(r.s->status().dont_save.empty() && r.s->status().ready, "and nothing is wrong");
        const std::string offer = offer_of(look_of(r, w));
        if (how == 2) { r.expect(offer.empty() && look_of(r, w).note.empty(), "its place is empty: it was taken off, nothing to ask"); continue; }
        r.expect(offer.find("Put it back on?") != std::string::npos, "asks: " + offer);
        if (how == 0) {
            r.expect(give_back(*r.s, w, false).how == How::Done && offer_of(look_of(r, w)).empty(), "no: the question is gone");
            r.load(s, true); r.run(40'000, 66);
            r.expect(offer_of(look_of(r, w)).empty(), "and does not come back with the same save");
            r.alike_now(off, "still off");
        }
        if (how == 1) {
            r.expect(give_back(*r.s, w, true).how == How::Done, "yes");
            r.run(20'000, 66);
            r.expect(r.s->status().news_text.find("Back on: ") == 0, "and it says so: " + r.s->status().news_text); r.expect(r.shows(watch) && r.listed(watch) && r.s->status().dont_save.empty(), "the watch is on again: " + r.s->status().news_text);
            r.does(r.s->undo(w), "undo"); r.expect(!r.shows(watch), "off again");
        }
        if (how == 3) { r.does(r.s->put_on(w, r.s->pick(w, watch)), "put on by hand"); r.expect(offer_of(look_of(r, w)).empty(), "the question is gone"); }
        r.nothing_left("taken off");
    }
    { // a head, eyes and hair are never asked about, the watch still is
        Rig r(std::string("found-offmix-") + called(w), start);
        r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.hair[1])), "hair");
        put_and_save(r, w, watch, "watch");
        r.s->end_disk(); r.s.reset();
        off_in_game(r.g, w, watch, false); off_in_game(r.g, w, x.hair[1], false);
        r.g.start_save(); r.g.step(3'000);
        r.g.load(r.g.last_save, true); r.start(); r.run(95'000, 66);
        r.expect(r.shows(x.hair[1]) && !r.shows(watch), "the hair comes back, the watch not");
        r.expect(!offer_of(look_of(r, w)).empty() && r.s->status().dont_save.empty(), "and the watch is asked about");
    }
    { // two steps, both watches gone from everywhere: more than one save fits, and nothing of Ace's is on. No note
        Rig r(std::string("found-quiet-") + called(w), start);
        r.settle();
        r.save();
        put_and_save(r, w, watch, "watch");
        off_in_game(r.g, w, watch, true); r.run(2'000); r.save();
        r.load(r.g.last_save, true); r.run(40'000, 66);
        r.expect(look_of(r, w).note.empty() && !r.shows(watch), "nothing to tell the player: " + look_of(r, w).note);
    }
}

// The trousers were taken off and boxers went on. The game does not keep the boxers: the trousers must not come back for that
void not_what_was_taken_off(const Start& start, const Wardrobe& x)
{
    const Who w = Who::Jason;
    Rig r("found-boxers", [&](World& g) { start(g); for (KitList* l : {&g.record(w, kWornRecord), &g.bodies[static_cast<int>(w)]}) std::erase_if(*l, [](Kit k) { return k.id == kBoxers; }); });
    r.settle(); r.save();
    const State before = r.now();
    (void)r.s->clothes_off(w); yes(r);
    r.expect(r.s->reply().how == How::Done && r.shows(kBoxers) && !r.shows(x.shoes[0]), "clothes are off, boxers on: " + r.s->reply().text);
    r.save();
    Saved s = r.g.last_save;
    r.s->end_disk(); r.s.reset(); r.g.pinned.erase(kBoxers);
    for (auto& [slot, l] : s.records[static_cast<int>(w)]) std::erase_if(l, [](Kit k) { return k.id == kBoxers; });
    r.g.load(s, true); r.start(); r.run(95'000, 66);
    r.expect(!r.shows(x.shoes[0]) && !has(r.now().find(kWornRecord)->kits, x.shoes[0]), "what was taken off stays off");
    r.expect(offer_of(look_of(r, w)).empty(), "and nobody asks about it");
    (void)r.s->undo(w); yes(r); // it may ask: the boxers are gone since
    r.expect(r.s->reply().how == How::Done && r.shows(x.shoes[0]), "undo is still there, and brings the clothes back: " + r.s->reply().text);
}

// ---- Ace's own files ---------------------------------------------------------------------------------------------------------
void files(Who w, const Start& start, const Wardrobe& x)
{
    const std::wstring names[] = {L"\x4e2d\x6587.txt", L"\x0416-\x05d0-long name.txt", L"000001-\x0416.txt"};
    for (std::size_t i = 0; i < std::size(names); ++i) {
        Rig r(std::string("found-name-") + called(w) + std::to_string(i), start, true);
        r.settle(); r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "watch"); r.save();
        const Saved s = r.g.last_save;
        r.s->end_disk(); r.s.reset();
        { std::ofstream f(history_of(r) / names[i]); f << "x"; }
        r.g.load(s, true); r.start(); r.run(60'000, 100);
        r.expect(r.s->status().ready && r.listed(x.watches[1]), "a file with a strange name does not stop Ace: " + r.s->status().why_not);
        if (r.s->status().ready) r.does(r.s->undo(w), "undo");
    }
    // "Don't save", then its files are damaged, then a start with the bad save
    for (int harm = 0; harm < 7; ++harm) {
        Rig r(std::string("found-danger-") + called(w) + std::to_string(harm), start, true);
        r.settle(); put_and_save(r, w, x.watches[1], "watch");
        const Saved good = r.g.last_save;
        r.g.eats_row = true; r.g.more_rows(30);
        (void)r.s->become(w, w == Who::Lucia ? kNine : "billy", kHair); yes(r); r.run(2'000);
        r.expect(!r.s->status().dont_save.empty(), "a change that went wrong: don't save");
        r.g.start_save(); const Saved bad = r.g.last_save; r.run(3'000); r.s->end_disk(); r.s.reset();
        const fs::path one = history_of(r) / "danger.txt", two = history_of(r) / "danger-2.txt", look = history_of(r) / "danger-look.txt";
        std::error_code e;
        const auto half = [&](const fs::path& f) { if (fs::exists(f, e)) fs::resize_file(f, fs::file_size(f, e) / 2, e); };
        if (harm == 1) half(one);
        if (harm == 2) fs::resize_file(one, 0, e);
        if (harm == 3) fs::remove(one, e);
        if (harm == 4) { half(one); half(two); }
        if (harm == 5) { half(one); half(two); half(look); }
        if (harm == 6) { fs::remove(two, e); half(one); fs::remove(look, e); }
        r.g.eats_row = false;
        r.g.load(bad, true); r.start(); r.run(60'000, 66);
        r.expect(!r.s->status().dont_save.empty(), "still says not to save, harm " + std::to_string(harm));
        if (harm) r.expect(harm == 3 || r.logged("damaged"), "and the log says that a file is damaged");
        r.load(good, false); r.run(60'000, 66);
        r.expect(r.s->status().dont_save.empty() && r.s->status().ready, "a good save ends it, harm " + std::to_string(harm) + ": " + r.s->status().dont_save);
        r.load(good, true); r.expect(r.s->status().dont_save.empty(), "for good, harm " + std::to_string(harm));
    }
    for (int harm = 0; harm < 3; ++harm) { // the files of the newest step and of the save are cut, empty or gone. An older look fits badly: nothing of it is put on
        Rig r(std::string("found-lost-step-") + called(w) + std::to_string(harm), start);
        r.settle();
        put_and_save(r, w, x.watches[1], "watch"); put_and_save(r, w, x.shirts[1], "shirt");
        r.does(r.s->take_off(w, x.watches[1]), "the watch off"); r.save();
        const State is = r.now();
        const Saved s = r.g.last_save;
        r.s->end_disk(); r.s.reset();
        std::vector<fs::path> hurt;
        fs::path newest;
        for (auto& f : fs::directory_iterator(history_of(r))) { const auto n = f.path().filename().string(); if (n.ends_with("mark.txt")) hurt.push_back(f.path()); if (n.ends_with("step.txt") && f.path() > newest) newest = f.path(); }
        hurt.push_back(newest);
        std::error_code e;
        for (auto& f : hurt) if (harm == 2) fs::remove(f, e); else fs::resize_file(f, harm ? 0 : fs::file_size(f, e) / 2, e);
        r.g.load(s, true); r.start(); r.run(95'000, 66);
        r.alike_now(is, "nothing old is put on");
        r.expect(r.s->status().dont_save.empty() && offer_of(look_of(r, w)).empty(), "no false warning and no question: " + r.s->status().dont_save);
        r.expect(!look_of(r, w).note.empty(), "but it says that something doesn't fit");
    }
}

// Make-up of a person that is in no outfit and in no place any more: somebody has taken it away. Not stored into the save again
void make_up_gone(Who w, const Start& start, const std::string& person)
{
    Rig r(std::string("found-makeup-") + called(w), start);
    r.settle(); r.does(r.s->become(w, person, kFace | kHair), "person"); r.save();
    uint32_t paint = 0;
    for (uint32_t k : r.now().places) if (k && (role_of(w, k) == Role::Overlay || role_of(w, k) == Role::Decal || role_of(w, k) == Role::Lashes || role_of(w, k) == Role::Brows)) paint = k;
    r.expect(paint != 0, "the person has make-up that is stored");
    r.s->end_disk(); r.s.reset();
    off_in_game(r.g, w, paint, true); r.g.start_save(); r.g.step(3'000);
    r.g.load(r.g.last_save, true); r.start(); r.run(95'000, 66);
    r.expect(!in(r.now().places, paint) && !r.shows(paint), "it is not stored again");
    r.expect(r.s->status().dont_save.empty() && !look_of(r, w).note.empty(), "a note, no warning: " + r.s->status().dont_save);
}

// ---- a save that has lost the face -------------------------------------------------------------------------------------------
void no_head(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("found-nohead-") + called(w), [&](World& g) {
        start(g);
        for (const uint32_t k : {0xf5434f36u, 0x39d4343au, kBoxers}) g.pinned.insert(k);
        for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit k) { return role_of(w, k.id) == Role::Head; });
        std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit k) { return role_of(w, k.id) == Role::Head; });
        const Person* bozer = nullptr; // the eyes of somebody else are still there: a look seen in a save
        for (const Person& p : people()) if (p.who == w && !bozer) for (Kit k : kits(p.face)) if (k.id == (w == Who::Jason ? 0x75cdc97bu : 0xf64d90b8u)) bozer = &p;
        if (bozer) for (Kit k : kits(bozer->face)) if (role_of(w, k.id) == Role::Eyes) { g.pinned.insert(k.id); g.record(w, kBaseLook).push_back(k); }
    });
    r.settle();
    if (look_records(r.now()).empty()) return; // the lists call nothing in it a face
    (void)r.s->remove(w, {x.shoes[0]}); yes(r);
    r.expect(r.s->reply().how == How::Done && !r.shows(x.shoes[0]), "shoes come off without a head: " + r.s->reply().text);
    if (r.s->reply().how == How::Done) { r.does(r.s->undo(w), "undo"); r.expect(r.shows(x.shoes[0]), "and on again"); }
}
// ---- every storage place is taken --------------------------------------------------------------------------------------------
void full(Who w, const Start& start, const Wardrobe& x, const std::string& person)
{
    const Person* p = find_person(w, person);
    std::vector<uint32_t> left; // pieces of a face nobody wears any more, stored by a tool that is not Ace
    for (const auto* some : {&p->face, &p->hair}) for (const Kit k : kits(*some)) if (left.size() < 2 && needs_place(w, k.id) && role_of(w, k.id) != Role::Eyes && std::find(left.begin(), left.end(), k.id) == left.end()) left.push_back(k.id);
    if (left.size() < 2) for (const Person& q : people()) if (q.who == w && q.model_key && left.size() < 2) for (const Kit k : kits(q.face)) if (left.size() < 2 && role_of(w, k.id) == Role::Head && needs_place(w, k.id) && std::find(left.begin(), left.end(), k.id) == left.end()) left.push_back(k.id);
    if (left.size() < 2) { ++failures; return; }
    const auto fill = [&](World& g, bool leftovers) {
        start(g);
        for (int i = 2; i < 22; ++i) if (auto& at = g.chars[static_cast<int>(w)].places[i]; !at) at = 0x70007000u + static_cast<uint32_t>(i) * 0x10001u;
        if (leftovers) for (int i = 0; i < 2; ++i) g.chars[static_cast<int>(w)].places[10 + i] = left[static_cast<std::size_t>(i)];
        for (const uint32_t k : left) g.pinned.insert(k);
        g.sync_places();
    };
    {
        Rig r(std::string("found-full-") + called(w), [&](World& g) { fill(g, true); });
        for (const uint32_t k : left) r.foreign[static_cast<int>(w)].erase(k);
        r.settle();
        const State first = r.now();
        r.expect(r.s->places_needed(w, {r.s->pick(w, x.watches[1])}).free == 0, "no place is free");
        if (r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch, without a question")) {
            r.expect(in(r.now().places, x.watches[1]), "it uses the place of a face nobody wears");
            r.expect(in(r.now().places, left[0]) != in(r.now().places, left[1]), "and only one of them");
            r.save(); r.load(r.g.last_save, true);
            r.expect(r.shows(x.watches[1]), "it is there after a start");
            r.does(r.s->undo(w), "undo");
            r.expect(r.now().places == first.places, "Undo stores the old piece again:" + differs(r.now(), first));
        }
        r.nothing_left("full");
    }
    Rig r(std::string("found-full-no-") + called(w), [&](World& g) { fill(g, false); });
    r.settle();
    const State first = r.now();
    const std::string why = "it needs 1 storage place, and none is free. Your outfits or another tool use the others.";
    (void)r.s->put_on(w, r.s->pick(w, x.hair[1])); r.finish();
    r.expect(r.s->reply().how == How::Failed && r.s->reply().text.find(why) != std::string::npos, "hair says who has the places: " + r.s->reply().text);
    (void)r.s->put_on(w, r.s->pick(w, x.watches[1])); r.finish();
    r.expect(r.s->reply().how == How::Asking && r.s->reply().text.find("your outfits or another tool use them") != std::string::npos, "a watch asks, and says it too: " + r.s->reply().text);
    r.s->answer(false); r.run(500);
    const int need = r.s->places_needed(w, person, kFace | kHair).more;
    (void)r.s->become(w, person, kFace | kHair); r.finish();
    r.expect(need > 1 && r.s->reply().text.find("it needs " + std::to_string(need) + " storage places, and none is free") != std::string::npos, "a person counts as the menu does, " + std::to_string(need) + ": " + r.s->reply().text);
    r.alike_now(first, "nothing was changed");
    r.nothing_left("full, no");
}

// ---- something went wrong, and the player loads the last save, as Ace says ------------------------------------------------------
void loaded_as_told(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("found-told-") + called(w), start);
    r.settle();
    r.save();
    const Saved good = r.g.last_save;
    // the game has stored something since: the save is not exactly what was there before the step
    r.g.chars[static_cast<int>(w)].places[13] = 0x71017101u; r.g.sync_places(); r.foreign[static_cast<int>(w)].clear();
    r.run(2'000);
    r.g.break_native(ace::live::n::kCopyToRecord, Bad::Silent, 2);
    (void)r.s->put_on(w, r.s->pick(w, x.ink[1])); yes(r); // goes into every outfit of the look, and nothing goes off for it
    r.g.mend(); r.g.mistakes.clear();
    r.expect(!r.s->status().dont_save.empty(), "the warning is there: " + r.s->reply().text);
    r.load(good, true); r.run(60'000, 66);
    r.expect(r.s->status().dont_save.empty(), "the save from before has nothing of it: " + r.s->status().dont_save);
}
// another program holds a file of the history for a moment, as a virus scanner does: that is no full disk
void held_file(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("found-held-") + called(w), start);
    r.settle();
    const fs::path file = r.folder / "ace-history" / "000001-step.txt"; fs::create_directories(file.parent_path());
    const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    r.expect(h != INVALID_HANDLE_VALUE, "the file is held");
    std::atomic<bool> stop = false;
    std::thread scanner([&] {
        while (!stop && !fs::exists(fs::path(file) += ".new")) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        CloseHandle(h);
    });
    (void)r.s->put_on(w, r.s->pick(w, x.ink[1])); yes(r);
    stop = true; scanner.join();
    r.expect(r.s->reply().how == How::Done, "a file held for a moment stops nothing: " + r.s->reply().text);
}
// As in the game, the files have their own thread here. A busy disk needs its time, and that is not the time of the game: this one runs a hundred times faster
void slow_disk(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("found-slow-") + called(w), start, true);
    r.settle();
    const fs::path file = r.folder / "ace-history" / "000001-step.txt"; fs::create_directories(file.parent_path());
    const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    r.expect(h != INVALID_HANDLE_VALUE, "the file is held");
    std::thread scanner([&] { std::this_thread::sleep_for(std::chrono::milliseconds(1'500)); CloseHandle(h); });
    const auto from = std::chrono::steady_clock::now();
    (void)r.s->put_on(w, r.s->pick(w, x.ink[1]));
    while (r.s->busy() && std::chrono::steady_clock::now() - from < std::chrono::seconds(60)) { if (r.s->reply().how == How::Asking) r.s->answer(true); r.step(33); }
    scanner.join();
    r.expect(r.s->reply().how == How::Done, "a slow disk stops nothing: " + r.s->reply().text);
}
// a look without a face, or without eyes: said, with a way out
void face_note(Who w, const Start& start)
{
    for (const Role gone : {Role::Head, Role::Eyes}) {
        Rig r(std::string("found-note-") + called(w) + (gone == Role::Head ? "h" : "e"), [&](World& g) { start(g); for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit k) { return role_of(w, k.id) == gone; }); });
        r.settle(); r.run(30'000, 66);
        r.expect(look_of(r, w).note.find(std::string(gone == Role::Head ? "The face" : "The eyes") + " of this look") == 0, "says what is missing: " + look_of(r, w).note);
        r.expect(look_of(r, w == Who::Lucia ? Who::Jason : Who::Lucia).note.empty(), "and not for the other one: " + look_of(r, w == Who::Lucia ? Who::Jason : Who::Lucia).note);
    }
}

// ---- cards that can never go on say why --------------------------------------------------------------------------------------
template <class P> bool never(const P& p) { if constexpr (requires { p.never; }) return p.never; else return false; }
void cards(Who w)
{
    Rig r(std::string("found-cards-") + called(w));
    r.settle();
    int hairy = 0, other = 0, phones = 0, tattoos = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (table.is_child(it.id)) continue;
        if (it.who && !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason))) { // on no card of this one. Picked all the same it is refused and marked
            if (static_cast<int>(it.tab) > 2) continue;
            if (const Pick p = r.s->pick(w, it.id); p.problem.find("'s body. It can't go on") != std::string::npos) { ++other; r.expect(!p.ok() && never(p), "a piece for the other body is marked"); }
            continue;
        }
        const bool zone = table.where(it.id).category == 0xe232c2d2 || table.where(it.id).category == 0xa34e73fa;
        if (static_cast<int>(it.tab) > 2 && !zone) continue;
        const Pick p = r.s->pick(w, it.id);
        r.expect(p.ok() || p.problem.find("Pick the part yourself") == std::string::npos, "nothing to pick on a card: " + std::string(it.name) + ": " + p.problem);
        if (it.kind_name == "Body hair") { ++hairy; r.expect(p.ok() && p.entry.part == Part::BodyLayer && p.entry.slot, "body hair goes on as a part of the body: " + ace::hash::hex(it.id) + " " + p.problem); }
        if (p.problem.find("'s body. It can't go on") != std::string::npos) { ++other; r.expect(never(p), "a piece for the other body is marked"); }
        if (it.name.find("Phone Case") != std::string_view::npos) { ++phones; r.expect(!p.ok() && never(p), "a phone case is marked: " + p.problem); }
        if (zone) { ++tattoos; r.expect(p.ok() && p.entry.part == Part::Tattoo, "a face tattoo goes on as one: " + p.problem); }
    }
    r.expect(hairy > 0 && other > 0 && phones > 0 && tattoos == 27, "all kinds were there: " + std::to_string(hairy) + " " + std::to_string(other) + " " + std::to_string(phones) + " " + std::to_string(tattoos));
}
// what the list says about loading is what the rule about wearers says: nobody a child's piece is on is ever asked
void loading(Who w)
{
    Rig r(std::string("found-loading-") + called(w));
    const Pieces lists(table, &items_index);
    int asked = 0, no_way = 0, wrong = 0, by_save = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        bool can = it.access == ace::items::Access::loaded;
        by_save += it.loaded && it.access > ace::items::Access::can_ask; // ready in every scan, but only because the save that was loaded had it stored
        for (uint32_t n = 0; n < it.carrier_count && !can; ++n) can = lists.to_ask(items_index.carrier(i, n).model, it) != nullptr;
        can = can && !table.is_child(it.id);
        wrong += can != lists.can_load(it.id), asked += can && it.access == ace::items::Access::can_ask, no_way += !can;
    }
    r.expect(!wrong && asked > 30'000 && no_way > 5'000, "the list and the wearers agree: " + std::to_string(wrong) + " wrong, " + std::to_string(asked) + " to ask for, " + std::to_string(no_way) + " without a way");
    r.expect(by_save > 0 && by_save < 50, "a few were ready only through the save: " + std::to_string(by_save));
    // so the running game is asked first: a pair of her boots, his jeans, and no list knows a way to them
    const uint32_t boots = w == Who::Lucia ? 0x161b39d8 : 0xf743d19b;
    for (const bool has_it : {false, true}) {
        Rig g(std::string("found-here-") + called(w) + (has_it ? "1" : "0"), [&](World& x) { x.who = w; if (has_it) x.pinned.insert(boots); });
        g.settle();
        g.expect(!lists.can_load(boots) && g.s->here(boots) == has_it, "only the game knows");
        (void)g.s->put_on(w, g.s->pick(w, boots)); yes(g);
        g.expect((g.s->reply().how == How::Done) == has_it && g.shows(boots) == has_it, "on when the game has it, else refused: " + g.s->reply().text);
        g.rules("boots");
    }
}
// on as a piece of the outfit, kept, and off again without a trace. The clothes stay on
void body_hair(Who w, const Start& start)
{
    std::vector<uint32_t> some[2]; // the game has it, somebody has to bring it
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (it.kind_name != "Body hair" || table.is_child(it.id) || is_own(w, it.id) || (it.who && !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason)))) continue;
        if (auto& l = some[!it.loaded]; l.size() < 2 && (it.loaded || !people_with_kit(w, it.id).empty())) l.push_back(it.id);
    }
    int done = 0;
    for (const bool brought : {false, true}) for (const uint32_t k : some[brought]) {
        Rig r("found-hairy-" + ace::hash::hex(k) + called(w), [&](World& g) { start(g); if (!brought) g.pinned.insert(k); g.real_pieces(); });
        r.settle();
        const State before = r.now();
        const Pick p = r.s->pick(w, k);
        if (p.never || has(before.find(kWornRecord)->kits, k)) continue;
        const std::string what = "body hair " + ace::hash::hex(k);
        (void)r.s->put_on(w, p); yes(r);
        r.expect(r.s->reply().how == How::Done && r.shows(k), what + ": is on, says " + r.s->reply().text);
        const State on = r.now();
        for (const uint32_t slot : look_records(on)) r.expect(has(on.find(slot)->kits, k), what + ": in every outfit with the face, as in the saves");
        r.expect(!has(on.find(kWornRecord)->kits, k), what + ": and not in the clothes too, or it would be there twice");
        for (const Kit c : before.find(kWornRecord)->kits) r.expect(has(on.find(kWornRecord)->kits, c.id), what + ": the clothes stay on: " + r.s->name(w, c.id));
        r.save(); r.load(r.g.last_save, true);
        r.expect(r.shows(k) && r.s->status().dont_save.empty(), what + ": still on after a start, " + r.s->status().dont_save);
        r.alike_now(on, what + ": the same after a start");
        (void)r.s->undo(w); yes(r);
        r.alike_now(before, what + ": undo brings back exactly what was there");
        (void)r.s->put_on(w, p); yes(r);
        (void)r.s->take_off(w, k); yes(r);
        r.expect(!r.shows(k), what + ": off again, says " + r.s->reply().text);
        r.alike_now(before, what + ": nothing of it is left");
        ++done;
    }
    Rig r(std::string("found-hairy-") + called(w));
    r.expect(done > 0, "some body hair was tried");
    std::printf("     body hair for %s: %d tried\n", called(w), done);
}
// a piece whose group is only a guess never counts as cover
void a_guess()
{
    constexpr uint32_t kGuess = 0x68f82400, kBra = 0x39d4343a, kBriefs = 0xf5434f36;
    uint32_t trousers = 0; // hers, always ready, and surely trousers
    for (uint32_t n = 0; n < items_index.size() && !trousers; ++n) if (const auto it = items_index.at(n); it.kind_name == "Pants" && it.loaded && !it.probably && it.who == ace::items::kLucia && !table.is_child(it.id) && it.name.find("Nudist") == std::string_view::npos && it.name.find("Story Piece") == std::string_view::npos) trousers = it.id;
    const auto i = items_index.find(kGuess);
    const auto start = [&](bool top) { return [=](World& g) {
        g.who = Who::Lucia;
        for (const uint32_t k : {kGuess, kBra, kBriefs, trousers}) g.pinned.insert(k);
        for (KitList* l : {&g.record(Who::Lucia, kWornRecord), &g.bodies[0]}) std::erase_if(*l, [](Kit k) { const auto n = items_index.find(k.id); return n >= 0 && items_index.at(static_cast<uint32_t>(n)).tab == ace::items::Tab::clothing; });
        for (KitList* l : {&g.record(Who::Lucia, kWornRecord), &g.bodies[0]}) { l->push_back({trousers}); l->push_back({top ? kGuess : kBra}); }
    }; };
    static_assert(static_cast<int>(Who::Lucia) == 0);
    { Rig r("found-guess-off", start(true)); r.expect(i >= 0 && items_index.at(static_cast<uint32_t>(i)).probably, "the test's piece is a guess"); r.settle(); (void)r.s->remove(Who::Lucia, {trousers}); yes(r); r.expect(r.shows(kBra) && r.shows(kBriefs), "a guess is no cover: underwear is on, says " + r.s->reply().text); }
    { Rig r("found-guess-gone", start(true)); r.settle(); (void)r.s->remove(Who::Lucia, {kGuess}); yes(r); r.expect(r.shows(kBra), "the guess comes off: underwear is on, says " + r.s->reply().text); }
    { Rig r("found-guess-on", start(false)); r.settle(); (void)r.s->put_on(Who::Lucia, r.s->pick(Who::Lucia, kGuess)); yes(r); r.expect(r.s->reply().how != How::Done || !r.shows(kGuess) || r.shows(kBra), "the guess goes on over underwear, says " + r.s->reply().text); }
}
} // namespace

void found(Who w, int part, const Start& start, const Wardrobe& x, const std::string& his_person)
{
    const std::string person = w == Who::Lucia ? kNine : his_person;
    switch (part) {
    case 0: return interrupted(w, start, person);
    case 1: return at_night(w, start, x, person);
    case 2: return own_again(w, start, x);
    case 3: return taken_off(w, start, x);
    case 4: files(w, start, x); return make_up_gone(w, start, person);
    case 5: return no_head(w, start, x);
    case 6: if (w == Who::Jason) not_what_was_taken_off(start, x); return;
    case 7: return full(w, start, x, person);
    case 8: cards(w); loading(w); if (w == Who::Lucia) a_guess(); return body_hair(w, start);
    case 9: loaded_as_told(w, start, x); held_file(w, start, x); slow_disk(w, start, x); return face_note(w, start);
    }
}
