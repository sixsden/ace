// The faults the face test had with other saves, a second person over the first, and copies that are not complete: none of
// them may be in the menu's actions either.
#include "rig.hpp"

namespace {
constexpr const char *kStrip = "s_f_x_pg_stripclubdancers_00_face10", *kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr uint32_t kStripHead = 0xa21ba642, kStripEyes = 0x39c2df7a, kNineHead = 0xaec9b72f, kNineEyes = 0xf64d90b8;
constexpr Who kHer = Who::Lucia;

Saved early(Saved s) // from early in the story: two outfits are still empty, another has fewer pieces
{
    s.records[0][0x2750d0b2].clear();
    s.records[0][0xa714bf1a].clear();
    std::erase_if(s.records[0][kBaseLook], [&](Kit k) { const Role r = role_of(kHer, k.id); return r != Role::Head && r != Role::Eyes && k.id % 3 == 0; });
    return s;
}
Saved without_textures(Saved s, uint32_t kit) { for (auto& l : s.defs) for (auto& d : l) if (d.id == kit) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0; return s; }
void real(World& g) { g.real_pieces(); g.eyes_fall = true; }
void restart(Rig& r, const Saved& x) { r.load(x, true); r.run(20'000, 66); }
bool same_records(const State& a, const State& b) { return alike(a, b); }

void other_saves()
{
    for (int how = 0; how < 3; ++how) {
        Rig r("older-early-" + std::to_string(how), real);
        r.settle();
        const Saved own = r.g.save();
        r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save();
        const Saved dancer = r.g.last_save;
        const State with = r.now();
        if (how == 1) { r.does(r.s->undo(kHer), "undo"); r.save(); }
        Saved x = early(own);
        if (how == 2) { for (auto& [slot, l] : x.records[0]) for (Kit& k : l) if (role_of(kHer, k.id) == Role::Eyes) k.id = kNineEyes; x.places[0][3] = kNineEyes; x.defs[0][3] = from_files(kNineEyes, Kin::Whole); r.first_places[0][3] = kNineEyes; }
        restart(r, x);
        const State here = r.now();
        r.expect(r.s->status().dont_save.empty(), "a healthy save from early in the story is no alarm: " + r.s->status().dont_save);
        const int writes = r.g.writes;
        r.s->undo(kHer); r.finish();
        r.expect(alike(r.now(), here) && r.g.writes == writes, "Undo writes no other save's look into it: " + r.s->reply().text);
        r.does(r.s->become(kHer, kNine, kFace | kHair), "another person"); r.expect(r.shows(kNineEyes) && r.shows(kNineHead), "with her eyes");
        r.save(); r.does(r.s->undo(kHer), "undo there"); r.alike_now(here, "that save's own look is back"); r.save();
        restart(r, dancer);
        r.expect(r.s->status().dont_save.empty() && same_records(r.now(), with), "the save with the dancer is as it was: " + r.s->status().dont_save + differs(r.now(), with));
        r.does(r.s->undo(kHer), "and can still be undone"); r.expect(!r.shows(kStripHead), "off");
    }
}
void one_over_the_other()
{
    Rig r("older-over", real);
    r.settle();
    const State first = r.now();
    r.does(r.s->become(kHer, kStrip, kFace | kHair), "one"); r.save(); const Saved a = r.g.last_save; const State one = r.now();
    r.does(r.s->become(kHer, kNine, kFace | kHair), "the other over her"); r.save(); const Saved b = r.g.last_save;
    r.expect(!r.shows(kStripHead) && !r.shows(kStripEyes) && r.shows(kNineEyes), "only the second one");
    restart(r, b); r.does(r.s->undo(kHer), "undo"); r.alike_now(one, "back to the first"); r.expect(r.shows(kStripEyes), "with her eyes");
    r.does(r.s->undo(kHer), "undo"); r.alike_now(first, "back to Lucia"); r.save();
    restart(r, a); r.does(r.s->undo(kHer), "undo in the older save"); r.alike_now(first, "Lucia is back there too");
    r.nothing_left("over");
}
void eyes_not_on_screen()
{
    { // the lists are right, the picture is not
        Rig r("older-screen", real);
        r.settle();
        r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save(); r.run(2'000);
        std::erase_if(r.g.body(), [](Kit k) { return k.id == kStripEyes; });
        r.s->become(kHer, kStrip, kFace | kHair); r.finish();
        const std::string said = r.s->reply().text;
        r.expect((r.s->reply().how == How::Failed && said.find("not on screen") != std::string::npos), "no Done while she has no eyes: " + said);
        r.run(20'000);
        r.expect(r.s->status().news_text.find("not on screen") != std::string::npos, "and the menu says it by itself: " + r.s->status().news_text);
        r.run(900);
        for (const Piece& p : r.s->wearing(kHer).pieces) if (p.kit.id == kStripEyes) r.expect(p.shows == r.shows(kStripEyes), "the Wearing list says it as well");
    }
    { // the eyes fell off and Ace has no files: put on again they have to be there
        Rig r("older-again", real);
        r.settle();
        r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save();
        const Saved x = r.g.last_save;
        r.s->end_disk(); r.s.reset();
        for (auto& f : fs::directory_iterator(r.folder)) fs::remove_all(f.path());
        r.g.load(x, true); r.start(); r.run(60'000, 66); r.settle();
        r.expect(r.shows(kStripHead) && !r.shows(kStripEyes), "she has no eyes now");
        r.s->become(kHer, kStrip, kFace | kHair); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
        r.expect(r.s->reply().how == How::Done && r.shows(kStripEyes), "put on again: the eyes are on screen: " + r.s->reply().text);
        r.rules("again");
    }
}
// the copy in the save has no textures. The way out has to be said whole, has to work, and the list has to say it
void broken_copy()
{
    Rig r("older-broken", [](World& g) { g.real_pieces(); g.eyes_fall = false; });
    r.settle();
    const State first = r.now();
    r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save();
    const Saved good = r.g.last_save;
    restart(r, without_textures(good, kStripEyes)); r.run(60'000, 100);
    r.expect(r.g.gives_back == r.shows(kStripEyes), "nobody can see them, or they were stored again");
    if (!r.g.gives_back) {
        const std::string says = r.s->status().dont_save;
        for (const char* part : {"Undo", "ave", "lose the game", "start it again"}) r.expect(says.find(part) != std::string::npos, std::string("the way out is said whole, with ") + part + ": " + says);
        r.run(20'000);
        const auto& l = r.s->wearing(kHer).pieces;
        r.expect(std::any_of(l.begin(), l.end(), [](auto& p) { return p.kit.id == kStripEyes && p.keeps == Keeps::Broken; }), "the Wearing list says that they are not complete");
        r.g.load(good, false); r.run(60'000, 66); r.settle();
        r.expect(!r.shows(kStripEyes), "a good save loaded now still shows the broken ones");
        r.expect(r.s->status().dont_save.find("lose the game") != std::string::npos || r.s->status().news_text.find("lose the game") != std::string::npos, "and Ace says what helps: " + r.s->status().dont_save + " / " + r.s->status().news_text);
        restart(r, good); r.run(30'000, 66);
        r.expect(r.shows(kStripEyes) && r.s->status().dont_save.empty(), "after a start they are there, with no alarm: " + r.s->status().dont_save);
    }
    r.does(r.s->undo(kHer), "undo"); r.alike_now(first, "Lucia is back");
    r.nothing_left("broken");
}
// a piece that is stored twice, by somebody else: no alarm, and what Ace does still works
void stored_twice()
{
    const uint32_t twin = wardrobe[0].shoes[0];
    Rig r("older-twice", [&](World& g) { g.record(kHer, kWornRecord).push_back({twin}); g.body().push_back({twin}); g.chars[0].places[2] = g.chars[0].places[13] = twin; g.real_pieces(); });
    r.settle();
    const State first = r.now();
    const auto as_first = [&] { State n = r.now(); for (int i : {2, 13}) if (!n.places[i]) n.places[i] = first.places[i]; return alike(n, first) && in(r.now().places, twin); }; // one of the two may go
    r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save();
    restart(r, r.g.last_save);
    r.expect(r.s->status().dont_save.empty() && r.shows(kStripEyes) && r.shows(twin), "no alarm: " + r.s->status().dont_save);
    r.does(r.s->remove(kHer, {twin}), "the shoes off"); r.expect(!r.shows(twin), "they are off");
    r.does(r.s->undo(kHer), "undo"); r.expect(r.shows(twin), "and on again");
    r.does(r.s->undo(kHer), "undo"); r.expect(as_first(), "as it was:" + differs(r.now(), first));
}
void no_lists() // never seen in the real logs, but the native can say so
{
    Rig r("older-no-lists", [](World& g) { g.lose_lists(); g.real_pieces(); });
    r.settle();
    const State first = r.now();
    r.does(r.s->become(kHer, kStrip, kFace | kHair), "on"); r.save();
    restart(r, r.g.last_save);
    r.expect(r.shows(kStripEyes) && r.s->status().dont_save.empty(), "there after the restart");
    r.does(r.s->undo(kHer), "undo"); r.alike_now(first, "Lucia is back");
}
} // namespace

void older() { other_saves(); one_over_the_other(); eyes_not_on_screen(); broken_copy(); stored_twice(); no_lists(); }
