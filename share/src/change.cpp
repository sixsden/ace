// The garment table, and what a change needs beside the lists: places, pieces to load, pieces that will not stay.
#include "internal.hpp"

namespace ace::share::detail {
namespace {
struct KeptPiece { std::uint8_t who; std::uint32_t kit, value; };
#include "../generated/garments.inc"
static_assert(std::is_sorted(std::begin(kGarments), std::end(kGarments), [](const Garment& a, const Garment& b) { return a.id < b.id; }));

// Empty places in the order they are used, as swap/ and hash/. Never 0, 1 and 22: the hat, glasses and headphones worn.
constexpr int kOrder[] = {11, 10, 9, 8, 7, 6, 5, 4, 21, 20, 19, 18, 17, 16, 15, 14, 13, 3, 2, 12};

bool slider_kit(std::uint32_t kit) noexcept
{
    for (const auto& s : codes::body_sliders()) for (const auto& step : s.steps) if (step.kit == kit) return true;
    return false;
}
} // namespace

Garment garment(std::uint32_t kit) noexcept
{
    const auto i = std::lower_bound(std::begin(kGarments), std::end(kGarments), kit, [](const Garment& g, std::uint32_t k) { return g.id < k; });
    return i != std::end(kGarments) && i->id == kit ? *i : Garment{};
}
std::uint32_t slot_of(const Garment& g) noexcept { return kSlots[g.slot]; }
std::uint32_t item_slot_of(const Garment& g) noexcept { return kSlots[g.item_slot]; }
bool known_state(Who who, std::uint32_t state) noexcept
{
    return who == Who::Lucia ? std::binary_search(std::begin(kStatesL), std::end(kStatesL), state) : std::binary_search(std::begin(kStatesJ), std::end(kStatesJ), state);
}
bool seen_worn(Who who, Kit kit) noexcept
{
    return std::any_of(std::begin(kSeenWorn), std::end(kSeenWorn), [&](const KeptPiece& p) { return p.who == static_cast<std::uint8_t>(who) && p.kit == kit.id && p.value == kit.state; });
}
bool stays_on(Who who, std::uint32_t kit, std::span<const std::uint32_t> taken_slots) noexcept
{
    if (!(garment(kit).bits & of(who, kKeptL))) return false;
    return std::none_of(std::begin(kKept), std::end(kKept), [&](const KeptPiece& p) { return p.who == static_cast<std::uint8_t>(who) && p.kit == kit && holds(taken_slots, p.value); });
}

items::Item item_of(const items::Index* catalog, std::uint32_t kit) noexcept
{
    const std::int64_t i = catalog && catalog->ready() ? catalog->find(kit) : -1;
    return i < 0 ? items::Item{} : catalog->at(static_cast<std::uint32_t>(i));
}

// SaveGarage's own list first. What it does not know: a piece the player put on as clothing, then the hash list, then the item list.
Kind kind_of(const Lists& lists, Who who, std::uint32_t kit, hash::Earlier kept) noexcept
{
    const hash::Table& t = lists.table;
    const std::uint32_t bits = garment(kit).bits;
    if (bits & of(who, kClothesL)) return Kind::Clothes;
    for (std::size_t i = kept.size(); i-- > 0;) if (kept[i].kit == kit) return kept[i].part == hash::Part::Piece && !t.is_own(who, kit) ? Kind::Clothes : Kind::NotClothes;
    if (bits & of(who, kLookL) || t.is_own(who, kit) || t.group(who, kit) != swap::Group::None || swap::role_of(who, kit) != swap::Role::None || slider_kit(kit)) return Kind::NotClothes;
    switch (t.verdict(who, hash::Part::Piece, kit)) {
    case hash::Verdict::Ok: case hash::Verdict::OtherBody: return Kind::Clothes;
    case hash::Verdict::Unknown: { const items::Item i = item_of(lists.catalog, kit); if (i.kind_name == "Heads") return Kind::NotClothes; return i.id && i.tab == items::Tab::clothing && i.reason != "car_part" && !t.is_version(kit) ? Kind::Clothes : Kind::Unknown; }
    default: return Kind::NotClothes;
    }
}

void finish(Change& c, std::span<const std::uint32_t> wants, hash::Earlier kept)
{
    const State& now = c.before;
    State& to = c.after;
    for (std::size_t i = 0; i < now.records.size(); ++i)
        if (to.records[i].kits != now.records[i].kits) c.records.push_back({now.records[i].slot, now.records[i].kits, to.records[i].kits});

    // Places Ace filled earlier and nothing uses any more. One list that can't be read may use anything: then none.
    const bool all_read = std::all_of(now.records.begin(), now.records.end(), [](const swap::Record& r) { return r.readable; });
    const auto used = [&](std::uint32_t kit) {
        return holds(now.other_uses, kit) || holds(now.carried, kit) || std::any_of(to.records.begin(), to.records.end(), [&](const swap::Record& r) { return holds(r.kits, kit); });
    };
    std::vector<int> empty, spare;
    for (const int i : kOrder) {
        const std::uint32_t is = now.places[static_cast<std::size_t>(i)];
        if (!is) empty.push_back(i);
        else if (all_read && !used(is) && (slider_kit(is) || std::any_of(kept.begin(), kept.end(), [&](const hash::Remembered& r) { return r.kit == is; }))) spare.push_back(i);
    }
    c.room = static_cast<int>(empty.size() + spare.size());
    for (const int i : spare) to.places[static_cast<std::size_t>(i)] = 0;
    empty.insert(empty.end(), spare.begin(), spare.end());
    std::size_t next = 0;
    std::vector<std::uint32_t> once;
    for (const std::uint32_t k : wants) {
        if (holds(once, k)) continue;
        once.push_back(k);
        ++c.needed;
        if (holds(now.places, k)) { ++c.room; continue; }  // stored already: it stays where it is
        if (next == empty.size()) { c.will_not_stay.push_back(k); continue; }
        const int place = empty[next++];
        c.store.push_back({place, k, now.places[static_cast<std::size_t>(place)]});
        to.places[static_cast<std::size_t>(place)] = k;
    }
    for (const int i : spare) if (!to.places[static_cast<std::size_t>(i)]) c.free.push_back({i, now.places[static_cast<std::size_t>(i)]});

    const auto here = [&](std::uint32_t kit) { return std::any_of(now.records.begin(), now.records.end(), [&](const swap::Record& r) { return holds(r.kits, kit); }); };
    for (const auto& r : c.records) for (const Kit k : r.after) if (!here(k.id) && !holds(c.load, k.id)) {
        c.load.push_back(k);
        if (holds(wants, k.id) && !holds(now.places, k.id)) c.hold.push_back(k);
    }
}

} // namespace ace::share::detail
