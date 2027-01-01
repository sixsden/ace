// The rules by which a look goes into a list of pieces: SaveGarage 1.69.1's charlooks.reskin, worn_for and helpers, on
// plain lists. swap/test/diff_test.py holds it to the original.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0.
#include "tables.hpp"
#include <algorithm>
#include <atomic>

namespace ace::swap::detail {
namespace {
constexpr uint32_t kVickiSkin = 0xc4a50ff5; // Vicki brings her own upper-body skin: Lucia's goes
constexpr Kit kNone{};
std::atomic<MadeEyes> made_is{nullptr};
std::atomic<const void*> made_of{nullptr};

bool one_of(Role r, std::initializer_list<Role> list) { return std::find(list.begin(), list.end(), r) != list.end(); }
bool keep_role(Role r) { return one_of(r, {Role::Overlay, Role::EyeCaps, Role::Teeth, Role::Decal, Role::Tattoo}); }
bool skin_role(Role r) { return one_of(r, {Role::Hands, Role::Feet, Role::Complexion, Role::Overlay, Role::SkinSet}); }
bool skin_only(Role r) { return skin_role(r) && !keep_role(r); }
bool barber_kind(Who w, Kind k) { return w == Who::Jason && (k == Kind::Colour || k == Kind::BeardColour || k == Kind::Shade); }

int part_of(Group g) { return g == Group::None ? 0 : 1 << (static_cast<int>(g) - 1); }
int look_part(uint32_t kit, const Look& p) { return keeps(kit, p) ? 0 : part_of(group_of(p.who, kit)); }
bool style_flag(Who w, uint32_t kit) { return flag(kit, of(w, kStyleL)); }
bool style_kit(Who w, uint32_t kit) { return flag(kit, of(w, kStyleKitL)); }
bool brings_style(const Look& p) { return std::any_of(p.group[1].begin(), p.group[1].end(), [&](Kit k) { return style_flag(p.who, k.id); }); }

// a catalogue piece of this character on one of these slots (a necklace where the look puts a chain)
bool on_slot(Who w, uint32_t kit, uint32_t slots) { const auto& r = row(kit); return r.slot && (slots >> r.slot & 1) && (r.flags & of(w, kForL)); }

// the group a look's piece is in: this look's own lists, 0 when it has none
int part_in(const Look& p, uint32_t kit)
{
    for (int g = 2; g >= 0; --g) if (has(p.group[g], kit)) return 1 << g;
    return 0;
}
} // namespace

void set_eyes(MadeEyes is, const void* of) noexcept
{
    made_is.store(nullptr, std::memory_order_release);
    made_of.store(of, std::memory_order_relaxed);
    made_is.store(is, std::memory_order_release);
}
bool has(const KitList& list, uint32_t kit) { return std::any_of(list.begin(), list.end(), [&](Kit k) { return k.id == kit; }); }
bool Look::in(uint32_t kit) const { return detail::has(group[0], kit) || detail::has(group[1], kit) || detail::has(group[2], kit); }
bool is_piercing(uint32_t kit) { return flag(kit, kPiercing); }
bool is_head(Who w, uint32_t kit) { const Role r = role_of(w, kit); return r == Role::Head || r == Role::Eyes; }

KitRow row(uint32_t kit)
{
    const auto* e = std::end(kKits);
    const auto* i = std::lower_bound(std::begin(kKits), e, kit, [](const KitRow& r, uint32_t k) { return r.id < k; });
    if (i != e && i->id == kit) return *i;
    const MadeEyes made = made_is.load(std::memory_order_acquire);
    const void* of = made_of.load(std::memory_order_relaxed);
    if (!kit || !made || !of || !made(of, kit)) return {};
    constexpr auto face = static_cast<uint8_t>(Group::Face);
    KitRow eyes{kit, kHasDef | kWorn};
    eyes.role = static_cast<uint8_t>(Role::Eyes); // nobody's own: they need a place, and go with the face
    eyes.group[0] = eyes.group[1] = eyes.preset_group = face;
    return eyes;
}
Kit unpack(uint32_t v) { return {kKits[v >> 8].id, kStates[v & 0xff]}; }

Look look_of(const Person& p)
{
    Look l{p.who, p.id, p.flags};
    l.group[0] = kits(p.face); l.group[1] = kits(p.hair); l.group[2] = kits(p.body);
    l.outfit = kits(p.outfit); l.worn = kits(p.worn); l.pieces = kits(p.pieces);
    if (p.piece_slot) l.piece_slots = 1u << p.piece_slot;
    return l;
}

Look with_own_skin(Look p)
{
    auto strip = [&](KitList& l) { std::erase_if(l, [&](Kit k) { return skin_role(role_of(p.who, k.id)); }); };
    for (auto& g : p.group) strip(g);
    strip(p.worn);
    p.own_skin = true;
    return p;
}

bool keeps(uint32_t kit, const Look& p)
{
    const Who w = p.who;
    const Role mine = own(w, kit);
    const bool dropped = kit == kVickiSkin && !p.own_skin && w == Who::Lucia && p.id == "vicki";
    if (p.has(kPConfirmed)) return ((flag(kit, kKeepConfirmed) || keep_role(mine)) && !dropped) || (p.own_skin && skin_role(mine));
    if (p.has(kPKeepsNothing) || p.in(kit)) return false;
    auto brings = [&](Role r) { for (auto& g : p.group) for (Kit k : g) if (role_of(w, k.id) == r) return true; return false; };
    if (skin_role(mine) && p.own_skin) return true;
    if (mine == Role::Complexion || mine == Role::EyeCaps || mine == Role::Teeth) return !brings(mine);
    if ((keep_role(mine) || flag(kit, of(w, kKeepL))) && !dropped) return true;
    const Kind k = kind(w, kit);
    if (!barber_kind(w, k)) return false;
    const bool beard = k == Kind::BeardColour || k == Kind::Shade; // the two count as one
    for (auto& g : p.group) for (Kit x : g) {
        const Kind b = kind(w, x.id);
        if (b == k || (beard && (b == Kind::BeardColour || b == Kind::Shade))) return false;
    }
    return true;
}

KitList record_rule(const KitList& in, const Look& p, int parts)
{
    const Who w = p.who;
    parts &= kFace | kHair | kBody;
    bool had_role[32]{};
    for (Kit k : in) if (!flag(k.id, of(w, kKeepL))) had_role[static_cast<int>(own(w, k.id))] = true;
    struct Item { Kit kit; bool brought; };
    std::vector<Item> out;
    int placed = 0;
    for (Kit k : in) {
        if ((parts & kFace) && !p.has(kPKeepsNothing) && is_piercing(k.id)) continue;
        const int whole = part_of(group_of(w, k.id)), part = look_part(k.id, p);
        const bool out_goes = (part & parts) != 0;
        // "keep own skin": the player's own hands, feet and complexion stay and still mark where the group goes
        const bool stays = !part && p.own_skin && skin_only(own(w, k.id)) && !flag(k.id, of(w, kKeepL)) && (whole & parts);
        if ((out_goes || stays) && !(placed & whole)) {
            placed |= whole;
            const int g = whole == kFace ? 0 : whole == kHair ? 1 : 2;
            for (Kit x : p.group[g]) out.push_back({x, true});
            if (p.own_skin) { // give skin back that an earlier look took out
                const Person& o = own_look(w);
                // by role in the order the roles first appear, as the original
                std::vector<Role> roles;
                const KitList mine = kits(g == 0 ? o.face : g == 1 ? o.hair : o.body);
                auto fits = [&](Kit x) { return skin_only(own(w, x.id)) && !flag(x.id, of(w, kKeepL)); };
                for (Kit x : mine) if (fits(x) && std::find(roles.begin(), roles.end(), own(w, x.id)) == roles.end()) roles.push_back(own(w, x.id));
                for (Role r : roles) if (!had_role[static_cast<int>(r)])
                    for (Kit x : mine) if (fits(x) && own(w, x.id) == r) out.push_back({{x.id, kBaseState}, false});
            }
        }
        if (!out_goes) out.push_back({k, false});
    }
    bool brought[16]{};
    for (auto& i : out) if (i.brought) brought[static_cast<int>(kind(w, i.kit.id))] = true;
    KitList r;
    for (auto& i : out) {
        const Kind k = kind(w, i.kit.id);
        const bool single = k == Kind::Style || k == Kind::Colour || k == Kind::Beard; // only one of each
        if (i.brought || !single || !brought[static_cast<int>(k)] || group_of(w, i.kit.id) == Group::None) r.push_back(i.kit);
    }
    return r;
}

KitList worn_rule(const KitList& in, const Look& p, int parts)
{
    const Who w = p.who;
    const int gs = parts & (kFace | kHair | kBody);
    const bool pierce = (gs & kFace) && !p.has(kPKeepsNothing);
    auto preset_part = [](uint32_t kit) { return part_of(static_cast<Group>(row(kit).preset_group)); };
    if (p.has(kPWholeSave)) { // a look out of a working save, with its clothes
        KitList out;
        for (Kit k : in) {
            const int part = look_part(k.id, p);
            if ((part & gs) || flag(k.id, kPiece) || (pierce && flag(k.id, kShopPiercing)) || ((parts & kClothes) && !part)) continue;
            out.push_back(k);
        }
        const KitList had = out;
        for (Kit k : p.worn) {
            if (has(had, k.id)) continue;
            if (has(p.outfit, k.id) ? (parts & kClothes) != 0 : ((p.has(kPCommunity) ? part_in(p, k.id) : preset_part(k.id)) & gs) != 0) out.push_back(k);
        }
        return out;
    }
    KitList put;
    for (Kit k : p.worn) if (part_in(p, k.id) & gs) put.push_back(k);
    const KitList pieces = parts & kClothes ? p.pieces : KitList{};
    const uint32_t slots = pieces.empty() ? 0 : p.piece_slots;
    auto finish = [&](KitList l) {
        std::erase_if(l, [&](Kit k) { return flag(k.id, kPiece) || on_slot(w, k.id, slots); });
        for (Kit k : put) if (!has(l, k.id)) l.push_back(k);
        l.insert(l.end(), pieces.begin(), pieces.end());
        return l;
    };
    if (std::any_of(in.begin(), in.end(), [&](Kit k) { return is_head(w, k.id) && !flag(k.id, kWorn); })) { // the player's own head is worn
        KitList l = record_rule(in, p, gs);
        std::erase_if(l, [&](Kit k) { return has(put, k.id); });
        l = finish(std::move(l));
        // SaveGarage stops here and refuses the result: the player's own brows, lashes and the like are still in it, next
        // to the person's. With the own head gone the ordinary rule below takes them out.
        const bool own_head = std::any_of(l.begin(), l.end(), [&](Kit k) { return is_head(w, k.id) && !flag(k.id, kWorn); });
        return p.id == "own" || own_head ? l : worn_rule(l, p, parts);
    }
    const bool new_style = (gs & kHair) && brings_style(p);
    auto brings = [&](Role r) { return std::any_of(p.group[0].begin(), p.group[0].end(), [&](Kit k) { return own(w, k.id) == Role::None && any_role(k.id) == r; }); };
    KitList out;
    for (Kit k : in) {
        const bool other = flag(k.id, kWorn) || (flag(k.id, kPreset) && own(w, k.id) == Role::None);
        if (other && (preset_part(k.id) & gs) && (has(put, k.id) || !p.in(k.id))) continue; // an earlier look's, or ours (goes to the end)
        const Role groom = grooming(w, k.id);
        if ((gs & kFace) && p.id != "own" && !has(p.worn, k.id) && groom != Role::None && (w == Who::Jason || brings(groom))) continue;
        if (pierce && flag(k.id, kShopPiercing)) continue;
        if (new_style && style_kit(w, k.id) && !(style_flag(w, k.id) && has(p.group[1], k.id))) continue;
        out.push_back(k);
    }
    return finish(std::move(out));
}

// clothes of a person beside any look (charlookshash.worn with npcoutfits.bare)
KitList wear_rule(const KitList& in, Who w, std::span<const WearPiece> set, bool bare)
{
    KitList out = in;
    if (bare) {
        uint32_t gone = 0;
        for (auto& e : set) gone |= kAreaSlots[e.area];
        std::erase_if(out, [&](Kit k) {
            if (std::any_of(set.begin(), set.end(), [&](const WearPiece& e) { return unpack(e.kit).id == k.id; })) return false;
            return flag(k.id, kClothing) && on_slot(w, k.id, gone);
        });
    }
    for (auto& e : set) {
        const Kit kit = unpack(e.kit);
        std::size_t place = out.size(), i = 0;
        bool found = false;
        KitList rest;
        for (Kit k : out) {
            if (k.id != kit.id && e.slot && on_slot(w, k.id, 1u << e.slot)) { if (!found) { place = i; found = true; } }
            else rest.push_back(k);
            ++i;
        }
        if (!found) place = rest.size();
        if (has(rest, kit.id) || own(w, kit.id) != Role::None) { // already worn: only another version of it
            if (kit.state != kBaseState) for (Kit& k : rest) if (k.id == kit.id) k.state = kit.state;
        } else rest.insert(rest.begin() + static_cast<std::ptrdiff_t>(place), kit);
        out = std::move(rest);
    }
    return out;
}

bool cuts_hair_row(const Look& p, int parts)
{
    if (!(parts & kHair) || p.id == "own") return false;
    if (p.has(kPRecipe)) return true;
    if (p.who == Who::Lucia) return brings_style(p);
    if (p.has(kPWholeSave) || p.has(kPKeepsNothing)) return false;
    return brings_style(p);
}

} // namespace ace::swap::detail
