// Shared by the parts of ace::share: what SaveGarage knows about garments (generated/garments.inc), and the places.
#pragma once
#include "ace/share/share.hpp"
#include <algorithm>
#include <set>

namespace ace::share::detail {

// one bit a line of generated/garments.inc: the same names and order as BITS in tools/make_tables.py
enum Bit : std::uint32_t {
    kClothesL = 1, kClothesJ = 2,           // npcdress.is_clothes: comes off for another outfit, goes into a code
    kLookL = 4, kLookJ = 8,                 // npcdress.is_piece: a piece of somebody's look, stays on
    kHidesL = 0x10, kHidesJ = 0x20,         // equip.HIDES: a console hid the whole outfit
    kOtherL = 0x40, kOtherJ = 0x80,         // made for the other body
    kNewL = 0x100, kNewJ = 0x200,           // the game never gave it to this character
    kDropped = 0x400, kHidesAny = 0x800, kNotShown = 0x1000,
    kTights = 0x2000, kUndies = 0x4000,     // the one pair that shares a slot
    kItemL = 0x8000, kItemJ = 0x10000,      // in the item list of this character
    kKeptL = 0x20000, kKeptJ = 0x40000,     // stays on under new clothes (Kodak's chain)
};
constexpr std::uint32_t of(Who w, std::uint32_t lucia) noexcept { return w == Who::Lucia ? lucia : lucia << 1; }

struct Garment { std::uint32_t id = 0, bits = 0; std::uint8_t slot = 0, item_slot = 0; };
Garment garment(std::uint32_t kit) noexcept;                                // id 0: not in the table
std::uint32_t slot_of(const Garment& g) noexcept;                           // the wardrobe slot, 0 = none known
std::uint32_t item_slot_of(const Garment& g) noexcept;                      // only the slots stays_on asks for
bool known_state(Who who, std::uint32_t state) noexcept;                    // the game writes this version on somebody
bool seen_worn(Who who, Kit kit) noexcept;                                  // a console kept exactly this
// SaveGarage's kept_pieces for one worn piece: none of the new clothes takes its slot
bool stays_on(Who who, std::uint32_t kit, std::span<const std::uint32_t> taken_slots) noexcept;

enum class Kind : std::uint8_t { Clothes, NotClothes, Unknown };
items::Item item_of(const items::Index* catalog, std::uint32_t kit) noexcept; // id 0: not in the list
Kind kind_of(const Lists& lists, Who who, std::uint32_t kit, hash::Earlier kept) noexcept;

inline bool holds(const KitList& l, std::uint32_t kit) noexcept { return std::any_of(l.begin(), l.end(), [&](Kit k) { return k.id == kit; }); }
inline bool holds(std::span<const std::uint32_t> l, std::uint32_t kit) noexcept { return kit && std::find(l.begin(), l.end(), kit) != l.end(); }
constexpr const char* name_of(Who w) noexcept { return w == Who::Lucia ? "Lucia" : "Jason"; }
inline std::string count(int n, const char* one, const char* many) { return std::to_string(n) + ' ' + (n == 1 ? one : many); }

// Fills in everything of a change but `before`, `after.records`, `after.active` and `after.last`, which have to be set.
// wants: pieces that do not survive a load without a place, the most important first. The new ones have to be held too.
void finish(Change& c, std::span<const std::uint32_t> wants, hash::Earlier kept);

inline constexpr std::string_view kNoMemory = "Not enough memory. Nothing was changed.";
inline constexpr std::string_view kUnreadable = "One of the outfits can't be read. Nothing was changed.";
inline constexpr std::string_view kNoList = "The hash list did not load. Reinstall Ace.";
inline constexpr std::string_view kNoFace = "There is no face in this save's outfits, so Ace can't change them.";
inline constexpr std::string_view kOn = "This is already on.";

} // namespace ace::share::detail
