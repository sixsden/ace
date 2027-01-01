// The generated tables and the look-ups on them. Internal to ace::swap.
#pragma once
#include "ace/swap/swap.hpp"

namespace ace::swap::detail {

struct KitRow {
    uint32_t id, flags;
    uint8_t own[2], role, group[2], preset_group, kind[2], grooming[2], slot; // [0] for Lucia, [1] for Jason
};
struct WearPiece { uint32_t kit; uint8_t slot, area; };
struct WearRow { const char* name; uint32_t first, count; int missing; };
struct RecipeRow { uint32_t record; ListRef kits; };
#include "../src/people_data.inc"
#include "../src/wearers_data.inc"
#include "../src/sunburn_data.inc"

enum class Kind : uint8_t { None, Style, Colour, Beard, BeardColour, Shade, Brows, Lashes, OtherColour };

void set_eyes(MadeEyes is, const void* of) noexcept;
KitRow row(uint32_t kit); // an all-zero row for a piece the data does not know
inline int at(Who w) { return static_cast<int>(w); }
inline bool flag(uint32_t kit, uint32_t f) { return (row(kit).flags & f) != 0; }
inline uint32_t of(Who w, uint32_t lucia_flag) { return w == Who::Lucia ? lucia_flag : lucia_flag << 1; } // the ..J flag follows ..L
inline Role own(Who w, uint32_t kit) { return static_cast<Role>(row(kit).own[at(w)]); }
inline Role any_role(uint32_t kit) { return static_cast<Role>(row(kit).role); }
inline Kind kind(Who w, uint32_t kit) { return static_cast<Kind>(row(kit).kind[at(w)]); }
inline Role grooming(Who w, uint32_t kit) { return static_cast<Role>(row(kit).grooming[at(w)]); }
Kit unpack(uint32_t packed);
inline const std::string kHaircutOff = "The barber's haircut comes off, or the game would put it back over this hair. Undo brings it back.";

// A person as the rules use one: whole lists, after the options were applied
struct Look {
    Who who; std::string_view id; uint32_t flags = 0;
    KitList group[3], outfit, worn, pieces;       // group: face, hair, body
    uint32_t piece_slots = 0;                     // bit per slot of kSlots
    bool own_skin = false;
    bool has(PersonFlag f) const { return (flags & f) != 0; }
    bool in(uint32_t kit) const;                  // in one of the three groups
};
Look look_of(const Person& p);
Look with_own_skin(Look p);
bool keeps(uint32_t kit, const Look& p);          // the player's piece stays although its part is ticked
KitList record_rule(const KitList& kits, const Look& p, int parts);
KitList worn_rule(const KitList& kits, const Look& p, int parts);
KitList wear_rule(const KitList& kits, Who who, std::span<const WearPiece> set, bool bare);
bool cuts_hair_row(const Look& p, int parts);
bool is_piercing(uint32_t kit);
bool is_head(Who w, uint32_t kit);
bool has(const KitList& list, uint32_t kit);

} // namespace ace::swap::detail
