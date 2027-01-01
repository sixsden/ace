// Turns "what is on now" and "who, which parts" into the complete change. Touches nothing itself.
// The lists follow SaveGarage (rules.cpp). The places, the undo and the refusals are Ace's own: swap/README.md says why.
#include "tables.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace ace::swap {
using namespace detail;
namespace {

// Never 0, 1 and 22: the hat, glasses and headphones being worn. The carried ones fill 2 up and 12 up, so those go last.
constexpr int kOrder[] = {11, 10, 9, 8, 7, 6, 5, 4, 21, 20, 19, 18, 17, 16, 15, 14, 13, 3, 2, 12};
bool usable(int place) { return std::find(std::begin(kOrder), std::end(kOrder), place) != std::end(kOrder); }

bool saved_outfit(uint32_t slot) { return std::find(std::begin(kOutfitSlots), std::end(kOutfitSlots), slot) != std::end(kOutfitSlots); }

// what is stored first: the face, then hair, body, clothes, and tattoos last
int rank(Who w, uint32_t kit)
{
    static constexpr Role order[] = {Role::Head, Role::Eyes, Role::Hair, Role::Teeth, Role::EyeCaps, Role::Brows, Role::Lashes, Role::Complexion,
        Role::Overlay, Role::Decal, Role::HairColour, Role::Hands, Role::Feet, Role::SkinSet, Role::Build, Role::Shape, Role::BodyDecal, Role::None, Role::Tattoo};
    if (!flag(kit, kHasDef)) return 90; // nobody has a definition of it: the game may not have one either
    Role r = role_of(w, kit);
    const Group g = group_of(w, kit); // a tattoo on the arm must not take the place of the hands, and lipstick is a part of the face
    if (r == Role::Decal && g == Group::Body) r = Role::BodyDecal;
    if ((r == Role::Tattoo || r == Role::BodyDecal) && g == Group::Face) r = Role::Decal;
    if (r == Role::None) switch (g) { case Group::Face: return 9; case Group::Hair: return 10; case Group::Body: return 16; default: break; }
    return static_cast<int>(std::find(std::begin(order), std::end(order), r) - std::begin(order));
}
bool must_have(Who w, uint32_t kit) // without it the change is not made at all
{
    const Role r = role_of(w, kit);
    if (r == Role::None && group_of(w, kit) == Group::None && flag(kit, of(w, kSafeL)) && !flag(kit, kClothing)) return false; // always there anyway
    return flag(kit, kHasDef) && r != Role::Overlay && r != Role::Decal && r != Role::Tattoo && r != Role::BodyDecal && r != Role::HairColour;
}
// a stored piece Ace may take away: a person's piece, never a hat, glasses, headphones or something it does not know
bool can_free(Who w, uint32_t kit, const std::set<uint32_t>& used, const std::vector<CustomHash>& custom)
{
    const auto& r = row(kit);
    if (!kit || used.contains(kit)) return false;
    if (r.id != kit) return std::any_of(custom.begin(), custom.end(), [&](const CustomHash& c) { return c.kit == kit; }); // Ace stored it itself
    return !(r.flags & (kHeadwear | of(w, kSafeL)));
}
std::string join(const std::map<std::string, int>& n)
{
    std::string s;
    for (auto& [word, count] : n) s += (s.empty() ? "" : ", ") + word + (count > 1 ? " (" + std::to_string(count) + ")" : "");
    return s;
}

struct Work {
    const State& now;
    Plan plan;
    std::map<uint32_t, KitList> looks;  // the look records as they will be
    KitList worn_before, worn;
    std::set<uint32_t> look_kits;       // what the looks of this change brought
    std::set<uint32_t> ready;           // Request::look_too and worn_too: no place for them
    std::vector<uint32_t> hair_rows;
    std::vector<CustomHash> custom;
    std::vector<uint32_t> game_keeps;   // Request::game_keeps
    std::vector<uint32_t> give_back;    // Request::give_back
    KitList must_carry;                 // Request::carry
    KitList shown;                      // the outfit that is on, as it is now
    bool point_to_worn = false, copied_outfit = false;
    bool all_read = true;               // else nobody knows what the unreadable outfit still needs

    explicit Work(const State& s) : now(s), worn_before(), hair_rows(s.hair_rows) { plan.who = s.who; plan.places = s.places; plan.active = s.active; plan.last = s.last; for (auto& r : s.records) all_read = all_read && r.readable; }
    Plan fail(Status st, std::string why) { plan.status = st; plan.problem = std::move(why); return plan; }
    void warn(std::string s) { plan.warnings.push_back(std::move(s)); }

    bool load(bool keep_clothes)
    {
        for (auto& r : now.records) {
            const bool head = std::any_of(r.kits.begin(), r.kits.end(), [&](Kit k) { return is_head(now.who, k.id); });
            if (r.slot == kWornRecord) { if (!r.readable) return false; worn_before = worn = r.kits; }
            else if (head && !saved_outfit(r.slot)) { if (!r.readable) return false; looks[r.slot] = r.kits; }
        }
        if (!now.find(kWornRecord)) return false;
        if (keep_clothes && now.active != kWornRecord)
            if (const Record* a = now.find(now.active); a && a->readable && !a->kits.empty()) { worn = a->kits; // an empty one: the game shows the worn outfit
                copied_outfit = true; }
        shown = worn;
        return true;
    }

    // SaveGarage's hashes_out: the custom hashes of the parts this look replaces go, except the look's own pieces
    void custom_out(KitList& l, const Look& p, int parts, bool worn_record) const
    {
        std::erase_if(l, [&](Kit k) {
            const auto c = std::find_if(custom.begin(), custom.end(), [&](const CustomHash& x) { return x.kit == k.id; });
            if (c == custom.end() || p.in(k.id)) return false;
            if (p.has(kPRecipe) && std::any_of(std::begin(kRecipe), std::end(kRecipe), [&](auto& r) { return has(kits(r.kits), k.id); })) return false;
            return c->part ? (parts & c->part) != 0 : worn_record && p.id == "own";
        });
    }

    // one look, or one pass of it ("face from", "hair from")
    void apply(const Look& p, int parts)
    {
        const KitList start = worn;
        if (p.has(kPRecipe)) {
            for (auto& r : kRecipe) {
                if (r.record == kWornRecord) worn = kits(r.kits);
                else if (now.find(r.record)) looks[r.record] = kits(r.kits);
            }
            // the recipe names three records; a fourth one with a head would bring the old face back
            for (auto& [slot, list] : looks)
                if (std::none_of(std::begin(kRecipe), std::end(kRecipe), [&](auto& r) { return r.record == slot; })) list = record_rule(list, p, parts);
            if (!p.pieces.empty()) {
                std::erase_if(worn, [&](Kit k) { return row(k.id).slot && (p.piece_slots >> row(k.id).slot & 1) && flag(k.id, of(p.who, kForL)); });
                worn.insert(worn.end(), p.pieces.begin(), p.pieces.end());
            }
            for (auto& r : kRecipe) for (Kit k : kits(r.kits)) look_kits.insert(k.id);
        } else {
            if (!p.has(kPRawWorn)) for (auto& [slot, list] : looks) list = record_rule(list, p, parts);
            worn = worn_rule(worn, p, parts);
        }
        if (!p.has(kPRawWorn)) for (auto& [slot, list] : looks) custom_out(list, p, parts, false);
        custom_out(worn, p, parts, true);
        for (int g = 0; g < 3; ++g) if (parts & (1 << g)) for (Kit k : p.group[g]) look_kits.insert(k.id);
        for (auto* l : {&p.worn, &p.pieces}) for (Kit k : *l) if (has(worn, k.id)) look_kits.insert(k.id);
        point_to_worn = point_to_worn || p.has(kPWholeSave) || p.has(kPRecipe) || std::any_of(worn.begin(), worn.end(), [&](Kit k) {
            return flag(k.id, kDrawn) && (has(p.worn, k.id) || (grooming(p.who, k.id) == Role::None && !is_own(p.who, k.id)));
        });
        if (copied_outfit && worn != start) point_to_worn = true;
        if (cuts_hair_row(p, parts)) { // else the game puts the barber's haircut back over the person's
            std::vector<uint32_t> keep;
            for (uint32_t r : hair_rows) if (keep.empty() && has(p.group[1], r) && flag(r, of(p.who, kStyleL))) keep.push_back(r);
            hair_rows = keep;
        }
    }

    void set_records(bool with_worn)
    {
        for (auto& [slot, list] : looks) if (slot != kBaseLook) plan.records.push_back({slot, now.find(slot)->kits, list});
        if (looks.contains(kBaseLook)) plan.records.push_back({kBaseLook, now.find(kBaseLook)->kits, looks[kBaseLook]});
        if (with_worn) plan.records.push_back({kWornRecord, worn_before, worn});
    }
    void set_rows(const std::vector<uint32_t>& want)
    {
        for (uint32_t r : now.hair_rows) if (std::find(want.begin(), want.end(), r) == want.end()) plan.hair_rows_out.push_back(r);
        for (uint32_t r : want) if (std::find(now.hair_rows.begin(), now.hair_rows.end(), r) == now.hair_rows.end()) plan.hair_rows_in.push_back(r);
    }
    // every piece some record of either character will hold, or that is carried on the wheel
    std::set<uint32_t> used() const
    {
        std::set<uint32_t> u(now.other_uses.begin(), now.other_uses.end());
        u.insert(now.carried.begin(), now.carried.end());
        for (auto& r : now.records) { const auto* p = plan.find(r.slot); for (Kit k : p ? p->after : r.kits) u.insert(k.id); }
        return u;
    }
    int place_of(uint32_t kit) const { const auto i = std::find(plan.places.begin(), plan.places.end(), kit); return i == plan.places.end() ? -1 : static_cast<int>(i - plan.places.begin()); }
    void put(int place, uint32_t kit) { plan.store.push_back({place, kit, now.places[place]}); plan.places[place] = kit; }

    // A place for every piece that would not survive a load without one. Empty places first, then those of an earlier
    // person nothing uses any more. Nothing is moved, nothing goes past place 22.
    void give_places(const State* before)
    {
        const Who w = now.who;
        const auto in_use = used();
        std::vector<uint32_t> wants;
        std::set<uint32_t> once, was;
        for (auto& r : plan.records) for (Kit k : r.before) was.insert(k.id);
        for (auto& r : plan.records) for (Kit k : r.after)
            if ((look_kits.contains(k.id) || !was.contains(k.id)) && !ready.contains(k.id) && needs_place(w, k.id) && once.insert(k.id).second) wants.push_back(k.id);
        std::stable_sort(wants.begin(), wants.end(), [&](uint32_t a, uint32_t b) { return rank(w, a) < rank(w, b); });

        std::set<uint32_t> undo; // what the way back needs: taken away only if there is no other room
        const State& old = before ? *before : now;
        for (auto& r : old.records) for (Kit k : r.kits) undo.insert(k.id);
        std::vector<int> empty, spare, last;
        for (int i : kOrder) {
            const uint32_t k = now.places[i];
            if (!k) empty.push_back(i);
            else if (all_read && can_free(w, k, in_use, custom)) (undo.contains(k) ? last : spare).push_back(i);
        }
        std::vector<int> open = empty;
        open.insert(open.end(), spare.begin(), spare.end());
        open.insert(open.end(), last.begin(), last.end());
        plan.needed = static_cast<int>(wants.size());
        plan.room = static_cast<int>(open.size());
        std::size_t next = 0;
        for (uint32_t k : wants) {
            if (place_of(k) >= 0) { ++plan.room; continue; } // already stored: leave it where it is
            if (next < open.size()) { put(open[next++], k); continue; }
            plan.will_not_stay.push_back({k, role_of(w, k), kit_word(w, k)});
        }
        for (int i : spare) if (plan.places[i] == now.places[i]) { plan.free.push_back({i, now.places[i]}); plan.places[i] = 0; }
        const auto needed = [&](uint32_t k) { // by an outfit of either character, as they will be
            return std::find(now.other_uses.begin(), now.other_uses.end(), k) != now.other_uses.end()
                || std::any_of(now.records.begin(), now.records.end(), [&](const Record& r) { const PlannedRecord* p = plan.find(r.slot); return has(p ? p->after : r.kits, k); });
        };
        if (all_read) for (int i : kOrder) if (const uint32_t k = now.places[i]; k && plan.places[i] == k && std::find(give_back.begin(), give_back.end(), k) != give_back.end() && !needed(k)) { plan.free.push_back({i, k}); plan.places[i] = 0; }
        if (std::any_of(plan.store.begin(), plan.store.end(), [&](const Placed& s) { return std::find(last.begin(), last.end(), s.place) != last.end(); }))
            warn("There was too little room, so a piece of the old look had to give up its place. Undo has to load it again.");
        if (std::any_of(plan.store.begin(), plan.store.end(), [](const Placed& s) { return s.place == 2 || s.place == 3 || s.place == 12; }))
            warn("Room is very tight: the next hat or glasses picked up can take the place of a piece of this look.");
        if (!plan.will_not_stay.empty()) {
            std::map<std::string, int> n;
            bool core = false;
            for (auto& k : plan.will_not_stay) { ++n[k.what]; core = core || k.role == Role::Head || k.role == Role::Eyes || k.role == Role::Hair; }
            const std::string sum = "Needs " + std::to_string(plan.needed) + " places, has room for " + std::to_string(plan.room) + ".";
            if (core) { plan.status = Status::NotEnoughRoom; plan.problem = "Not enough room to save this look. " + sum; }
            warn("These will be gone after the next load: " + join(n) + ". " + sum);
        }
    }

    // which definitions the game has to have loaded
    void set_loads()
    {
        std::set<uint32_t> here, once;
        for (auto& r : now.records) for (Kit k : r.kits) here.insert(k.id);
        auto add = [&](uint32_t k) { if (once.insert(k).second) (must_have(now.who, k) ? plan.must_load : plan.may_load).push_back(k); };
        for (auto& r : plan.records) for (Kit k : r.after) if (!here.contains(k.id) && !is_own(now.who, k.id)) add(k.id);
        for (auto& s : plan.store) add(s.kit);
        for (Kit k : plan.carry) if (once.insert(k.id).second) (has(must_carry, k.id) ? plan.must_load : plan.may_load).push_back(k.id);
    }

    Plan done()
    {
        std::erase_if(plan.records, [](const PlannedRecord& r) { return !r.changed(); });
        const bool any = !plan.records.empty() || !plan.store.empty() || !plan.free.empty() || !plan.hair_rows_in.empty() || !plan.hair_rows_out.empty()
            || plan.active != now.active || plan.last != now.last || !plan.carry.empty() || !plan.carry_off.empty();
        if (plan.status != Status::NotEnoughRoom) plan.status = any ? Status::Ready : Status::NothingToDo;
        return plan;
    }
    // a new hat, glasses or headphones: the game keeps those itself, outside every outfit
    void leave_to_the_game(KitList& after, const KitList& before)
    {
        std::erase_if(after, [&](Kit k) {
            if (std::find(game_keeps.begin(), game_keeps.end(), k.id) == game_keeps.end() || has(before, k.id)) return false;
            if (!has(plan.carry, k.id)) plan.carry.push_back(k);
            return true;
        });
    }
    Plan finish(const State* before)
    {
        for (int i : {0, 1, 22}) if (now.places[i]) game_keeps.push_back(now.places[i]); // it has them already
        leave_to_the_game(worn, shown);
        for (auto& [slot, list] : looks) if (const Record* r = now.find(slot)) leave_to_the_game(list, r->kits); // some people bring their clothes in these too
        // a saved outfit stays active when nothing of the look has to be worn
        const bool keep_outfit = copied_outfit && !point_to_worn;
        if (keep_outfit) worn = worn_before;
        else if (point_to_worn) plan.active = plan.last = kWornRecord;
        set_records(true);
        set_rows(hair_rows);
        plan.status = Status::Ready;
        give_places(before);
        set_loads();
        if (copied_outfit && !keep_outfit) warn("A saved outfit is on. Its clothes are copied first, so they stay on.");
        if (!plan.hair_rows_out.empty()) warn(kHaircutOff);
        if (!plan.store.empty() && little_room(plan.places)) warn("Don't pick up hats or glasses while wearing this look. The game may need the room, and pieces can disappear.");
        return done();
    }
};

Plan undo(const State& now, const Request& r)
{
    Work w(now);
    if (!r.before) return w.fail(Status::BadRequest, "There is no copy of the old look.");
    State old = *r.before;
    if (old.who != now.who) return w.fail(Status::BadRequest, "The kept copy is of the other character.");
    const auto old_looks = look_records(old), now_looks = look_records(now);
    if (old_looks.empty()) return w.fail(Status::NoLook, "The kept copy has no face in it.");
    w.plan.carry = w.must_carry = r.carry;
    w.game_keeps = r.game_keeps;
    for (auto& o : old.records) if (const Record* n = now.find(o.slot)) w.leave_to_the_game(o.kits, n->kits);
    for (int i = 0; i < kPlaces; ++i) {
        const uint32_t want = old.places[i], is = now.places[i];
        if (!carried_place(i)) { if (want != is && std::find(r.game_keeps.begin(), r.game_keeps.end(), want) != r.game_keeps.end()) old.places[i] = is; continue; }
        // The game writes these places when the person wears the piece. So the old one goes on again, unless the player has taken another since
        if (r.after && want != r.after->places[i] && is == r.after->places[i]) {
            if (is) w.plan.carry_off.push_back(is);
            if (want && !has(w.plan.carry, want)) w.plan.carry.push_back({want});
        }
        old.places[i] = is;
    }
    for (uint32_t k : r.take_off) if (std::find(w.plan.carry_off.begin(), w.plan.carry_off.end(), k) == w.plan.carry_off.end()) w.plan.carry_off.push_back(k);
    bool changed = false;
    for (auto& o : old.records) {
        const Record* n = now.find(o.slot);
        const Record* a = r.after ? r.after->find(o.slot) : nullptr;
        auto in = [&](const std::vector<uint32_t>& l) { return std::find(l.begin(), l.end(), o.slot) != l.end(); };
        const bool ours = r.after ? a && a->kits != o.kits : o.slot == kWornRecord || in(old_looks) || in(now_looks);
        if (!ours) continue;
        if (!n || !n->readable || !o.readable) return w.fail(Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
        if (a && a->kits != n->kits) changed = true;
        w.plan.records.push_back({o.slot, n->kits, o.kits});
    }
    std::stable_sort(w.plan.records.begin(), w.plan.records.end(), [](auto& a, auto& b) {
        auto rank = [](uint32_t s) { return s == kWornRecord ? 2 : s == kBaseLook ? 1 : 0; };
        return rank(a.slot) < rank(b.slot);
    });
    w.plan.active = old.active; w.plan.last = old.last;
    w.set_rows(old.hair_rows);
    lie_as_now(old, now);
    State left; // the look after the step, for its places
    if (r.after) { left = *r.after; lie_as_now(left, now); }
    // the places: back to what they were. What was stored since stays: that was the player, or the game itself
    const auto in_use = w.used();
    auto& places = w.plan.places;
    const auto in = [](const auto& l, uint32_t k) { return std::find(l.begin(), l.end(), k) != l.end(); };
    // An outfit this Undo does not touch has got a piece of the step since: the player has saved what was on. It still needs its place
    const auto taken_up = [&](uint32_t k) { return r.after && std::any_of(now.records.begin(), now.records.end(), [&](const Record& x) { const Record* a = r.after->find(x.slot); return !w.plan.find(x.slot) && has(x.kits, k) && !(a && has(a->kits, k)); }); };
    // what Ace stored itself goes, even if the old look holds the piece too: it had no place there and did not need one
    const auto open = [&](int i) { return !now.places[i] || (r.after ? now.places[i] == left.places[i] && !taken_up(now.places[i]) : w.all_read && can_free(now.who, now.places[i], in_use, r.custom)); };
    std::set<uint32_t> stays; // pieces in places that are not ours to change
    for (int i = 0; i < kPlaces; ++i) if (now.places[i] && (now.places[i] == old.places[i] || !open(i))) stays.insert(now.places[i]);
    struct Want { uint32_t kit; int place; }; // place: where it was. -1: any
    std::vector<Want> wants, unused;
    std::set<uint32_t> once;
    for (int i = 0; i < kPlaces; ++i) if (const uint32_t k = old.places[i]; k && k != now.places[i] && !stays.contains(k) && once.insert(k).second) { // one piece in two places: seen in a real save, and the game's own native refuses the second one
        if (in_use.contains(k) && needs_place(now.who, k)) wants.push_back({k, i});
        else if (open(i)) unused.push_back({k, i});
    }
    for (uint32_t k : r.store_too) if (!stays.contains(k) && once.insert(k).second) wants.push_back({k, -1});
    std::stable_sort(wants.begin(), wants.end(), [&](const Want& a, const Want& b) { return rank(now.who, a.kit) < rank(now.who, b.kit); });
    std::set<int> room; // places that can have something else now
    for (int i = 0; i < kPlaces; ++i) if (usable(i) && (!now.places[i] || (now.places[i] != old.places[i] && open(i)))) room.insert(i);
    // too few places: the least important pieces of the old look have none, as in give_places()
    std::vector<uint32_t> homeless;
    while (wants.size() > room.size()) { homeless.insert(homeless.begin(), wants.back().kit); wants.pop_back(); }
    std::map<int, uint32_t> goes; // place, piece
    std::vector<uint32_t> anywhere;
    for (const Want& x : wants) if (x.place >= 0 && room.contains(x.place)) goes[x.place] = x.kit; else anywhere.push_back(x.kit);
    for (const Want& x : unused) if (room.contains(x.place) && goes.size() + anywhere.size() < room.size()) goes[x.place] = x.kit;
    for (const auto& [i, k] : goes) w.put(i, k);
    for (uint32_t k : anywhere) { // an empty place, or one that this Undo gives back
        auto i = std::find_if(std::begin(kOrder), std::end(kOrder), [&](int p) { return room.contains(p) && !goes.contains(p) && !now.places[p]; });
        if (i == std::end(kOrder)) i = std::find_if(std::begin(kOrder), std::end(kOrder), [&](int p) { return room.contains(p) && !goes.contains(p); });
        goes[*i] = k;
        w.put(*i, k);
    }
    for (const int i : room) if (now.places[i] && !goes.contains(i)) { w.plan.free.push_back({i, now.places[i]}); places[i] = 0; }
    // Still without one, and more important than something of the same look that has one: that one gives way. The face goes last.
    // What an outfit has on that this Undo does not touch keeps its place
    constexpr int rank_of_hair = 2; // rank(): head, eyes, hair
    const auto elsewhere = [&](uint32_t k) { return std::any_of(now.records.begin(), now.records.end(), [&](const Record& x) { return !w.plan.find(x.slot) && has(x.kits, k); }); };
    for (uint32_t& k : homeless) {
        int from = -1;
        const auto less = [&](int i) { return rank(now.who, places[i]) > rank(now.who, k) && (from < 0 || rank(now.who, places[i]) > rank(now.who, places[from])); };
        for (int i = 0; i < kPlaces; ++i) if (const uint32_t o = now.places[i]; o && usable(i) && places[i] == o && old.places[i] == o && (!r.after || left.places[i] == o) && !in(r.fixed, o) && !in(now.other_uses, o) && !in(now.carried, o) && !elsewhere(o) && less(i)) from = i;
        // Nothing of the look can: a person without a head, eyes or hair is worse than a saved outfit without a small piece
        if (from < 0 && rank(now.who, k) <= rank_of_hair) for (int i = 0; i < kPlaces; ++i) if (const uint32_t o = now.places[i]; o && usable(i) && places[i] == o && in(r.gives_way, o) && !in(now.other_uses, o) && !in(now.carried, o) && less(i)) from = i;
        if (from < 0) continue;
        const uint32_t o = places[from];
        w.put(from, k);
        k = o;
    }
    std::erase_if(homeless, [&](uint32_t k) { return !in_use.contains(k) || !needs_place(now.who, k); });
    for (uint32_t k : homeless) {
        w.plan.will_not_stay.push_back({k, role_of(now.who, k), kit_word(now.who, k)});
        w.warn(std::string("The game has used a place since. This piece will be gone after the next load: ") + kit_word(now.who, k) + ".");
    }
    std::stable_partition(w.plan.store.begin(), w.plan.store.end(), [](const Placed& s) { return !s.was; });
    if (changed) w.warn("You changed the look since. Undo takes that back too. \"Put it back anyway\" keeps your new clothes and tattoos.");
    w.set_loads();
    return w.done();
}

// only face, hair and body from the kept copy; clothes, tattoos from the shop and jewellery stay as they are now
Plan undo_anyway(const State& now, const Request& r)
{
    Work w(now);
    if (!r.before || r.before->who != now.who) return w.fail(Status::BadRequest, "There is no copy of the old look.");
    const Who who = now.who;
    std::map<uint32_t, Look> by;
    for (uint32_t slot : look_records(*r.before)) {
        Look l{who, "own", kPKeepsNothing};
        bool mine = false;
        for (Kit k : r.before->find(slot)->kits) {
            if (is_head(who, k.id)) { if (!is_own(who, k.id)) return w.fail(Status::BadRequest, "The look before was somebody else already. Use Undo."); mine = true; }
            const Group g = group_of(who, k.id);
            if (g != Group::None) l.group[static_cast<int>(g) - 1].push_back(k);
        }
        if (mine) by.emplace(slot, std::move(l));
    }
    if (by.empty()) return w.fail(Status::NoLook, "The kept copy has no face in it.");
    if (!w.load(r.keep_clothes_worn_now)) return w.fail(Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
    if (w.looks.empty()) return w.fail(Status::NoLook, "There is no face to change in this save.");
    w.custom = r.custom;
    const Look& base = by.contains(kBaseLook) ? by.at(kBaseLook) : by.begin()->second;
    int some = 0;
    for (int g = 0; g < 3; ++g) if (!base.group[g].empty()) some |= 1 << g;
    const auto records = w.looks;
    w.apply(base, kFace | kHair | kBody); // the worn record, pointers
    for (auto& [slot, list] : records) {
        w.looks[slot] = by.contains(slot) ? record_rule(list, by.at(slot), kFace | kHair | kBody) : record_rule(list, base, some);
        w.custom_out(w.looks[slot], base, kFace | kHair | kBody, false);
    }
    w.hair_rows = r.before->hair_rows;
    return w.finish(r.before);
}

Plan piercings(const State& now)
{
    Work w(now);
    const auto looks = look_records(now);
    for (auto& r : now.records) {
        const bool look = std::find(looks.begin(), looks.end(), r.slot) != looks.end();
        KitList after = r.kits;
        std::erase_if(after, [&](Kit k) { return flag(k.id, look ? kPiercing : kShopPiercing); });
        if (after == r.kits) continue;
        if (!r.readable) return w.fail(Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
        w.plan.records.push_back({r.slot, r.kits, std::move(after)});
    }
    return w.done();
}
} // namespace

int importance(Who who, uint32_t kit) { return rank(who, kit); }
bool wardrobe_outfit(uint32_t slot) { return slot == kWornRecord || saved_outfit(slot); }
const Record* State::find(uint32_t slot) const { for (auto& r : records) if (r.slot == slot) return &r; return nullptr; }
Record* State::find(uint32_t slot) { for (auto& r : records) if (r.slot == slot) return &r; return nullptr; }
const PlannedRecord* Plan::find(uint32_t slot) const { for (auto& r : records) if (r.slot == slot) return &r; return nullptr; }

std::vector<uint32_t> look_records(const State& s)
{
    std::vector<uint32_t> r;
    for (auto& x : s.records)
        if (x.slot != kWornRecord && !saved_outfit(x.slot) && std::any_of(x.kits.begin(), x.kits.end(), [&](Kit k) { return is_head(s.who, k.id); })) r.push_back(x.slot);
    return r;
}

int possible_parts(const Person& p)
{
    if (p.has(kPRecipe)) return kAllParts;
    return (p.face.count ? kFace : 0) | (p.hair.count ? kHair : 0) | (p.body.count ? kBody : 0) | (p.has(kPClothes) ? kClothes : 0);
}
// everything this person has, as SaveGarage's page ticks it (CL_PARTS)
int default_parts(const Person& p) { return possible_parts(p); }

void lie_as_now(State& s, const State& now)
{
    for (int j = 0; j < kPlaces; ++j) if (const uint32_t k = now.places[j]; k && !carried_place(j) && s.places[j] != k) {
        int i = 0;
        while (i < kPlaces && (carried_place(i) || s.places[i] != k || now.places[i] == k)) ++i; // the same piece twice: each stays
        if (i < kPlaces) std::swap(s.places[i], s.places[j]);
    }
}

Plan make_plan(const State& now, const Request& r)
{
    if (r.kind == Request::Kind::Undo) return undo(now, r);
    if (r.kind == Request::Kind::UndoAnyway) return undo_anyway(now, r);
    if (r.kind == Request::Kind::TakePiercingsOut) return piercings(now);

    Work w(now);
    const Who who = now.who;
    auto lookup = [&](const std::string& id, std::string& why) -> const Person* {
        if (const Person* p = find_person(who, id)) return p;
        for (auto& f : kFaceless) if (id == f.name) { w.plan.status = Status::NoFaceData; why = "Ace doesn't have " + id + "'s face yet. That does not mean they have none."; return nullptr; }
        w.plan.status = Status::NotOffered;
        why = find_person(who == Who::Lucia ? Who::Jason : Who::Lucia, id) ? "This person only fits the other character." : "This person is not in the list.";
        return nullptr;
    };
    const bool own = r.kind == Request::Kind::OwnLook;
    std::string why;
    const Person* p = own ? &own_look(who) : lookup(r.person, why);
    if (!p) return w.fail(w.plan.status, why);
    int parts = r.parts < 0 ? default_parts(*p) : r.parts & kAllParts;
    if (p->has(kPRecipe)) parts = kAllParts;
    parts &= possible_parts(*p);
    if (!parts) return w.fail(Status::BadRequest, "Tick at least one part this person has.");

    Look main = look_of(*p);
    if (r.keep_own_skin && p->has(kPOwnSkinChoice) && !p->has(kPRecipe)) main = with_own_skin(std::move(main)); // after the parts: a body of hands only must still give the player's back
    if (r.no_hand_mark && main.id == "mandy" && (parts & kFace)) std::erase_if(main.group[0], [](Kit k) { return k.id == 0xbdee046e || k.id == 0xa28df068; });
    if (p->has(kPRecipe) && r.add_pieces) { main.pieces = kits(kRecipePieces); for (uint8_t s : kRecipePieceSlots) main.piece_slots |= 1u << s; }

    struct Pass { const Person* who; int part; };
    std::vector<Pass> more;
    for (auto [id, part] : {std::pair{&r.face_from, int(kFace)}, {&r.hair_from, int(kHair)}}) {
        if (id->empty()) continue;
        const Person* q = lookup(*id, why);
        if (!q) return w.fail(w.plan.status, why);
        if (own || (parts & part) || q == p || p->has(kPRecipe) || p->has(kPRawWorn) || q->has(kPRecipe) || q->has(kPRawWorn) || !(possible_parts(*q) & part))
            return w.fail(Status::BadRequest, "This face or hair cannot be mixed with this person.");
        more.push_back({q, part});
    }
    if (r.wear >= p->wears_count) return w.fail(Status::BadRequest, "This person has no such clothes.");

    if (!w.load(r.keep_clothes_worn_now)) return w.fail(Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
    if (w.looks.empty() && !p->has(kPRawWorn)) return w.fail(Status::NoLook, "There is no face to change in this save.");
    if (p->has(kPRecipe) && !now.find(kBaseLook)) return w.fail(Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
    w.custom = r.custom;
    w.game_keeps = r.game_keeps;
    w.apply(main, parts);
    for (auto& m : more) w.apply(look_of(*m.who), m.part);
    if (r.wear >= 0) {
        const WearRow& set = kWears[p->wears_first + r.wear];
        w.worn = wear_rule(w.worn, who, std::span(kWearPieces).subspan(set.first, set.count), r.take_off_own_clothes);
        for (uint32_t i = 0; i < set.count; ++i) w.look_kits.insert(unpack(kWearPieces[set.first + i].kit).id);
        w.point_to_worn = true;
        if (set.missing) w.warn("Not all of these clothes can be put on: " + std::to_string(set.missing) + " are missing in Ace's data.");
    }

    for (Kit k : r.look_too) for (auto& [slot, list] : w.looks) if (w.ready.insert(k.id); !has(list, k.id)) list.push_back(k);
    for (const auto& [slot, k] : r.look_back) if (const auto at = w.looks.find(slot); at != w.looks.end()) if (w.ready.insert(k.id); !has(at->second, k.id)) at->second.push_back(k);
    w.give_back = r.give_back;
    for (Kit k : r.worn_too) if (w.ready.insert(k.id); !has(w.worn, k.id)) { w.worn.push_back(k); w.point_to_worn = w.point_to_worn || w.copied_outfit; }

    if (r.no_sunburn && !own) {
        const auto burnt = [](Kit k) { return is_sunburn(k.id); };
        for (auto& [slot, list] : w.looks) std::erase_if(list, burnt);
        if (std::erase_if(w.worn, burnt)) w.point_to_worn = w.point_to_worn || w.copied_outfit;
    }

    const Person* face = own ? nullptr : p->has(kPRawWorn) || !(parts & kFace) ? nullptr : p;
    for (auto& m : more) if (m.part == kFace) face = m.who;
    w.plan.person = face;
    w.plan.parts = parts;
    for (auto& m : more) w.plan.parts |= m.part;
    if (p->has(kPRawWorn)) w.warn(std::string(p->name) + " has no face of their own in the game's data. The face stays as it is.");
    if (p->has(kPSkinUnsure) && !r.keep_own_skin && (parts & (kFace | kBody))) w.warn("The skin color may be off with this person.");
    if (face && !(w.plan.parts & kBody)) w.warn("Only the head changes. The body can have another skin tone.");
    return w.finish(r.before);
}

State after_plan(const State& now, const Plan& p)
{
    State s = now;
    for (auto& r : p.records) if (Record* x = s.find(r.slot)) x->kits = r.after;
    s.places = p.places; s.active = p.active; s.last = p.last;
    for (uint32_t r : p.hair_rows_out) std::erase(s.hair_rows, r);
    s.hair_rows.insert(s.hair_rows.end(), p.hair_rows_in.begin(), p.hair_rows_in.end());
    return s;
}

} // namespace ace::swap
