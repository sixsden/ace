// What the check of the save side found. Each part fails on the code from before
#include "ace/share/share.hpp" // before the test's own globals
#include "rig.hpp"

namespace {
namespace share = ace::share;
constexpr uint32_t kTrunks = 0xd1bdb144, kBriefs = 0xf5434f36, kBra = 0x39d4343a, kBoxers = 0x6afb626b, kShorts = 0x58dcfb15, kAnkle = 0x12340077;
constexpr uint32_t kHisLashes = 0x5d08bce5, kTheirLashes = 0x73c1edb8;
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }
void yes(Rig& r) { r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } }
std::string kind_of(uint32_t k) { const auto i = items_index.find(k); return i < 0 ? "" : std::string(items_index.at(static_cast<uint32_t>(i)).kind_name); }
// exactly these clothes on, all of them always loaded
std::function<void(World&)> wears(Who w, std::vector<uint32_t> l, std::vector<uint32_t> ready = {})
{
    return [=](World& g) {
        g.who = w;
        for (Who x : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(x, slot);
        for (const uint32_t k : {kBriefs, kBra, kBoxers}) g.pinned.insert(k); // always ready in the real game
        for (const uint32_t k : ready) g.pinned.insert(k);
        KitList& worn = g.record(w, kWornRecord), &body = g.bodies[static_cast<int>(w)];
        std::erase_if(body, [&](Kit k) { return has(worn, k.id); });
        worn.clear();
        for (const uint32_t k : l) { g.pinned.insert(k); worn.push_back({k}); body.push_back({k}); }
    };
}
KitList list(Rig& r, uint32_t slot) { return r.now().find(slot)->kits; }
bool lower(Rig& r) { for (Kit k : list(r, kWornRecord)) for (auto n : {"Pants", "Shorts", "Skirts", "Leggings", "Underwear and bikini bottoms"}) if (kind_of(k.id) == n) return true; return false; }
void outfit_code(Rig& r, Who w, const KitList& worn)
{
    const share::Lists lists{table, &items_index};
    State from = r.now();
    from.find(kWornRecord)->kits = worn; from.active = from.last = kWornRecord;
    const auto found = share::look_at(table, share::export_outfit(lists, from, {}).code);
    r.expect(found.is == share::Is::Outfit, "a code");
    (void)r.s->change(w, [&, o = found.outfit](const State& now, ace::hash::Earlier kept) {
        const auto p = share::plan_outfit(lists, now, o, {.kept = kept});
        return Planned{p.can == share::Can::Yes, std::string(p.problem), p.change.after, p.change.load, p.change.will_not_stay, p.kept, p.lines};
    }, "Outfit code");
    yes(r);
}

// Without a place some pieces are gone for sure, of others nobody knows. The question has to tell them apart as Wearing does
void maybe_gone()
{
    const Who w = Who::Lucia;
    uint32_t sure = 0, maybe = 0;
    for (uint32_t i = 0; i < items_index.size() && !(sure && maybe); ++i) {
        const auto x = items_index.at(i);
        if (x.probably || (x.who && !(x.who & ace::items::kLucia)) || table.is_child(x.id) || is_own(w, x.id) || !needs_place(w, x.id) || x.label == ace::items::Label::cannot) continue;
        const auto need = ace::hash::place_need(&items_index, table, w, x.id);
        if (x.kind_name == "Watches" && need == ace::hash::Need::Yes && !sure) sure = x.id;
        if (x.kind_name == "Shoes" && need == ace::hash::Need::Unknown && !maybe && table.check(w, ace::hash::Part::None, ace::hash::hex(x.id)).can_add(true)) maybe = x.id;
    }
    Rig r("checked-maybe-gone", [&](World& g) {
        wears(w, {kBriefs, kBra}, {sure, maybe})(g);
        for (int i = 2; i < 22; ++i) if (auto& p = g.chars[static_cast<int>(w)].places[i]; !p) p = 0x70007000u + static_cast<uint32_t>(i) * 0x10001u;
    });
    r.settle();
    r.expect(sure && maybe, "a piece of each: " + ace::hash::hex(sure) + " " + ace::hash::hex(maybe));
    (void)r.s->put_on(w, std::vector<Pick>{r.s->pick(w, sure), r.s->pick(w, maybe)});
    r.expect(r.finish() == How::Asking, "asks");
    const std::string text = r.s->reply().text;
    r.expect(text.find("not stay: " + r.s->name(w, sure) + ". They will") != std::string::npos || text.find("will not stay: " + r.s->name(w, sure)) != std::string::npos, "one is gone for sure: " + text);
    r.expect(text.find("may not stay: " + r.s->name(w, maybe) + ". It may be gone") != std::string::npos, "of the other nobody knows: " + text);
    r.s->answer(true); r.finish();
    r.expect(r.s->reply().how == How::Done && r.s->reply().text.find("Gone after the next load: " + r.s->name(w, sure) + ". 1 other may be gone too.") != std::string::npos, "on: " + r.s->reply().text);
    for (const auto& p : r.s->wearing(w).pieces) if (p.kit.id == sure || p.kit.id == maybe) r.expect(p.keeps == (p.kit.id == sure ? Keeps::No : Keeps::NotKnown), "and Wearing says the same");
}

// The last piece of the outfit comes off. The game never keeps an empty outfit, so Ace wrote one and then said "Don't save"
void last_piece() // his: hers is never only one piece, a bra goes with it
{
    const Who w = Who::Jason;
    uint32_t shoes = 0;
    for (uint32_t i = 0; i < items_index.size() && !shoes; ++i) if (const auto x = items_index.at(i); x.kind_name == "Shoes" && x.loaded && !x.probably && x.who == ace::items::kJason && !table.is_child(x.id)) shoes = x.id;
    for (int how = 0; how < 3; ++how) {
        Rig r("checked-last-" + std::to_string(how), [&](World& g) { // a piece nobody knows is in the look, as in the real saves
            wears(w, {shoes}, {kTrunks, kAnkle})(g);
            for (uint32_t slot : {0x2750d0b2u, kBaseLook, 0xa714bf1au}) g.record(w, slot).push_back({kAnkle});
            g.body().push_back({kAnkle});
        });
        r.settle();
        (void)r.s->put_on(w, r.s->pick(w, kTrunks)); yes(r);
        (void)r.s->clothes_off(w); yes(r); r.run(900);
        const State before = r.now();
        r.expect(before.find(kWornRecord)->kits.size() == 1 && r.shows(kTrunks), "only Ace's piece is on");
        if (how == 0) (void)r.s->take_off(w, kTrunks); else if (how == 1) (void)r.s->own_look(w); else (void)r.s->remove(w, {kTrunks});
        yes(r);
        r.expect(r.s->reply().how == How::Done && r.s->status().dont_save.empty(), "it comes off: " + r.s->reply().text);
        r.expect(!list(r, kWornRecord).empty() && lower(r), "and underwear is on");
        r.rules("last piece");
        (void)r.s->undo(w); yes(r);
        r.expect(r.s->reply().how == How::Done, "undo: " + r.s->reply().text); r.alike_now(before, "undo brings it back");
    }
}
// Under Ace's piece there is only something that covers nothing: a watch, or a piece nobody knows
void nothing_under(Who w)
{
    uint32_t watch = 0;
    for (uint32_t i = 0; i < items_index.size() && !watch; ++i) if (const auto it = items_index.at(i); it.kind_name == "Watches" && it.loaded) watch = it.id;
    for (const uint32_t left : {watch, kAnkle}) {
        Rig r(std::string("checked-under-") + called(w) + ace::hash::hex(left), wears(w, {left}, {kTrunks}));
        r.settle();
        (void)r.s->put_on(w, r.s->pick(w, kTrunks)); yes(r);
        r.expect(r.shows(kTrunks) && lower(r), "covered: " + r.s->reply().text);
        (void)r.s->take_off(w, kTrunks); yes(r);
        r.expect(r.s->reply().how == How::Done && !r.shows(kTrunks) && r.shows(left), "off: " + r.s->reply().text);
        r.expect(lower(r), "and still something below the waist");
    }
}
// She wears an open shirt and nothing under it. A code without a top leaves her a bra, and says so
void code_without_top()
{
    for (const uint32_t top : {0x250779e3u, 0x3dfbafe8u}) {
        Rig r("checked-top-" + ace::hash::hex(top), wears(Who::Lucia, {kShorts, top}));
        r.settle();
        outfit_code(r, Who::Lucia, KitList{Kit{kShorts}});
        r.expect(r.s->reply().how == How::Done && !r.shows(top), "the code is on: " + r.s->reply().text);
        r.expect(r.shows(kBra), "with a bra");
        const auto& l = r.s->reply().lines;
        r.expect(std::any_of(l.begin(), l.end(), [](auto& x) { return x.find("Underwear goes on") == 0; }), "and says so");
    }
}
// Genital and pubic pieces and the bare body: from no code, no number and no person
void no_bare_body(Who w)
{
    const uint32_t bare[] = {0x4916b136, 0x6c3fb0d3, 0x87f58d72, 0xc8452b46};
    Rig r(std::string("checked-bare-") + called(w), wears(w, {kShorts}, {bare, bare + 4}));
    r.settle();
    for (const uint32_t k : bare) {
        for (const bool any : {false, true}) r.expect(!r.s->pick_hash(w, Part::Piece, k, 0, 0, any).ok(), "refused by its number: " + ace::hash::hex(k));
        outfit_code(r, w, KitList{Kit{k}, Kit{kShorts}});
        const State before = r.now();
        for (auto& x : before.records) r.expect(!has(x.kits, k), "not from a code: " + ace::hash::hex(k));
        // handed over directly
        (void)r.s->change(w, [k](const State& now, ace::hash::Earlier) { Planned p; p.ok = true; p.after = now; p.load.push_back({k}); p.after.find(kWornRecord)->kits.push_back({k}); return p; }, "Change"); yes(r);
        r.alike_now(before, "nor handed over by a change: " + r.s->reply().text);
    }
    constexpr uint32_t naked[] = {0x04b7a85f, 0x0c3ef4a5, 0x0e675c06, 0x1058a252, 0x1d30f999, 0x279cee29, 0x3abed547, 0x557eea34, 0x5a0a328b, 0x6068d8b6, 0x76978833, 0x7d49e472, // catalog/generated/left-out-body.tsv
        0x7e843f4d, 0x87f58d72, 0x8d68149d, 0x99ffe38d, 0xab811a72, 0xc2f009e2, 0xd3d9803d, 0xdc0f0754, 0xf05464aa, 0xf0b420a0, 0xfb4eb459};
    for (const Person& p : people()) if (p.who == w && p.kind != PersonKind::Own) for (auto* l : {&p.face, &p.hair, &p.body, &p.outfit, &p.worn, &p.pieces})
        for (Kit k : kits(*l)) r.expect(!std::count(std::begin(naked), std::end(naked), k.id), "nor from " + std::string(p.id));
}
// A head, eyes and teeth of another tool. Ace's own list of people does not know them: they stayed on beside the new ones
void a_strange_face(Who w, const std::string& person)
{
    std::map<uint32_t, uint32_t> strange; // layer, piece
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const uint32_t k = items_index.at(i).id, layer = table.layer(k).id;
        if (layer != 0x378ad10c && layer != 0xea24b45e && layer != 0x96edae5c && layer != 0x7c50ad43) continue;
        if (strange.contains(layer) || table.is_child(k) || table.is_own(Who::Lucia, k) || table.is_own(Who::Jason, k) || role_of(w, k) != Role::None || group_of(w, k) != Group::None) continue;
        strange[layer] = k;
    }
    for (int how = 0; how < 2; ++how) for (auto& [layer, k] : strange) {
        Rig r(std::string("checked-face-") + called(w) + ace::hash::hex(k) + std::to_string(how), [&](World& g) {
            wears(w, {kShorts, kBra}, {k})(g);
            for (uint32_t slot : {0x2750d0b2u, kBaseLook, 0xa714bf1au}) { KitList& l = g.record(w, slot); std::erase_if(l, [&](Kit x) { return table.layer(x.id).id == layer; }); l.push_back({k}); }
            std::erase_if(g.body(), [&](Kit x) { return table.layer(x.id).id == layer; }); g.body().push_back({k});
        });
        r.settle();
        const State before = r.now();
        if (how) (void)r.s->own_look(w); else (void)r.s->become(w, person, kFace | kHair);
        yes(r);
        r.expect(r.s->reply().how == How::Done, "on: " + r.s->reply().text);
        for (uint32_t slot : look_records(r.now())) { int n = 0; for (Kit x : list(r, slot)) n += table.layer(x.id).id == layer; r.expect(n == 1, "one of this layer in the look, not " + std::to_string(n) + ": " + ace::hash::hex(layer)); }
        r.expect(!r.shows(k), "the strange one is off");
        (void)r.s->undo(w); yes(r);
        r.alike_now(before, "undo gives back the look from before");
    }
    Rig r(std::string("checked-face-") + called(w)); r.expect(strange.size() >= 3, "pieces to try: " + std::to_string(strange.size()));
}
// The game puts his own lashes into every look of Jason's. A person with lashes of its own must not have both
void one_set_of_lashes()
{
    int with = 0, without = 0;
    for (const Person& p : people()) if (p.who == Who::Jason && p.model_key && p.kind != PersonKind::Own && p.face.count && !p.has(kPRecipe) && !p.has(kPRawWorn)) {
        const auto l = kits(p.face);
        const bool brings = std::any_of(l.begin(), l.end(), [](Kit k) { return table.layer(k.id).id == 0x83a664e7; });
        if (int& n = brings ? with : without; n >= 3 || std::any_of(l.begin(), l.end(), [](Kit k) { return table.is_child(k.id); })) continue; else ++n;
        Rig r("checked-lashes-" + std::string(p.id), [](World& g) {
            wears(Who::Jason, {kShorts}, {kHisLashes})(g);
            for (uint32_t slot : {0x2750d0b2u, kBaseLook, 0x13cbed55u}) g.record(Who::Jason, slot).push_back({kHisLashes});
            g.body().push_back({kHisLashes});
        });
        r.settle();
        const State before = r.now();
        (void)r.s->become(Who::Jason, std::string(p.id), kFace | kHair); yes(r);
        if (r.s->reply().how != How::Done) { --(brings ? with : without); continue; }
        r.expect(r.shows(kHisLashes) != brings && has(list(r, kBaseLook), kHisLashes) != brings, brings ? "his own lashes give way" : "nobody else's: his own stay");
        const State on = r.now();
        (void)r.s->own_look(Who::Jason); yes(r);
        r.expect(r.s->reply().how == How::Done && has(list(r, kBaseLook), kHisLashes) && !has(list(r, kBaseLook), kTheirLashes), "own look: his own are back, " + r.s->reply().text);
        (void)r.s->undo(Who::Jason); yes(r); r.alike_now(on, "undo of own look");
        (void)r.s->undo(Who::Jason); yes(r); r.alike_now(before, "undo of the person");
    }
    Rig r("checked-lashes"); r.expect(with == 3 && without == 3, "people to try: " + std::to_string(with) + " and " + std::to_string(without));
}
// All places are full and a new piece stores nowhere: the game says yes and does nothing. The old look comes back, with no alarm
constexpr uint32_t kRaymond[] = {0x89e235c7, 0xc2036540}; // two tattoos on the body, seen stored in saves, though the game always has them. They go with the body
std::function<void(World&)> full_places(const std::vector<int>& free, std::vector<int> spare)
{
    return [=](World& g) {
        wears(Who::Jason, {kShorts})(g);
        auto& places = g.chars[1].places;
        for (int i = 2; i < 22; ++i) places[static_cast<std::size_t>(i)] = std::count(free.begin(), free.end(), i) ? 0 : 0x72007200u + static_cast<uint32_t>(i) * 0x10001u;
        for (std::size_t i = 0; i < spare.size(); ++i) places[static_cast<std::size_t>(spare[i])] = kRaymond[i];
        for (const uint32_t k : kRaymond) for (uint32_t slot : {0x2750d0b2u, kBaseLook, 0xa714bf1au}) g.record(Who::Jason, slot).push_back({k});
        for (const uint32_t k : kRaymond) g.body().push_back({k});
    };
}
void no_place_and_no_alarm()
{
    constexpr uint32_t kColour = 0x4ad582bc; // hers. Nobody has seen the real game do this with it: the test says what Ace does if it ever does
    int refused = 0;
    for (const Person* p : people_with_kit(Who::Jason, kColour)) {
        if (!p->model_key || p->has(kPRecipe) || refused >= 3) continue;
        for (int free = 0; free < 10; ++free) {
            std::vector<int> l; for (int i = 0; i < free; ++i) l.push_back(4 + i);
            Rig r("checked-full-" + std::string(p->id) + std::to_string(free), full_places(l, {20, 21}));
            r.g.stores_nowhere.insert(kColour);
            r.settle();
            const State before = r.now();
            (void)r.s->become(Who::Jason, std::string(p->id), kFace | kHair | kBody); yes(r);
            const std::string text = r.s->reply().text;
            r.expect(r.s->status().dont_save.empty() && text.find("Don't save") == std::string::npos, "no alarm: " + text);
            const State after = r.now();
            if (r.s->reply().how != How::Done) for (auto& x : before.records) r.expect(same_set(after.find(x.slot)->kits, x.kits), "nothing changed in the outfits");
            if (r.s->reply().how == How::Failed && text.find("no storage place any more") != std::string::npos) ++refused;
        }
    }
    Rig r("checked-full"); r.expect(refused > 0, "a refusal after places were taken over was tried");
}
// Undo gives two places back to pieces that store nowhere: it says how many
void undo_counts()
{
    int two = 0;
    for (const Person& p : people()) if (p.who == Who::Jason && p.model_key && p.kind != PersonKind::Own && p.face.count && !p.has(kPRecipe) && two < 2) {
        Rig r("checked-undo-" + std::string(p.id), full_places({4, 5, 6}, {20, 21}));
        r.settle();
        const State before = r.now();
        (void)r.s->become(Who::Jason, std::string(p.id), kFace | kHair | kBody); yes(r);
        if (r.s->reply().how != How::Done || in(r.now().places, kRaymond[0]) || in(r.now().places, kRaymond[1])) continue;
        (void)r.s->undo(Who::Jason); yes(r);
        r.expect(r.s->reply().how == How::Done, "undo: " + r.s->reply().text);
        const auto& l = r.s->reply().lines;
        std::string all; for (auto& x : l) all += x + " / ";
        r.expect(all.find("2 pieces did not get their storage places back") != std::string::npos, "says that it was two: " + all);
        const State after = r.now();
        for (auto& x : before.records) r.expect(same_set(after.find(x.slot)->kits, x.kits), "the outfits are as before");
        ++two;
    }
    Rig r("checked-undo"); r.expect(two == 2, "people to try: " + std::to_string(two));
}
// Piercings go out of the saved outfits too. That is said, and only when it is so
void piercings_line(Who w)
{
    const uint32_t hoop = 0x01c26b79; // Nose Ring - Silver, from the shop
    for (const bool saved : {false, true}) {
        Rig r(std::string("checked-piercings-") + called(w) + (saved ? "1" : "0"), [&](World& g) { wears(w, {kShorts, kBra, hoop})(g); if (saved) g.record(w, 0xfefd631d).push_back({hoop}); });
        r.settle();
        const State before = r.now();
        (void)r.s->piercings_out(w); yes(r);
        r.expect(r.s->reply().how == How::Done, "out: " + r.s->reply().text);
        const auto& l = r.s->reply().lines;
        r.expect(std::any_of(l.begin(), l.end(), [](auto& x) { return x == "They are out of your saved outfits too. Undo brings them back."; }) == saved, "said when it is so");
        (void)r.s->undo(w); yes(r); r.alike_now(before, "undo");
    }
}
// The outfits can't be read for minutes after a load. Nobody knows then if the hair stays, so there is a warning all the time, a whole
// sentence. No red text: that would say that something is missing (S7)
void no_empty_name(Who w, uint32_t hair)
{
    Rig r(std::string("checked-name-") + called(w), wears(w, {kShorts, kBra}));
    r.settle();
    r.does(r.s->put_on(w, r.s->pick(w, hair)), "hair"); r.save();
    Saved s = r.g.last_save; // the load loses it, and it is still stored: Ace starts to put it back
    for (auto& [slot, l] : s.records[static_cast<int>(w)]) std::erase_if(l, [&](Kit k) { return k.id == hair; });
    r.s->end_disk(); r.s.reset(); r.g.load(s, true); r.start();
    r.expect(r.until([&] { return r.logged("still missing") && has(list(r, kBaseLook), hair) && r.shows(hair); }, 90'000, 33), "it is back in the lists and on the character");
    r.run(3'500);
    r.g.break_native(ace::live::n::kListItem, Bad::Silent); r.run(200'000, 200);
    const std::string t = r.s->status().wait, me = called(w) == std::string("lucia") ? "Lucia" : "Jason";
    r.expect(t == "Don't save yet. The load lost some of " + me + "'s pieces, and Ace can't check them just now.", "no empty name: " + t);
    for (int i = 0; i < 1'500; ++i) { r.step(100); r.expect(r.s->status().wait.starts_with("Don't save yet.") && r.s->status().dont_save.empty(), "it stays: " + r.s->status().wait + r.s->status().dont_save); }
}
} // namespace

void checked(Who w, int part, const std::string& his_person)
{
    switch (part) {
    case 0: if (w == Who::Lucia) maybe_gone(); if (w == Who::Jason) last_piece(); return;
    case 1: return nothing_under(w);
    case 2: if (w == Who::Lucia) code_without_top(); return;
    case 3: return no_bare_body(w);
    case 4: return a_strange_face(w, w == Who::Lucia ? "s_f_y_aa_dancernine1nine_00_face5" : his_person);
    case 5: if (w == Who::Jason) one_set_of_lashes(); return;
    case 6: if (w == Who::Jason) no_place_and_no_alarm(); return;
    case 7: if (w == Who::Jason) undo_counts(); return;
    case 8: return piercings_line(w);
    case 9: return no_empty_name(w, wardrobe[static_cast<int>(w)].hair[1]);
    }
}
