// What a test in the real game found. Every part failed before the fix.
// The pretend game does here what the logs of that day show or make likely; `hook` is what the game does by itself, tick by tick.
#include "rig.hpp"

namespace {
constexpr const char* kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr uint32_t kSecondLook = 0x2750d0b2;
using Start = std::function<void(World&)>;
using Hook = std::function<void(World&)>;
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
const Look& look_of(Rig& r, Who w) { r.run(900); return r.s->status().look[static_cast<int>(w)]; }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
bool in_outfit(const State& s, uint32_t k) { return std::any_of(s.records.begin(), s.records.end(), [&](const Record& x) { return has(x.kits, k); }); }
void out_of_lists(World& g, Who w, uint32_t k) { for (uint32_t slot : ace::live::record_slots()) std::erase_if(g.record(w, slot), [&](Kit x) { return x.id == k; }); }
std::string all(const Reply& r) { std::string t = r.text; for (auto& l : r.lines) t += " / " + l; return t; }

struct Heard { std::set<std::string> news, alarms; }; // everything the player was told meanwhile
Heard run(Rig& r, int64_t ms, const Hook& hook = {}, const std::function<bool()>& until = {})
{
    Heard h;
    for (const int64_t end = r.g.now + ms; r.g.now < end && !(until && until());) {
        r.step(66);
        if (hook) hook(r.g);
        const auto& s = r.s->status();
        if (!s.news_text.empty()) h.news.insert(s.news_text);
        if (!s.dont_save.empty()) h.alarms.insert(s.dont_save);
    }
    return h;
}
std::string joined(const std::set<std::string>& l) { std::string t; for (auto& x : l) t += x + " / "; return t; }
// the save without these pieces in any outfit, still stored: how the game reads it when the outfits come before the stored pieces
Saved without(Saved s, Who w, const std::vector<uint32_t>& kits)
{
    for (auto& [slot, l] : s.records[static_cast<int>(w)]) std::erase_if(l, [&](Kit k) { return std::find(kits.begin(), kits.end(), k.id) != kits.end(); });
    return s;
}
// One load only: the tests say themselves what it brings. fresh: the game knows no stored piece yet, so every one of them is off. Else only what the save lacks
void restart(Rig& r, const Saved& s, bool fresh = true) { r.s->end_disk(); r.s.reset(); r.g.load(s, fresh); r.g.reread_at = -1; r.start(); }
std::vector<uint32_t> ink_for(Rig& r, Who w, std::size_t n) // tattoos of different layers that need a place and can be put on
{
    std::vector<uint32_t> l;
    for (uint32_t i = 0; i < items_index.size() && l.size() < n; ++i) if (const auto it = items_index.at(i); it.kind_name == "Other tattoos" && !table.is_own(w, it.id) && table.layer(it.id).id && role_of(w, it.id) == Role::None
        && ace::hash::place_need(&items_index, table, w, it.id) == ace::hash::Need::Yes && r.s->pick(w, it.id).ok() && std::none_of(l.begin(), l.end(), [&](uint32_t k) { return table.layer(k).id == table.layer(it.id).id; })) l.push_back(it.id);
    for (const uint32_t k : l) r.g.pinned.insert(k);
    return l;
}

// ---- T1: "Put back on" -----------------------------------------------------------------------------------------------------
void put_back_on(Who w, const Start& start)
{
    for (int how = 0; how < 4; ++how) { // 0: an outfit keeps only what is on the person. 1: and it never goes on. 2: then by hand. 3: then the same save again
        Rig r(std::string("real-back-") + called(w) + std::to_string(how), start);
        r.settle();
        const auto ink = ink_for(r, w, 1);
        r.expect(ink.size() == 1, "a tattoo to try");
        if (ink.empty()) return;
        const uint32_t k = ink[0];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "the tattoo"); r.save();
        restart(r, without(r.g.last_save, w, {k}));
        run(r, 45'000);
        r.expect(!look_of(r, w).offer.empty() && !r.shows(k), "one piece is off: it asks: " + r.s->status().look[static_cast<int>(w)].offer);
        r.expect(r.s->give_back(w, true).how == How::Done, "yes");
        const Hook game = [&](World& g) {
            if (how) std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit x) { return x.id == k; });
            if (!has(g.body(), k)) out_of_lists(g, w, k);
        };
        const Heard h = run(r, 90'000, game);
        r.expect(h.alarms.empty(), "never DON'T SAVE for a tattoo: " + joined(h.alarms));
        if (!how) { r.expect(joined(h.news).find("Back on: ") != std::string::npos && r.shows(k) && in_outfit(r.now(), k), "it is on, as with Put on: " + joined(h.news)); r.nothing_left("back on"); continue; }
        r.expect(joined(h.news).find("Ace could not put ") != std::string::npos && joined(h.news).find("off, but still stored. Put it on by hand, or leave it off.") != std::string::npos, "a calm note: " + joined(h.news));
        r.expect(in(r.now().places, k), "and it is still stored");
        r.save();
        r.expect(r.s->status().dont_save.empty(), "saving is fine");
        // what the note says has to work
        if (how == 2) { r.does(r.s->put_on(w, r.s->pick(w, k)), "put on by hand"); r.expect(r.shows(k) && r.listed(k), "and it is on"); }
        if (how == 3) { r.load(r.g.last_save, true); run(r, 30'000); r.expect(r.s->status().dont_save.empty() && !r.shows(k), "nothing is said to be damaged after the next load either"); }
        r.nothing_left("calm note");
    }
    { // the eyes can't be put back: that is damage, and the red text names them and not the tattoo
        Rig r(std::string("real-eyes-") + called(w), start);
        r.settle();
        const auto ink = ink_for(r, w, 2);
        const Person* p = nullptr;
        uint32_t eyes = 0;
        for (const Person& q : people()) if (q.who == w && q.kind != PersonKind::Own && q.model_key && !p && r.s->offered(q)) for (const Kit k : kits(q.face)) if (role_of(w, k.id) == Role::Eyes && !is_own(w, k.id) && needs_place(w, k.id)) { p = &q; eyes = k.id; }
        r.expect(p && ink.size() == 2, "somebody with eyes");
        if (!p || ink.size() < 2) return;
        (void)r.s->become(w, std::string(p->id), kFace); yes(r);
        r.expect(r.s->reply().how == How::Done && in(r.now().places, eyes), "the face is on: " + r.s->reply().text);
        for (const uint32_t k : ink) r.does(r.s->put_on(w, r.s->pick(w, k)), "a tattoo");
        r.save();
        restart(r, without(r.g.last_save, w, {eyes, ink[0], ink[1]}));
        const Heard h = run(r, 120'000, [&](World& g) { for (const uint32_t k : {eyes, ink[0], ink[1]}) { std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit x) { return x.id == k; }); out_of_lists(g, w, k); } });
        r.expect(joined(h.alarms).find("Don't save") != std::string::npos && joined(h.alarms).find(r.s->name(w, eyes)) != std::string::npos, "missing eyes are still DON'T SAVE: " + joined(h.alarms));
        for (const uint32_t k : ink) r.expect(joined(h.alarms).find(r.s->name(w, k)) == std::string::npos, "and only they are named: " + joined(h.alarms));
        run(r, 60'000); // the game lets it be now
        r.expect(r.s->status().dont_save.empty() && in_outfit(r.now(), eyes), "it goes on trying, and the warning ends when they are back: " + r.s->status().dont_save);
    }
}

// ---- T2: the game takes something out of a copy of the look while Undo works ---------------------------------------------------
void slips(Who w, const Start& start, const Wardrobe& x)
{
    for (int how = 0; how < 4; ++how) { // 0: once. 1: every time. 2: once, while a piece goes on. 3: once, but it is gone from the person and all outfits too
        Rig r(std::string("real-slip-") + called(w) + std::to_string(how), [&](World& g) { start(g); g.record(w, kSecondLook) = g.record(w, kBaseLook); });
        r.settle();
        const auto ink = ink_for(r, w, 1);
        if (ink.empty()) { r.expect(false, "a tattoo to try"); return; }
        const uint32_t k = ink[0];
        r.does(r.s->put_on(w, r.s->pick(w, k)), "the tattoo");
        r.expect(has(r.now().find(kBaseLook)->kits, k) && has(r.now().find(kSecondLook)->kits, k), "it is in both copies of the look");
        const State before = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch");
        int times = 0;
        std::function<void(World&)> slip = [&](World& g) { ++times; if (how == 3) { out_of_lists(g, w, k); std::erase_if(g.bodies[static_cast<int>(w)], [&](Kit q) { return q.id == k; }); } else std::erase_if(g.record(w, kBaseLook), [&](Kit q) { return q.id == k; }); };
        if (how != 1) r.answer = slip;
        (void)(how == 2 ? r.s->put_on(w, r.s->pick(w, x.shirts[1])) : r.s->undo(w));
        for (int i = 0; i < 12'000 && r.s->busy() && r.s->reply().how != How::Asking; ++i) {
            r.step(33);
            if (how != 1) continue;
            r.answer = {};
            const bool there = has(r.g.record(w, kBaseLook), k);
            if (r.s->reply().text == "Trying it on..." && there) slip(r.g);
            else if (r.s->reply().text != "Trying it on..." && !there) r.g.record(w, kBaseLook).push_back({k});
        }
        r.answer = {};
        const std::string text = all(r.s->reply());
        r.expect(times > 0, "the game did it");
        if (how == 0) {
            r.expect(r.s->reply().how == How::Done && r.s->reply().text.starts_with("Undone."), "one press is enough, and nothing is asked: " + text);
            r.alike_now(before, "and the look is as before, the piece is in both copies again");
        }
        if (how == 1) r.expect(r.s->reply().how == How::Failed && text.find("Something changed in the meantime") != std::string::npos && times < 6, "again and again: then it says so: " + std::to_string(times) + " " + text);
        if (how == 2) r.expect(r.s->reply().how == How::Done && r.shows(x.shirts[1]) && r.shows(k) && text.find("The game took " + r.s->name(w, k)) != std::string::npos, "the piece is on, and it says what the game did: " + text);
        if (how == 3) r.expect(r.s->reply().how != How::Working && !(r.s->reply().how == How::Done && in_outfit(r.now(), k)), "somebody took it off for good: that is no slip: " + text);
        r.expect(r.s->status().dont_save.empty(), "nothing is damaged");
        r.nothing_left("slips");
    }
}

// ---- T3: lashes and brows come by themselves about 11 seconds after a load -----------------------------------------------------
void they_come_late(Who w, const Start& start)
{
    const Person* p = nullptr;
    std::vector<uint32_t> late;
    uint32_t eyes = 0;
    for (const Person& q : people()) if (q.who == w && q.kind != PersonKind::Own && q.model_key && !p) {
        late.clear(); eyes = 0;
        for (const Kit k : kits(q.face)) if (needs_place(w, k.id) && !is_own(w, k.id)) { if (role_of(w, k.id) == Role::Lashes || role_of(w, k.id) == Role::Brows) late.push_back(k.id); if (role_of(w, k.id) == Role::Eyes) eyes = k.id; }
        if (late.size() > 1 && eyes) p = &q;
    }
    Rig any(std::string("real-late-") + called(w), start);
    any.expect(p != nullptr, "somebody with lashes, brows and eyes of her own");
    if (!p) return;
    for (int how = 0; how < 4; ++how) { // when they come: 10.3, 11.9, 13 s after the load, as measured. 3: at 11.9 s, and the eyes are really gone
        Rig r(std::string("real-late-") + called(w) + std::to_string(how), start);
        r.settle();
        (void)r.s->become(w, std::string(p->id), kFace); yes(r);
        r.expect(r.s->reply().how == How::Done && std::all_of(late.begin(), late.end(), [&](uint32_t k) { return in(r.now().places, k); }), "the face is on: " + r.s->reply().text);
        r.save();
        const State look = r.now();
        auto gone = late;
        if (how == 3) gone.push_back(eyes);
        const Saved good = r.g.last_save;
        restart(r, good); run(r, 45'000); // the first load after a start is another matter: first_load()
        r.g.load(without(good, w, gone), false); r.g.reread_at = -1;
        r.log.clear();
        r.until([&] { return r.logged("a save was loaded"); }, 10'000);
        for (const uint32_t k : gone) std::erase_if(r.g.bodies[static_cast<int>(w)], [&](Kit x) { return x.id == k; });
        const int64_t at = r.g.now + (how == 0 ? 10'300 : how == 2 ? 13'000 : 11'900);
        bool came = false;
        const Heard h = run(r, 90'000, [&](World& g) {
            if (came || g.now < at) return;
            came = true;
            for (const auto& rec : look.records) for (const Kit k : rec.kits) if (std::find(late.begin(), late.end(), k.id) != late.end() && !has(g.record(w, rec.slot), k.id)) g.record(w, rec.slot).push_back(k);
            for (const auto& rec : look.records) if (rec.slot == kBaseLook) for (const Kit k : rec.kits) if (std::find(late.begin(), late.end(), k.id) != late.end() && !has(g.body(), k.id)) g.body().push_back(k);
        });
        r.expect(h.alarms.empty(), "no alarm: " + joined(h.alarms));
        const std::string news = joined(h.news);
        r.expect(news.find("lash") == std::string::npos && news.find("brow") == std::string::npos, "nobody says that lashes or brows were missing: " + news);
        if (how < 3) r.expect(news.empty() && !r.logged("still missing"), "not a word: " + news);
        else r.expect(news.find("eyes") != std::string::npos && r.shows(eyes) && in_outfit(r.now(), eyes), "the eyes are put back, and named: " + news);
        r.alike_now(look, "the look is whole");
    }
}

// ---- T4: the first load after a start of the game takes every stored piece off --------------------------------------------------
void first_load(Who w, const Start& start, const Wardrobe& x)
{
    // 0: all of them. 1: one is still on, so somebody took the others off. 2: clothes only. 3: one piece. 4: all, at a later load. 5: "no" was the answer before. 6: one stored copy is not complete
    for (int how = 0; how < 7; ++how) {
        Rig r(std::string("real-first-") + called(w) + std::to_string(how), [&](World& g) { start(g); g.real_pieces(); g.gives_back = false; });
        r.settle();
        const auto ink = ink_for(r, w, 3);
        r.expect(ink.size() == 3, "three tattoos");
        if (ink.size() < 3) return;
        std::vector<uint32_t> mine = how == 2 ? std::vector<uint32_t>{x.watches[1], x.shirts[1]} : how == 3 ? std::vector<uint32_t>{ink[0]} : std::vector<uint32_t>{ink[0], ink[1], ink[2], x.watches[1]};
        for (const uint32_t k : mine) r.does(r.s->put_on(w, r.s->pick(w, k)), r.s->name(w, k));
        r.save();
        std::vector<uint32_t> kept;
        for (const uint32_t k : mine) if (in(r.now().places, k)) kept.push_back(k);
        r.expect(kept.size() == mine.size(), "all are stored");
        const State look = r.now();
        const Saved good = r.g.last_save;
        std::vector<uint32_t> gone;
        for (const uint32_t k : look.places) if (k && k != 0x66666666 && in_outfit(look, k)) gone.push_back(k); // the own shoes too
        if (how == 1 || how == 5) std::erase(gone, ink[2]);
        if (how == 2 || how == 3) gone = mine;
        Saved bad = without(good, w, gone);
        if (how == 6) for (auto& d : bad.defs[static_cast<int>(w)]) if (d.id == ink[0]) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        if (how == 4) { restart(r, good); run(r, 45'000); r.g.load(bad, false); r.g.reread_at = -1; }
        else restart(r, bad, how == 0 || how == 6);
        if (how == 5) {
            run(r, 45'000);
            r.expect(r.s->give_back(w, false).how == How::Done, "no");
            restart(r, bad, false);
        }
        const Heard h = run(r, 90'000);
        const std::string news = joined(h.news), offer = look_of(r, w).offer;
        r.expect(h.alarms.empty(), "no alarm: " + joined(h.alarms));
        if (how == 0) {
            r.expect(offer.empty() && news.find("stored pieces off. Ace has put them back on. Save the game to keep it.") != std::string::npos, "all go back on by themselves, in one sentence: " + news + offer);
            r.alike_now(look, "the look is whole again");
            for (const uint32_t k : gone) r.expect(r.shows(k), "and on the person: " + r.s->name(w, k));
            r.expect(r.s->status().can_undo, "Undo is still there");
        } else if (how == 5) r.expect(offer.empty() && !r.shows(ink[0]) && !in_outfit(r.now(), ink[0]), "the answer was no: it stays off: " + offer);
        else {
            r.expect(!offer.empty() || how == 6, "it only asks: " + news);
            for (const uint32_t k : gone) if (k != ink[0] || how != 6) r.expect(!in_outfit(r.now(), k), "nothing goes on without a yes: " + r.s->name(w, k));
        }
    }
}

// ---- F2: what comes off stands before everything else -------------------------------------------------------------------------
void comes_off_first(Who w, const Start& start)
{
    Rig r(std::string("real-lines-") + called(w), start);
    r.settle();
    const auto ink = ink_for(r, w, 5);
    for (const uint32_t k : ink) r.does(r.s->put_on(w, r.s->pick(w, k)), "a tattoo");
    auto& places = r.g.chars[static_cast<int>(w)].places; // another tool uses the rest
    for (int i = 2; i < 22; ++i) if (!places[static_cast<std::size_t>(i)]) places[static_cast<std::size_t>(i)] = 0x72007200u + static_cast<uint32_t>(i) * 0x10001u;
    r.g.sync_places(); r.run(2'000);
    int both = 0;
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && p.face.count && p.body.count && both < 3 && r.s->offered(p)) {
        if (r.s->become(w, std::string(p.id), kFace | kHair | kBody).how != How::Working) continue;
        if (r.finish() != How::Asking) { if (r.s->reply().how == How::Done) { yes(r); (void)r.s->undo(w); yes(r); } continue; }
        const auto& l = r.s->reply().lines;
        const auto off = [](const std::string& t) { return t.ends_with(": comes off"); };
        const auto n = std::count_if(l.begin(), l.end(), off);
        if (n && n < static_cast<std::ptrdiff_t>(l.size())) { ++both; r.expect(std::all_of(l.begin(), l.begin() + n, off), std::string(p.id) + ": what comes off is first: " + all(r.s->reply())); }
        r.s->answer(false); r.run(200);
    }
    r.expect(both > 0, "somebody takes tattoos off and brings pieces that will not stay");
}

// ---- what the real test found about a piece stands before what the storage place promises --------------------------------------
void was_off(Who w, const Start& start)
{
    Rig r(std::string("real-was-off-") + called(w), start);
    r.settle();
    for (const uint32_t k : {0x00635cf8u, 0x91b55e7au}) { // stored and complete, and off after a restart. And one that stayed
        r.g.pinned.insert(k);
        Pick p = r.s->pick(w, k);
        p.entry.anyway = true; // as the menu does when the player says yes
        r.does(r.s->put_on(w, p), r.s->name(w, k));
        r.expect(in(r.now().places, k), "it has its place");
        r.expect((all(r.s->reply()).find("was off after a restart in our test. If that happens, put it on again.") != std::string::npos) == (k == 0x00635cf8u), "only the one says it: " + all(r.s->reply()));
    }
}

// ---- a tattoo whose stored copy came back without its textures: no damage, and Undo and Take off still work --------------------
void not_complete(Who w, const Start& start, const Wardrobe& x)
{
    for (int how = 0; how < 3; ++how) { // 0: Undo of what came after it, then of the tattoo. 1: Take off. 2: taking it off after a restart, then on again
        Rig r(std::string("real-broken-") + called(w) + std::to_string(how), [&](World& g) { start(g); g.real_pieces(); g.gives_back = false; });
        r.settle();
        const auto ink = ink_for(r, w, 1);
        r.expect(!ink.empty(), "a tattoo");
        if (ink.empty()) return;
        const uint32_t k = ink[0];
        const State bare = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, k)), "the tattoo");
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch");
        r.save();
        Saved bad = r.g.last_save;
        for (auto& d : bad.defs[static_cast<int>(w)]) if (d.id == k) for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
        restart(r, bad, false);
        const Heard h = run(r, 120'000);
        r.expect(h.alarms.empty(), "no DON'T SAVE for a tattoo: " + joined(h.alarms));
        r.expect(joined(h.news).find("stored copy in this save is not complete") != std::string::npos, "it says what is wrong with it: " + joined(h.news));
        r.expect(r.s->status().dont_save.empty() && !r.s->status().only_undo, "everything can be used");
        if (how == 0) {
            (void)r.s->undo(w); yes(r);
            r.expect(r.s->reply().how == How::Done, "Undo of the watch: " + all(r.s->reply()));
            if (in_outfit(r.now(), k)) { (void)r.s->undo(w); yes(r); }
            r.expect(r.s->reply().how == How::Done && !in_outfit(r.now(), k) && !in(r.now().places, k), "and of the tattoo: " + all(r.s->reply()));
            r.alike_now(bare, "the look from before");
        } else {
            (void)r.s->take_off(w, k); yes(r);
            r.expect(r.s->reply().how == How::Done && !in_outfit(r.now(), k) && !in(r.now().places, k), "it can be taken off: " + all(r.s->reply()));
            r.expect(in_outfit(r.now(), x.watches[1]), "the watch stays");
        }
        if (how == 2) {
            r.save();
            restart(r, r.g.last_save, false); run(r, 45'000);
            r.does(r.s->put_on(w, r.s->pick(w, k)), "after the next start it goes on again");
            r.expect(r.shows(k), "and shows");
        }
        r.nothing_left("not complete");
    }
}
// ---- Seen in the real game: a load had left an older look in the second list. While a person was on, the game made that list anew from the base
// look, without what another piece of the same layer hides. Undo asked about it, though nobody had changed anything ---------------------------
void copy_made_anew(Who w, const Start& start, const Wardrobe& x)
{
    enum How_ { Only, SecondStep, Restart, NotThere, Barber, OtherTool, OtherToolOff, Clothes, HisPiece, All }; // the first four: only the game. The others: somebody else too
    for (int how = 0; how < All; ++how) {
        const std::string what = std::string("real-anew-") + called(w) + std::to_string(how);
        const bool lucia = w == Who::Lucia;
        if (how == HisPiece && !lucia) continue;
        // Lucia: the kind of lists the real game had. Jason: his own look, and the same kind of difference
        const std::vector<uint32_t> both{0xadb206b7, 0x9b098d4e, 0x144e6ee3, 0x9a20772d, 0x343c3d48, 0x07d27af3, 0x492eee75, 0x9df06b83, 0xc4a50ff5, 0x1058a252, 0x5ba5864b, 0x49400ca6, 0x446b58a5, 0x70dae552, 0x6894c0ce, 0xf98afaf4, 0xc973eb3b, 0x101b07ad,
            0x35368f49, 0xd2ecdfb0, 0x20b0fcc8, 0x117d2b10, 0x09ee558b, 0x3556a951, 0xc59b1098, 0xb9691420, 0x07f3877b}, base_only{0x2e50b2e8, 0x776b20b8, 0x5305781b, 0x72c83830, 0xe3213548};
        const std::vector<uint32_t> stale = lucia ? std::vector<uint32_t>{0x9d40f390, 0x0625b177, 0x21bbb052, 0xa211f099, 0x18c412d7} : std::vector<uint32_t>{0x0625b177, 0x21bbb052};
        constexpr uint32_t kFreckle = 0x09ee558b, kForeign = 0x79797979, kOfBailey = 0x1d7862a3;
        Rig r(what, [&](World& g) {
            start(g);
            KitList &base = g.record(w, kBaseLook), &second = g.record(w, kSecondLook), &body = g.bodies[static_cast<int>(w)];
            if (lucia) {
                std::erase_if(body, [&](Kit k) { return has(base, k.id); });
                base.clear();
                for (const auto* l : {&both, &base_only}) for (const uint32_t k : *l) base.push_back({k});
                for (const Kit k : base) { g.pinned.insert(k.id); body.push_back(k); }
                second.clear();
                for (const uint32_t k : both) second.push_back({k});
                g.record(w, 0xa714bf1a).clear();
            } else for (const Kit k : base) g.pinned.insert(k.id);
            if (how == HisPiece) { g.pinned.insert(kOfBailey); second.push_back({kOfBailey}); }
            for (const uint32_t k : stale) { g.pinned.insert(k); second.push_back({k}); }
        });
        r.settle();
        const State first = r.now();
        std::string id = lucia ? "bailey" : "";
        if (lucia) (void)r.s->become(w, id, kFace | kHair | kBody);
        else for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && p.hair.count && p.body.count && r.s->offered(p)) {
            id = p.id;
            (void)r.s->become(w, id, kFace | kHair | kBody); yes(r);
            if (r.s->reply().how == How::Done) break;
        }
        yes(r);
        r.expect(r.s->reply().how == How::Done, what + ": " + id + " is on: " + all(r.s->reply()));
        const State on = r.now();
        const KitList left = on.find(kBaseLook)->kits, before = first.find(kBaseLook)->kits;
        r.expect(std::any_of(stale.begin(), stale.end(), [&](uint32_t k) { return has(on.find(kSecondLook)->kits, k); }), what + ": Ace leaves in the second list what is not the person's");
        if (how == Restart) { r.save(); r.load(r.g.last_save, true); }
        // the game. In the second real game test it gave the base look the own brows and lashes back too, beside those of the person
        const auto same_layer = [&](const KitList& l, Kit k) { return std::any_of(l.begin(), l.end(), [&](Kit x) { return x.id != k.id && table.layer(k.id).id && table.layer(x.id).id == table.layer(k.id).id; }); };
        KitList& base = r.g.record(w, kBaseLook);
        int back = 0;
        if (how != Only || !lucia) for (const Kit k : before) if (!has(left, k.id) && same_layer(left, k) && role_of(w, k.id) != Role::Head && role_of(w, k.id) != Role::Eyes && back < 2) { base.push_back(k); ++back; }
        r.expect((how == Only && lucia) || back, what + ": own pieces come back into the base look");
        KitList copy;
        for (const Kit k : base) if (!has(before, k.id) || !same_layer(base, k)) copy.push_back(k);
        std::reverse(copy.begin(), copy.end());
        r.expect(copy.size() < base.size(), what + ": the copy lacks what is hidden");
        r.g.record(w, kSecondLook) = copy;
        if (how == NotThere) { r.g.pinned.erase(stale.back()); r.g.resident.erase(stale.back()); }
        r.run(1'000);
        if (how == SecondStep) { // as in the real test: another step, and its Undo first
            r.save();
            const State then = r.now();
            r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch over it"); r.save();
            r.does(r.s->undo(w), "Undo of the watch"); r.alike_now(then, "as before the watch"); r.save();
        }
        // somebody else
        const uint32_t gone = how == HisPiece ? kOfBailey : lucia ? kFreckle : [&] { for (const Kit k : before) if (has(copy, k.id)) return k.id; return 0u; }();
        const auto take = [&](uint32_t slot) { std::erase_if(r.g.record(w, slot), [&](Kit k) { return k.id == gone; }); };
        if (how == Barber || how == HisPiece) { take(kBaseLook); take(kSecondLook); std::erase_if(r.g.body(), [&](Kit k) { return k.id == gone; }); }
        if (how == OtherTool) { r.g.pinned.insert(kForeign); r.g.record(w, kSecondLook).push_back({kForeign}); }
        if (how == OtherToolOff) take(kSecondLook);
        if (how == Clothes) { r.g.pinned.insert(kForeign); r.g.record(w, kWornRecord).push_back({kForeign}); r.g.body().push_back({kForeign}); }
        r.run(1'000);
        (void)r.s->undo(w);
        const bool asked = r.finish() == How::Asking;
        const std::string question = asked ? all(r.s->reply()) : std::string("no question");
        if (how < Barber) r.expect(!asked, what + ": nobody has changed anything, so nothing is asked: " + question);
        else r.expect(asked && question.find("The look was changed since. Undo takes that back too") != std::string::npos, what + ": a real change is asked about: " + question);
        yes(r);
        r.expect(r.s->reply().how == How::Done, what + ": Undo is done: " + all(r.s->reply()));
        State want = first;
        if (how == NotThere) std::erase_if(want.find(kSecondLook)->kits, [&](Kit k) { return k.id == stale.back(); });
        r.alike_now(want, what + ": the look from before, exactly");
        r.nothing_left(what);
    }
}

// ---- the game puts the character's own brows and lashes back into the look while a piece goes on -------------------------------------------
// Seen in the real game (31 Dec): Bailey was on, then a jacket: "Something changed in the meantime. Try again."
void own_back(Who w, const Start& start, const Wardrobe& x)
{
    for (int how = 0; how < 4; ++how) { // 0: the shirt by the lists. 1: something else comes with them. 2: first the one, a moment later the other. 3: they come while clothes in another list change too
        const KitList own = w == Who::Lucia ? KitList{{0x2e50b2e8}, {0x5305781b}} : KitList{{0x025f155a}, {0x5d08bce5}}; // brows, lashes
        Rig r(std::string("real-own-") + called(w) + std::to_string(how), [&](World& g) { start(g); for (const Kit k : own) { g.pinned.insert(k.id); g.record(w, kBaseLook).push_back(k); g.bodies[static_cast<int>(w)].push_back(k); } });
        r.settle();
        const Person* p = nullptr;
        for (const Person& q : people()) if (!p && q.who == w && q.kind != PersonKind::Own && q.model_key) {
            bool brows = false, lashes = false;
            for (const Kit k : kits(q.face)) if (!is_own(w, k.id)) { brows |= role_of(w, k.id) == Role::Brows; lashes |= role_of(w, k.id) == Role::Lashes; }
            if (brows && lashes) p = &q;
        }
        r.expect(p != nullptr, "somebody with brows and lashes of their own");
        if (!p) return;
        (void)r.s->become(w, std::string(p->id), kFace); yes(r);
        KitList back;
        for (const Kit k : own) if (!has(r.now().find(kBaseLook)->kits, k.id)) back.push_back(k);
        r.expect(r.s->reply().how == How::Done && !back.empty(), "the face is on, and own ones are out of the look: " + r.s->reply().text);
        if (back.empty()) return;
        int times = 0;
        std::function<void(World&)> game = [&](World& g) {
            auto& l = g.record(w, kBaseLook);
            const std::size_t n = how == 2 ? 1 : back.size();
            for (std::size_t i = 0; i < n; ++i) if (const Kit k = back[std::min(back.size() - 1, i + (how == 2 ? static_cast<std::size_t>(times) : 0))]; !has(l, k.id)) l.push_back(k);
            if (how == 1) l.push_back({x.watches[1]});
            if (how == 3) for (uint32_t slot : ace::live::record_slots()) if (slot != g.state(w).active && ace::swap::wardrobe_outfit(slot) && !g.record(w, slot).empty()) { g.record(w, slot).pop_back(); break; }
            if (++times == 1 && how == 2 && back.size() > 1) r.answer = game;
        };
        r.answer = game;
        r.log.clear();
        (void)r.s->put_on(w, r.s->pick(w, x.shirts[1])); yes(r);
        r.answer = {};
        const std::string text = all(r.s->reply());
        r.expect(times > 0, "the game did it");
        if (how == 0) {
            r.expect(r.s->reply().how == How::Done && r.shows(x.shirts[1]) && r.logged("once more, without a word") && text.find("Something changed") == std::string::npos, "it goes on with one click: " + text);
            for (const Kit k : back) r.expect(!has(r.now().find(kBaseLook)->kits, k.id), "the own ones go out again: with both in a save, the next load would take the person's off");
            const auto undone = r.s->undo(w); (void)undone; yes(r);
            r.expect(r.s->reply().how == How::Done && !r.shows(x.shirts[1]), "and Undo takes only the shirt off: " + all(r.s->reply()));
            for (const Kit k : back) r.expect(has(r.now().find(kBaseLook)->kits, k.id), "and leaves them there");
        } else if (how == 2) r.expect(times < 4 && (r.s->reply().how == How::Done ? r.shows(x.shirts[1]) : text.find("Something changed in the meantime") != std::string::npos), "it goes on or says so, and does not go on for ever: " + text);
        else r.expect(r.s->reply().how == How::Failed && text.find("Something changed in the meantime") != std::string::npos, "that is not for Ace to go on with: " + text);
        r.expect(r.s->status().dont_save.empty(), "nothing is damaged");
        r.nothing_left("own_back");
    }
}
} // namespace

void real(Who w, int part, const Start& start, const Wardrobe& x)
{
    switch (part) {
    case 0: return put_back_on(w, start);
    case 1: return slips(w, start, x);
    case 2: return they_come_late(w, start);
    case 3: return first_load(w, start, x);
    case 4: return comes_off_first(w, start);
    case 5: return was_off(w, start);
    case 6: return not_complete(w, start, x);
    case 7: return copy_made_anew(w, start, x);
    case 8: return own_back(w, start, x);
    }
}
