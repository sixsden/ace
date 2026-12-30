// How the lists of a piece and of its templates come together: the one rule for normal clothes (whole.cpp) and for pieces with a new look (copier.cpp).
// Links, hide masks and 7e43b9a9 from the nearest one that is not empty, extra textures too, state tags from all.
#pragma once
#include "tables.hpp"

namespace ace::maker {
struct Gain { int masks = 0, links = 0, other = 0, left_out = 0; bool any() const { return masks || links || other; } }; // versions that got something
const Version* version(const Piece& p, uint32_t id); // nullptr: it has no such version
bool odd(const std::vector<Extra>& l);               // extra textures of a kind Ace doesn't know, so it can't copy them
// What the game finds for one version when it asks the pieces from[at], from[at + 1]... false: a list is not in the order the game needs
bool complete(Version& v, const std::vector<Piece>& from, std::size_t at, bool own, Gain& added);
} // namespace ace::maker
