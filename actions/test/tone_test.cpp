// The skin tone against the pretend game: one for one in every outfit of the look, on any look, the normal one back, and through saves and loads
#include "ace/share/share.hpp"
#include "rig.hpp"
#include "ace/actions/pieces.hpp"

namespace {
constexpr uint32_t kTone = 0x2b7f9bc8, kLight = 0x244dc378, kDark = 0xa5a83897, kNeedsPlace = 0x31062584, kHis = 0x55a08b23;
constexpr struct { uint32_t kit, rgb; } kTones[] = {
#include "../../app/src/skin_tones.inc"
};
int at(Who w) { return static_cast<int>(w); }
std::vector<uint32_t> tones(const KitList& l) { std::vector<uint32_t> t; for (Kit k : l) if (table.layer(k.id).id == kTone) t.push_back(k.id); return t; }
uint32_t tone_in(const ace::swap::ListRef& l) { const auto t = tones(kits(l)); return t.empty() ? 0 : t[0]; }
std::string text(uint32_t k) { char c[12]; std::snprintf(c, sizeof c, "%08x", k); return c; }
std::string all(const std::vector<uint32_t>& l) { std::string t = l.empty() ? " none" : ""; for (const uint32_t k : l) t += " " + text(k); return t; }
// Every outfit of the look has exactly this one, no other, and so has the person on screen. 0: none at all
void only(Rig& r, uint32_t kit, const std::string& what)
{
    const State s = r.now();
    const auto good = [&](const std::vector<uint32_t>& t) { return kit ? t == std::vector{kit} : t.empty(); };
    for (const uint32_t slot : look_records(s)) r.expect(good(tones(s.find(slot)->kits)), what + ": outfit " + text(slot) + " has the tone " + text(kit) + ", not" + all(tones(s.find(slot)->kits)));
    if (const Record* worn = s.find(kWornRecord)) r.expect(tones(worn->kits).empty() || good(tones(worn->kits)), what + ": the clothes bring no other one");
    r.expect(good(tones(r.g.body())), what + ": and the person on screen");
    r.run(900);
    r.expect(r.s->tone(s.who).known && r.s->tone(s.who).on == kit, what + ": Ace says so: " + text(r.s->tone(s.who).on));
}
void same_but_tone(Rig& r, const State& before, const std::string& what)
{
    const State after = r.now();
    for (const auto& a : before.records) if (const Record* b = after.find(a.slot)) {
        KitList p = a.kits, q = b->kits;
        for (KitList* l : {&p, &q}) std::erase_if(*l, [](Kit k) { return table.layer(k.id).id == kTone; });
        r.expect(same_set(p, q), what + ": nothing else is another one");
    }
}
bool put(Rig& r, Who w, uint32_t kit, const std::string& what)
{
    const Reply x = r.s->skin_tone(w, kit);
    r.expect(x.how == How::Working, what + ": starts: " + x.text);
    if (x.how != How::Working) return false;
    r.finish();
    r.expect(r.s->reply().how == How::Done, what + ": is done without a question: " + r.s->reply().text);
    r.rules(what);
    return r.s->reply().how == How::Done;
}
const Person* somebody(Rig& r, Who w, const std::function<bool(const Person&, uint32_t)>& f)
{
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && (possible_parts(p) & kFace) && !head_ids(p).empty() && !is_own(w, head_ids(p)[0]) && f(p, tone_in(p.face))) return &p;
    return nullptr;
}
bool become(Rig& r, Who w, const Person* p, bool own_skin = false)
{
    r.expect(p != nullptr, "there is such a person");
    if (!p) return false;
    const Reply x = r.s->become(w, p->id, kFace | kHair | kBody, own_skin);
    r.expect(x.how == How::Working, std::string(p->name) + " starts: " + x.text);
    r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
    r.expect(r.s->reply().how == How::Done, std::string(p->name) + " is on: " + r.s->reply().text);
    return r.s->reply().how == How::Done;
}
std::function<Planner(const std::vector<uint32_t>&)> clothes_of(Who w) // as in npc_test.cpp
{
    return [w](const std::vector<uint32_t>& list) -> Planner {
        ace::codes::Outfit o; o.character = ace::share::to_codes(w);
        for (uint32_t k : list) o.garments.push_back({k, ace::swap::kBaseState});
        return [o](const State& now, ace::hash::Earlier kept) {
            const auto p = ace::share::plan_outfit({table, &items_index}, now, o, {.kept = kept});
            return Planned{p.can == ace::share::Can::Yes, std::string(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines, p.change.carry};
        };
    };
}
} // namespace

void tone_test(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x)
{
    Rig r(std::string("tone-") + (w == Who::Lucia ? "lucia" : "jason") + std::to_string(part), [&](World& g) {
        if (start) start(g);
        for (const auto& t : kTones) if (const auto n = items_index.find(t.kit); n >= 0 && items_index.at(static_cast<uint32_t>(n)).access == ace::items::Access::loaded) g.pinned.insert(t.kit); // as the scan of the game says
    });
    r.settle(); r.run(900);
    const State first = r.now();
    const uint32_t own = w == Who::Lucia ? 0 : kHis;
    switch (part) {
    case 0: { // the own look, a save, a restart, Undo, and the normal one
        only(r, own, "at the start");
        r.expect(r.s->tone(w).normal_known && r.s->tone(w).normal == own, "the own tone is the normal one: " + text(r.s->tone(w).normal));
        r.refuses(r.s->skin_tone(w, 0), "already on", "the normal one is on");
        r.refuses(r.s->skin_tone(w, 0x492eee75), "no skin tone", "a body is no skin tone");
        if (!put(r, w, kDark, "dark")) return;
        only(r, kDark, "dark"); same_but_tone(r, first, "dark");
        r.expect(r.s->status().undo_what == "Skin tone", "Undo has its name: " + r.s->status().undo_what);
        r.refuses(r.s->skin_tone(w, kDark), "already on", "pressed twice");
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved."), "the save is noticed: " + r.s->status().news_text);
        const State saved = r.now();
        r.load(r.g.last_save, false); only(r, kDark, "after a load");
        r.load(r.g.last_save, true); only(r, kDark, "after a restart");
        r.alike_now(saved, "after a restart all is as it was saved");
        r.expect(r.s->status().dont_save.empty(), "no alarm: " + r.s->status().dont_save);
        r.expect(r.s->tone(w).normal == own, "the normal one is still known: " + text(r.s->tone(w).normal));
        if (!put(r, w, kLight, "light on top")) return;
        only(r, kLight, "light");
        if (!put(r, w, 0, "the normal one")) return;
        r.expect(r.s->reply().text.ends_with("Save the game to keep it."), "says it is done: " + r.s->reply().text);
        only(r, own, "normal"); r.alike_now(first, "exactly the look from the start");
        for (const uint32_t t : {kLight, kDark, own}) { r.does(r.s->undo(w), "undo"); only(r, t, "undo"); }
        r.alike_now(first, "all undone");
        if (!put(r, w, kLight, "light again") || !put(r, w, 0, "and normal")) return;
        r.save(); r.load(r.g.last_save, true); only(r, own, "normal, after a restart"); r.alike_now(first, "and after a restart");
        break;
    }
    case 1: { // on top of somebody else, and somebody else on top of it
        const Person* a = somebody(r, w, [](const Person&, uint32_t t) { return t && t != kDark && t != kLight; });
        if (!become(r, w, a)) return;
        const uint32_t theirs = tone_in(a->face);
        only(r, theirs, "the person brings a tone");
        const State look = r.now();
        r.expect(r.s->tone(w).normal == theirs, "which is the normal one now");
        if (!put(r, w, kDark, "dark on a person")) return;
        only(r, kDark, "dark on a person"); same_but_tone(r, look, "dark on a person");
        r.expect(r.s->tone(w).normal == theirs, "the normal one stays that of the person");
        r.expect(r.s->status().look[at(w)].person == a, "it is still the look of that person");
        r.save(); r.load(r.g.last_save, true); only(r, kDark, "dark on a person after a restart");
        if (!put(r, w, 0, "their own again")) return;
        only(r, theirs, "their own again"); r.alike_now(look, "exactly their look");
        r.does(r.s->undo(w), "undo"); only(r, kDark, "undo");
        r.does(r.s->take_off(w, {kDark}), "taken off on the page Wearing"); only(r, theirs, "taken off on the page Wearing"); r.alike_now(look, "and exactly their look");
        r.does(r.s->undo(w), "undo"); only(r, kDark, "undo");
        const Person* b = somebody(r, w, [&](const Person& p, uint32_t t) { return t && t != theirs && t != kDark && p.has(kPOwnSkinChoice); });
        const State dark = r.now();
        if (!become(r, w, b)) return;
        only(r, tone_in(b->face), "somebody new brings a tone of their own");
        r.does(r.s->undo(w), "undo"); r.alike_now(dark, "undo brings the tone back too"); only(r, kDark, "undo");
        if (!become(r, w, b, true)) return;
        only(r, kDark, "with the own skin kept the tone stays");
        if (!put(r, w, 0, "the normal one of the new person")) return;
        only(r, tone_in(b->face), "the normal one of the new person");
        r.does(r.s->undo(w), "undo"); only(r, kDark, "undo");
        r.s->own_look(w); r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
        r.expect(r.s->reply().how == How::Done, "own look: " + r.s->reply().text);
        if (r.s->tone(w).on != kLight && !put(r, w, kLight, "light, then a code")) return;
        std::vector<uint32_t> pieces; // the code of a person: it brings a tone of its own
        for (const auto* l : {&b->face, &b->hair, &b->body}) for (const Kit k : kits(*l)) pieces.push_back(k.id);
        const State light = r.now();
        const Reply code = r.s->put_on_look(w, pieces, {}, {});
        r.expect(code.how == How::Working, "a code starts: " + code.text);
        r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
        only(r, tone_in(b->face), "a code brings its own tone");
        r.does(r.s->undo(w), "undo"); only(r, kLight, "undo of the code"); r.alike_now(light, "undo of the code");
        if (!put(r, w, 0, "normal after a code")) return;
        only(r, own, "the own look has its own tone again"); same_but_tone(r, first, "and is as at the start"); // the places stay in use, for Undo
        break;
    }
    case 2: { // one that needs a storage place
        r.wears[kNeedsPlace] = {people()[0].model_key, 0xA002};
        for (const Person& p : people()) if (p.who == w && p.model_key && p.kind != PersonKind::Own && r.s->offered(p)) { r.wears[kNeedsPlace] = {p.model_key, 0xA002}; break; }
        const bool ready = r.s->pick(w, kNeedsPlace).ok();
        r.expect(ready, "it can go on");
        r.g.pinned.insert(kNeedsPlace);
        const Places need = r.s->places_needed(w, {r.s->pick(w, kNeedsPlace)});
        r.expect(need.known && need.more == 1, "it needs one place: " + std::to_string(need.more));
        if (!put(r, w, kNeedsPlace, "one with a place")) return;
        only(r, kNeedsPlace, "one with a place");
        r.expect(in(r.now().places, kNeedsPlace), "it is stored");
        r.save(); r.g.pinned.erase(kNeedsPlace); r.load(r.g.last_save, true);
        only(r, kNeedsPlace, "after a restart");
        if (!put(r, w, 0, "normal")) return;
        only(r, own, "normal");
        r.expect(!in(r.now().places, kNeedsPlace), "its place is free again"); r.alike_now(first, "as at the start");
        break;
    }
    case 3: { // the match of the body and the tone don't disturb each other, and other pieces stay
        std::vector<uint32_t> l;
        for (auto* k : {&x.shoes, &x.hair, &x.brows, &x.ink}) if (k->size() > 1) l.push_back((*k)[1]);
        for (const uint32_t k : l) { r.s->put_on(w, r.s->pick(w, k)); r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } r.expect(r.s->reply().how == How::Done, "put on: " + r.s->reply().text); }
        const State with = r.now();
        if (!put(r, w, kLight, "with a lot on")) return;
        only(r, kLight, "with a lot on"); same_but_tone(r, with, "with a lot on");
        r.expect(r.s->body_match(w).is == SkinMatch::Is::Already, "the head and the body still match: " + r.s->body_match(w).says);
        for (const uint32_t k : l) r.expect(r.shows(k), "still on: " + text(k));
        if (!put(r, w, 0, "normal")) return;
        r.alike_now(with, "as before"); only(r, own, "normal");
        r.does(r.s->undo(w), "undo"); r.does(r.s->undo(w), "undo"); r.alike_now(with, "undone");
        break;
    }
    case 4: { // all of them, one after the other
        int other = 0;
        for (const auto& t : kTones) {
            r.g.pinned.insert(t.kit);
            const auto n = items_index.find(t.kit);
            r.expect(n >= 0 && items_index.at(static_cast<uint32_t>(n)).kind_name == "Skin tones" && table.layer(t.kit).id == kTone, text(t.kit) + " is a skin tone");
            if (r.s->tone(w).on == t.kit) continue;
            if (const Pick p = r.s->pick(w, t.kit); !p.ok()) { // made for the other body
                r.refuses(r.s->skin_tone(w, t.kit), "made for", text(t.kit));
                ++other;
                continue;
            }
            if (!put(r, w, t.kit, text(t.kit))) return;
            only(r, t.kit, text(t.kit));
            r.expect(r.s->tone(w).normal_known && r.s->tone(w).normal == own && !r.s->status().look[at(w)].person, text(t.kit) + ": still the own look, with the own normal one");
        }
        if (!put(r, w, 0, "normal")) return;
        r.alike_now(first, "as at the start");
        for (std::uint32_t i = 0; i < items_index.size(); ++i) if (const auto it = items_index.at(i); it.kind_name == "Skin tones") r.expect(table.layer(it.id).id == kTone, text(it.id) + ": its layer says it too");
        r.expect(!other, "none is made for the other body only: " + std::to_string(other));
        break;
    }
    case 5: { // the looks of the story: the character's own head, and another tone does not make it another look
        int n = 0;
        for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && (possible_parts(p) & kFace) && !head_ids(p).empty() && is_own(w, head_ids(p)[0]) && n < 4) {
            r.s->become(w, p.id, kFace | kHair); r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
            if (r.s->reply().how != How::Done) continue;
            r.run(900);
            const auto is = r.s->status().look[at(w)].person;
            const uint32_t theirs = r.s->tone(w).on;
            if (!is || theirs == kDark) continue;
            ++n;
            if (!put(r, w, kDark, "dark on a story look")) return;
            only(r, kDark, "dark on a story look");
            r.expect(r.s->status().look[at(w)].person == is, std::string("still the look ") + is->name);
            r.expect(r.s->tone(w).normal == theirs, "its tone is still the normal one: " + text(r.s->tone(w).normal) + ", not " + text(theirs));
        }
        std::cout << "  tone: " << n << " looks of the story tried\n";
        break;
    }
    case 6: { // people with clothes on, as a code of somebody in the street brings them: a tone at once, after a load and after a restart
        const Saved start_save = r.g.last_save;
        const auto on = [&](const Reply& y) { if (y.how != How::Working) return false; r.finish(); for (int q = 0; q < 4 && r.s->reply().how == How::Asking; ++q) { r.s->answer(true); r.finish(); } return r.s->reply().how == How::Done; };
        std::vector<const Person*> l;
        for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own && p.model_key && r.s->offered(p) && !p.has(kPRecipe) && !p.has(kPRawWorn) && tone_in(p.face) && p.body.count && p.hair.count) l.push_back(&p);
        std::map<uint64_t, std::map<std::string, uint32_t>> wardrobes; // model -> kind -> one piece of clothing the item list has seen on it
        for (uint32_t i = 0; i < items_index.size(); ++i) {
            const auto it = items_index.at(i);
            if (it.tab != ace::items::Tab::clothing || it.animal || table.is_child(it.id) || !r.s->pick(w, it.id).ok() || r.s->pick(w, it.id).ask_game) continue;
            for (const char* kind : {"T-shirts and tops", "Jackets and coats", "Pants", "Shorts", "Shoes", "Watches"}) if (it.kind_name == kind)
                for (uint32_t c = 0; c < it.carrier_count; ++c) wardrobes[items_index.carrier(i, c).model].try_emplace(kind, it.id);
        }
        int done = 0;
        for (std::size_t i = 0; i < l.size() && done < 14; ++i) {
            const Person& p = *l[i];
            const auto its = wardrobes.find(p.model_key);
            if (its == wardrobes.end() || its->second.size() < 3) continue;
            r.load(start_save, true);
            std::vector<uint32_t> pieces;
            for (const auto* k : {&p.face, &p.hair, &p.body}) for (const Kit q : kits(*k)) pieces.push_back(q.id);
            for (const auto& [kind, k] : its->second) { r.wears[k] = {p.model_key, 0xA002}; pieces.push_back(k); }
            const std::string me = std::string(p.name) + " dressed";
            if (!on(r.s->put_on_look(w, pieces, {}, clothes_of(w)))) { std::cout << "  " << me << " did not go on: " << r.s->reply().text << "\n"; continue; }
            r.run(3'000);
            const auto tone = [&](const std::string& when) {
                const uint32_t to = r.s->tone(w).on == kDark ? kLight : kDark;
                const State before = r.now();
                r.expect(on(r.s->skin_tone(w, to)), me + " " + when + ": " + r.s->reply().text);
                only(r, to, me + " " + when); same_but_tone(r, before, me + " " + when);
            };
            tone("at once");
            r.save(); r.load(r.g.last_save, false); tone("after a load");
            r.save(); r.load(r.g.last_save, true); tone("after a restart");
            ++done;
        }
        std::cout << "  tone: " << done << " people with clothes\n";
        r.expect(done >= 12, "enough of them: " + std::to_string(done));
        return;
    }
    }
    r.nothing_left("at the end");
}

// Seen in the real game (1 Jan): a person had been on, and the own look came back without the build, so the body was not hers, and with 8 of the person's pieces
// still stored: 6 places free instead of 14. The menu would not put the own look back a second time either
void own_build(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& own)
{
    enum { Plain, Restart, OldSave, FromHistory, NotReady, OtherSave, FromCode, PutOn, NotRead, StoredByOthers };
    const uint32_t usual = w == Who::Lucia ? 0xe3213548u : 0x01b58f25u, hers = w == Who::Lucia ? 0x595dfcfcu : 0xd6304f1eu, second = w == Who::Lucia ? 0x9d40f390u : 0x3d95302fu;
    const auto is_build = [&](Kit k) { return k.id == usual || k.id == hers || k.id == second; };
    const auto without = [&](World& g) { for (const auto& x : g.state(w).records) if (x.readable) std::erase_if(g.record(w, x.slot), is_build); std::erase_if(g.bodies[at(w)], is_build); };
    Rig r("own-build-" + std::string(w == Who::Lucia ? "lucia" : "jason") + std::to_string(part), [&](World& g) {
        start(g);
        without(g);
        if (part != NotReady) for (const uint32_t k : {usual, hers, second}) g.pinned.insert(k);
        if (part == OldSave || part == NotReady) return;
        uint32_t k = hers; // not the same one in every outfit: seen in a real save
        for (const uint32_t slot : look_records(g.state(w))) { g.record(w, slot).push_back({k}); k = second; }
        g.bodies[at(w)].push_back({g.record(w, kBaseLook).back()});
    });
    r.settle(); r.run(1'000);
    const auto me = [&]() -> const ace::actions::Look& { r.run(700); return r.s->status().look[at(w)]; };
    const auto stored = [](const State& s) { std::multiset<uint32_t> l; for (const uint32_t k : s.places) if (k) l.insert(k); return l; };
    const State first = r.now();
    const Person* p = somebody(r, w, [&](const Person& x, uint32_t) { int n = 0; for (const auto* l : {&x.face, &x.hair, &x.body}) for (const Kit k : kits(*l)) n += needs_place(w, k.id); return x.body.count && n >= 3; });
    if (!p) return r.expect(false, "there is such a person");
    if (part == Plain || part == NotReady) {
        r.expect(!me().own_open, "nothing to put back at first");
        r.expect(r.s->own_look(w).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("own look already") != std::string::npos, "and nothing is done then: " + r.s->reply().text);
        r.alike_now(first, "nothing has changed");
    }
    if (part == OldSave) { // as Ace 0.1.5 left it, and no files that know of it
        int i = 11;
        for (const auto* l : {&p->face, &p->hair, &p->body}) for (const Kit k : kits(*l)) if (i > 5 && needs_place(w, k.id) && std::none_of(first.places.begin(), first.places.end(), [&](uint32_t x) { return x == k.id; }) && !r.g.chars[at(w)].places[i]) r.g.chars[at(w)].places[i--] = k.id;
        if (w == Who::Lucia) { r.expect(group_of(w, 0xa5c67adc) == Group::None, "make-up of no known group"); r.g.chars[at(w)].places[15] = 0xa5c67adc; } // seen in the real save
        r.g.sync_places();
        r.expect(i < 11, "some are stored");
        r.expect(me().own_open, "the menu offers the own look");
        r.does(r.s->own_look(w), "own look over an old one");
        for (const uint32_t slot : look_records(r.now())) r.expect(has(r.now().find(slot)->kits, usual), "the usual build, in " + text(slot));
        r.expect(r.now().places == first.places, "the places are free again");
        r.expect(!me().own_open, "and that was all");
        return r.nothing_left("old save");
    }
    if (part == NotRead) { // nothing Ace remembers, and an outfit without a list: what is stored may be in it, so the menu offers nothing that would not work
        for (const uint32_t slot : look_records(first)) r.expect(has(first.find(slot)->kits, hers) || has(first.find(slot)->kits, second), "the build is on");
        r.g.chars[at(w)].places[15] = 0x58be41ae; r.g.sync_places();
        r.expect(me().own_open, "a leftover, and all can be read: offered");
        r.g.chars[at(w)].records[0xfefd631d] = -1;
        r.expect(!r.now().find(0xfefd631d)->readable, "now one can't be read");
        r.expect(!me().own_open, "not offered");
        return;
    }
    if (part == StoredByOthers) { // Ace has stored this one in another save. In this save somebody else did, and it was only put on: the place is not Ace's to give
        const uint32_t k = own.shirts[0];
        r.save(); const Saved clean = r.g.last_save;
        r.does(r.s->put_on(w, r.s->pick(w, k)), "a shirt");
        r.expect(stored(r.now()).count(k) == 1, "which Ace stores");
        r.save(); r.load(clean, true);
        r.g.chars[at(w)].places[15] = k; r.g.sync_places(); r.run(1'000);
        r.does(r.s->put_on(w, r.s->pick(w, k)), "the same shirt, already stored");
        r.does(r.s->own_look(w), "own look");
        r.expect(r.now().places[15] == k, "it stays stored");
        return;
    }
    if (part == PutOn) { // a build that the player has put on with Ace is not the character's own
        const uint32_t other = w == Who::Lucia ? 0xd3dd051d : usual;
        r.g.pinned.insert(other);
        const Reply y = r.s->put_on(w, r.s->pick(w, other));
        r.expect(y.how == How::Working, "another build starts: " + y.text);
        if (y.how != How::Working) return;
        r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); }
        r.expect(has(r.now().find(kBaseLook)->kits, other), "another build is on: " + r.s->reply().text);
    }
    if (!become(r, w, p)) return;
    if (part == FromCode) { // Kat's, as a code can bring it, and one of the character's own kind beside it
        r.g.pinned.insert(0xf8be3faf);
        for (const uint32_t slot : look_records(r.now())) { r.g.record(w, slot).push_back({0xf8be3faf}); r.g.record(w, slot).push_back({usual}); }
        r.run(1'000);
    }
    const State on = r.now();
    if (part != FromCode) for (const uint32_t slot : look_records(on)) r.expect(std::none_of(on.find(slot)->kits.begin(), on.find(slot)->kits.end(), is_build), "the person has a body of their own");
    r.expect(stored(on).size() > stored(first).size(), "and needs places");
    if (part == Restart) { r.save(); r.load(r.g.last_save, true); }
    r.does(r.s->own_look(w), "own look");
    const State back = r.now();
    for (const uint32_t slot : look_records(first)) r.expect(same_set(back.find(slot)->kits, first.find(slot)->kits), "exactly the own look, with the build of this outfit: " + text(slot));
    r.expect(stored(back) == stored(first), "no place is taken that was free before");
    r.expect(!me().own_open && me().free_places == static_cast<int>(20 - [&] { int n = 0; for (int i = 0; i < kPlaces; ++i) n += i != 0 && i != 1 && i != 22 && first.places[i]; return n; }()), "the menu counts them as free");
    if (part == NotReady) return r.nothing_left("not ready");
    if (part == FromCode || part == PutOn) return;
    if (part == OtherSave) { // a save without the build that Ace has no steps of: the build of the base look in the saves it knows, not the usual one
        r.save();
        without(r.g); r.g.sync_places();
        r.load(r.g.save(), true);
        r.expect(me().own_open, "the menu offers the own look in the other save");
        r.does(r.s->own_look(w), "own look in the other save");
        for (const uint32_t slot : look_records(first)) { const State s = r.now(); const auto& l = s.find(slot)->kits; r.expect(!has(l, usual) && std::count_if(l.begin(), l.end(), is_build) == 1, "one build, and the character's own: " + text(slot)); }
        for (const Kit k : first.find(kBaseLook)->kits) if (is_build(k)) r.expect(has(r.now().find(kBaseLook)->kits, k.id), "the one of the base look: " + text(k.id));
        r.expect(r.s->reply().text.find("may be gone") == std::string::npos, "and no warning: the game keeps it itself. " + r.s->reply().text);
        r.expect(!me().own_open, "and that was all");
        return;
    }
    if (part == FromHistory) { // the build is lost: Ace knows which one it was
        without(r.g); r.run(1'000);
        r.expect(me().own_open, "the menu offers the own look again");
        r.does(r.s->own_look(w), "own look once more");
        for (const uint32_t slot : look_records(first)) r.expect(same_set(r.now().find(slot)->kits, first.find(slot)->kits), "the same build as before: " + text(slot));
        return r.nothing_left("history");
    }
    r.does(r.s->undo(w), "undo");
    for (const auto& x : on.records) r.expect(same_set(r.now().find(x.slot)->kits, x.kits), "the person again: " + text(x.slot));
    r.expect(stored(r.now()) == stored(on), "with all their places");
    r.save(); r.load(r.g.last_save, true);
    for (const auto& x : on.records) r.expect(same_set(r.now().find(x.slot)->kits, x.kits), "also after a restart: " + text(x.slot));
    r.does(r.s->own_look(w), "own look after that");
    r.expect(stored(r.now()) == stored(first), "and the places are free again");
    r.nothing_left("own build");
}
