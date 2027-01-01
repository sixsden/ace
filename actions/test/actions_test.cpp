// Every action of the menu, against the pretend game. Proves Ace's own logic, not the game.
#include "rig.hpp"

void codes(Who w, const Wardrobe& x); // codes_test.cpp
void wear(Who w, const Wardrobe& x, const std::string& his_person); // wear_test.cpp
void bare_checks(Who w, const Wardrobe& x);
void tone_test(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x); // tone_test.cpp
void in_a_saved_outfit(World& g, Who w);
void older(); // older_test.cpp
void hats(Who w, int part, const Wardrobe& x, const std::string& his_person); // hats_test.cpp
void answers(Who w, int kind, const Wardrobe& x, const std::string& his_person);
void found(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x, const std::string& his_person); // found_test.cpp
void checked(Who w, int part, const std::string& his_person); // checked_test.cpp
void joined(Who w, int part, const Wardrobe& x, const Wardrobe& his, const std::string& his_person); // joined_test.cpp
void kept(Who w, int part, const Wardrobe& x); // kept_test.cpp
void real(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x); // real_test.cpp
void last(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x); // last_test.cpp
void again(Who w, std::size_t slice, std::size_t slices); // again_test.cpp
void kinds(Who w, int part, int parts, const std::function<void(World&)>& start); // kinds_test.cpp
void kinds_mixed(Who w, unsigned seed, const std::function<void(World&)>& start);
void kinds_more(Who w, const std::function<void(World&)>& start);
void kinds_table();
void notes(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x, const std::string& his_person); // notes_test.cpp
void nails(int part); // nails_test.cpp
void npc_code(Who w, int part, const std::function<void(World&)>& start); // npc_test.cpp
void npc_not_shown(int part, const std::function<void(World&)>& start);
void npc_not_shown_else(int part, const std::function<void(World&)>& start);
void npc_own_back(int part, const std::function<void(World&)>& start);
void skin_rule(const std::string& file); // skin_test.cpp
void skin_test(Who w, int part, const std::function<void(World&)>& start, const Wardrobe& x);

namespace {
constexpr const char* kNine = "s_f_y_aa_dancernine1nine_00_face5";
constexpr const char* kStrip = "s_f_x_pg_stripclubdancers_00_face10";
constexpr uint32_t kNineHead = 0xaec9b72f, kStripHead = 0xa21ba642, kUnknown = 0x12341234;
std::string a_jason; // a person for Jason
const char* called(Who w) { return w == Who::Lucia ? "lucia" : "jason"; }

void fill_wardrobe()
{
    for (Who w : {Who::Lucia, Who::Jason}) {
        World g; Rig r("wardrobe");
        Wardrobe& x = wardrobe[static_cast<int>(w)];
        const int bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
        for (uint32_t i = 0; i < items_index.size(); ++i) {
            const auto it = items_index.at(i);
            if ((it.who && !(it.who & bit)) || table.is_child(it.id) || table.is_own(w, it.id) || g.known(it.id)) continue;
            const auto from = people_with_kit(w, it.id);
            if (std::none_of(from.begin(), from.end(), [](auto* p) { return p->model_key != 0; })) continue;
            const Pick p = r.s->pick(w, it.id);
            if (!p.ok() || ace::hash::place_need(&items_index, table, w, it.id) != ace::hash::Need::Yes || it.label == ace::items::Label::cannot) continue;
            const auto to = [&](std::vector<uint32_t>& l) { if (l.size() < 6) l.push_back(it.id); };
            const auto slot = table.slot_name(p.entry.slot);
            if (p.entry.part == Part::Piece && slot == "Shoes") to(x.shoes);
            if (p.entry.part == Part::Piece && it.kind_name == "Watches" && p.entry.slot) to(x.watches);
            if (p.entry.part == Part::Piece && slot == "Shirt") to(x.shirts);
            if (const int at = Rig::game_place(it.id); at >= 0) to(at == 0 ? x.caps : at == 1 ? x.glasses : x.phones);
            if (p.entry.part == Part::Hair) to(x.hair);
            if (p.entry.part == Part::HairColour) to(x.colours);
            if (p.entry.part == Part::Brows) to(x.brows);
            if (p.entry.part == Part::Beard) to(x.beards);
            if (p.entry.part == Part::Overlay || p.entry.part == Part::Tattoo) to(x.ink);
        }
        std::cout << called(w) << ": shoes " << x.shoes.size() << ", watches " << x.watches.size() << ", shirts " << x.shirts.size() << ", hair " << x.hair.size() << ", colours " << x.colours.size() << ", brows " << x.brows.size() << ", beards " << x.beards.size() << ", ink " << x.ink.size() << "\n";
    }
    for (const Person& p : people()) if (p.who == Who::Jason && p.model_key && p.face.count && p.hair.count && p.kind != PersonKind::Own && !head_ids(p).empty() && !is_own(Who::Jason, head_ids(p)[0]) && [&] { auto l = kits(p.face); for (Kit k : kits(p.hair)) l.push_back(k); return std::none_of(l.begin(), l.end(), [](Kit k) { return is_own(Who::Lucia, k.id) && needs_place(Who::Jason, k.id); }); }()) { a_jason = p.id; break; }
    int shared[2]{}, all[2]{}; // the pretend game stores no piece that is the other character's own. What the real one does is not known
    for (const Person& p : people()) if (p.kind != PersonKind::Own) { const int w = static_cast<int>(p.who); ++all[w]; auto l = kits(p.face); for (Kit k : kits(p.hair)) l.push_back(k); shared[w] += std::any_of(l.begin(), l.end(), [&](Kit k) { return is_own(static_cast<Who>(1 - w), k.id) && needs_place(p.who, k.id); }); }
    std::cout << "people with a face or hair piece of the other character: " << shared[0] << " of " << all[0] << " for Lucia, " << shared[1] << " of " << all[1] << " for Jason\n";
    std::map<std::string, std::set<uint32_t>> young;
    for (const Person& p : people()) for (const auto* l : {&p.face, &p.hair, &p.body, &p.outfit, &p.worn, &p.pieces}) for (Kit k : kits(*l)) if (table.is_child(k.id)) young[p.id].insert(k.id);
    std::cout << "people with a piece the hash list calls a child's: " << young.size() << "\n";
    int shown = 0;
    for (auto& [id, l] : young) if (++shown <= 40) { std::cout << "  " << id << ":"; for (uint32_t k : l) std::cout << " " << std::hex << k << std::dec << " " << kit_word(find_person(Who::Lucia, id) ? Who::Lucia : Who::Jason, k); std::cout << "\n"; }
    std::cout << "jason's person: " << a_jason << "\n";
}

Wardrobe& of(Who w) { return wardrobe[static_cast<int>(w)]; }
// the start of a test: own shoes and an own shirt from the item list, the shoes stored in place 5 by the game
std::function<void(World&)> dressed(Who w)
{
    return [w](World& g) {
        g.who = w;
        // in the real game every outfit had a list, 19 of 31 empty (face test). The tests as Jason keep the ones without
        if (w == Who::Lucia) for (Who x : {Who::Lucia, Who::Jason}) for (uint32_t slot : ace::live::record_slots()) (void)g.record(x, slot);
        for (Who x : {Who::Lucia, Who::Jason}) {
            const auto& l = of(x);
            KitList& worn = g.record(x, kWornRecord);
            worn.push_back({l.shoes[0]});
            g.chars[static_cast<int>(x)].places[5] = l.shoes[0];
            g.bodies[static_cast<int>(x)].push_back({l.shoes[0]});
            // nobody knows what the test's own clothes cover, so underwear is on under them. The real game always has it ready
            for (const uint32_t k : x == Who::Lucia ? std::vector<uint32_t>{0xf5434f36, 0x39d4343a} : std::vector<uint32_t>{0x6afb626b}) { g.pinned.insert(k); worn.push_back({k}); g.bodies[static_cast<int>(x)].push_back({k}); }
        }
    };
}
uint32_t version_now(Rig& r, uint32_t kit) { for (auto& x : r.now().records) for (Kit k : x.kits) if (k.id == kit) return k.state; return 0; }

// ---- one piece of every kind, on and off again ---------------------------------------------------------------------------
void pieces(Who w)
{
    Rig r(std::string("pieces-") + called(w), dressed(w));
    r.settle();
    const State first = r.now(), other = r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia);
    const auto& x = of(w);
    std::vector<uint32_t> all;
    for (auto* l : {&x.shoes, &x.watches, &x.shirts, &x.hair, &x.colours, &x.brows, &x.beards, &x.ink}) if (l->size() > 1) all.push_back((*l)[1]);
    r.expect(all.size() >= 6, "every kind has a piece");
    for (const uint32_t k : all) {
        const std::string what = r.s->name(w, k);
        const Pick p = r.s->pick(w, k);
        r.expect(p.ok(), what + ": can go on, " + p.problem);
        const Places need = r.s->places_needed(w, {p});
        const auto used = [&] { const auto s = r.now(); return static_cast<int>(kPlaces - std::count(s.places.begin(), s.places.end(), 0u)); };
        const int before = used();
        if (!r.does(r.s->put_on(w, p), what)) return;
        r.expect(r.s->reply().text.find("Save the game to keep it.") != std::string::npos, what + ": says to save");
        r.expect(r.shows(k), what + ": is on the character");
        r.expect(need.known && used() - before == need.more, what + ": takes as many places as was said: " + std::to_string(need.more) + ", took " + std::to_string(used() - before));
        r.expect(r.listed(k) && r.s->status().can_undo && r.s->status().unsaved, what + ": is shown as on");
        const Reply again = r.s->put_on(w, p);
        r.expect(again.how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("already on") != std::string::npos, what + ": a second time does nothing");
        r.save();
        r.expect(r.s->status().news_text.starts_with("Saved.") && !r.s->status().unsaved, what + ": the save is noticed, " + r.s->status().news_text);
        r.does(r.s->take_off(w, k), what + " off");
        r.alike_now(first, what + ": off, and everything is as before");
        r.expect(!r.shows(k) && !r.listed(k), what + ": and gone");
        r.run(2'000);
    }
    // all on together, then Undo step by step to the very first look
    std::vector<State> steps;
    for (const uint32_t k : all) { steps.push_back(r.now()); r.does(r.s->put_on(w, r.s->pick(w, k)), r.s->name(w, k)); }
    for (const uint32_t k : all) r.expect(r.listed(k), "all are on together");
    r.save();
    while (!steps.empty()) { r.does(r.s->undo(w), "undo"); r.alike_now(steps.back(), "undo gives exactly the look before"); steps.pop_back(); }
    r.expect(same(r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia), other), "the other one is as before");
    r.nothing_left("pieces");
}

void several(Who w)
{
    Rig r(std::string("several-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    const auto& x = of(w);
    std::vector<Pick> l;
    for (const uint32_t k : {x.shoes[1], x.watches[1], x.shirts[1], x.hair[1], x.ink[1]}) l.push_back(r.s->pick(w, k));
    r.does(r.s->put_on(w, l), "five at once");
    for (const auto& p : l) r.expect(r.listed(p.entry.kit), "each is on");
    r.does(r.s->take_off(w, std::vector<uint32_t>{x.watches[1], x.ink[1]}), "two off at once");
    r.expect(!r.listed(x.watches[1]) && r.listed(x.shoes[1]), "only those two");
    r.does(r.s->undo(w), "undo of taking off");
    r.expect(r.listed(x.watches[1]), "they are on again");
    r.does(r.s->take_off(w, std::vector<uint32_t>{}), "all off");
    r.alike_now(first, "as at first");
    r.refuses(r.s->put_on(w, std::vector<Pick>{r.s->pick(w, x.watches[1]), r.s->pick(w, x.watches[2])}), "can't go on together", "two watches at once");
    r.refuses(r.s->put_on(w, std::vector<Pick>{}), "nothing", "no piece at all");
    // one shoe after the other: off again brings the character's own back, not the one between
    r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
    r.does(r.s->put_on(w, r.s->pick(w, x.shoes[2])), "other shoes");
    r.expect(!r.shows(x.shoes[1]) && !in(r.now().places, x.shoes[1]), "the first pair is gone, and its place is free");
    r.does(r.s->take_off(w, x.shoes[2]), "off");
    r.alike_now(first, "her own shoes are back");
    // clothes changed in the game in between stay changed
    r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch");
    for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) for (Kit& a : *k) if (a.id == 0x11111111) a.id = 0x99999999;
    r.does(r.s->take_off(w, x.watches[1]), "the watch off");
    r.expect(r.shows(0x99999999) && !r.shows(0x11111111) && has(r.now().find(kWornRecord)->kits, 0x99999999), "the new clothes stay on");
    r.nothing_left("several");
}

void versions(Who w)
{
    Rig r(std::string("versions-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    int in_table = 0, only_list = 0;
    const int bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
    for (uint32_t i = 0; i < items_index.size() && (in_table < 3 || only_list < 3); ++i) {
        const auto it = items_index.at(i);
        if (it.state_count < 2 || (it.who && !(it.who & bit)) || table.is_own(w, it.id) || r.g.known(it.id) || Rig::game_place(it.id) >= 0) continue; // hats: hats_test.cpp
        const bool ours = table.check(w, Part::None, ace::hash::hex(it.id)).verdict == ace::hash::Verdict::Unknown; // Save Garage does not know it: the versions in hash/ come from the item list
        const auto from = people_with_kit(w, it.id);
        if (!ours && (from.empty() || !from[0]->model_key)) continue;
        if (ours) { // only the item list knows who wears it
            if (it.loaded || !it.carrier_count || !from.empty() || only_list >= 3) continue;
            const auto c = items_index.carrier(i, 0);
            const auto all = people();
            if (std::none_of(all.begin(), all.end(), [&](const Person& p) { return p.model_key == c.model; })) continue;
            r.wears[it.id] = {c.model, 0xA002};
        }
        int& n = ours ? only_list : in_table;
        const uint32_t v = it.states[0] == kBaseState ? it.states[1] : it.states[0];
        const Pick a = r.s->pick(w, it.id, v), b = r.s->pick(w, it.id, kBaseState);
        if (n >= 3 || !a.ok() || !b.ok() || ace::hash::place_need(&items_index, table, w, it.id) != ace::hash::Need::Yes || it.label == ace::items::Label::cannot) continue;
        ++n;
        const std::string what = std::string(it.name) + (ours ? " (versions from the item list)" : "");
        if (!r.does(r.s->put_on(w, a), what)) return;
        r.expect(version_now(r, it.id) == v, what + ": has the version that was picked");
        r.does(r.s->put_on(w, b), what + " base");
        r.expect(version_now(r, it.id) == kBaseState, what + ": back to the normal version");
        r.does(r.s->undo(w), "undo"); r.expect(version_now(r, it.id) == v, "undo brings the version back");
        r.does(r.s->take_off(w, it.id), "off");
        r.alike_now(first, what + ": off, as before");
    }
    r.expect(in_table == 3 && only_list == 3, "both kinds of versions were tried: " + std::to_string(in_table) + " and " + std::to_string(only_list));
    r.expect(!r.s->pick(w, of(w).watches[0], 0x12345).ok(), "a version nobody knows is refused");
    r.nothing_left("versions");
}

// ---- people ----------------------------------------------------------------------------------------------------------------
void person(Who w)
{
    Rig r(std::string("person-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    const KitList body = r.g.body();
    const std::string id = w == Who::Lucia ? kNine : a_jason;
    const Person& p = *find_person(w, id);
    const auto& x = of(w);
    r.run(700);
    r.expect(r.s->status().look[static_cast<int>(w)].own_face, "the own face");
    r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch first");
    const State watch = r.now();
    const Places need = r.s->places_needed(w, id, kFace | kHair);
    const auto used = [&] { const auto n = r.now(); return static_cast<int>(kPlaces - std::count(n.places.begin(), n.places.end(), 0u)); };
    const int before = used();
    if (!r.does(r.s->become(w, id, kFace | kHair), "a person")) return;
    r.expect(need.known && used() - before == need.more, "says how many places a person needs: " + std::to_string(need.more) + ", took " + std::to_string(used() - before) + " " + need.problem);
    r.run(700);
    r.expect(r.s->status().look[static_cast<int>(w)].person == &p || r.s->status().look[static_cast<int>(w)].person, "the menu knows whose face it is: " + std::to_string(p.model_key) + " parts " + std::to_string(p.face.count) + " flags " + std::to_string(p.flags) + " heads " + std::to_string(head_ids(p).size()) + " kind " + std::to_string(static_cast<int>(p.kind)) + " own " + std::to_string(r.s->status().look[static_cast<int>(w)].own_face));
    r.expect(r.listed(x.watches[1]), "the watch stays on");
    const State look = r.now();
    r.does(r.s->put_on(w, r.s->pick(w, x.hair[1])), "other hair on that person");
    r.does(r.s->take_off(w, x.hair[1]), "that hair off");
    r.alike_now(look, "the person's hair is back, not the own one");
    r.save();
    r.load(r.g.last_save, true);
    r.expect(alike(r.now(), look) && r.listed(x.watches[1]), "after a restart it is known again");
    // hair on and off again made no difference: after a load, Undo goes back over it
    r.does(r.s->undo(w), "undo of the person");
    r.alike_now(watch, "the own look with the watch");
    r.does(r.s->undo(w), "undo of the watch");
    r.expect(alike(r.now(), first) && r.now().hair_rows == first.hair_rows, "the first look, the barber row too");
    // own look: pieces off as well, and what they replaced comes back
    r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes");
    r.does(r.s->become(w, id, kFace | kHair), "the person again");
    r.does(r.s->own_look(w), "own look");
    const State own = r.now();
    r.expect(r.shows(x.shoes[0]) && !r.shows(x.shoes[1]), "the own shoes are back on");
    for (uint32_t slot : look_records(first)) r.expect(same_set(own.find(slot)->kits, first.find(slot)->kits), "the own face, hair and body");
    r.does(r.s->undo(w), "undo of the own look");
    r.expect(r.shows(x.shoes[1]), "one Undo takes back both halves");
    r.does(r.s->own_look(w), "own look again");
    // the places the person had are kept for Undo until something needs them: clothes that find no other room do
    const State full = r.now();
    std::vector<uint32_t> fill;
    for (int i = 2; i < 22; ++i) if (auto& f = r.g.chars[static_cast<int>(w)].places[i]; !f) { f = 0x71007100u + static_cast<uint32_t>(i) * 0x10001u; r.foreign[static_cast<int>(w)].insert(f); fill.push_back(f); }
    r.run(700);
    r.does(r.s->put_on(w, r.s->pick(w, x.watches[2])), "a watch, with no empty place left");
    r.expect(in(r.now().places, x.watches[2]) && r.s->reply().text.find("can't be saved") == std::string::npos, "it got a place an earlier look had");
    r.does(r.s->undo(w), "undo of that");
    for (auto& f : r.g.chars[static_cast<int>(w)].places) if (std::find(fill.begin(), fill.end(), f) != fill.end()) { r.foreign[static_cast<int>(w)].erase(f); f = 0; }
    r.alike_now(full, "as before the watch");
    r.does(r.s->own_look(w), "own look a third time gives the places back");
    r.expect(r.s->own_look(w).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("own look already") != std::string::npos, "and then there is nothing to do");
    r.refuses(r.s->become(w, w == Who::Lucia ? a_jason : kNine), "only fits", "a person of the other one");
    r.refuses(r.s->become(w, "nobody"), "not in Ace's list", "a person nobody knows");
    r.nothing_left("person");
}

void piercings()
{
    Rig r("piercings", dressed(Who::Lucia));
    r.settle();
    const State first = r.now();
    r.expect(r.s->piercings_out(Who::Lucia).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("no piercings") != std::string::npos, "none are in");
    const auto from = people_with_kit(Who::Lucia, ace::hash::kBodyPiercings);
    if (from.empty()) r.wears[ace::hash::kBodyPiercings] = {find_person(Who::Lucia, kNine)->model_key, 0xA000};
    const uint32_t v = table.piercing(3).state;
    const Pick p = r.s->pick_hash(Who::Lucia, Part::Piece, ace::hash::kBodyPiercings, 0, v, false);
    r.expect(p.ok(), "body piercings can go on: " + p.problem);
    const bool wearer = r.s->put_on(Who::Lucia, p).how == How::Working && r.finish() == How::Done;
    if (wearer) {
        r.expect(version_now(r, ace::hash::kBodyPiercings) == v, "in the version that was picked");
        r.does(r.s->piercings_out(Who::Lucia), "piercings out");
        r.expect(!r.shows(ace::hash::kBodyPiercings), "they are out");
        r.does(r.s->undo(Who::Lucia), "undo"); r.expect(r.shows(ace::hash::kBodyPiercings), "in again");
        r.does(r.s->undo(Who::Lucia), "undo"); r.alike_now(first, "as at first");
    } else r.expect(r.s->reply().text.find("Couldn't load") != std::string::npos, "nobody brings them: says so, " + r.s->reply().text);
    r.nothing_left("piercings");
}

void hashes(Who w)
{
    Rig r(std::string("hashes-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    r.expect(!r.s->pick_hash(w, Part::Piece, kUnknown, 0, 0, false).ok(), "an unknown hash needs \"anyway\"");
    const Pick p = r.s->pick_hash(w, Part::Piece, kUnknown, 0, 0, true);
    r.does(r.s->put_on(w, p), "an unknown hash");
    r.run(700);
    const auto& on = r.s->status().look[static_cast<int>(w)].on;
    r.expect(on.size() == 1 && on[0].custom && on[0].entry.anyway && on[0].entry.part == Part::Piece, "shown as a custom hash");
    r.save(); r.load(r.g.last_save, true);
    r.expect(r.listed(kUnknown), "known after a restart");
    r.does(r.s->take_off(w, kUnknown), "off"); r.alike_now(first, "as before");
    r.expect(r.s->take_off(w, kUnknown).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("Ace didn't put this on") != std::string::npos, "off a second time");
    // children: on no way
    int children = 0;
    { // body hair goes on as a piece, and nothing on this character's list is called the other one's
        std::size_t hair = 0, no_hair = 0, other = 0;
        const std::uint8_t bit = w == Who::Lucia ? ace::items::kLucia : ace::items::kJason;
        for (uint32_t i = 0; i < items_index.size(); ++i) {
            const auto it = items_index.at(i);
            if (it.kind_name == "Body hair" && it.id != 0x83675bce && (!it.who || it.who & bit)) // that one counts as a haircut and would take the hair off
                ++hair, no_hair += !r.s->pick(w, it.id).ok();
            other += (it.who & bit) && table.check(w, Part::None, ace::hash::hex(it.id)).verdict == ace::hash::Verdict::OtherBody;
        }
        r.expect(hair > 2 && !no_hair, "body hair can be picked: " + std::to_string(no_hair) + " of " + std::to_string(hair) + " can't");
        r.expect(!other, "listed for this character, but called the other one's: " + std::to_string(other));
    }
    for (uint32_t i = 0; i < table.size() && children < 40; ++i) if (const uint32_t k = table.id_at(i); table.is_child(k)) {
        ++children;
        r.expect(!r.s->pick(w, k).ok() && !r.s->pick_hash(w, Part::Piece, k, 0, 0, true).ok() && !r.s->pick_hash(w, Part::Hair, k, 0, 0, true).ok(), "a child's piece can't be picked");
        Pick bad; bad.entry = {Part::Piece, k, 0, 0, true};
        r.refuses(r.s->put_on(w, bad), "child", "a child's piece, sent anyway");
        r.expect(r.s->change(w, [&](const State& now, ace::hash::Earlier) { Planned c; c.ok = true; c.after = now; c.after.find(kWornRecord)->kits.push_back({k}); return c; }, "x").how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("child") != std::string::npos, "a child's piece in a code");
    }
    int kept_out = 0;
    for (const Person& who : people()) if (who.who == w && !r.s->offered(who)) { ++kept_out; r.refuses(r.s->become(w, who.id), "may be a child's", "a person with a piece that may be a child's"); }
    r.expect(kept_out > 0 || w == Who::Jason || !find_person(Who::Lucia, "arnica"), "arnica is left out");
    r.expect(children > 0, "there are children's pieces to try");
    r.alike_now(first, "nothing was changed");
    r.nothing_left("hashes");
}

// ---- pieces that will not stay --------------------------------------------------------------------------------------------
void question(Who w)
{
    Rig r(std::string("question-") + called(w), [w](World& g) { dressed(w)(g); for (int i = 2; i < 22; ++i) if (auto& p = g.chars[static_cast<int>(w)].places[i]; !p) p = 0x70007000u + static_cast<uint32_t>(i) * 0x10001u; });
    r.settle();
    const State first = r.now();
    const uint32_t watch = of(w).watches[1];
    const Pick p = r.s->pick(w, watch);
    r.expect(r.s->places_needed(w, {p}).free == 0 && r.s->places_needed(w, {p}).more == 1, "says that there is no room");
    r.expect(r.s->put_on(w, p).how == How::Working && r.finish() == How::Asking, "asks");
    r.expect(r.s->reply().text.find("One piece will not stay: " + r.s->name(w, watch)) != std::string::npos && r.s->reply().lines.size() == 1, "with the name: " + r.s->reply().text);
    r.s->answer(false);
    r.run(100);
    r.expect(!r.s->busy() && r.s->reply().text == "Nothing was changed." && alike(r.now(), first), "no: nothing was changed");
    r.s->put_on(w, p); r.finish();
    r.run(20'000);
    r.s->answer(true);
    r.finish();
    r.expect(r.s->reply().how == How::Done && r.shows(watch) && r.s->reply().text.find("can't all be saved") != std::string::npos, "yes: it goes on, and the truth is told: " + r.s->reply().text);
    r.expect(r.now().places == first.places, "no place was taken");
    r.save(); r.load(r.g.last_save, true);
    r.expect(!r.listed(watch) && !r.shows(watch) && alike(r.now(), first), "after the load it is gone");
    r.expect(r.s->status().dont_save.empty(), "without an alarm");
    // one place for two pieces: one stays, the other goes, and Ace says which
    r.g.chars[static_cast<int>(w)].places[14] = 0; r.foreign[static_cast<int>(w)].erase(0x70007000u + 14 * 0x10001u); r.run(1'000);
    r.s->put_on(w, std::vector<Pick>{p, r.s->pick(w, of(w).shoes[1])});
    r.expect(r.finish() == How::Asking && r.s->reply().lines.size() == 1, "asks about one of two: " + r.s->reply().text);
    r.s->answer(true); r.finish(); r.save(); r.load(r.g.last_save, true);
    r.expect(r.s->status().news_text.starts_with("Gone after the load, because it could not be saved: ") && r.listed(watch) != r.listed(of(w).shoes[1]), "says what is gone: " + r.s->status().news_text);
    r.expect(r.s->status().dont_save.empty(), "without an alarm");
    r.nothing_left("question");
}

// ---- a change somebody else planned ------------------------------------------------------------------------------------------
void changes(Who w)
{
    Rig r(std::string("changes-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    const auto& x = of(w);
    int asked = 0;
    const auto outfit = [&](const State& now, ace::hash::Earlier kept) {
        ++asked;
        Planned c; c.ok = true; c.after = now;
        auto& worn = c.after.find(kWornRecord)->kits;
        std::erase_if(worn, [](Kit k) { return k.id == 0x11111111; });
        for (const uint32_t k : {x.watches[2], x.shirts[1]}) { worn.push_back({k}); c.load.push_back({k}); c.kept.push_back({k, Part::Piece, r.s->pick(w, k).entry.slot, false}); }
        c.kept.insert(c.kept.end(), kept.begin(), kept.end());
        c.after.places[11] = x.watches[2]; c.after.places[10] = x.shirts[1];
        c.lines = {"One piece was left out."};
        return c;
    };
    r.does(r.s->change(w, outfit, "Outfit code"), "an outfit");
    r.expect(asked >= 2 && r.shows(x.watches[2]) && !r.shows(0x11111111), "planned again before the write, and on");
    r.expect(r.listed(x.watches[2]) && r.listed(x.shirts[1]) && r.s->status().undo_what == "Outfit code", "its pieces count as Ace's");
    r.expect(std::find(r.s->reply().lines.begin(), r.s->reply().lines.end(), "One piece was left out.") != r.s->reply().lines.end(), "its lines are shown");
    r.save(); r.load(r.g.last_save, true);
    r.does(r.s->undo(w), "undo"); r.alike_now(first, "as before");
    const auto bad = [&](const std::function<void(State&)>& f, const char* words) {
        const int writes = r.g.writes;
        r.expect(r.s->change(w, [&](const State& now, ace::hash::Earlier) { Planned c; c.ok = true; c.after = now; f(c.after); return c; }, "bad").how == How::Working && r.finish() == How::Failed && r.s->reply().text.find(words) != std::string::npos, std::string(words) + ": " + r.s->reply().text);
        r.expect(r.g.writes == writes, "nothing was written");
    };
    bad([](State& s) { s.places[0] = 0x31313131; }, "storage place");
    bad([](State& s) { s.places[1] = 0; }, "storage place");
    bad([](State& s) { s.places[5] = 0x31313131; }, "storage place");
    bad([](State& s) { s.places[12] = 0; }, "storage place");
    bad([](State& s) { s.who = s.who == Who::Lucia ? Who::Jason : Who::Lucia; }, "other character");
    bad([](State&) {}, "like that already");
    r.expect(r.s->change(w, [](const State&, ace::hash::Earlier) -> Planned { throw 1; }, "x").how == How::Working && r.finish() == How::Failed, "a planner that throws");
    r.nothing_left("changes");
}

// ---- saves ---------------------------------------------------------------------------------------------------------------------
void saves(Who w)
{
    const auto& x = of(w);
    const std::string id = w == Who::Lucia ? kNine : a_jason;
    { // two saves in turn, with and without a restart
        Rig r(std::string("saves-") + called(w), dressed(w), true);
        r.settle();
        const Saved empty = r.g.save();
        const State none = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch"); r.save();
        const Saved watch = r.g.last_save; const State with_hat = r.now();
        r.load(empty, false);
        r.expect(!r.s->status().can_undo && !r.listed(x.watches[1]) && r.s->status().look[static_cast<int>(w)].on.empty(), "the save without it: nothing is on, nothing to undo");
        r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes"); r.does(r.s->become(w, id, kFace | kHair), "a person"); r.save();
        const Saved who = r.g.last_save; const State as_person = r.now();
        for (int turn = 0; turn < 4; ++turn) {
            r.load(watch, turn % 2 != 0);
            r.expect(alike(r.now(), with_hat) && r.listed(x.watches[1]) && !r.listed(x.shoes[1]), "the save with the watch");
            r.expect(r.s->status().dont_save.empty() && r.s->status().wait.empty(), "and all is well");
            if (turn == 1) { r.does(r.s->undo(w), "undo there"); r.alike_now(none, "gives that save's look from before"); }
            if (turn == 2) { r.does(r.s->take_off(w, x.watches[1]), "watch off there"); r.alike_now(none, "off"); }
            r.load(who, turn > 1);
            r.expect(alike(r.now(), as_person) && r.listed(x.shoes[1]) && !r.listed(x.watches[1]), "the save with the person");
            if (turn == 3) { r.does(r.s->undo(w), "undo"); r.does(r.s->undo(w), "undo"); r.alike_now(none, "both steps go back"); }
        }
        r.nothing_left("saves");
    }
    { // other clothes put on in the game, saved, loaded
        Rig r(std::string("clothes-") + called(w), dressed(w));
        r.settle();
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "a watch"); r.save();
        const auto change = [&] { for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) for (Kit& a : *k) if (a.id == 0x22222222) a = {0x88888888}; };
        change();
        r.save();
        r.load(r.g.last_save, true);
        r.expect(r.listed(x.watches[1]), "the watch is known with other clothes");
        r.expect(r.s->undo(w).how == How::Working && r.finish() == How::Asking && r.s->reply().text.find("changed since") != std::string::npos, "Undo asks: " + r.s->reply().text);
        r.s->answer(false); r.run(100);
        r.expect(r.shows(0x88888888), "no: nothing changes");
        r.does(r.s->take_off(w, x.watches[1]), "the watch off"); r.expect(r.shows(0x88888888) && !r.shows(x.watches[1]), "only the watch goes");
        r.does(r.s->undo(w), "on again");
        // the same without Ace being there when it was saved
        for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) for (Kit& a : *k) if (a.id == 0x33333333) a = {0x77887788};
        r.load(r.g.save(), true);
        r.expect(r.listed(x.watches[1]), "known also when Ace did not see the save");
        r.nothing_left("clothes");
    }
    { // the same look with two different pasts: nothing is guessed
        Rig r(std::string("twins-") + called(w), dressed(w));
        r.settle();
        const Saved empty = r.g.save();
        r.does(r.s->put_on(w, r.s->pick(w, x.watches[1])), "watch 1"); r.does(r.s->put_on(w, r.s->pick(w, x.watches[2])), "watch 2"); r.save();
        const Saved a = r.g.last_save;
        const State twin = r.now();
        r.load(empty, false);
        r.does(r.s->change(w, [&](const State& now, ace::hash::Earlier) { // the very same look in one step
            Planned c; c.ok = true; (void)now; c.after = twin; c.load = {{x.watches[2]}};
            c.kept = {{x.watches[2], Part::Piece, r.s->pick(w, x.watches[2]).entry.slot, false}}; return c; }, "code"), "watch 2 at once");
        r.save();
        r.load(a, true);
        r.expect(r.listed(x.watches[2]) && !r.s->status().can_undo, "it is on, but Undo is not offered");
        r.refuses(r.s->undo(w), "can't tell", "undo");
        r.does(r.s->take_off(w, x.watches[2]), "taking it off is safe"); 
        r.expect(!r.shows(x.watches[2]) && !r.shows(x.watches[1]), "no watch is on");
        r.nothing_left("twins");
    }
    { // the plugin goes away in the middle of everything
        for (int at = 0; at < 40; ++at) {
            Rig r(std::string("crash-") + called(w) + std::to_string(at), dressed(w));
            r.settle();
            const State before = r.now();
            int writes = 0; bool cut = false; Saved caught;
            r.g.watch = [&](uint64_t h) { if (is_write(h) && h != n::kApply && writes++ == at) { cut = true; caught = r.g.save(); } };
            r.s->become(w, id, kFace | kHair); r.until([&] { return cut || !r.s->busy(); }, 200'000);
            r.g.watch = {};
            if (!cut) break;
            r.crash(caught); // an autosave has caught the outfits after `at` writes
            r.run(2'000);
            const ace::actions::Status s = r.s->status();
            const State now = r.now();
            const bool as_before = alike(now, before);
            if (as_before) r.expect(s.dont_save.empty() && s.look[static_cast<int>(w)].on.empty(), "nothing of it in the save: no alarm, " + s.dont_save);
            else if (!s.dont_save.empty()) { // half of it: says so, and Undo mends it
                r.expect(s.dont_save.find("Don't save") != std::string::npos && s.can_undo, "half a look: Don't save, and Undo");
                r.does(r.s->undo(w), "undo of half a look");
                r.expect(alike(r.now(), before) && r.s->status().dont_save.empty(), "the old look is back and the alarm is over");
            } else if (s.can_undo) { r.does(r.s->undo(w), "undo after the crash"); r.alike_now(before, "the old look is back"); }
            r.nothing_left("crash");
        }
    }
}

void disk(Who w)
{
    Rig r(std::string("disk-") + called(w), dressed(w));
    r.settle();
    const State first = r.now();
    { std::ofstream f(r.folder / "ace-history"); f << "in the way"; }
    const int writes = r.g.called[n::kCopyToRecord] + r.g.called[n::kStore];
    r.expect(r.s->put_on(w, r.s->pick(w, of(w).watches[1])).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("can't be written right now") != std::string::npos, "no file, no change: " + r.s->reply().text);
    r.expect(r.g.called[n::kCopyToRecord] + r.g.called[n::kStore] == writes && alike(r.now(), first), "nothing was written into the outfits");
    fs::remove(r.folder / "ace-history");
    r.does(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "with a disk again"); r.save();
    const Saved a = r.g.last_save;
    // damaged files are never used
    for (auto& e : fs::directory_iterator(r.folder / "ace-history")) if (e.path().string().find("-before") != std::string::npos) { std::ofstream f(e.path(), std::ios::app); f << "x"; }
    r.load(a, true);
    r.expect(!r.s->status().can_undo && r.logged("damaged") && r.shows(of(w).watches[1]), "a damaged step is not used");
    r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "and Ace goes on");
    r.nothing_left("disk");
}

void people_from_the_list()
{
    // a piece nobody of the people list has, but the item list knows who wears it
    Rig r("wearer", dressed(Who::Jason));
    r.settle();
    int tried = 0;
    std::map<uint64_t, const Person*> models;
    for (auto& p : people()) if (p.model_key) models.emplace(p.model_key, &p);
    for (uint32_t i = 0; i < items_index.size() && tried < 4; ++i) {
        const auto it = items_index.at(i);
        if (it.loaded || !it.carrier_count || table.is_child(it.id) || table.is_own(Who::Jason, it.id) || r.g.known(it.id) || !people_with_kit(Who::Jason, it.id).empty() || !people_with_kit(Who::Lucia, it.id).empty()) continue;
        const Pick p = r.s->pick(Who::Jason, it.id);
        const auto c = items_index.carrier(i, 0);
        if (!p.ok() || !models.contains(c.model) || ace::hash::place_need(&items_index, table, Who::Jason, it.id) != ace::hash::Need::Yes || it.label == ace::items::Label::cannot) continue;
        ++tried;
        const State before = r.now();
        r.expect(r.s->put_on(Who::Jason, p).how == How::Working && r.finish() == How::Failed && r.s->reply().text.find("Couldn't load " + r.s->name(Who::Jason, it.id)) != std::string::npos, "nobody brings it: says so, " + r.s->reply().text);
        r.alike_now(before, "nothing was changed");
        r.wears[it.id] = {c.model, 0xA002};
        r.does(r.s->put_on(Who::Jason, p), "somebody who wears it brings it");
        r.does(r.s->undo(Who::Jason), "undo");
    }
    r.expect(tried == 4, "pieces to try");
    r.nothing_left("wearer");
    // grown people who are on no page of Ace: they bring their clothes, and nobody becomes one. The racer jacket is only on one of them
    constexpr uint64_t kNever[] = {0x81d06b37b96821f6, 0x397adc12ac14eee3, 0x51e85dcde2e476a1, 0x7ca631fedd1f9b70, 0x94d07ef2a436a0d3, 0xc3710a826b814ad4, 0xf78bb15d0a04c78b};
    const Pieces lists(table, &items_index);
    for (const Person& p : ace::swap::only_wearers()) {
        r.expect(p.model_key && models.count(p.model_key) == 0 && !ace::swap::find_person(Who::Lucia, p.id) && !ace::swap::find_person(Who::Jason, p.id), "on no page: " + std::string(p.id));
        r.expect(kits(p.face).empty() && kits(p.hair).empty() && kits(p.body).empty() && kits(p.outfit).empty() && !p.wears_count, "nothing to put on as a person: " + std::string(p.id));
        r.expect(std::find(std::begin(kNever), std::end(kNever), p.model_key) == std::end(kNever) && lists.of_model(p.model_key) == &p, "may bring clothes: " + std::string(p.id));
        r.expect(r.s->become(Who::Jason, p.id, kFace).how == How::Failed && r.s->become(Who::Lucia, p.id, kClothes).how == How::Failed, "nobody can become " + std::string(p.id));
    }
    constexpr uint32_t kRacer = 0x4c919e47;
    Rig g("extra-wearer", dressed(Who::Jason));
    g.settle();
    const Pick racer = g.s->pick(Who::Jason, kRacer);
    const State bare = g.now();
    g.expect(racer.ok() && !models.contains(0xb690372a3e5ef3dbull), "the racer jacket can be picked, and its wearer is on no page");
    g.expect(g.s->put_on(Who::Jason, racer).how == How::Working && g.finish() == How::Failed, "the game does not give it: says so");
    g.alike_now(bare, "and nothing was changed");
    g.wears[kRacer] = {0xb690372a3e5ef3dbull, 0xA002};
    g.does(g.s->put_on(Who::Jason, racer), "the racer jacket"); g.expect(g.shows(kRacer), "the racer jacket is on");
    g.does(g.s->undo(Who::Jason), "undo"); g.alike_now(bare, "as before");
    g.nothing_left("extra wearer");
}

// Found by a check: Custom hash with "anyway" ticked put 101 heads on that only people on no page have, Papa Audacity's among them.
// These people bring clothes, hair, tattoos and the like. Never their head: not by its hash, not in a code, not when the game has it ready.
// Another checker, the same day: the heads of people who are held back or left out still went on, Catfish's and Jeremy's without any tick. It is one rule for all
// now: somebody is known to have the head, and nobody on the People page has it
void heads_of_people_on_no_page()
{
    constexpr uint64_t kLeftOut = 0xf78bb15d0a04c78b; // m_bil_fun_f_00: the scan left her wardrobe out, and the list names no wearer for two heads that are only in it
    std::map<uint64_t, bool> offered, only; // models
    const Pieces lists(table, &items_index);
    for (const Person& p : people()) if (p.model_key && lists.offered(p)) offered[p.model_key] = true;
    for (const Person& p : ace::swap::only_wearers()) only[p.model_key] = true;
    std::vector<std::pair<uint32_t, uint64_t>> theirs; // the head, and who has it
    std::set<uint32_t> shared;                        // somebody on People has it too: those stay as they were
    int asked_for = 0;
    for (uint32_t i = 0; i < items_index.size(); ++i) {
        const auto it = items_index.at(i);
        if (it.kind_name != "Heads" || table.is_child(it.id)) continue;
        uint64_t who = 0, first = it.carrier_count ? items_index.carrier(i, 0).model : it.access == ace::items::Access::may_not_ask ? kLeftOut : 0;
        bool also = it.loaded;
        for (const Who w : {Who::Lucia, Who::Jason}) for (const Person* p : people_with_kit(w, it.id)) also = also || lists.offered(*p); // Catfish has a head too, and is not offered
        for (uint32_t n = 0; n < it.carrier_count; ++n) { const uint64_t m = items_index.carrier(i, n).model; also = also || offered.contains(m); if (!who && only.contains(m)) who = m; }
        if (!who) who = first; // nobody who brings clothes has it: somebody who is held back or left out
        if (who && !also) theirs.push_back({it.id, who}), asked_for += lists.can_load(it.id);
        if (who && also && lists.can_load(it.id)) shared.insert(it.id);
    }
    const auto is_theirs = [&](uint32_t k) { return std::any_of(theirs.begin(), theirs.end(), [&](const auto& x) { return x.first == k; }); };
    for (const Who w : {Who::Jason, Who::Lucia}) {
        Rig r(std::string("no-page-head-") + called(w), dressed(w));
        r.settle();
        const State first = r.now();
        r.expect(theirs.size() > 90 && shared.size() > 500, "there are such heads: " + std::to_string(theirs.size()) + ", and " + std::to_string(shared.size()) + " that somebody on People has too");
        r.expect(!asked_for, "nobody is asked for one of them: " + std::to_string(asked_for) + " would be");
        if (w == Who::Jason) for (const uint32_t k : {0xe45e41ddu, 0x13c0ccc2u, 0x1199b365u, 0x1da1d2dcu, 0x84b40627u}) r.expect(is_theirs(k), "the checker's: " + ace::hash::hex(k));
        r.expect(w == Who::Jason || is_theirs(0x78ad46a8), "Shanese's");
        // Catfish, Jeremy, Arnica, Monalisa and Roxy, four of the nine, two of a left-out wardrobe
        const std::vector<uint32_t> named = w == Who::Jason ? std::vector<uint32_t>{0x461ad456, 0x9e411273, 0x03564794, 0xcfa7d3c1, 0x3cbf9915, 0x40afe67d} : std::vector<uint32_t>{0x0282bf9e, 0x78a10cbb, 0x5e77603c, 0x4f5d0f81, 0xf050573f};
        for (const uint32_t k : named) r.expect(is_theirs(k) && lists.off_limits(k), "of somebody who is held back, left out or only brings clothes: " + ace::hash::hex(k));
        for (const uint32_t k : {0xb84aa372u, 0x910aa455u, 0x8cb75b7cu}) r.expect(!is_theirs(k) && !lists.off_limits(k) && lists.can_load(k), "Genpop Rural (M) #2 is on the People page, and so is his head: " + ace::hash::hex(k));
        int by_hash = 0, past_page = 0, in_code = 0; // went on
        const auto on = [&](uint32_t k, int& count) { const bool is = r.shows(k); count += is; if (is) { r.does(r.s->undo(w), "off again"); } return is; };
        int picked = 0, wrong_words = 0, other_words = 0, lost = 0, tried = 0;
        for (const auto& [k, model] : theirs) {
            const Pick card = r.s->pick(w, k);
            picked += card.ok();
            for (const Part part : {Part::Head, Part::Piece, Part::Tattoo, Part::Overlay, Part::Hair, Part::Skin}) for (const bool anyway : {false, true}) {
                const Pick p = r.s->pick_hash(w, part, k, 0, 0, anyway);
                picked += p.ok(), wrong_words += p.problem.find("Ace never puts it on.") == std::string::npos, other_words += !card.never && p.problem != card.problem;
            }
        }
        r.expect(!picked, "none of them can be picked, whatever part and also with \"anyway\": " + std::to_string(picked) + " can");
        r.expect(!wrong_words && !other_words, "and Custom hash says why, in the words of the card: " + std::to_string(wrong_words) + ", " + std::to_string(other_words) + " wrong");
        for (const uint32_t k : shared) lost += !r.s->pick_hash(w, Part::Head, k, 0, 0, true).ok() && r.s->pick_hash(w, Part::Head, k, 0, 0, true).problem.find("Ace never puts it on.") != std::string::npos;
        r.expect(!lost, "a head that somebody on People has too stays as it was: " + std::to_string(lost) + " lost");
        std::vector<std::pair<uint32_t, uint64_t>> try_these;
        for (const auto& x : theirs) if (!only.contains(x.second)) try_these.push_back(x); // all of the held-back and left-out ones
        const std::size_t held = try_these.size();
        for (std::size_t i = 0; i < theirs.size(); i += 5) if (only.contains(theirs[i].second)) try_these.push_back(theirs[i]);
        r.expect(held >= 9, "heads of people who are held back or left out: " + std::to_string(held));
        for (std::size_t i = 0; i < try_these.size() && (i < held || tried < 24); ++i) { // on every way into the look, first when the wearer would bring it, then when the game has it ready
            const auto [k, model] = try_these[i];
            const auto it = items_index.at(static_cast<uint32_t>(items_index.find(k)));
            if (it.who && !(it.who & (w == Who::Lucia ? ace::items::kLucia : ace::items::kJason))) continue;
            ++tried;
            for (const bool ready : {false, true}) {
                const std::string at = ace::hash::hex(k) + (ready ? ", ready in the game" : ", its wearer would bring it");
                r.wears.clear(); r.wears[k] = {model, 0xA002};
                if (ready) r.g.pinned.insert(k);
                for (const Part part : {Part::Head, Part::Piece}) {
                    if (r.s->put_on(w, r.s->pick_hash(w, part, k, 0, 0, true)).how == How::Working) for (int n = 0; r.finish() == How::Asking && n < 4; ++n) r.s->answer(true);
                    r.expect(!on(k, by_hash), "not by its hash: " + at);
                    Pick raw; raw.entry = {part, k, 0, 0, true};
                    if (r.s->put_on(w, raw).how == How::Working) for (int n = 0; r.finish() == How::Asking && n < 4; ++n) r.s->answer(true);
                    r.expect(!on(k, past_page), "nor sent past the page: " + at);
                }
                if (r.s->change(w, [&, k = k](const State& now, ace::hash::Earlier) { Planned c; c.ok = true; c.after = now; c.after.find(kWornRecord)->kits.push_back({k}); c.load.push_back({k}); return c; }, "Outfit code").how == How::Working)
                    for (int n = 0; r.finish() == How::Asking && n < 4; ++n) r.s->answer(true);
                r.expect(r.s->reply().how == How::Failed && !on(k, in_code), "nor in a code: " + at + ", " + r.s->reply().text);
                r.g.pinned.erase(k);
            }
        }
        r.expect(tried > 3, "heads to try: " + std::to_string(tried));
        { std::lock_guard l(out); std::cout << "heads of people on no page, " << called(w) << ": " << tried << " tried, went on " << by_hash << " times by the hash, " << past_page << " past the page, " << in_code << " in a code\n"; }
        r.alike_now(first, "nothing was changed");
        r.nothing_left("heads of people on no page");
    }
}

// The game loads twice after a start, and the second time the look has no eyes (seen in the real game with eyes that were not complete)
void repair(Who w)
{
    const Who other = w == Who::Lucia ? Who::Jason : Who::Lucia;
    for (const bool played : {true, false}) {
        Rig r(std::string("repair-") + called(w) + (played ? "" : "-other"), [w](World& g) { dressed(w)(g); g.eyes_fall = true; }, true);
        r.settle();
        r.does(r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair), "a person"); r.does(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "a watch"); r.save();
        const State look = r.now();
        Saved saved = r.g.last_save;
        if (!played) { r.g.play(other); r.run(3'000); r.does(r.s->put_on(other, r.s->pick(other, of(other).shoes[1])), "shoes for the other one"); r.save(); saved = r.g.last_save; }
        r.s->end_disk(); r.s.reset(); r.g.load(saved, true); r.start();
        bool waited = false, early = false;
        for (int i = 0; i < 600; ++i) {
            r.step(66);
            const auto& s = r.s->status();
            waited = waited || s.wait.find("Wait a moment before saving") != std::string::npos;
            early = early || (s.ready && played && !alike(r.g.state(w), look));
            if (!s.ready) r.expect(r.s->put_on(r.g.who, r.s->pick(r.g.who, of(r.g.who).ink[1])).how == How::Failed, "nothing starts while pieces are missing");
        }
        r.expect(waited, "says to wait before saving");
        r.expect(!early, "ready only when all is back");
        if (!played) {
            r.expect(!alike(r.g.state(w), look) && r.s->status().look[static_cast<int>(w)].note.find("Play as") != std::string::npos, "says who has to be played");
            r.g.play(w); r.run(20'000);
        }
        r.alike_now(look, "the eyes are back");
        r.expect(r.s->status().news_text.find("Ace put them back") != std::string::npos && r.s->status().dont_save.empty() && r.s->status().wait.empty(), "and Ace says so: " + r.s->status().news_text);
        r.does(r.s->undo(w), "undo of the watch"); r.does(r.s->undo(w), "undo of the person");
        r.nothing_left("repair");
    }
    { // it can't be put back: a warning that stays, and only a good load ends it
        Rig r(std::string("lost-") + called(w), [w](World& g) { dressed(w)(g); g.eyes_fall = true; });
        r.settle();
        r.does(r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair), "a person"); r.save();
        const Saved saved = r.g.last_save;
        const State look = r.now();
        r.s.reset(); r.g.load(saved, true); r.start();
        r.g.break_native(n::kCopyToRecord, Bad::Silent);
        r.run(80'000, 100);
        r.expect(r.s->status().dont_save.starts_with("Don't save yet. Missing from "), "a warning with the names: " + r.s->status().dont_save);
        r.g.mend();
        r.g.eyes_fall = false;
        r.load(saved, false);
        r.expect(alike(r.now(), look) && r.s->status().dont_save.empty(), "a good load ends it: " + r.s->status().dont_save);
        r.nothing_left("lost");
    }
}

// The game saves a stored piece without what it takes from its template (face test 3). live/ fills that in. A save from before
// that, or from another tool, has eyes nobody can see: they are stored again
void whole_pieces(Who w)
{
    for (const bool gives_back : {true, false}) { // can the game forget a broken copy that came out of a save, or not? Both are possible
    const auto whole = [](const Saved& s, uint32_t kit) { for (auto& l : s.defs) for (auto& d : l) if (d.id == kit) return std::all_of(d.vers.begin(), d.vers.end(), [](auto& v) { return !v.shape || (v.tex_a && v.tex_b && v.material); }); return false; };
    Rig r(std::string("whole-") + called(w) + (gives_back ? "" : "-stays"), [=](World& g) { dressed(w)(g); g.real_pieces(); g.eyes_fall = false; g.gives_back = gives_back; });
    r.settle();
    const State first = r.now();
    const std::string id = w == Who::Lucia ? kNine : a_jason;
    r.does(r.s->become(w, id, kFace | kHair), "a person"); r.does(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "a watch"); r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "shoes");
    r.save();
    const State look = r.now();
    Saved saved = r.g.last_save;
    int stored = 0;
    for (int i = 2; i < 22; ++i) if (look.places[i] && look.places[i] != first.places[i]) { ++stored; r.expect(whole(saved, look.places[i]), "complete in the save: " + r.s->name(w, look.places[i])); }
    r.expect(stored > 4, "pieces were stored");
    r.load(saved, true);
    r.alike_now(look, "all there after a restart");
    r.expect(r.s->status().dont_save.empty() && !r.logged("keeper:"), "and nothing had to be repaired");
    // the same save as an older Ace left it: the eyes without textures
    uint32_t eyes = 0;
    for (auto& l : saved.defs) for (auto& d : l) if (d.id && role_of(w, d.id) == Role::Eyes) { eyes = d.id; for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0; }
    r.expect(eyes != 0, "the eyes are stored");
    r.load(saved, true); r.run(60'000, 100); r.settle();
    r.expect(r.now().places == look.places, "no place was lost");
    r.expect(gives_back == r.s->status().dont_save.empty(), "mended if the game lets Ace, else said: " + r.s->status().dont_save);
    if (gives_back) r.alike_now(look, "the lists are right");
    if (r.s->status().dont_save.empty()) { r.save(); r.expect(whole(r.g.last_save, eyes) && r.logged("not complete"), "the eyes were stored again, complete: " + r.s->status().news_text); }
    else r.expect(r.s->status().dont_save.find("Undo") != std::string::npos && r.s->status().can_undo, "or the player hears what to do: " + r.s->status().dont_save);
    std::cout << (std::string(called(w)) + ", eyes without textures: " + r.s->status().news_text + " " + r.s->status().dont_save + "\n");
    r.does(r.s->undo(w), "undo");
    if (gives_back) { r.does(r.s->undo(w), "undo"); r.does(r.s->undo(w), "undo"); }
    else r.expect(std::none_of(r.s->reply().lines.begin(), r.s->reply().lines.end(), [](auto& l) { return l.find("You changed") != std::string::npos; }), "the player is not blamed for it");
    if (!gives_back) r.expect(!r.s->status().can_undo, "one Undo was enough, also with clothes put on after the face");
    r.alike_now(first, "back to the first look");
    r.expect(r.s->status().dont_save.empty(), "and no alarm is left");
    if (gives_back) { r.nothing_left("whole"); continue; }
    // what the sentence says: Undo, save, start again, put it on again. Then it is whole
    r.save(); saved = r.g.last_save; r.load(saved, true); r.run(30'000, 66);
    r.does(r.s->become(w, id, kFace | kHair), "the person again, after the restart"); r.save();
    r.expect(whole(r.g.last_save, eyes), "and now the eyes are complete in the save");
    const State again = r.now();
    saved = r.g.last_save; r.load(saved, true); r.run(30'000, 66);
    r.alike_now(again, "and there after the next start");
    r.expect(r.s->status().dont_save.empty(), "with no warning: " + r.s->status().dont_save);
    r.nothing_left("whole");
    }
}

// After a restart the game loads twice and the second time the eyes are gone. Something else happens in the middle of that
void second_load(Who w)
{
    enum class In { Autosave, Undo, Switch, Load, LoadOther };
    constexpr const char* names[] = {"autosave", "undo", "switch", "load", "load-other"};
    const Who other = w == Who::Lucia ? Who::Jason : Who::Lucia;
    int lost = 0;
    for (const In in : {In::Autosave, In::Undo, In::Switch, In::Load, In::LoadOther}) for (const int64_t at : {1'000, 4'000, 6'500, 7'500, 9'000, 13'000, 18'000, 25'000}) {
        const std::string what = std::string("second-") + names[static_cast<int>(in)] + "-" + called(w) + "-" + std::to_string(at);
        Rig r(what, [w](World& g) { dressed(w)(g); g.real_pieces(); g.eyes_fall = true; });
        r.settle();
        const Saved plain = r.g.save();
        const State first = r.now();
        r.does(r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair), "a person");
        r.does(r.s->put_on(w, r.s->pick(w, of(w).ink[1])), "a tattoo or make-up");
        r.does(r.s->put_on(w, r.s->pick_hash(w, Part::Piece, of(w).watches[1], r.s->pick(w, of(w).watches[1]).entry.slot, 0, false)), "a watch by its hash");
        const State before_last = r.now();
        r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "shoes");
        r.save();
        const State look = r.now();
        const Saved saved = r.g.last_save;
        r.s->end_disk(); r.s.reset(); r.g.load(saved, true); r.start();
        const int64_t from = r.g.now;
        bool undone = false;
        r.until([&] { lost += !alike(r.g.state(w), look); return r.g.now - from >= at; }, at + 100, 66);
        if (in == In::Autosave && !r.g.loading) { r.g.start_save(); r.run(2'000); }
        if (in == In::Undo) { undone = r.s->undo(w).how == How::Working; r.finish(); if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(); } undone = undone && r.s->reply().how == How::Done; if (undone) r.alike_now(before_last, what + ": undo gives exactly the look before"); }
        if (in == In::Switch) { r.g.play(other); r.run(12'000); r.g.play(w); }
        if (in == In::Load) r.g.load(saved, false);
        if (in == In::LoadOther) r.g.load(plain, false);
        r.run(70'000, 66); r.settle();
        r.expect(r.s->status().dont_save.empty() && r.s->status().wait.empty(), what + ": no alarm is left, " + r.s->status().dont_save + r.s->status().wait);
        r.alike_now(in == In::LoadOther ? first : undone ? before_last : look, what + ": the whole look is there");
        if (in == In::LoadOther) { r.expect(!r.s->status().can_undo, what + ": nothing of Ace's in that save"); r.nothing_left(what); continue; }
        r.save();
        r.expect(r.g.last_save.places[static_cast<int>(w)] == r.now().places, what + ": saved");
        r.load(r.g.last_save, true); r.run(30'000, 66); // and the next start, with its own second load
        r.alike_now(undone ? before_last : look, what + ": also after the next start");
        for (int i = undone ? 3 : 4; i > 0; --i) r.does(r.s->undo(w), what + ": undo");
        r.alike_now(first, what + ": back to the first look");
        r.nothing_left(what);
    }
    std::lock_guard l(out);
    if (!lost) { ++failures; std::cout << "FAILED second_load: the pretend game never lost a piece\n"; }
}

// "Loaded" is not enough: a piece that is there only because of somebody in the street, or because Ace let go of it a moment
// ago, is taken off again as soon as nobody holds it. No storage place holds it here: they are all full
void only_loaded(Who w)
{
    for (const bool street : {true, false}) for (const bool full : {true, false}) {
        const std::string what = std::string("loaded-") + called(w) + (street ? "-street" : "-letgo") + (full ? "-full" : "");
        Rig r(what, [w, full](World& g) { dressed(w)(g); if (full) for (uint32_t i = 2; i < 22; ++i) if (!g.chars[static_cast<int>(w)].places[i]) { const uint32_t id = 0x5a000000 + i * 0x101; g.chars[static_cast<int>(w)].places[i] = id; g.record(w, ace::live::record_slots()[i]).push_back({id}); } });
        r.settle();
        const uint32_t kit = of(w).watches[1];
        const auto on = [&] { auto x = r.s->put_on(w, r.s->pick(w, kit)); r.expect(x.how == How::Working, what + ": starts, " + x.text); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); } r.expect(r.s->reply().how == How::Done && r.shows(kit), what + ": is on, " + r.s->reply().text); };
        if (street) r.g.pinned.insert(kit);
        else { on(); r.does(r.s->take_off(w, kit), what + ": off"); }
        r.expect(r.g.known(kit), what + ": the game has it already");
        on();
        r.expect(full != in(r.now().places, kit), what + ": stored only when there is room");
        r.g.pinned.erase(kit); // the person in the street goes away
        r.run(120'000, 66);
        r.expect(r.shows(kit) && r.g.known(kit), what + ": still on after two minutes");
        r.nothing_left(what);
    }
}

// Another plugin that changes clothes is there: Ace looks, answers, and writes nothing
void held_still(Who w)
{
    Rig r(std::string("held-") + called(w), [w](World& g) { dressed(w)(g); g.real_pieces(); g.eyes_fall = true; }, true);
    r.settle();
    const State first = r.now();
    r.does(r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair), "a person"); r.save();
    const State look = r.now();
    r.s->hold_still("Another plugin is on.");
    int writes = r.g.writes;
    r.refuses(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "Another plugin", "putting on");
    r.refuses(r.s->undo(w), "Another plugin", "undo");
    r.refuses(r.s->own_look(w), "Another plugin", "own look");
    r.run(700);
    r.expect(r.s->status().look[static_cast<int>(w)].known && r.s->status().look[static_cast<int>(w)].person && !r.s->status().ready, "it still looks");
    r.s->end_disk(); r.s.reset(); r.g.load(r.g.last_save, true); r.start(); r.s->hold_still("Another plugin is on.");
    writes = r.g.writes;
    r.run(60'000, 66);
    r.expect(!alike(r.now(), look) && r.g.writes == writes, "the second load lost the eyes, and nothing is repaired");
    r.expect(r.s->status().wait.find("Don't save yet") != std::string::npos, "but the player hears about it: " + r.s->status().wait);
    r.s->hold_still({});
    r.run(30'000, 66);
    r.alike_now(look, "allowed again: the eyes are put back");
    r.does(r.s->undo(w), "undo"); r.alike_now(first, "as at first");
    // in the middle of an action: before the write it stops, later it runs to its end
    for (int64_t at = 0; at < 6'000; at += 150) {
        r.s->put_on(w, r.s->pick(w, of(w).watches[1])); r.run(at);
        r.s->hold_still("Another plugin is on."); r.finish();
        const bool done = r.s->reply().how == How::Done;
        r.expect(done ? r.shows(of(w).watches[1]) : alike(r.now(), first), "held after " + std::to_string(at) + " ms: all or nothing, " + r.s->reply().text);
        r.s->hold_still({}); r.run(1'500);
        if (done) { r.does(r.s->undo(w), "undo"); r.alike_now(first, "as at first"); if (at > 3'000) break; }
    }
    r.nothing_left("held");
}

// "Saved." only when the stored copies are complete: the game's own memory is looked at after the save
void honest_saved(Who w)
{
    const uint32_t kit = of(w).watches[1];
    { Rig r(std::string("honest-") + called(w), [w](World& g) { dressed(w)(g); g.real_pieces(); });
      r.settle();
      r.does(r.s->put_on(w, r.s->pick(w, kit)), "a watch");
      int place = -1;
      for (int i = 0; i < kPlaces; ++i) if (r.now().places[i] == kit) place = i;
      r.expect(place > 1 && place < 22, "stored");
      r.save();
      r.expect(r.s->status().news_text.starts_with("Saved."), "complete: " + r.s->status().news_text);
      auto d = r.g.stored_def(w, place);
      for (auto& v : d.vers) v.tex_a = v.tex_b = v.material = 0;
      r.g.set_stored_def(w, place, d); // something has damaged the stored copy since
      r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "shoes");
      r.save();
      r.expect(!r.s->status().news_text.starts_with("Saved") && r.s->status().news_text.find("not stored completely: " + r.s->name(w, kit)) != std::string::npos, "not complete: " + r.s->status().news_text);
      r.nothing_left("honest"); }
    { Rig r(std::string("honest-build-") + called(w), [w](World& g) { dressed(w)(g); g.real_pieces(); g.memory_off = true; });
      r.settle();
      r.s->put_on(w, r.s->pick(w, kit)); if (r.finish() == How::Asking) { r.s->answer(true); r.finish(); }
      if (r.s->reply().how == How::Done) { r.save(); r.expect(!r.s->status().news_text.starts_with("Saved") && r.s->status().news_text.find("can't check") != std::string::npos, "another game version: " + r.s->status().news_text); }
      r.nothing_left("honest-build"); }
}

// The write broke, the game saved the damage, and that save is loaded
void bad_save(Who w)
{
    int alarms = 0;
    for (int at = 0; at < 30; ++at) for (const bool restart : {false, true}) {
        const std::string what = std::string("bad-") + called(w) + std::to_string(at) + (restart ? "r" : "");
        Rig r(what, dressed(w));
        r.settle();
        const Saved good = r.g.save();
        const State before = r.now();
        int writes = 0;
        r.g.watch = [&](uint64_t h) { if (is_write(h) && h != n::kApply && writes++ == at) r.g.break_native(h, Bad::Silent); };
        r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair); r.finish();
        r.g.mend(); r.g.watch = {};
        if (r.s->status().dont_save.empty()) { if (!alike(r.now(), before)) r.expect(r.s->reply().how == How::Done, what + ": changed without an alarm: " + r.s->reply().text); continue; }
        ++alarms;
        r.g.loading = true; r.run(5'000); r.g.loading = false; r.run(40'000, 100); // a loading screen that is no load
        r.expect(!r.s->status().dont_save.empty() || alike(r.now(), before), what + ": a loading screen does not end the alarm");
        const Saved bad = r.g.save();
        r.load(bad, restart); r.run(3'000);
        if (!alike(r.now(), before) && r.s->status().dont_save.empty()) { // all back by itself, or as planned
            r.expect(r.s->status().can_undo, what + ": a whole look, and Undo knows it");
            r.does(r.s->undo(w), what + " undo"); r.alike_now(before, what + ": undo");
        } else if (!r.s->status().dont_save.empty()) {
            if (at % 2 && r.s->status().can_undo) { r.does(r.s->undo(w), what + ": undo mends it"); r.alike_now(before, what + ": undo mends it"); r.expect(r.s->status().dont_save.empty(), what + ": and ends the alarm"); }
            else { r.load(good, !restart); r.alike_now(before, what + ": the good save"); r.expect(r.s->status().dont_save.empty(), what + ": the good save ends the alarm"); }
        }
        r.nothing_left(what);
    }
    if (!alarms) { ++failures; std::cout << "bad_save: never an alarm\n"; }
}

// Faces that come with no outfit
void faces(Who w)
{
    const std::string id = w == Who::Lucia ? kNine : a_jason;
    for (const bool hidden : {false, true}) for (const auto heads : {World::Heads::OnlyOnPeople, World::Heads::Nowhere}) {
        Rig r(std::string("faces-") + called(w) + (hidden ? "-hidden" : "") + std::to_string(static_cast<int>(heads)), [&](World& g) { dressed(w)(g); g.heads = heads; });
        r.hidden = hidden; r.start(); r.settle();
        const State before = r.now();
        r.s->become(w, id, kFace | kHair); r.finish();
        const bool there = hidden && heads == World::Heads::OnlyOnPeople;
        r.expect((r.s->reply().how == How::Done) == there, "a face the game only has on people: " + r.s->reply().text);
        if (!there) { r.alike_now(before, "nothing was changed"); r.expect(r.s->reply().text.size() > 20 && r.s->status().dont_save.empty(), "an honest sentence: " + r.s->reply().text); }
        r.expect(hidden || r.g.made == 0, "no hidden person unless it is switched on: " + std::to_string(r.g.made));
        r.does(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "clothes go on all the same");
        const int made = r.g.made;
        r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "shoes");
        r.expect(r.g.made == made, "nobody is made for clothes");
        r.nothing_left("faces");
    }
}

void big()
{
    int round = 0; // twice: in the first round the pretend game itself still looks up what each piece is
    for (Who w : {Who::Lucia, Who::Jason, Who::Lucia, Who::Jason}) {
        Rig r(std::string("big-") + called(w) + (round++ < 2 ? "-first" : ""), [w](World& g) { dressed(w)(g); g.more_rows(2'450); }, true);
        r.settle();
        const State first = r.now();
        const std::string id = w == Who::Lucia ? kNine : a_jason;
        int64_t tick = -1; int here = 0, most = 0;
        r.timed = true;
        r.g.watch = [&](uint64_t h) { if (h != n::kGetChild) return; if (tick != r.g.now) { tick = r.g.now; here = 0; } most = std::max(most, ++here); };
        r.does(r.s->put_on(w, r.s->pick(w, of(w).watches[1])), "a watch"); r.does(r.s->become(w, id, kFace | kHair), "a person"); r.save();
        r.load(r.g.last_save, true);
        r.does(r.s->undo(w), "undo"); r.does(r.s->undo(w), "undo");
        r.expect(alike(r.now(), first) && r.now().hair_rows == first.hair_rows, "as at first, with 2,500 rows");
        r.expect(most > 2'400 && most < 11'000, "walks through a wardrobe in one tick: " + std::to_string(most) + " rows");
        r.g.watch = {};
        for (const uint32_t k : {of(w).watches[2], of(w).hair[2]}) { const auto t = std::chrono::steady_clock::now(); (void)r.s->places_needed(w, {r.s->pick(w, k)}); r.asks.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); }
        const auto took = [](auto f) { const auto t = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
        const double picks = took([&] { (void)r.s->pick(w, of(w).watches[3]); }), starts = took([&] { r.s->put_on(w, r.s->pick(w, of(w).watches[3])); });
        r.finish();
        const double makes = took([&] { Options o; o.folder = r.folder / "second"; const Session second(r.natives, table, &items_index, o); });
        std::sort(r.times.begin(), r.times.end());
        std::lock_guard l(out);
        std::cout << r.name << ": Ace's own time in a tick with status(), " << r.times.size() << " ticks: half under " << r.times[r.times.size() / 2] << " ms, 99% under " << r.times[r.times.size() * 99 / 100] << " ms, longest " << r.times.back() << " ms; places_needed " << r.asks[0] << " and " << r.asks[1] << " ms, pick " << picks << " ms, put_on " << starts << " ms, making a Session " << makes << " ms\n";
        r.nothing_left("big");
    }
}

void situations(Who w)
{
    Rig r(std::string("situations-") + called(w), dressed(w));
    const Pick p = r.s->pick(w, of(w).watches[1]);
    r.refuses(r.s->put_on(w, p), "", "before anything is loaded");
    r.settle();
    const State first = r.now();
    const Who other = w == Who::Lucia ? Who::Jason : Who::Lucia;
    const auto no = [&](bool& f, const char* words) { f = true; r.run(100); r.refuses(r.s->put_on(w, p), words, words); f = false; r.run(1'500); };
    no(r.g.cutscene, "cutscene"); no(r.g.mission, "mission"); no(r.g.vehicle, "vehicle"); no(r.g.dead, "on your feet"); no(r.g.vise_off, "switched a part");
    r.refuses(r.s->put_on(other, r.s->pick(other, of(other).watches[1])), "not playing", "the one who is not played");
    r.expect(r.s->put_on(w, p).how == How::Working, "starts");
    r.refuses(r.s->undo(w), "busy", "a second action at the same time");
    r.s->show(false); // the menu is closed before anything was written
    r.expect(r.finish() == How::Failed && alike(r.now(), first), "menu closed: nothing was changed, " + r.s->reply().text);
    r.s->show(true);
    r.does(r.s->put_on(w, p), "a watch"); // a new action while the first only waits for the save
    r.does(r.s->put_on(w, r.s->pick(w, of(w).shoes[1])), "shoes at once");
    r.run(120'000, 100);
    r.expect(r.s->status().unsaved, "still not saved after two minutes");
    r.save();
    r.expect(!r.s->status().unsaved && r.s->status().news_text.starts_with("Saved"), "a late save is noticed");
    // the save ends right in the write: only the next one counts
    r.g.start_save(60'000); r.run(100);
    r.expect(r.s->take_off(w, of(w).watches[1]).how == How::Working && r.finish(30'000) == How::Failed && r.s->reply().text.find("saving") != std::string::npos, "not while the game saves: " + r.s->reply().text);
    r.run(60'000, 100);
    r.expect(r.listed(of(w).watches[1]), "the watch is still on");
    // the plugin goes
    r.s->put_on(w, r.s->pick(w, of(w).shirts[1])); r.run(300);
    r.s->stop();
    r.expect(r.until([&] { return r.s->quiet(); }, 100'000), "it comes to rest");
    r.expect(r.g.script_lists() == 0 && r.g.open_requests() == 0, "and holds nothing");
    r.refuses(r.s->undo(w), "closing", "nothing new starts");
    r.nothing_left("situations");
}

// ---- something breaks -----------------------------------------------------------------------------------------------------------------
enum class Do { Watch, Hair, Person, TakeOff, Undo, UndoPerson, Own, Change, Remove, Undress, Cap, UndoCap };
constexpr Do kDo[] = {Do::Watch, Do::Hair, Do::Person, Do::TakeOff, Do::Undo, Do::UndoPerson, Do::Own, Do::Change, Do::Remove, Do::Undress, Do::Cap, Do::UndoCap};
const char* word(Do d) { constexpr const char* l[] = {"watch", "hair", "person", "off", "undo", "undo-person", "own", "change", "remove", "undress", "cap", "undo-cap"}; return l[static_cast<int>(d)]; }
void prepare(Rig& r, Do d)
{
    const Who w = r.who();
    const auto& x = of(w);
    const std::string id = w == Who::Lucia ? kNine : a_jason;
    if (d == Do::TakeOff || d == Do::Undo || d == Do::Own) r.does(r.s->put_on(w, r.s->pick(w, x.shoes[1])), "shoes first");
    if (d == Do::UndoPerson || d == Do::Own || d == Do::Remove) r.does(r.s->become(w, id, kFace | kHair), "a person first");
    if (d == Do::Undress) in_a_saved_outfit(r.g, w);
    if (d == Do::UndoCap) { r.does(r.s->put_on(w, r.s->pick(w, x.caps[0])), "a cap first"); r.does(r.s->put_on(w, r.s->pick(w, x.caps[1])), "and another"); }
    if (d != Do::Watch && d != Do::Hair && d != Do::Person && d != Do::Change && d != Do::Cap) r.save();
    r.run(1'000);
}
Reply act(Rig& r, Do d)
{
    const Who w = r.who();
    const auto& x = of(w);
    switch (d) {
    case Do::Watch: return r.s->put_on(w, r.s->pick(w, x.watches[1]));
    case Do::Cap: return r.s->put_on(w, r.s->pick(w, x.caps[1]));
    case Do::Hair: return r.s->put_on(w, r.s->pick(w, x.hair[1]));
    case Do::Person: return r.s->become(w, w == Who::Lucia ? kNine : a_jason, kFace | kHair);
    case Do::TakeOff: return r.s->take_off(w, x.shoes[1]);
    case Do::Own: return r.s->own_look(w);
    case Do::Remove: { std::vector<uint32_t> l; const State n = r.now(); for (Kit k : n.find(kBaseLook)->kits) if (role_of(w, k.id) == Role::Hair && !is_own(w, k.id)) l.push_back(k.id); return r.s->remove(w, l); } // the person's hair
    case Do::Undress: { // the question is answered at once
        const Reply a = r.s->clothes_off(w);
        if (r.finish(400'000, 66) != How::Asking) return a;
        r.s->answer(true);
        return r.s->reply();
    }
    case Do::Change: return r.s->change(w, [&x](const State& now, ace::hash::Earlier) { Planned c; c.ok = true; c.after = now; c.after.find(kWornRecord)->kits.push_back({x.watches[1]}); c.after.places[11] = x.watches[1]; c.load = {{x.watches[1]}}; return c; }, "code");
    default: return r.s->undo(w);
    }
}
// As before, as planned, or a large "Don't save". Nothing else.
void verdict(Rig& r, const State& before, const State& other, bool leaks, const std::string& what)
{
    const Who w = r.who();
    r.expect(!r.s->busy(), what + ": it ends");
    r.run(1'500, 66);
    const State now = r.now();
    const ace::actions::Status s = r.s->status();
    if (s.dont_save.empty()) {
        if (r.s->reply().how == How::Failed && r.s->reply().text.find("Only half of this is done") == std::string::npos) {
            // The game itself takes a hat into place 0 when it is worn. Where Ace could not bring the old one back, it has to say so
            State but = now;
            for (int i : {0, 1, 22}) but.places[i] = before.places[i];
            const bool told = r.s->reply().text.find("items menu") != std::string::npos;
            r.expect(alike(now, before) ? !told || r.s->reply().text.find("may be others now") != std::string::npos : told && alike(but, before), what + ": failed, so everything is as before. " + r.s->reply().text);
        }
        if (r.s->reply().how == How::Done) r.expect(!alike(now, before), what + ": done, so it has changed");
    } else r.expect(s.dont_save.find("on't save") != std::string::npos, what + ": " + s.dont_save);
    r.expect(same(r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia), other), what + ": the other one is as before");
    if (leaks) r.nothing_left(what); else r.rules(what);
}
std::vector<uint64_t> used()
{
    std::set<uint64_t> l;
    for (Do d : kDo) { Rig r("used", dressed(Who::Lucia)); r.settle(); prepare(r, d); r.g.called.clear(); act(r, d); r.finish(); for (auto& [h, c] : r.g.called) l.insert(h); }
    return {l.begin(), l.end()};
}
void faults(const std::vector<uint64_t>& hashes, std::size_t part, std::size_t parts)
{
    std::size_t i = 0;
    for (const uint64_t h : hashes) for (Bad how : {Bad::Silent, Bad::Zero, Bad::One, Bad::Junk}) for (int kind = 0; kind < 4; ++kind) for (Do d : kDo) {
        if (i++ % parts != part) continue;
        const Who w = (i / parts + static_cast<std::size_t>(d)) % 2 ? Who::Lucia : Who::Jason;
        char b[96];
        std::snprintf(b, sizeof b, "fault-%s-%s-%016llx-%d-%d", word(d), called(w), static_cast<unsigned long long>(h), static_cast<int>(how), kind);
        Rig r(b, dressed(w));
        r.settle();
        prepare(r, d);
        const State before = r.now(), other = r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia);
        const Saved kept = r.g.save();
        if (kind == 0) r.g.break_native(h, how);
        if (kind == 1) r.g.break_native(h, how, 0, 1);
        if (kind == 2) r.g.break_native(h, how, 40 + static_cast<int>(h % 50));
        if (kind == 3) r.g.break_native(h, how, 3 + static_cast<int>(h % 7), 2);
        act(r, d);
        r.finish(400'000, 66);
        if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(400'000, 66); }
        r.g.mend();
        // Natives that say "done" and do nothing when they only let go of something, and reading ones that always answer wrong,
        // can't be seen through: the same exceptions as in the face test
        const bool lies = how != Bad::Silent && (h == n::kReleaseList || h == n::kReleaseRequest || h == n::kNewList || h == n::kModelOutfit);
        if ((kind == 0 || kind == 2) && how != Bad::Silent && h == n::kGetStored) continue;
        if (r.g.loading) continue;
        r.run(2'000, 66);
        if (!r.s->status().dont_save.empty() && r.s->status().dont_save.find("Load") != std::string::npos) {
            r.g.load(kept, false); r.run(60'000, 100);
            r.expect(r.s->status().dont_save.empty() && alike(r.now(), before), std::string(b) + ": loading the last save mends it, " + r.s->status().dont_save);
            if (!lies) r.nothing_left(b);
        } else verdict(r, before, other, !lies, b);
    }
}
void cut_off(Do d, Who w, int how)
{
    for (int at = 0;; ++at) {
        const std::string what = std::string("cut-") + word(d) + "-" + called(w) + "-" + std::to_string(how) + "-" + std::to_string(at);
        Rig r(what, dressed(w));
        r.settle();
        prepare(r, d);
        const State before = r.now(), other = r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia);
        const Saved kept = r.g.save();
        int writes = 0; bool cut = false;
        r.g.watch = [&](uint64_t h) {
            if (!is_write(h) || writes++ != at) return;
            cut = true;
            if (how == 0) r.g.break_native(h, Bad::Silent, 0, 1);
            if (how == 1) r.g.break_native(h, Bad::Zero, 0, 2);
            if (how == 2) r.g.break_native(h, Bad::Silent);
            if (how == 3) r.g.break_native(n::kGetStored, Bad::Silent);
            if (how == 4) r.g.break_native(n::kListItem, Bad::Silent);
        };
        const Reply a = act(r, d);
        r.expect(a.how == How::Working, what + ": starts, says " + a.text);
        r.finish(400'000, 66);
        r.run(3'000, 66);
        r.g.mend(); r.g.watch = {};
        r.run(3'000, 66);
        if (!r.s->status().dont_save.empty()) {
            const int w0 = r.g.writes;
            r.refuses(r.s->put_on(w, r.s->pick(w, of(w).ink[1])), "on't save", what + ": nothing new");
            r.expect(r.g.writes == w0, "nothing is written");
            r.load(kept, at % 2 == 1); r.run(30'000, 100);
            r.alike_now(before, what + ": loading the last save mends it"); r.expect(r.s->status().dont_save.empty(), what + ": and the alarm ends");
            r.nothing_left(what);
        } else verdict(r, before, other, true, what);
        if (!cut) return;
    }
}

// something happens at every moment of an action
enum class Event { Load, Switch, Save, Cancel, Close, Death, Clothes };
void events(Event e, Do d, Who w)
{
    constexpr const char* names[] = {"load", "switch", "save", "cancel", "close", "death", "clothes"};
    for (int64_t at = 0;; at += 132) {
        const std::string what = std::string("event-") + names[static_cast<int>(e)] + "-" + word(d) + "-" + called(w) + "-" + std::to_string(at);
        Rig r(what, dressed(w));
        r.settle();
        prepare(r, d);
        const State before = r.now(), other = r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia);
        const Saved kept = r.g.save();
        act(r, d);
        const int64_t from = r.g.now;
        r.until([&] { return r.g.now - from >= at || !r.s->busy(); }, at + 1);
        const bool last = !r.s->busy();
        if (e == Event::Load) {
            r.g.load(kept, false);
            // Only the person may still be dressed: hash/ and swap/ put the old clothes back on when the outfits are the same
            const auto stored = [&] { int n = 0; for (auto& [h, c] : r.g.called) if (is_write(h) && h != n::kApply) n += c; return n; };
            const int writes = stored();
            r.run(90'000, 66);
            r.expect(stored() == writes || r.logged("still missing"), what + ": nothing is written after the load: " + std::to_string(stored() - writes));
            r.alike_now(before, what + ": the loaded save is as it was");
            r.expect(!r.s->busy() && r.s->status().dont_save.empty() && r.s->status().ready, what + ": it has ended, without an alarm " + r.s->status().dont_save);
            r.nothing_left(what);
        } else {
            if (e == Event::Switch) { r.g.play(w == Who::Lucia ? Who::Jason : Who::Lucia, at % 264 == 0); r.run(5'000); r.expect(same(r.g.state(w == Who::Lucia ? Who::Jason : Who::Lucia), other), what + ": the other one"); r.g.play(w); }
            if (e == Event::Save) r.g.start_save(1'000);
            if (e == Event::Cancel) r.s->cancel();
            if (e == Event::Close) r.s->show(false);
            if (e == Event::Death) { bool& what_now = at % 396 == 0 ? r.g.dead : at % 396 == 132 ? r.g.mission : r.g.cutscene; what_now = true; r.run(3'000); what_now = false; }
            if (e == Event::Clothes) for (KitList* k : {&r.g.record(w, kWornRecord), &r.g.body()}) k->push_back({0x99999999});
            r.finish(400'000, 66);
            if (r.s->reply().how == How::Asking) { r.s->answer(true); r.finish(400'000, 66); }
            if (e == Event::Close) r.s->show(true);
            if (e == Event::Clothes) {
                r.expect(r.s->reply().how == How::Done ? d == Do::Undo || d == Do::UndoPerson || r.shows(0x99999999) || last : true, what + ": the new clothes stay");
                r.nothing_left(what);
            } else verdict(r, before, other, true, what);
        }
        if (last) return;
    }
}

// ---- long random runs -----------------------------------------------------------------------------------------------------------------------
std::map<std::string, int> reasons;
void random_run(unsigned seed)
{
    const std::string what = "random-" + std::to_string(seed);
    std::mt19937 dice(seed);
    const auto roll = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    Rig r(what, [&](World& g) { // every third run in a save with little room left
        dressed(seed % 2 ? Who::Jason : Who::Lucia)(g);
        if (seed % 3 == 0) for (auto& c : g.chars) for (int i = 13; i < 22; ++i) c.places[i] = 0x72007200u + static_cast<uint32_t>(i) * 0x10001u;
        for (const uint32_t k : {0xf5434f36u, 0x39d4343au, 0x6afb626bu}) g.pinned.insert(k); // the underwear the item list calls always loaded
        g.eyes_fall = seed / 2 % 2 == 0; // both games: the second load takes even whole eyes off, or it does not
        if (seed % 5 == 2) g.real_pieces(); // pieces that take their textures from a template, which a save does not hold
    }, seed % 4 == 1);
    r.settle();
    std::map<std::string, int> why;
    struct Slot { Saved saved; State state[2]; std::set<uint32_t> on[2]; bool unsure[2]; int steps[2]; bool vague[2]{}; }; // unsure: Ace said then that it can't tell what is its own
    std::vector<Slot> slots;
    std::set<uint32_t> lost; // agreed to
    std::vector<State> past[2]; // looks before each step of this session, while no save was loaded
    int done = 0, asked = 0, failed = 0, taken_off = 0, steps[2]{}; // steps: that Ace may have written down, by character
    const auto listed = [&](int w) { r.run(700, 66); std::set<uint32_t> l; for (auto& o : r.s->status().look[w].on) l.insert(o.entry.kit); return l; };
    const auto keep = [&] { r.save(); slots.push_back({r.g.last_save, {r.g.state(Who::Lucia), r.g.state(Who::Jason)}, {listed(0), listed(1)}, {!r.s->status().look[0].note.empty(), !r.s->status().look[1].note.empty()}, {steps[0], steps[1]}});
        for (int c = 0; c < 2; ++c) { // what the player agreed to lose is gone after the load, and nothing else
            State& x = slots.back().state[c];
            const auto goes = [&](uint32_t k) { return lost.contains(k) && !in(x.places, k); };
            for (auto& l : x.records) std::erase_if(l.kits, [&](Kit k) { return goes(k.id); });
            std::erase_if(slots.back().on[c], goes);
        } if (slots.size() > 4) slots.erase(slots.begin() + static_cast<std::ptrdiff_t>(roll(4))); };
    keep();
    for (int i = 0; i < (seed % 8 == 0 ? 200 : 60) && !r.failed; ++i) {
        const Who w = r.who();
        const int k = static_cast<int>(w);
        const auto& x = of(w);
        const std::vector<uint32_t>* kinds[] = {&x.shoes, &x.watches, &x.shirts, &x.hair, &x.colours, &x.brows, &x.ink, w == Who::Jason ? &x.beards : &x.shoes};
        const auto any = [&] { const auto& l = *kinds[roll(8)]; return l[roll(l.size())]; };
        const State before = r.now();
        const std::string at = what + "-" + std::to_string(i);
        bool undo = false;
        std::vector<uint32_t> off; // taken off here
        Reply a;
        switch (roll(14)) {
        case 0: case 1: case 2: a = r.s->put_on(w, r.s->pick(w, any())); break;
        case 3: { std::vector<Pick> l; for (std::size_t n = 1 + roll(5); n; --n) l.push_back(r.s->pick(w, any())); a = r.s->put_on(w, l); break; }
        case 4: { const auto l = listed(k); if (!l.empty()) a = r.s->take_off(w, *std::next(l.begin(), static_cast<std::ptrdiff_t>(roll(l.size())))); break; }
        case 5: { const auto all = people(); for (int tries = 0; tries < 200; ++tries) if (const Person& p = all[roll(all.size())]; p.who == w && p.model_key && p.kind != PersonKind::Own) { a = r.s->become(w, p.id, roll(2) ? -1 : kFace | kHair, roll(2) != 0); break; } break; }
        case 6: a = r.s->own_look(w); break;
        case 7: case 8: a = r.s->undo(w); undo = true; break;
        case 12: { // any one or two that are on, whoever put them on
            r.run(900, 66);
            std::vector<uint32_t> can, l;
            for (const auto& p : r.s->wearing(w).pieces) if (p.off) can.push_back(p.kit.id);
            for (std::size_t n = 1 + roll(2); n && !can.empty(); --n) if (const uint32_t one = can[roll(can.size())]; std::find(l.begin(), l.end(), one) == l.end()) l.push_back(one);
            a = r.s->remove(w, l); off = l; ++taken_off; break;
        }
        case 13: a = r.s->clothes_off(w); ++taken_off; break;
        case 9: keep(); continue;
        case 10: r.g.play(w == Who::Lucia ? Who::Jason : Who::Lucia); r.run(3'000, 66); continue;
        case 11: {
            // Ace remembers 60 steps for each character. An older save is nobody's: it is loaded no more
            std::erase_if(slots, [&](const Slot& o) { return steps[0] - o.steps[0] > 55 || steps[1] - o.steps[1] > 55; });
            if (slots.empty()) { keep(); continue; }
            Slot& s = slots[roll(slots.size())];
            r.load(s.saved, roll(2) != 0);
            past[0].clear(); past[1].clear();
            for (int c = 0; c < 2; ++c) {
                // what this load lost of the one who is not played comes back when he or she is
                if (r.s->status().look[c].note.find("Play as") != std::string::npos) { r.g.play(static_cast<Who>(c)); r.run(3'000, 66); r.settle(); }
                State is = r.g.state(static_cast<Who>(c)); // what was agreed to be lost may be there: something else kept it loaded
                for (auto& l : is.records) std::erase_if(l.kits, [&](Kit q) { return lost.contains(q.id) && !in(is.places, q.id) && !has(s.state[c].find(l.slot)->kits, q.id); });
                r.expect(alike(is, s.state[c]), at + ": the save comes back as it was:" + differs(r.g.state(static_cast<Who>(c)), s.state[c]));
                const auto now = listed(c);
                std::string odd; // the difference
                if (now != s.on[c]) { for (auto q : now) if (!s.on[c].contains(q)) odd += " +" + r.s->name(static_cast<Who>(c), q); for (auto q : s.on[c]) if (!now.contains(q)) odd += " -" + r.s->name(static_cast<Who>(c), q); odd += c ? " Jason" : " Lucia"; }
                r.expect(now == s.on[c] || !r.s->status().look[c].note.empty() || (s.unsure[c] && std::includes(now.begin(), now.end(), s.on[c].begin(), s.on[c].end()))
                    || (s.vague[c] && std::includes(s.on[c].begin(), s.on[c].end(), now.begin(), now.end())), // Ace could not tell the first time: then it may claim less, never more
                     at + ": the same pieces are on as when it was saved:" + odd);
                s.vague[c] = s.vague[c] || !r.s->status().look[c].note.empty();
            }
            r.expect(r.s->status().dont_save.empty(), at + ": no alarm, " + r.s->status().dont_save);
            r.rules(at);
            continue;
        }
        }
        if (a.how != How::Working) { ++failed; ++why[a.text]; continue; }
        steps[k] += 2; // "Own look" can be two
        if (roll(12) == 0) { r.run(static_cast<int64_t>(roll(3'000)), 66); r.s->cancel(); }
        r.finish(400'000, 66);
        if (r.s->reply().how == How::Asking) {
            ++asked;
            const bool yes = roll(3) != 0;
            const std::vector<std::string> named = r.s->reply().lines; // what will not stay, as the player reads it
            r.s->answer(yes); r.finish(400'000, 66);
            if (const State is = r.now(); yes) for (auto& rec : is.records) for (Kit q : rec.kits) if (!in(is.places, q.id) && std::any_of(named.begin(), named.end(), [&](const std::string& n) { return n.starts_with(r.s->name(w, q.id)); }) && r.s->reply().text.find("one after the next load: ") != std::string::npos) lost.insert(q.id);
        }
        const Reply end = r.s->reply();
        r.rules(at);
        r.expect(r.s->status().dont_save.empty(), at + ": no alarm, " + r.s->status().dont_save);
        if (end.how == How::Done) {
            ++done;
            for (const uint32_t q : off) {
                const State is = r.now();
                auto look = look_records(is); look.push_back(kWornRecord);
                r.expect(!r.shows(q) && std::none_of(look.begin(), look.end(), [&](uint32_t slot) { return has(is.find(slot)->kits, q); }), at + ": " + r.s->name(w, q) + " is off");
            }
            if (undo && !past[k].empty()) { r.expect(alike(r.now(), past[k].back()), at + ": undo gives exactly the look before"); past[k].pop_back(); }
            else if (undo) {} // a step from before the load
            else past[k].push_back(before);
        } else { ++failed; ++why[end.text.substr(0, 45)]; if (end.text.find("Only half of this is done") == std::string::npos) r.alike_now(before, at + ": failed, so nothing has changed. " + end.text); else past[k].push_back(before); }
    }
    r.expect(done > 10, what + ": something was done: " + std::to_string(done));
    r.s->stop(); r.until([&] { return r.s->quiet(); }, 100'000, 100);
    r.expect(r.g.script_lists() == 0 && r.g.open_requests() == 0, what + ": nothing dangles: " + std::to_string(r.g.script_lists()) + " lists, " + std::to_string(r.g.open_requests()) + " requests, quiet " + std::to_string(r.s->quiet()));
    r.nothing_left(what);
    std::lock_guard l(out);
    for (auto& [t, n] : why) reasons[t] += n;
    std::cout << what << ": " << done << " done, " << failed << " refused or failed, " << asked << " asked, " << taken_off << " taken off\n";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 4) return 2;
    root = argv[1];
    { std::error_code none; fs::remove(fs::path(root) / "removals.txt", none); } // written anew for diff_test.py
    if (table.open(fs::path(argv[2]).c_str()) != ace::hash::FileError::None || items_index.open(fs::path(argv[3]).c_str()) != ace::items::Error::none) { std::cout << "lists not found\n"; return 2; }
    const std::string only = argc > 4 ? argv[4] : "";
    kind_game = argc > 6 && std::string(argv[6]) == "kind"; // both have to pass
    const auto start = std::chrono::steady_clock::now();
    fill_wardrobe();
    std::vector<std::pair<std::string, std::function<void()>>> parts;
    for (Who w : {Who::Lucia, Who::Jason}) {
        const std::string c = std::string("-") + called(w);
        parts.push_back({"pieces" + c, [=] { pieces(w); }}); parts.push_back({"several" + c, [=] { several(w); }}); parts.push_back({"versions" + c, [=] { versions(w); }});
        parts.push_back({"person" + c, [=] { person(w); }}); parts.push_back({"hashes" + c, [=] { hashes(w); }}); parts.push_back({"question" + c, [=] { question(w); }});
        parts.push_back({"changes" + c, [=] { changes(w); }}); parts.push_back({"saves" + c, [=] { saves(w); }}); parts.push_back({"disk" + c, [=] { disk(w); }});
        parts.push_back({"codes" + c, [=] { codes(w, of(w)); }});
        for (int i = 0; i < (w == Who::Lucia ? 8 : 1); ++i) parts.push_back({"npc" + c + std::to_string(i), [=] { npc_code(w, i, dressed(w)); }});
        if (w == Who::Lucia) for (int i = 0; i < 5; ++i) parts.push_back({"npcshown" + std::to_string(i), [=] { npc_not_shown(i, dressed(w)); }});
        if (w == Who::Lucia) for (int i = 0; i < 6; ++i) parts.push_back({"npcown" + std::to_string(i), [=] { npc_own_back(i, dressed(w)); }});
        if (w == Who::Lucia) for (int i = 0; i < 7; ++i) parts.push_back({"npcelse" + std::to_string(i), [=] { npc_not_shown_else(i, dressed(w)); }});
        parts.push_back({"wear" + c, [=] { wear(w, of(w), a_jason); }}); parts.push_back({"bare" + c, [=] { bare_checks(w, of(w)); }});
        parts.push_back({"repair" + c, [=] { repair(w); }}); parts.push_back({"badsave" + c, [=] { bad_save(w); }}); parts.push_back({"whole" + c, [=] { whole_pieces(w); }}); parts.push_back({"faces" + c, [=] { faces(w); }});
        parts.push_back({"second" + c, [=] { second_load(w); }}); parts.push_back({"loaded" + c, [=] { only_loaded(w); }}); parts.push_back({"held" + c, [=] { held_still(w); }}); parts.push_back({"honest" + c, [=] { honest_saved(w); }});
        parts.push_back({"kindmore" + c, [=] { kinds_more(w, dressed(w)); }});
        for (unsigned i = 0; i < 40; ++i) parts.push_back({"kindmix" + c + "-" + std::to_string(i), [=] { kinds_mixed(w, i, dressed(w)); }});
        parts.push_back({"situations" + c, [=] { situations(w); }});
        for (int i = 0; i < 6; ++i) parts.push_back({"hats" + c + std::to_string(i), [=] { hats(w, i, of(w), a_jason); }});
        for (int i = 0; i < 12; ++i) parts.push_back({"answers" + c + std::to_string(i) + ".", [=] { answers(w, i, of(w), a_jason); }});
        for (int i = 0; i < 10; ++i) parts.push_back({"found" + c + std::to_string(i), [=] { found(w, i, dressed(w), of(w), a_jason); }});
        for (int i = 0; i < 10; ++i) parts.push_back({"checked" + c + std::to_string(i), [=] { checked(w, i, a_jason); }});
        for (int i = 0; i < 16; ++i) parts.push_back({"joined" + c + std::to_string(i) + ".", [=] { joined(w, i, of(w), of(w == Who::Lucia ? Who::Jason : Who::Lucia), a_jason); }});
        for (int i = 0; i < 29; ++i) parts.push_back({"kept" + c + std::to_string(i) + ".", [=] { kept(w, i, of(w)); }});
        for (int i = 0; i < 3; ++i) parts.push_back({"notes" + c + std::to_string(i), [=] { notes(w, i, dressed(w), of(w), a_jason); }});
        for (int i = 0; i < 13; ++i) parts.push_back({"skin" + c + std::to_string(i) + ".", [=] { skin_test(w, i, dressed(w), of(w)); }});
        for (int i = 0; i < 7; ++i) parts.push_back({"tone" + c + std::to_string(i) + ".", [=] { tone_test(w, i, dressed(w), of(w)); }});
        for (int i = 0; i < 9; ++i) parts.push_back({"real" + c + std::to_string(i), [=] { real(w, i, dressed(w), of(w)); }});
        for (int i = 0; i < 38; ++i) parts.push_back({"last" + c + std::to_string(i) + ".", [=] { last(w, i, dressed(w), of(w)); }});
        for (Do d : kDo) for (int how = 0; how < 5; ++how) parts.push_back({std::string("cut-") + word(d) + c + std::to_string(how), [=] { cut_off(d, w, how); }});
        for (Do d : kDo) for (int e = 0; e < 7; ++e) parts.push_back({std::string("event-") + word(d) + c + std::to_string(e), [=] { events(static_cast<Event>(e), d, w); }});
    }
    for (Who w : {Who::Lucia, Who::Jason}) for (std::size_t i = 0; i < 24; ++i) parts.push_back({std::string("again-") + called(w) + std::to_string(i) + ".", [=] { again(w, i, 24); }});
    for (int i = 0; i < 9; ++i) parts.push_back({"nails-" + std::to_string(i), [=] { nails(i); }});
    parts.push_back({"skin-rule", [=] { skin_rule((fs::path(argv[3]).parent_path().parent_path() / "evidence/skin/generated/skin-rule.tsv").string()); }}); // made by catalog/evidence/skin/make_skin.py
    parts.push_back({"piercings", piercings}); parts.push_back({"older", older}); parts.push_back({"wearer", people_from_the_list}); parts.push_back({"no-page-heads", heads_of_people_on_no_page}); parts.push_back({"big", big});
    for (unsigned i = 0; i < (argc > 5 ? static_cast<unsigned>(std::atoi(argv[5])) : 24u); ++i) parts.push_back({"random-" + std::to_string(i), [=] { random_run(i); }});
    // all pieces of some 25 kinds, for minutes. Only when asked for: "kinds" or "kinds-lucia-17"
    constexpr int kSlices = 100;
    if (only.starts_with("kinds")) for (Who w : {Who::Lucia, Who::Jason}) for (int i = 0; i < kSlices; ++i) parts.push_back({std::string("kinds-") + called(w) + "-" + std::to_string(i) + ".", [=] { kinds(w, i, kSlices, dressed(w)); }});
    const auto hashes_used = used();
    for (std::size_t i = 0; i < 16; ++i) parts.push_back({"fault-" + std::to_string(i), [=] { faults(hashes_used, i, 16); }});
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) threads.emplace_back([&] { // not more: somebody may be playing
        for (std::size_t i; (i = next++) < parts.size();) if (only.empty() || parts[i].first.starts_with(only)) {
            const auto from = std::chrono::steady_clock::now();
            const int bad = failures;
            try { parts[i].second(); } catch (const std::exception& e) { std::lock_guard l(out); ++failures; std::cout << "FAILED " << parts[i].first << ": stopped with " << e.what() << std::endl; }
            std::lock_guard l(out);
            if (!only.empty() || failures != bad) std::cout << parts[i].first << ": " << std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() << " s" << std::endl;
        }
    });
    for (auto& t : threads) t.join();
    kinds_table();
    for (auto& [t, n] : reasons) std::cout << "  " << n << " x " << t << "\n";
    std::cout << parts.size() << " parts, " << hashes_used.size() << " natives broken in turn, " << checks << " checks, " << failures << " failures, " << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
    return failures != 0;
}
