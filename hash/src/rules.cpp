// The list rules of SaveGarage's charlookshash.py (entries, fits, _put, record, worn) and npcoutfits.py (bare), and Ace's way back.
#include "internal.hpp"
#include <algorithm>

namespace ace::hash {
namespace {
bool adds(Part p) noexcept { return p == Part::Overlay || p == Part::Tattoo; } // put in beside what is there
swap::Group group_of_part(Part p) noexcept
{
    switch (p) {
    case Part::Hair: case Part::HairColour: return swap::Group::Hair;
    case Part::HairLayer: return swap::Group::Hair;
    case Part::Tattoo: case Part::BodyLayer: return swap::Group::Body;
    case Part::Piece: case Part::None: case Part::WornLayer: return swap::Group::None;
    default: return swap::Group::Face;
    }
}
// A tattoo on the arm belongs to the body and lipstick to the face, whatever part it was put on as. Save Garage has every tattoo that its
// definition names under "Make-up", so a new face took them off the whole body
swap::Group group_of(const Table& t, std::uint32_t kit, Part p, std::uint32_t slot) noexcept
{
    if (adds(p) || is_layer(p)) {
        Layer l = t.layer(kit);
        if (!l.id && is_layer(p)) l = t.layer_named(slot); // the running game named it
        if (l.spot != swap::Group::None) return l.spot;
    }
    return group_of_part(p);
}
const Remembered* earlier_of(Earlier earlier, std::uint32_t kit) noexcept
{
    for (std::size_t i = earlier.size(); i-- > 0;) if (earlier[i].kit == kit) return &earlier[i]; // the last one counts
    return nullptr;
}
bool holds(const KitList& l, std::uint32_t kit) noexcept { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); }

// is this piece what a custom hash of that part replaces?
bool fits(const Table& t, Who who, std::uint32_t kit, Part part, Earlier earlier) noexcept
{
    if (const Remembered* r = earlier_of(earlier, kit); r && !is_layer(r->part)) return r->part == part;
    return t.fits(who, kit, part);
}
bool in_layer(const Table& t, std::uint32_t kit, std::uint32_t layer, Earlier earlier) noexcept
{
    if (const Remembered* r = earlier_of(earlier, kit); r && is_layer(r->part)) return layer && r->slot == layer; // the running game may have said it
    const Layer l = t.layer(kit);
    return layer && l.id == layer && !l.many;
}
swap::Group group(const Table& t, Who who, std::uint32_t kit, Earlier earlier) noexcept
{
    if (const Remembered* r = earlier_of(earlier, kit)) if (const swap::Group g = group_of(t, kit, r->part, r->slot); g != swap::Group::None) return g;
    return t.group(who, kit);
}
bool takes_slot(const Table& t, Who who, std::uint32_t kit, std::uint32_t slot, Earlier earlier) noexcept
{
    if (const Remembered* r = earlier_of(earlier, kit); r && r->part == Part::Piece) return slot && r->slot == slot;
    return slot && t.item_slot(who, kit) == slot;
}

void put(const Table& t, Who who, KitList& kits, const Entry& e, Earlier earlier, bool worn)
{
    const bool there = holds(kits, e.kit), mine = worn && t.is_own(who, e.kit); // the player's own pieces are never worn
    const Kit kit{e.kit, e.state ? e.state : swap::kBaseState};
    const auto restate = [&] { if (e.state) for (Kit& k : kits) if (k.id == e.kit) k.state = e.state; };
    const auto after_last = [&](auto&& is) { std::size_t at = 0; for (std::size_t i = 0; i < kits.size(); ++i) if (is(kits[i].id)) at = i + 1; return at; };
    const auto in_group = [&](std::uint32_t k) { return group(t, who, k, earlier) == (is_layer(e.part) ? group_of_part(e.part) : group_of(t, e.kit, e.part, e.slot)); };
    if (adds(e.part)) {
        if (there || mine) return restate();
        std::size_t at = after_last([&](std::uint32_t k) { return fits(t, who, k, e.part, earlier); });
        if (!at && !worn && !(at = after_last(in_group))) return; // an outfit with nothing of this group gets none
        kits.insert(at ? kits.begin() + static_cast<std::ptrdiff_t>(at) : kits.end(), kit);
        return;
    }
    const auto goes = [&](std::uint32_t k) {
        return k != e.kit && (is_layer(e.part) ? in_layer(t, k, e.slot, earlier) : e.part == Part::Piece ? takes_slot(t, who, k, e.slot, earlier) : fits(t, who, k, e.part, earlier));
    };
    const auto first = std::find_if(kits.begin(), kits.end(), [&](Kit k) { return goes(k.id); });
    const bool gone = first != kits.end();
    std::size_t at = static_cast<std::size_t>(first - kits.begin()); // nothing before the first one goes, so this stays right
    if (!gone && worn && is_layer(e.part) && e.part != Part::WornLayer) return restate(); // the look holds it: the outfit worn only when it had one too
    if (!gone && !worn && !there) {
        at = after_last(in_group);
        if (is_layer(e.part) && !at) at = kits.size();
        if (e.part == Part::BodyLayer) for (std::size_t i = 0; i < at; ++i) if (group(t, who, kits[i].id, earlier) == swap::Group::Hair) at = i; // SaveGarage: never behind the hair
        if (!at) return;
    }
    std::erase_if(kits, [&](Kit k) { return goes(k.id); });
    if (there || mine) return restate();
    kits.insert(kits.begin() + static_cast<std::ptrdiff_t>(at), kit);
}

Error check_one(const Table& t, Who who, const Entry& e) noexcept
{
    if (t.is_child(e.kit)) return Error::ChildPiece;
    if (t.is_bare(who, e.kit)) return Error::BareBody;
    switch (t.verdict(who, e.part, e.kit)) {
    case Verdict::WrongPart: return Error::WrongPart;
    case Verdict::OtherBody: return Error::OtherBody;
    case Verdict::Unknown: if (t.is_version(e.kit)) return Error::VersionCode; return e.anyway ? Error::None : Error::Unknown;
    default: return Error::None;
    }
}
// The table's own word about a piece can't be talked away. What it does not know the running game may have said, but never of a head, eyes or a body
bool good_layer(const Table& t, const Entry& e) noexcept
{
    if (const Layer l = t.layer(e.kit); l.id) return l.part == e.part && e.slot == (l.many ? 0 : l.id);
    const Layer l = t.layer_named(e.slot);
    return l.id && l.part == e.part && !must_stay(e);
}
bool good_state(const Table& t, std::uint32_t kit, std::uint32_t state) noexcept
{
    const auto v = t.versions(kit);
    return std::find(v.begin(), v.end(), state) != v.end();
}
bool same_place(const Entry& a, const Entry& b) noexcept // only one of the two can be on
{
    if (a.kit == b.kit) return true;
    return a.part == b.part && !adds(a.part) && a.slot == b.slot && (!has_slot(a.part) || a.slot);
}
} // namespace

Picked entries(const Table& t, Who who, std::span<const Wanted> wanted) noexcept
{
    Picked r;
    const auto no = [&](Error e, std::uint32_t hash = 0, What what = What::None) { r.error = e; r.hash = hash; r.what = what; r.list.clear(); return std::move(r); };
    if (!t.ready() || wanted.empty() || wanted.size() > kMaxCustom) return no(Error::BadRequest);
    try {
        for (const Wanted& w : wanted) {
            if (!offered(who, w.part) || is_layer(w.part) || (w.slot && (w.part != Part::Piece || t.slot_name(*w.slot).empty()))) return no(Error::BadRequest);
            const Parsed p = parse(w.typed);
            if (!p.hash) return no(Error::HashBad);
            Entry e{w.part, p.hash, 0, 0, w.anyway};
            if (const Error x = check_one(t, who, e); x != Error::None) return no(x, p.hash, t.known(who, p.hash).what);
            e.anyway = t.verdict(who, w.part, p.hash) == Verdict::Unknown;
            if (w.part == Part::Piece) e.slot = t.piece_slot(p.hash, w.slot.value_or(0));
            if (w.state) {
                if (!good_state(t, p.hash, *w.state)) return no(Error::BadRequest);
                e.state = *w.state == swap::kBaseState ? 0 : *w.state;
            }
            for (const Entry& o : r.list) if (same_place(o, e)) return no(Error::BadRequest);
            r.list.push_back(e);
        }
    } catch (...) { return no(Error::NoMemory); }
    return r;
}

Error check_entries(const Table& t, Who who, std::span<const Entry> list, std::uint32_t* which) noexcept
{
    if (which) *which = 0;
    if (!t.ready() || list.empty() || list.size() > kMaxCustom) return Error::BadRequest;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Entry& e = list[i];
        if (which) *which = e.kit;
        if (!e.kit || !offered(who, e.part) || (e.part == Part::Piece ? t.piece_slot(e.kit, e.slot) != e.slot : is_layer(e.part) ? !good_layer(t, e) : e.slot != 0)) return Error::BadRequest;
        if (const Error x = check_one(t, who, e); x != Error::None) return x;
        if (e.state && !good_state(t, e.kit, e.state)) return Error::BadRequest;
        for (std::size_t k = 0; k < i; ++k) if (same_place(list[k], e)) return Error::BadRequest;
    }
    if (which) *which = 0;
    return Error::None;
}

Entry entry_from(const Check& c, std::uint32_t state) noexcept
{
    return {c.part, c.hash, c.part == Part::Piece ? c.slot : 0, state == swap::kBaseState ? 0 : state, c.verdict == Verdict::Unknown};
}
Entry piercing_entry(std::uint32_t state) noexcept { return {Part::Piece, kBodyPiercings, 0, state == swap::kBaseState ? 0 : state, false}; }
std::uint32_t piercing_now(const KitList& worn) noexcept
{
    for (Kit k : worn) if (k.id == kBodyPiercings) return k.state;
    return 0;
}

bool must_stay(const Entry& e) noexcept
{
    constexpr std::uint32_t whole[] = {0x378ad10c, 0xea24b45e, 0xf87ba513, 0x96edae5c, 0x3817131d, 0x44925bfd}; // heads, eyes, eye caps, teeth, upper and lower body
    return e.part == Part::Head || e.part == Part::Hair || (is_layer(e.part) && std::find(std::begin(whole), std::end(whole), e.slot) != std::end(whole));
}

bool add(std::vector<Entry>& list, const Entry& e) noexcept
{
    const auto left = static_cast<std::size_t>(std::count_if(list.begin(), list.end(), [&](const Entry& o) { return !same_place(o, e); }));
    if (left >= kMaxCustom) return false;
    try {
        list.reserve(list.size() + 1);
        std::erase_if(list, [&](const Entry& o) { return same_place(o, e); });
        list.push_back(e);
    } catch (...) { return false; }
    return true;
}
bool remember(std::vector<Remembered>& list, const Entry& e, bool bare) noexcept
{
    try {
        list.reserve(list.size() + 1);
        std::erase_if(list, [&](const Remembered& r) { return r.kit == e.kit; });
        list.push_back({e.kit, e.part, has_slot(e.part) ? e.slot : 0, bare && e.part == Part::Piece});
        if (list.size() > kMaxRemembered) list.erase(list.begin(), list.end() - static_cast<std::ptrdiff_t>(kMaxRemembered));
    } catch (...) { return false; }
    return true;
}

bool record(const Table& t, Who who, const KitList& kits, Custom custom, Earlier earlier, KitList& out) noexcept
{
    try {
        KitList l = kits;
        for (const Entry& e : custom) if (e.part < Part::Piece || (is_layer(e.part) && e.part != Part::WornLayer)) put(t, who, l, e, earlier, false);
        out = std::move(l);
    } catch (...) { return false; }
    return true;
}

bool worn(const Table& t, Who who, const KitList& kits, Custom custom, Earlier earlier, bool bare, KitList& out) noexcept
{
    try {
        KitList l = kits;
        if (bare) std::erase_if(l, [&](Kit k) {
            if (!t.is_clothing(who, k.id) || std::any_of(custom.begin(), custom.end(), [&](const Entry& e) { return e.kit == k.id; })) return false;
            return std::any_of(custom.begin(), custom.end(), [&](const Entry& e) { return t.clears(e, t.item_slot(who, k.id)); });
        });
        for (const Entry& e : custom) if (goes_on_worn(who, e.part)) put(t, who, l, e, earlier, true);
        out = std::move(l);
    } catch (...) { return false; }
    return true;
}

bool face_ok(const Table& t, Who who, const KitList& kits) noexcept { return std::any_of(kits.begin(), kits.end(), [&](Kit k) { return t.is_head(who, k.id); }); }

bool hashes_out(const Table& t, const KitList& kits, Earlier earlier, const KitList& look, int parts, bool own_look, bool worn, KitList& out) noexcept
{
    try {
        KitList l = kits;
        std::erase_if(l, [&](Kit k) {
            const Remembered* r = earlier_of(earlier, k.id);
            if (!r || holds(look, k.id)) return false;
            if (r->part == Part::Piece || r->part == Part::WornLayer) return worn && own_look;
            const int g = static_cast<int>(group_of(t, r->kit, r->part, r->slot));
            return g > 0 && (parts >> (g - 1) & 1) != 0; // swap::Parts: face 1, hair 2, body 4
        });
        out = std::move(l);
    } catch (...) { return false; }
    return true;
}

std::vector<swap::CustomHash> for_swap(const Table& t, Earlier earlier)
{
    std::vector<swap::CustomHash> l;
    for (const Remembered& r : earlier) {
        const int g = static_cast<int>(group_of(t, r.kit, r.part, r.slot)); // face 1, hair 2, body 3; clothes have none
        l.push_back({r.kit, g > 0 ? 1 << (g - 1) : 0});
    }
    return l;
}
std::vector<Remembered> still_on(const swap::State& after, Earlier earlier)
{
    std::vector<Remembered> l;
    for (const Remembered& r : earlier)
        if (std::any_of(after.records.begin(), after.records.end(), [&](const swap::Record& x) { return !x.readable || holds(x.kits, r.kit); })) l.push_back(r); // unreadable: it may be in there
    return l;
}

bool take_out(const Table& t, Who who, const KitList& kits, const KitList* original, Earlier off, Earlier all, bool worn, KitList& out) noexcept
{
    try {
        KitList l = kits;
        std::erase_if(l, [&](Kit k) { return earlier_of(off, k.id) != nullptr; });
        if (!original) { out = std::move(l); return true; }
        const KitList left = l;
        // the player put something on this part, or this slot, after the hash: then what was there before stays away
        const auto newer = [&](auto&& is) { return std::any_of(left.begin(), left.end(), [&](Kit k) { return !holds(*original, k.id) && is(k.id); }); };
        const auto comes_back = [&](std::uint32_t k) {
            if (holds(left, k)) return false;
            for (const Remembered& r : off) {
                if (!holds(kits, r.kit) && !(worn && t.is_own(who, r.kit))) continue; // it was not in this outfit
                if (r.kit == k) return true;                                          // it was there before, in another version
                if (is_layer(r.part)) {
                    if (in_layer(t, k, r.slot, all) && !newer([&](std::uint32_t n) { return in_layer(t, n, r.slot, all); })) return true;
                } else if (r.part < Part::Piece && !adds(r.part)) {
                    if ((t.fits(who, k, r.part) || fits(t, who, k, r.part, all)) && !newer([&](std::uint32_t n) { return fits(t, who, n, r.part, all); })) return true;
                } else if (r.part == Part::Piece) {
                    // by the same rules it went away: its slot (for an earlier hash the one the player picked), or "own clothes off"
                    const bool replaced = takes_slot(t, who, k, r.slot, all);
                    const std::uint32_t slot = replaced ? r.slot : t.item_slot(who, k);
                    if (!slot || newer([&](std::uint32_t n) { return takes_slot(t, who, n, slot, all); })) continue;
                    if (replaced || (r.bare && t.is_clothing(who, k) && t.clears({Part::Piece, r.kit, r.slot}, slot))) return true;
                }
            }
            return false;
        };
        std::size_t at = 0; // right behind the last piece of the old list that is there
        bool any = false;
        for (std::size_t i = 0; i < original->size(); ++i) {
            const Kit k = (*original)[i];
            if (comes_back(k.id)) {
                if (!any) { // nothing before it is there: it goes before the next one that is
                    at = l.size();
                    for (std::size_t j = i + 1; j < original->size() && at == l.size(); ++j)
                        at = static_cast<std::size_t>(std::find_if(l.begin(), l.end(), [&](Kit x) { return x.id == (*original)[j].id; }) - l.begin());
                }
                l.insert(l.begin() + static_cast<std::ptrdiff_t>(at), k);
                ++at; any = true;
            } else if (const auto here = std::find_if(l.begin(), l.end(), [&](Kit x) { return x.id == k.id; }); here != l.end()) {
                at = static_cast<std::size_t>(here - l.begin()) + 1; any = true;
            }
        }
        out = std::move(l);
    } catch (...) { return false; }
    return true;
}

} // namespace ace::hash
