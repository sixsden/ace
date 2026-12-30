// What the maker has to know from the item list and the hash table: who may get a new look, and who wears it. No natives.
#pragma once
#include "ace/actions/pieces.hpp"
#include "ace/maker/maker.hpp"
#include "ace/maker/whole.hpp"

namespace ace::maker {
// Fills in refuse, of_the_game, wearers and originals. table, index and pieces have to be ready and outlive the maker. `lender` and `wait`
// are left to the menu: the list of palettes and the Session are there
// covers: may this pattern go on this underwear, bra or swimsuit? Only the pattern list knows which patterns may be see-through:
//   [&](uint32_t piece, uint32_t pattern) { return list.fit(piece, pattern).no == patterns::No::fine; }
// Without it underwear gets no pattern at all. Whoever calls the maker (a page, a typed number, a shared code) comes through here
using Covers = std::function<bool(uint32_t piece, uint32_t pattern)>;
Options options(const hash::Table& table, const items::Index& index, const actions::Pieces& pieces, Covers covers);
std::string refuse(const hash::Table& table, const items::Index& index, Who who, const Choice& c, const Covers& covers); // why this piece gets no new look. Empty: it may
// For complete_clothes (whole.hpp): normal clothes of the item list, under their own number. Not what the game moves between places by itself, no pieces
// Ace made, nothing of a child, no hair, heads or bodies. table and index have to outlive it
WholeCopies::Options whole_options(const hash::Table& table, const items::Index& index, std::function<void(const std::string&)> log);
bool is_underwear(const items::Item& i); // it has to cover: the three kinds of the item list
} // namespace ace::maker
