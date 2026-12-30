// What the last two checks before the third real game test found (S1 to S8, G3 on the own head, FACE-1). Every part failed before the
// fix. As in real_test.cpp the pretend game shows here what the logs of the real one show or make likely: it keeps a piece away, tick by tick.
#include "rig.hpp"

namespace {
using Start = std::function<void(World&)>;
using Hook = std::function<void(World&)>;
constexpr uint32_t kSecond = 0x2750d0b2, kThird = 0xa714bf1a;
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
bool in_outfit(const State& s, uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](const Record& x) { return has(x.kits, k); }); }
void take_away(World& g, Who w, uint32_t k) // out of every outfit and off the person
{
    for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit x) { return x.id == k; });
    std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit x) { return x.id == k; });
}
bool whole(Rig& r, Who w, uint32_t k) { return has(r.g.record(w, kBaseLook), k) && has(r.g.bodies[static_cast<int>(w)], k); }
std::string all(const Reply& r) { std::string t = r.text; for (auto& l : r.lines) t += " / " + l; return t; }
bool wear(Rig& r, Who w, uint32_t k) { (void)r.s->put_on(w, r.s->pick(w, k)); yes(r); return r.s->reply().how == How::Done; }

struct Heard { // everything the player was told meanwhile
    std::vector<std::string> news, red;
    std::string all() const { std::string t; for (const auto* l : {&news, &red}) for (auto& x : *l) t += x + " / "; return t; }
    bool says(std::string_view t) const { return all().find(t) != std::string::npos; }
};
Heard run(Rig& r, int64_t ms, const Hook& hook = {})
{
    Heard h;
    const auto add = [](std::vector<std::string>& l, const std::string& t) { if (!t.empty() && std::find(l.begin(), l.end(), t) == l.end()) l.push_back(t); };
    for (const int64_t end = r.g.now + ms; r.g.now < end;) {
        r.step(66);
        if (hook) hook(r.g);
        add(h.news, r.s->status().news_text); add(h.red, r.s->status().dont_save);
    }
    return h;
}
Saved without(Saved s, Who w, const std::vector<uint32_t>& kits) // the save without these in any outfit, still stored
{
    for (auto& [slot, l] : s.records[static_cast<int>(w)]) std::erase_if(l, [&](Kit k) { return std::find(kits.begin(), kits.end(), k.id) != kits.end(); });
    return s;
}
void restart(Rig& r, const Saved& s) { r.s->end_disk(); r.s.reset(); r.g.load(s, false); r.g.reread_at = -1; r.start(); }
std::vector<uint32_t> of_kind(Rig& r, Who w, std::string_view kind, std::size_t n) // of different layers, with a place of their own
{
    std::vector<uint32_t> l;
    for (uint32_t i = 0; i < items_index.size() && l.size() < n; ++i) if (const auto it = items_index.at(i); it.kind_name == kind && !table.is_own(w, it.id) && table.layer(it.id).id
        && ace::hash::place_need(&items_index, table, w, it.id) == ace::hash::Need::Yes && r.s->pick(w, it.id).ok() && !r.s->pick(w, it.id).ask_game && std::none_of(l.begin(), l.end(), [&](uint32_t k) { return table.layer(k).id == table.layer(it.id).id; })) l.push_back(it.id);
    for (const uint32_t k : l) r.g.pinned.insert(k);
    r.expect(l.size() == n, "enough to try of " + std::string(kind));
    return l;
}
struct Dressed { uint32_t eyes = 0, hair = 0, head = 0; std::vector<uint32_t> ink; bool good = false; };
// Somebody's face with eyes, hair and head that need a place, tattoos, and a watch. Saved
Dressed dress(Rig& r, Who w, std::size_t ink, const Wardrobe& x, int parts = kFace, bool watch = true)
{
    Dressed t;
    r.settle();
    for (const Person& q : people()) if (!t.good && q.who == w && q.kind != PersonKind::Own && q.model_key && q.hair.count && r.s->offered(q)) {
        t.eyes = t.hair = t.head = 0;
        for (const auto* p : {&q.face, &q.hair}) for (const Kit k : kits(*p)) if (!is_own(w, k.id) && !is_own(static_cast<Who>(1 - static_cast<int>(w)), k.id) && needs_place(w, k.id)) {
            const Role role = role_of(w, k.id);
            if (role == Role::Eyes) t.eyes = k.id;
            if (role == Role::Hair) t.hair = k.id;
            if (role == Role::Head) t.head = k.id;
        }
        if (!t.eyes || !t.hair || !t.head) continue;
        (void)r.s->become(w, std::string(q.id), parts); yes(r);
        t.good = r.s->reply().how == How::Done; // the pretend game can't store everybody's hair
    }
    r.expect(t.good, "somebody's face is on: " + all(r.s->reply()));
    if (!t.good) return t;
    if (ink) t.ink = of_kind(r, w, "Other tattoos", ink);
    t.good = t.ink.size() == ink;
    for (const uint32_t k : t.ink) r.expect(wear(r, w, k), "a tattoo: " + all(r.s->reply()));
    if (watch) r.expect(wear(r, w, x.watches[1]), "the watch: " + all(r.s->reply()));
    r.save();
    return t;
}

// ---- S1: one tattoo that never goes back must not leave the person without the rest, with the head and the eyes in the lists only -----
void one_of_four(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-four-") + called(w), start);
    const Dressed t = dress(r, w, 3, x);
    if (!t.good) return;
    std::vector<uint32_t> gone;
    for (const uint32_t k : r.now().places) if (k && k != 0x66666666 && in_outfit(r.now(), k)) gone.push_back(k);
    r.expect(gone.size() > 5, "a real load takes everything with a place");
    restart(r, without(r.g.last_save, w, gone));
    const uint32_t bad = t.ink[2];
    const Heard h = run(r, 150'000, [&](World& g) { take_away(g, w, bad); });
    for (const uint32_t k : gone) if (k != bad) r.expect(in_outfit(r.now(), k) && r.shows(k), "S1: back in the outfits and on the person: " + r.s->name(w, k) + " | " + h.all());
    r.expect(r.s->status().dont_save.empty(), "S1: a tattoo is no damage: " + r.s->status().dont_save);
    r.expect(h.says(r.s->name(w, bad)), "S1: the one that is off is named: " + h.all());
    r.rules("S1");
}
void hidden_core(Who w, const Start& start, const Wardrobe& x, int which)
{
    Rig r(std::string("last-core-") + called(w) + std::to_string(which), start);
    const Dressed t = dress(r, w, 1, x, kFace | kHair, false);
    if (!t.good) return;
    const uint32_t core = which == 0 ? t.hair : which == 1 ? t.head : t.eyes, k = t.ink[0];
    restart(r, without(r.g.last_save, w, {core, k}));
    r.until([&] { return !r.g.loading; }, 10'000);
    std::erase_if(r.g.bodies[static_cast<int>(w)], [&](Kit q) { return q.id == core; });
    const Heard h = run(r, 150'000, [&](World& g) { take_away(g, w, k); });
    r.expect(whole(r, w, core), "S1: " + r.s->name(w, core) + " is back in the outfits and on the person: " + h.all());
    r.expect(r.s->status().dont_save.empty(), "S1: no red text is left: " + r.s->status().dont_save);
}
// ---- S2: the barber cuts the hair while Ace is repairing. That is no success ----------------------------------------------------------
void new_haircut(Who w, const Start& start, const Wardrobe& x, bool eyes)
{
    Rig r(std::string("last-barber-") + called(w) + (eyes ? "1" : "0"), start);
    const Dressed t = dress(r, w, 1, x);
    if (!t.good) return;
    const Saved good = r.g.last_save;
    restart(r, good); run(r, 45'000); // not the first load any more: there Ace puts back everything
    const uint32_t k = eyes ? t.eyes : t.ink[0];
    r.g.load(without(good, w, {k}), false); r.g.reread_at = -1;
    bool hold = true;
    const Hook game = [&](World& g) { if (hold) take_away(g, w, k); };
    run(r, 80'000, game);
    if (eyes) r.expect(!r.s->status().dont_save.empty(), "S2: the eyes are missing, and that is red");
    else { r.expect(r.s->give_back(w, true).how != How::Failed, "S2: the tattoo is asked for"); run(r, 500, game); }
    const int before = r.s->status().news;
    r.g.pinned.insert(x.hair[1]);
    const auto cut = [&](KitList& l) { std::erase_if(l, [&](Kit q) { return role_of(w, q.id) == Role::Hair; }); l.push_back({x.hair[1]}); };
    for (const uint32_t slot : {kBaseLook, kSecond, kThird}) cut(r.g.record(w, slot));
    cut(r.g.bodies[static_cast<int>(w)]);
    Heard h;
    for (int i = 0; i < 900; ++i) {
        r.step(66); game(r.g);
        const auto& s = r.s->status();
        if (s.news != before && !whole(r, w, k)) r.expect(s.news_text.find("Back on") == std::string::npos && s.news_text.find("has put back") == std::string::npos, "S2: nothing is said to be back: " + s.news_text);
        if (eyes && i > 150) r.expect(!s.dont_save.empty(), "S2: the red text stays as long as the eyes are off, " + std::to_string(i));
    }
    r.expect(has(r.now().find(kBaseLook)->kits, x.hair[1]), "S2: and the new haircut stays");
    if (!eyes) return;
    hold = false;
    run(r, 60'000);
    r.expect(whole(r, w, k) && r.s->status().dont_save.empty(), "S2: Ace has gone on, and the eyes are back: " + r.s->status().dont_save);
    r.expect(has(r.now().find(kBaseLook)->kits, x.hair[1]), "S2: with the new haircut");
}
// ---- S3: a piece that has slipped out of every outfit is on the person only until the next load ------------------------------------------
void slipped_out(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-slip-") + called(w), start);
    r.settle();
    const auto make_up = of_kind(r, w, "Make-up", 1);
    if (make_up.empty()) return;
    const uint32_t k = make_up[0];
    r.expect(wear(r, w, k), "make-up: " + all(r.s->reply()));
    r.save();
    r.answer = [&](World& g) { for (const uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit q) { return q.id == k; }); };
    (void)r.s->put_on(w, r.s->pick(w, x.watches[1])); yes(r);
    const std::string t = all(r.s->reply());
    r.expect(r.s->reply().how == How::Done, "the watch: " + t);
    r.expect(in_outfit(r.now(), k) || (t.find("out of the look by itself") != std::string::npos && t.find(r.s->name(w, k)) != std::string::npos), "S3: it is said: " + t);
}
// ---- S4: a stored face that is still on: this load took nothing with it. What else is off the player may have taken off ------------------
void face_still_on(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-face-") + called(w), start);
    const Dressed t = dress(r, w, 0, x);
    const auto make_up = of_kind(r, w, "Make-up", 1);
    if (!t.good || make_up.empty()) return;
    r.expect(wear(r, w, make_up[0]), "make-up: " + all(r.s->reply()));
    r.save();
    restart(r, without(r.g.last_save, w, {make_up[0], x.watches[1]}));
    const Heard h = run(r, 60'000);
    r.expect(whole(r, w, t.head), "the face is on");
    r.expect(!in_outfit(r.now(), make_up[0]) && !in_outfit(r.now(), x.watches[1]), "S4: nothing goes on without a yes: " + h.all());
    r.expect(!r.s->status().look[static_cast<int>(w)].offer.empty(), "S4: the player is asked");
}
// ---- S5, S8: something is put on, or a "yes" said, while the red text about the eyes is up -------------------------------------------------
void while_red(Who w, const Start& start, const Wardrobe& x, bool put, bool later)
{
    Rig r(std::string("last-red-") + called(w) + (put ? "1" : "0") + (later ? "later" : ""), start);
    const Dressed t = dress(r, w, 1, x);
    if (!t.good) return;
    const Saved good = r.g.last_save;
    restart(r, good); run(r, 45'000);
    r.g.load(without(good, w, {t.eyes, t.ink[0]}), false); r.g.reread_at = -1;
    bool hold = true;
    const Hook game = [&](World& g) { if (hold) take_away(g, w, t.eyes); };
    run(r, 80'000, game);
    const std::string id = put ? "S5" : "S8";
    r.expect(!r.s->status().dont_save.empty(), id + ": the eyes are missing, and that is red");
    if (put) {
        (void)r.s->put_on(w, r.s->pick(w, x.shirts[1]));
        for (int i = 0; i < 4'000 && r.s->busy(); ++i) { r.step(33); game(r.g); if (r.s->reply().how == How::Asking) r.s->answer(true); }
        r.expect(r.s->reply().how == How::Done, "S5: the shirt: " + all(r.s->reply()));
    } else r.expect(r.s->give_back(w, true).how != How::Failed, "S8: yes to the tattoo");
    if (later) hold = false;
    Heard h = run(r, 60'000, game);
    if (later) {
        r.expect(whole(r, w, t.eyes), id + ": the eyes are back: " + h.all());
        r.expect(r.s->status().dont_save.empty(), id + ": and nothing is red: " + r.s->status().dont_save);
        if (!put) r.expect(whole(r, w, t.ink[0]), "S8: the tattoo too");
        return;
    }
    r.expect(!r.s->status().dont_save.empty(), id + ": still red without the eyes");
    r.g.start_save();
    h = run(r, 8'000, game);
    r.expect(!r.s->status().dont_save.empty(), id + ": red after a save too");
    for (const auto& n : h.news) r.expect(!n.starts_with("Saved."), id + ": a save without the eyes is no good news: " + n);
    restart(r, r.g.last_save);
    h = run(r, 80'000);
    r.expect(whole(r, w, t.eyes) || !r.s->status().dont_save.empty(), id + ": after a restart the eyes are back, or it is said: " + h.all());
}
// ---- S6: one copy of the look never keeps the tattoo. It is on the person all the time ----------------------------------------------------
void one_copy(Who w, const Start& start)
{
    Rig r(std::string("last-copy-") + called(w), start);
    r.settle();
    const auto ink = of_kind(r, w, "Other tattoos", 1);
    if (ink.empty()) return;
    const uint32_t k = ink[0];
    r.expect(wear(r, w, k), "a tattoo: " + all(r.s->reply()));
    r.save();
    Saved s = r.g.last_save;
    std::erase_if(s.records[static_cast<int>(w)][kSecond], [&](Kit q) { return q.id == k; });
    restart(r, s);
    const Heard h = run(r, 120'000, [&](World& g) { std::erase_if(g.record(w, kSecond), [&](Kit q) { return q.id == k; }); });
    r.expect(whole(r, w, k), "it is on");
    for (const auto& n : h.news) r.expect(n.find("It is off") == std::string::npos && n.find("is still off") == std::string::npos && n.find("They are off") == std::string::npos, "S6: nothing is said to be off that is on: " + n);
}
// ---- S7: a minute in which Ace has to wait is no minute in which it failed -----------------------------------------------------------------
void waited(Who w, const Start& start, int how, bool eyes)
{
    for (const int when : {0, 660, 1'650, 2'640, 4'950}) {
        Rig r(std::string("last-wait-") + called(w) + std::to_string(how) + (eyes ? "eyes" : "ink") + std::to_string(when), start);
        const Dressed t = dress(r, w, eyes ? 0 : 1, wardrobe[static_cast<int>(w)], kFace, false);
        if (!t.good) return;
        const uint32_t k = eyes ? t.eyes : t.ink[0];
        restart(r, without(r.g.last_save, w, {k}));
        if (eyes) r.expect(r.until([&] { return r.logged("still missing: "); }, 60'000), "S7: the load has lost the eyes");
        else { run(r, 45'000); r.expect(r.s->give_back(w, true).how != How::Failed, "S7: yes to the tattoo"); }
        run(r, when);
        const int before = r.s->status().news;
        if (how == 0) r.g.play(static_cast<Who>(1 - static_cast<int>(w))); else if (how == 1) r.g.cutscene = true; else if (how == 2) r.s->hold_still("Another plugin is here."); else r.g.mission = true;
        Heard h = run(r, 60'000);
        if (how == 0) r.g.play(w); else if (how == 1) r.g.cutscene = false; else if (how == 2) r.s->hold_still(""); else r.g.mission = false;
        const Heard then = run(r, 90'000);
        const std::string at = "S7, stopped after " + std::to_string(when) + " ms: ";
        r.expect(h.red.empty() && then.red.empty(), at + "never red: " + h.all() + then.all());
        r.expect(whole(r, w, k), at + "and it is back on: " + then.all());
        if (r.s->status().news != before) for (const Heard* x : std::initializer_list<const Heard*>{&h, &then}) for (const auto& n : x->news) if (n.find("Put it back on?") == std::string::npos)
            r.expect(n.find("could not") == std::string::npos && n.find("still off") == std::string::npos && n.find("It is off") == std::string::npos, at + "nobody says that it failed: " + n);
        r.rules(at);
    }
}
// ---- S8: "No" while another tattoo is being repaired is remembered ------------------------------------------------------------------------
void no_stays(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-no-") + called(w), start);
    r.settle();
    const auto ink = of_kind(r, w, "Other tattoos", 3);
    if (ink.size() < 3) return;
    for (const uint32_t k : ink) r.expect(wear(r, w, k), "a tattoo: " + all(r.s->reply()));
    r.expect(wear(r, w, x.watches[1]), "the watch");
    r.save();
    Saved bad = without(r.g.last_save, w, {ink[0], ink[1]});
    std::erase_if(bad.records[static_cast<int>(w)][kSecond], [&](Kit q) { return q.id == ink[2]; });
    restart(r, bad);
    const auto offer = [&] { return r.s->status().look[static_cast<int>(w)].offer; };
    r.expect(r.until([&] { return !offer().empty(); }, 60'000, 66), "S8: asked once");
    r.expect(r.s->give_back(w, false).how != How::Failed, "S8: no");
    run(r, 40'000);
    r.expect(offer().empty(), "S8: not asked again: " + offer());
    restart(r, bad);
    const Heard h = run(r, 60'000);
    r.expect(offer().empty(), "S8: and not after a restart: " + offer());
    r.expect(!r.shows(ink[0]) && !r.shows(ink[1]), "S8: they stay off: " + h.all());
}
// ---- G3: the card of the own head -----------------------------------------------------------------------------------------------------------
void own_head(Who w, const Start& start)
{
    Rig r(std::string("last-head-") + called(w), start);
    r.settle(); r.run(900);
    int heads = 0;
    for (const Kit k : KitList(r.g.body())) if (role_of(w, k.id) == Role::Head) {
        ++heads;
        const Can c = r.s->can_go_on(w, k.id);
        r.expect(c.on && !c.now && c.why == "This is on.", "G3: the head is on: " + c.why);
    }
    r.expect(heads == 1, "one head");
    const Dressed t = dress(r, w, 0, wardrobe[static_cast<int>(w)], kFace, false);
    const uint32_t own = [&] { for (const Kit k : kits(own_look(w).face)) if (role_of(w, k.id) == Role::Head) return k.id; return 0u; }();
    r.run(900);
    if (const Pick p = r.s->pick(w, own); !p.ok()) { const Can c = r.s->can_go_on(w, own); r.expect(!c.on && !c.now && c.why == p.problem, "G3: and with another face on it is not: " + c.why); }
}
// ---- FACE-1: somebody who has no hairstyle in the list. With the own hair left on, only the face is theirs -----------------------------------
void no_hairstyle(Who w)
{
    int tried = 0;
    for (const Person& p : people()) {
        if (p.who != w || !p.model_key || p.kind == PersonKind::Own || tried >= 4) continue;
        const auto hairstyle = [&](const KitList& l) { return std::any_of(l.begin(), l.end(), [&](Kit k) { return role_of(w, k.id) == Role::Hair; }); };
        if (hairstyle(kits(p.hair)) || !(possible_parts(p) & kHair)) continue;
        Rig r(std::string("last-bald-") + called(w) + std::to_string(tried), {});
        r.settle();
        if (!r.s->offered(p)) continue;
        const std::string id(p.id);
        const auto look = [&] { r.run(900); return r.s->status().look[static_cast<int>(w)]; };
        (void)r.s->become(w, id, possible_parts(p) & ~kHair); yes(r);
        if (r.s->reply().how != How::Done) continue;
        ++tried;
        Look now = look();
        r.expect(hairstyle(r.g.record(w, kBaseLook)), id + ": the own hair is still on");
        r.expect(now.person && now.person->id == p.id && now.face_only, "FACE-1: " + id + ": only the face is theirs");
        (void)r.s->become(w, id, possible_parts(p)); yes(r);
        now = look();
        if (r.s->reply().how == How::Done && !hairstyle(r.g.record(w, kBaseLook))) r.expect(now.person && !now.face_only, "FACE-1: " + id + ": face and hair");
    }
    ++checks;
    if (w == Who::Lucia && !tried) { ++failures; std::cout << "FAILED last-bald: nobody to try\n"; }
}
// ---- SAV-3: a load takes a stored piece out of every outfit that has it, also out of a saved one that is not on ------------------------------
// 0: with everything else, so Ace puts all of it back by itself. 1: only the saved outfit has the piece, so it asks. 2: the saved outfit never
// keeps it. 3: the player has saved other clothes there. 4: "no" to the question
void saved_outfit(Who w, const Start& start, const Wardrobe& x, int how)
{
    constexpr uint32_t kSaved = 0xfefd631d;
    Rig r(std::string("last-saved-") + called(w) + std::to_string(how), start);
    const uint32_t shirt = x.shirts[1], watch = x.watches[1];
    const bool face = how == 0 || how == 2 || how == 3;
    if (face && !dress(r, w, 1, x, kFace, false).good) return;
    r.settle();
    r.expect(wear(r, w, shirt), "the shirt: " + all(r.s->reply()));
    r.g.record(w, kSaved) = r.g.record(w, kWornRecord); // the player saves the outfit in the game's wardrobe
    if (how == 3) r.g.record(w, kSaved) = {{0x11111111}, {0x22222222}}; // the plain clothes of the pretend game
    if (!face) r.expect(wear(r, w, x.shirts[0]), "another shirt: " + all(r.s->reply())); // now only the saved outfit has the first one
    r.expect(wear(r, w, watch), "the watch: " + all(r.s->reply()));
    r.save();
    const State good = r.now();
    r.expect(in(good.places, shirt) && has(good.find(kSaved)->kits, shirt) == (how != 3) && has(good.find(kWornRecord)->kits, shirt) == face, "SAV-3: the shirt is stored and in the saved outfit");
    std::vector<uint32_t> gone{shirt};
    if (face) for (const uint32_t k : good.places) if (k && k != 0x66666666 && in_outfit(good, k)) gone.push_back(k);
    Saved bad = without(r.g.last_save, w, gone);
    restart(r, bad);
    const Hook game = [&](World& g) { if (how == 2) std::erase_if(g.record(w, kSaved), [&](Kit k) { return k.id == shirt; }); };
    Heard h = run(r, 90'000, game);
    const auto kept = [&] { return has(r.g.record(w, kSaved), shirt); };
    const auto offer = [&] { return r.s->status().look[static_cast<int>(w)].offer; };
    if (!face) {
        r.expect(offer().find("in a saved outfit when Ace saw it last. It is still stored. Put it back in?") != std::string::npos && !kept(), "SAV-3: it asks, and says where it was: " + offer());
        r.expect(r.s->give_back(w, how == 1).how == How::Done, "SAV-3: the answer");
        h = run(r, 60'000, game);
        r.expect(kept() == (how == 1) && !has(r.g.record(w, kWornRecord), shirt), "SAV-3: in the saved outfit after a yes, and nowhere else: " + h.all());
        if (how == 1) r.expect(h.says("Back in the saved outfit: " + r.s->name(w, shirt) + ". Save the game to keep it.") && !h.says("Back on"), "SAV-3: and it says so: " + h.all());
    } else {
        for (const uint32_t k : gone) r.expect(has(r.g.bodies[static_cast<int>(w)], k), "SAV-3: on again: " + r.s->name(w, k) + " | " + offer() + " | " + h.all());
        if (how == 0) r.expect(kept() && h.says("Ace has put") && h.says("Save the game to keep it."), "SAV-3: the saved outfit has it again too: " + h.all());
        if (how == 2) r.expect(!kept() && h.says("A saved outfit still lacks " + r.s->name(w, shirt) + ". Load this save once more before you save.") && !h.says("Save the game to keep"), "SAV-3: no advice that loses it: " + h.all());
        if (how == 3) r.expect(r.g.record(w, kSaved) == KitList{{0x11111111}, {0x22222222}}, "SAV-3: other clothes there stay as they are:" + [&] { std::string l; for (const Kit k : r.g.record(w, kSaved)) l += " " + r.s->name(w, k.id); return l; }());
    }
    r.expect(h.red.empty(), "SAV-3: this is no damage: " + h.all());
    const Heard s = [&] { r.save(); return run(r, 5'000, game); }();
    r.expect(s.red.empty() && !s.says("gone after the next load"), "SAV-3: nothing wrong after a save: " + s.all());
    if (how > 1) return;
    restart(r, r.g.last_save);
    h = run(r, 60'000);
    r.expect(kept() && offer().empty() && h.red.empty(), "SAV-3: and after the next start: " + offer() + h.all());
    r.expect(alike(r.now(), good), "SAV-3: all as it was saved:" + differs(r.now(), good));
}
// ---- LAST-1: the game takes the piece at last, Ace has written the outfits, and the player does something before the character is dressed -----------
// core: 0 eyes, 1 head, 2 hair. act: 0 something goes on, 1 Undo, 2 something comes off
void just_written(Who w, const Start& start, const Wardrobe& x, int core, int act)
{
    int lists_only = 0;
    for (int ms = 0; ms < 2'640; ms += 660) {
        Rig r(std::string("last-window-") + called(w) + std::to_string(core) + std::to_string(act) + "-" + std::to_string(ms), start);
        const Dressed t = dress(r, w, 1, x, kFace | kHair);
        if (!t.good) return;
        const Saved good = r.g.last_save;
        restart(r, good); run(r, 45'000);
        const uint32_t k = core == 0 ? t.eyes : core == 1 ? t.head : t.hair;
        r.g.load(without(good, w, {k}), false); r.g.reread_at = -1;
        bool hold = true;
        run(r, 80'000, [&](World& g) { if (hold) take_away(g, w, k); });
        r.expect(!r.s->status().dont_save.empty(), "LAST-1: it is missing, and that is red");
        hold = false;
        r.until([&] { return in_outfit(r.now(), k); }, 60'000);
        run(r, ms);
        if (r.s->status().dont_save.empty()) break; // Ace was done before
        lists_only += !r.shows(k);
        (void)(act == 0 ? r.s->put_on(w, r.s->pick(w, x.shirts[1])) : act == 1 ? r.s->undo(w) : r.s->take_off(w, x.watches[1])); yes(r);
        const std::string did = all(r.s->reply());
        for (int i = 0; i < 700; ++i) {
            r.step(66);
            if (!r.shows(k) && !r.s->busy() && r.s->status().dont_save.empty()) { r.expect(false, "LAST-1: no red text, and it is not on the character: " + r.s->name(w, k) + ", " + did); break; }
        }
        r.expect(whole(r, w, k), "LAST-1: it is on the character in the end: " + r.s->name(w, k) + ", " + did);
        r.expect(r.s->status().dont_save.empty(), "LAST-1: and then nothing is red: " + r.s->status().dont_save);
        r.rules("LAST-1");
    }
    Rig r(std::string("last-window-") + called(w), start);
    r.expect(lists_only > 0, "LAST-1: one of the moments was the one between the outfits and the character");
}
// ---- LAST-4: the place of an offered piece is emptied before the yes. all: of the only one, else of one of two ----------------------------
void place_gone(Who w, const Start& start, const Wardrobe& x, bool only)
{
    Rig r(std::string("last-place-") + called(w) + (only ? "1" : "2"), start);
    const Dressed t = dress(r, w, 2, x);
    if (!t.good) return;
    const Saved good = r.g.last_save;
    restart(r, good); run(r, 45'000);
    r.g.load(without(good, w, only ? std::vector<uint32_t>{t.ink[0]} : t.ink), false); r.g.reread_at = -1;
    run(r, 60'000);
    r.expect(!r.s->status().look[static_cast<int>(w)].offer.empty(), "LAST-4: it asks");
    for (auto& p : r.g.chars[static_cast<int>(w)].places) if (p == t.ink[0]) p = 0;
    r.g.sync_places();
    const Reply a = r.s->give_back(w, true);
    const Heard h = run(r, 60'000);
    const std::string lost = r.s->name(w, t.ink[0]), other = r.s->name(w, t.ink[1]), told = all(a) + " / " + h.all();
    r.expect(!r.shows(t.ink[0]), "LAST-4: without a place it stays off");
    r.expect(told.find(lost + " has lost its storage place since, so it stays off. Put it on again by hand.") != std::string::npos, "LAST-4: and that is said: " + told);
    r.expect(told.find("Back on: " + lost) == std::string::npos, "LAST-4: nobody says it is back: " + told);
    if (only) r.expect(a.how == How::Failed, "LAST-4: nothing was done");
    else r.expect(whole(r, w, t.ink[1]) && told.find("Back on: " + other + ". Save the game to keep it.") != std::string::npos, "LAST-4: the other one is back: " + told);
    r.expect(h.red.empty() && r.s->status().ready, "LAST-4: and nothing is stuck");
}
// ---- LAST-5: the outfits have the eyes, only the character never shows them. A save is whole then ------------------------------------------
void never_shown(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-unseen-") + called(w), start);
    const Dressed t = dress(r, w, 1, x);
    if (!t.good) return;
    const Saved good = r.g.last_save;
    restart(r, good); run(r, 45'000);
    r.g.load(without(good, w, {t.eyes}), false); r.g.reread_at = -1;
    const Hook game = [&](World& g) { std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit k) { return k.id == t.eyes; }); };
    run(r, 120'000, game);
    r.expect(!r.s->status().dont_save.empty() && in_outfit(r.now(), t.eyes), "LAST-5: red, and in the outfits: " + r.s->status().dont_save);
    (void)r.s->put_on(w, r.s->pick(w, x.shirts[1]));
    for (int i = 0; i < 4'000 && r.s->busy(); ++i) { r.step(33); game(r.g); if (r.s->reply().how == How::Asking) r.s->answer(true); }
    r.g.start_save();
    const Heard h = run(r, 8'000, game);
    r.expect(!h.says("not complete in that save"), "LAST-5: the save is whole: " + h.all());
    r.expect(h.says("The game has saved. " + r.s->name(w, t.eyes) + " is in that save, but not on " + (w == Who::Lucia ? "Lucia" : "Jason") + " yet."), "LAST-5: and that is said: " + h.all());
    restart(r, r.g.last_save); run(r, 60'000);
    r.expect(whole(r, w, t.eyes) && r.shows(x.shirts[1]) && r.s->status().dont_save.empty(), "LAST-5: loaded again, everything is on: " + r.s->status().dont_save);
}
// ---- A tattoo that a load took and Ace put back has a name. "Clothes" would send the player looking for a shirt ----------------------------
void by_its_name(Who w, const Start& start, const Wardrobe& x)
{
    Rig r(std::string("last-named-") + called(w), start);
    const Dressed t = dress(r, w, 1, x);
    if (!t.good) return;
    Saved s = r.g.last_save;
    std::erase_if(s.records[static_cast<int>(w)][kSecond], [&](Kit q) { return q.id == t.ink[0]; });
    restart(r, s);
    const Heard h = run(r, 90'000);
    r.expect(whole(r, w, t.ink[0]), "it is on");
    r.expect(!h.says("clothes"), "a tattoo is no clothes: " + h.all());
    r.expect(h.news.empty() || h.says(r.s->name(w, t.ink[0])), "named: " + h.all());
}
} // namespace

void last(Who w, int part, const std::function<void(World&)>& start0, const Wardrobe& x)
{
    // As the real game: a broken stored copy stays broken, and a load gives nothing back by itself. And a place free of shoes
    const Start start = [=](World& g) {
        start0(g); g.real_pieces(); g.gives_back = false;
        for (int c = 0; c < 2; ++c) {
            const uint32_t shoe = std::exchange(g.chars[c].places[5], 0);
            std::erase_if(g.record(static_cast<Who>(c), kWornRecord), [&](Kit k) { return k.id == shoe; });
            std::erase_if(g.bodies[c], [&](Kit k) { return k.id == shoe; });
        }
    };
    switch (part) {
    case 0: return one_of_four(w, start, x);
    case 1: case 2: case 3: return hidden_core(w, start, x, part - 1);
    case 4: case 5: return new_haircut(w, start, x, part == 5);
    case 6: return slipped_out(w, start0, x);
    case 7: return face_still_on(w, start, x);
    case 8: case 9: case 10: case 11: return while_red(w, start, x, part >= 10, part & 1);
    case 12: return one_copy(w, start);
    case 13: case 14: case 15: case 16: case 17: case 18: case 19: case 20: return waited(w, start, (part - 13) / 2, part & 1);
    case 21: return no_stays(w, start, x);
    case 22: return own_head(w, start0);
    case 23: return no_hairstyle(w);
    case 24: case 25: case 26: case 27: case 28: return saved_outfit(w, start, x, part - 24);
    case 29: case 30: case 31: return just_written(w, start, x, part - 29, 0);
    case 32: case 33: return just_written(w, start, x, 0, part - 31);
    case 34: case 35: return place_gone(w, start, x, part == 34);
    case 36: return never_shown(w, start, x);
    case 37: return by_its_name(w, start, x);
    }
}
