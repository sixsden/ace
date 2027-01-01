// The complete change for the running game: every outfit list, the places, the warnings. Touches nothing itself.
#include "ace/hash/live.hpp"
#include "items.hpp"
#include <algorithm>

namespace ace::hash {
namespace {
// Empty places in the order they are used. Never 0, 1 and 22: the hat, glasses and headphones being worn. The carried ones
// fill 2 up and 12 up, so those go last. The same order as swap/.
constexpr int kOrder[] = {11, 10, 9, 8, 7, 6, 5, 4, 21, 20, 19, 18, 17, 16, 15, 14, 13, 3, 2, 12};

items::Item item_of(const items::Index* catalog, std::uint32_t kit) noexcept
{
    const std::int64_t i = catalog && catalog->ready() ? catalog->find(kit) : -1;
    return i < 0 ? items::Item{} : catalog->at(static_cast<std::uint32_t>(i));
}
bool holds(const KitList& l, std::uint32_t kit) noexcept { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); }
bool holds(std::span<const std::uint32_t> l, std::uint32_t kit) noexcept { return std::find(l.begin(), l.end(), kit) != l.end(); }

// what has to stay first: the face, the hair, then clothes, and tattoos and make-up last
int importance(const Entry& e) noexcept
{
    if (is_layer(e.part) && must_stay(e)) return 0;
    switch (e.part) {
    case Part::Head: return 0;
    case Part::Hair: return 1;
    case Part::Brows: case Part::Beard: return 2;
    case Part::Skin: case Part::HairColour: return 3;
    case Part::Piece: case Part::WornLayer: return 4;
    default: return 5;
    }
}

struct Work {
    const Table& t;
    const items::Index* catalog;
    const swap::State& now;
    const Order& order;
    Plan p;

    Plan no(swap::Status status, std::string why) { p.lists.status = status; p.lists.problem = std::move(why); return std::move(p); }
    Plan refuse(Error e, std::uint32_t hash = 0) { p.error = e; p.error_hash = hash; return no(swap::Status::BadRequest, sentence(t, now.who, e, hash)); }
    void warn(std::string s) { p.lists.warnings.push_back(std::move(s)); }
    // A new hat, glasses or headphones: the game keeps those itself, outside every outfit. What they replace in the outfit still goes out
    void leave_to_the_game(const KitList& before, KitList& after)
    {
        for (const Entry& e : p.custom) if (!holds(before, e.kit) && (worn_place(catalog, t, e.kit) >= 0 || holds(order.game_keeps, e.kit) || e.kit == now.places[0] || e.kit == now.places[1] || e.kit == now.places[22])) {
            std::erase_if(after, [&](Kit k) { return k.id == e.kit; });
            if (!holds(p.lists.carry, e.kit)) p.lists.carry.push_back({e.kit, e.state ? e.state : swap::kBaseState});
        }
    }

    Plan run()
    {
        const Who who = now.who;
        const bool on = order.kind == Order::Kind::PutOn;
        auto& l = p.lists;
        l.who = who; l.places = now.places; l.active = now.active; l.last = now.last;
        if (!t.ready()) return no(swap::Status::BadRequest, "The hash list did not load. Reinstall Ace.");
        p.after = order.earlier;
        std::vector<Remembered> off;
        if (on) {
            std::uint32_t which = 0;
            if (const Error e = check_entries(t, who, order.custom, &which); e != Error::None) return refuse(e, which);
            p.custom = order.custom;
            for (const Entry& e : p.custom) if (!remember(p.after, e, order.bare)) return refuse(Error::NoMemory);
        } else {
            for (const Remembered& r : order.earlier) if (order.off.empty() || holds(order.off, r.kit)) off.push_back(r);
            if (off.empty()) return no(swap::Status::NothingToDo, "There is no custom hash to take off.");
            std::erase_if(p.after, [&](const Remembered& r) { return std::find(off.begin(), off.end(), r) != off.end(); });
        }

        // the outfits that hold the look, the base look last, then the outfit worn
        auto looks = swap::look_records(now);
        if (looks.empty()) return no(swap::Status::NoLook, "There is no face to change in this save.");
        std::stable_partition(looks.begin(), looks.end(), [](std::uint32_t s) { return s != swap::kBaseLook; });
        for (const std::uint32_t slot : looks) {
            const swap::Record& r = *now.find(slot);
            if (!r.readable) return no(swap::Status::Unreadable, "One of the outfits cannot be read. Nothing was changed.");
            KitList after;
            if (on ? !record(t, who, r.kits, p.custom, p.after, after) : !take_off(r.kits, slot, off, false, after)) return refuse(Error::NoMemory);
            if (on) leave_to_the_game(r.kits, after);
            if (after != r.kits && !face_ok(t, who, after)) return refuse(Error::NoFace);
            if (!on && lost_head(r.kits, after, off)) return refuse(Error::NoFace);
            l.records.push_back({slot, r.kits, std::move(after)});
        }
        if (!wear(on, off)) return std::move(p);
        std::erase_if(l.records, [](const swap::PlannedRecord& r) { return !r.changed(); });
        std::erase_if(l.carry, [&](Kit k) { return in_records(k.id) || shown_now(k.id); }); // the outfit that is on has it already: it stays as it is
        std::erase_if(p.after, [&](const Remembered& r) { return holds(l.carry, r.kit); });

        if (!places(on, off)) return refuse(Error::NoMemory);
        // what the game has to know before anything is written
        for (const auto& r : l.records) for (Kit k : r.after) if (!holds(r.before, k.id) && !holds(l.must_load, k.id)) l.must_load.push_back(k.id);
        for (const Entry& e : p.custom) if (!holds(l.must_load, e.kit) && in_records(e.kit)) l.must_load.push_back(e.kit);

        for (Kit k : l.carry) if (!holds(l.must_load, k.id)) l.must_load.push_back(k.id);

        if (l.status == swap::Status::NotEnoughRoom) return std::move(p);
        const bool any = !l.carry.empty() || !l.records.empty() || !l.store.empty() || !l.free.empty() || l.active != now.active || l.last != now.last;
        l.status = any ? swap::Status::Ready : swap::Status::NothingToDo;
        if (!any) l.problem = !on ? "None of these hashes are on any more." : shown_now(p.custom[0].kit)
            ? "This is already on." : "There is nothing on this part that it could go with. Nothing was changed.";
        return std::move(p);
    }

    bool in_records(std::uint32_t kit) const
    {
        return std::any_of(p.lists.records.begin(), p.lists.records.end(), [&](auto& r) { return holds(r.after, kit); });
    }
    // the same outfit in the kept copy; without a copy the character's own look, which knows no clothes
    bool take_off(const KitList& kits, std::uint32_t slot, const std::vector<Remembered>& off, bool worn, KitList& out)
    {
        const swap::State* copy = order.original && order.original->who == now.who ? order.original : nullptr;
        const swap::Record* old = copy ? copy->find(slot) : nullptr;
        if (copy && worn) if (const swap::Record* a = copy->find(copy->active)) old = a; // a saved outfit was on: its clothes were copied
        if (old && old->readable) return take_out(t, now.who, kits, &old->kits, off, order.earlier, worn, out);
        if (worn) return take_out(t, now.who, kits, nullptr, off, order.earlier, worn, out);
        const swap::Person& own = swap::own_look(now.who);
        KitList look = swap::kits(own.face);
        for (const auto* more : {&own.hair, &own.body}) for (Kit k : swap::kits(*more)) look.push_back(k);
        return take_out(t, now.who, kits, &look, off, order.earlier, worn, out);
    }
    // a head was taken off and none came back. Eyes alone would pass face_ok
    bool lost_head(const KitList& before, const KitList& after, const std::vector<Remembered>& off) const
    {
        const bool had = std::any_of(off.begin(), off.end(), [&](const Remembered& r) { return r.part == Part::Head && holds(before, r.kit); });
        return had && std::none_of(after.begin(), after.end(), [&](Kit k) {
            return t.fits(now.who, k.id, Part::Head) || std::any_of(p.after.begin(), p.after.end(), [&](const Remembered& r) { return r.kit == k.id && r.part == Part::Head; });
        });
    }

    bool wear(bool on, const std::vector<Remembered>& off)
    {
        auto& l = p.lists;
        const bool touches = on ? std::any_of(p.custom.begin(), p.custom.end(), [&](const Entry& e) { return goes_on_worn(now.who, e.part); }) : true;
        if (!touches) return true;
        const swap::Record* worn_now = now.find(swap::kWornRecord);
        const swap::Record* active = now.find(now.active);
        if (!on) active = worn_now;     // what was put on went into the outfit worn
        if (!active || (active->readable && active->kits.empty())) active = worn_now; // the game shows the worn outfit then too
        if (!worn_now) {
            if (on && std::any_of(p.custom.begin(), p.custom.end(), [](const Entry& e) { return e.part == Part::Piece || e.part == Part::WornLayer; })) { no(swap::Status::Unreadable, "The outfit worn cannot be read. Nothing was changed."); return false; }
            return true;
        }
        if (!worn_now->readable || !active->readable) { no(swap::Status::Unreadable, "The outfit worn cannot be read. Nothing was changed."); return false; }
        KitList after;
        if (on ? !hash::worn(t, now.who, active->kits, p.custom, p.after, order.bare, after) : !take_off(worn_now->kits, swap::kWornRecord, off, true, after)) { refuse(Error::NoMemory); return false; }
        if (on) leave_to_the_game(active->kits, after);
        if (after == active->kits) return true;
        if (on && active != worn_now) warn("A saved outfit is on. Its clothes are copied first, so they stay on.");
        l.records.push_back({swap::kWornRecord, worn_now->kits, std::move(after)});
        if (on) l.active = l.last = swap::kWornRecord;
        return true;
    }

    bool places(bool on, const std::vector<Remembered>& off)
    {
        auto& l = p.lists;
        // Hashes that are in no outfit any more give their place back, if Ace gave it to them. An outfit that cannot be read
        // may hold them: then nothing is given back.
        const bool all_read = std::all_of(now.records.begin(), now.records.end(), [](const swap::Record& r) { return r.readable; });
        const auto used = [&](std::uint32_t kit) {
            if (holds(now.other_uses, kit) || holds(now.carried, kit)) return true;
            return std::any_of(now.records.begin(), now.records.end(), [&](const swap::Record& r) { const auto* planned = l.find(r.slot); return holds(planned ? planned->after : r.kits, kit); });
        };
        for (const Remembered& r : on ? order.earlier : off)
            for (int i = 0; i < swap::kPlaces; ++i)
                if (all_read && now.places[i] == r.kit && !used(r.kit) && !(order.original && order.original->places[i] == r.kit) && i != 0 && i != 1 && i != 22) { l.free.push_back({i, r.kit}); l.places[i] = 0; }
        for (const std::uint32_t k : order.give_back)
            for (int i = 2; i < 22; ++i)
                if (on && all_read && l.places[i] == k && !used(k)) { l.free.push_back({i, k}); l.places[i] = 0; }
        // Replaced hashes stay remembered: only the list knows their part when the kept copy brings one back. One that did
        // come back is on again.
        for (const Remembered& r : off) if (used(r.kit)) p.after.push_back(r);

        std::vector<const Entry*> list;
        for (const Entry& e : p.custom) if (used(e.kit) && !holds(l.carry, e.kit) && (in_records(e.kit) || holds_now(e.kit))) list.push_back(&e);
        std::stable_sort(list.begin(), list.end(), [](auto* a, auto* b) { return importance(*a) < importance(*b); });
        std::vector<std::uint32_t> want;
        for (const Entry* e : list) {
            const Need n = place_need(catalog, t, now.who, e->kit);
            if (n == Need::Unknown) p.unsure.push_back(e->kit);
            if (n != Need::No) want.push_back(e->kit);
            if (item_of(catalog, e->kit).label == items::Label::cannot) l.will_not_stay.push_back({e->kit, swap::Role::None, std::string(t.part_name(e->part))});
        }
        Room room;
        if (!find_room(now.places, want, room)) return false;
        l.needed = room.needed; l.room = room.free; l.store = room.put;
        for (const auto& s : room.put) l.places[s.place] = s.kit;
        bool core = false;
        for (const std::uint32_t k : room.no_room) {
            const Entry& e = **std::find_if(list.begin(), list.end(), [&](const Entry* x) { return x->kit == k; });
            core = core || must_stay(e);
            if (std::none_of(l.will_not_stay.begin(), l.will_not_stay.end(), [&](auto& x) { return x.kit == k; })) l.will_not_stay.push_back({k, swap::Role::None, std::string(t.part_name(e.part))});
        }
        if (!on) come_back();
        const std::string sum = "It needs " + std::to_string(room.needed) + " of the 23 places. " + std::to_string(room.free) + (room.free == 1 ? " is free." : " are free.");
        if (room.needed) warn(sum);
        if (core) { l.status = swap::Status::NotEnoughRoom; l.problem = "Not enough room to save this. " + sum; return true; }
        if (!l.will_not_stay.empty()) warn("Can't be saved: it will be gone after the next load.");
        if (!room.put.empty() && swap::little_room(l.places)) warn("Don't pick up hats or glasses while this is on. The game may need the room, and pieces can disappear.");
        if (on && std::any_of(p.custom.begin(), p.custom.end(), [](const Entry& e) { return e.part == Part::Hair; }) && !now.hair_rows.empty())
            warn("The barber's haircut may come back over this hair.");
        return true;
    }
    // A piece that comes back needs the place it had in the kept copy. Something else may have cleared or used that since.
    void come_back()
    {
        auto& l = p.lists;
        const swap::State* copy = order.original && order.original->who == now.who ? order.original : nullptr;
        if (!copy) return;
        for (int i = 0; i < swap::kPlaces; ++i) {
            const std::uint32_t k = copy->places[i];
            if (!k || holds(l.places, k) || !in_records(k) || shown_now(k) || hash::worn_place(catalog, t, k) >= 0) continue; // still in a saved outfit: it needs a place all the same
            int to = l.places[i] || now.places[i] || i == 0 || i == 1 || i == 22 ? -1 : i;
            for (const int o : kOrder) if (to < 0 && !l.places[o] && !now.places[o]) to = o;
            if (to >= 0) { l.store.push_back({to, k, 0}); l.places[to] = k; }
            else l.will_not_stay.push_back({k, swap::Role::None, "a piece that comes back"});
        }
    }
    bool shown_now(std::uint32_t kit) const // in the look, or in the outfit that is on. A hat in another saved outfit is not on
    {
        const swap::Record* a = now.find(now.active);
        const std::uint32_t on = a && a->readable && !a->kits.empty() ? now.active : swap::kWornRecord;
        const auto looks = swap::look_records(now);
        return std::any_of(now.records.begin(), now.records.end(), [&](auto& r) { return (r.slot == on || std::find(looks.begin(), looks.end(), r.slot) != looks.end()) && holds(r.kits, kit); });
    }
    bool holds_now(std::uint32_t kit) const { return std::any_of(now.records.begin(), now.records.end(), [&](auto& r) { return holds(r.kits, kit); }); }
};
} // namespace

Need place_need(const items::Index* catalog, const Table& t, Who who, std::uint32_t kit) noexcept
{
    if (t.is_own(who, kit)) return Need::No; // the character's own pieces are always there
    if (t.is_made(kit)) return Need::Yes; // in no file of the game: only its place keeps it
    const items::Item i = item_of(catalog, kit);
    if (!i.id || i.place == items::Place::unknown) return Need::Unknown;
    if (i.place == items::Place::yes) return Need::Yes;
    // story outfits too: free for their owner, not proven for the other one
    return i.reason.starts_with("own_piece") && !(i.who & (who == Who::Lucia ? items::kLucia : items::kJason)) ? Need::Unknown : Need::No;
}
int worn_place(const items::Index* catalog, const Table& t, std::uint32_t kit) noexcept
{
    int place = -1;
    const items::Item i = item_of(catalog, kit);
    switch (t.layer(kit).id) {
    case 0x9925c067: case 0xb8f8d0ae: place = 0; break;
    case 0xd49a5421: case 0xaa762282: place = 1; break;
    case 0xbcc9a791: place = 22; break;
    case 0: return i.probably ? -1 : i.kind_name == "Hats and caps" ? 0 : i.kind_name == "Glasses" ? 1 : i.kind_name == "Headphones" ? 22 : -1; // the list doesn't know its layer: of those it knows, 99 in 100 are kept there
    default: return -1;
    }
    return i.kind_name == "Masks" ? -1 : place; // some have the layer of the scarves, and no save has one there
}
std::string_view save_label(const items::Index* catalog, const Table& t, Who who, std::uint32_t kit, int free_places, bool stored) noexcept
{
    const items::Item i = item_of(catalog, kit);
    const Need need = place_need(catalog, t, who, kit);
    if (i.label == items::Label::cannot || (free_places <= 0 && !stored && need != Need::No)) return "Can't be saved";
    const bool known = i.id && need != Need::Unknown && (!i.who || i.who & (who == Who::Lucia ? items::kLucia : items::kJason));
    return known ? i.label_text : std::string_view("Untested");
}

bool find_room(std::span<const std::uint32_t, swap::kPlaces> places, std::span<const std::uint32_t> kits, Room& out) noexcept
{
    try {
        Room r;
        std::vector<int> empty;
        for (const int i : kOrder) if (!places[static_cast<std::size_t>(i)]) empty.push_back(i);
        r.free = static_cast<int>(empty.size());
        std::vector<std::uint32_t> once;
        for (const std::uint32_t k : kits) {
            if (!k || holds(places, k) || holds(once, k)) continue;
            once.push_back(k);
            if (r.put.size() < empty.size()) r.put.push_back({empty[r.put.size()], k, 0});
            else r.no_room.push_back(k);
        }
        r.needed = static_cast<int>(once.size());
        out = std::move(r);
    } catch (...) { return false; }
    return true;
}

Plan make_plan(const Table& t, const items::Index* catalog, const swap::State& now, const Order& order) noexcept
{
    try { return Work{t, catalog, now, order, {}}.run(); }
    catch (...) {
        Plan p;
        p.error = Error::NoMemory;
        p.lists.status = swap::Status::BadRequest;
        return p; // the sentence for it needs memory too: Error::NoMemory says enough
    }
}

} // namespace ace::hash
