// The real lists, and the way back from what the menu shows to what it means. For connect_lists.cpp and for Actions.
//
//   if (const Lists* lists = lists_if_loaded())             // script tick: never waits
//       if (const auto thing = lists->meaning(item_id)) {
//           thing->who;                                     // whose list it was picked from
//           if (thing->person) ... thing->person->id        // swap::Request::person
//           else ... thing->piece.id, versions_of(thing->piece), lists->index.carrier(thing->row, 0)
//       }
#pragma once

#include "model.hpp"
#include "pattern_desk.hpp"

#include "ace/actions/pieces.hpp"
#include "items.hpp"

#include <atomic>

namespace ace {

constexpr swap::Who to_swap(Who who) { return who == Who::lucia ? swap::Who::Lucia : swap::Who::Jason; }
constexpr Who from_swap(swap::Who who) { return who == swap::Who::Lucia ? Who::lucia : Who::jason; }
constexpr hash::Part to_hash(HashPart part) { return static_cast<hash::Part>(part); }
constexpr HashPart from_hash(hash::Part part) { return static_cast<HashPart>(part); }
static_assert(to_hash(HashPart::face) == hash::Part::Head && to_hash(HashPart::hair_colour) == hash::Part::HairColour && to_hash(HashPart::beard) == hash::Part::Beard &&
              to_hash(HashPart::make_up) == hash::Part::Overlay && to_hash(HashPart::clothing) == hash::Part::Piece && to_hash(HashPart::none) == hash::Part::None);
// What hash::Order wants for a pick the menu sent. The hash library checks it once more.
constexpr hash::Entry to_entry(const HashPick& p) { return {to_hash(p.part), p.hash, p.slot, p.version == swap::kBaseState ? 0 : p.version, p.anyway}; }

// An ItemId says all of it: the piece or the person, and from whose list. It stays the same when the lists are made again.
//   bits 0-31  the piece's id, or the joaat hash of swap::Person::id
//   bit 32     Lucia's list      bit 33  a person      bit 34  always set
ItemId item_id(Who who, std::uint32_t piece);
ItemId item_id(const swap::Person& person);

// The versions in the menu's order: the base version first when the piece has one. The menu's Choice::id is one of these.
std::vector<std::uint32_t> versions_of(const items::Item& piece);

struct Meaning {
    Who who = Who::jason;
    std::uint32_t row = 0;                  // of the piece, for items::Index
    items::Item piece;                      // id 0 for a person
    const swap::Person* person = nullptr;
};
struct Lists {
    items::Index index;                     // ace-items.bin
    hash::Table table;                      // ace-hash.bin
    std::string index_problem, table_problem; // a sentence for the player, empty when the file is fine
    std::optional<Meaning> meaning(ItemId id) const; // empty: not a number the menu can have shown
};
const Lists& load_lists(const std::filesystem::path& folder); // reads both files the first time, about 15 to 35 ms
const Lists* lists_if_loaded();                               // null until then. Any thread
// Who knows what the pieces Ace has made itself were made from. Both lists answer for such a piece with its original. Null: nobody yet
extern std::atomic<const PatternDesk*> made_by;

// The letter picture for one of the catalog's kinds, also for those no page lists. An unknown kind: the picture for unknown things
const char* shape_of(std::string_view kind);

// Takes the wearer out of a name: "Hat (worn by Dunk) #2" becomes "Hat #2", and "Worn by Dunk" is returned
std::string take_wearer(std::string& name);

// The custom hash page. `lists.table` has to be ready.
HashPage hash_page(const Lists& lists);
HashAnswer check_hash(const Lists& lists, const HashQuestion& question);
ByHash by_hash(const Lists& lists, Who who, std::uint32_t piece); // what somebody can do with the bare hash
// Those the page Custom hash offers, in the order of the cards: "version 2 of 3" is the same one everywhere
std::vector<std::uint32_t> versions_of(const Lists& lists, std::uint32_t piece);
// What the lists promise about a piece, and the sentence for it. Only for a character the catalog gives the piece to:
// one of Lucia's own pieces is only proven to stay on Lucia, and the catalog has it for her alone.
struct Promise { Saves saves = Saves::untested; std::string says; std::string placed{}, shirt{}; }; // placed: see Item. shirt: Item::note_shirt
Promise promise(const items::Item& piece);
// The same for what is put on: a hat, glasses or headphones are on the person only, use no place, and come off at every load
Promise promise(const Lists& lists, const items::Item& piece);
bool comes_off(const Lists& lists, std::uint32_t piece); // such a piece

} // namespace ace
