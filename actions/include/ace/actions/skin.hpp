// Which skin belongs to a head, and which body pieces are the same body in that skin. Lists only: knows no game and changes nothing.
// The data: catalog/evidence/skin/make_skin.py. A body piece is a shape, a relief (muscles and folds) and a skin picture; the picture gives the tone.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

namespace ace::actions::skin {

enum class Fit : std::uint8_t {
    None,       // there is no such piece
    Already,    // the piece that is on has this tone
    Same,       // the same shape and relief in another color
    Relief,     // the same shape, but the muscles are drawn a little differently
    Near,       // not in this tone: the nearest one
};
struct Body { bool known = false, lower = false, jason = false; int shape = 0, tone = 0, set = 0; }; // tone 0: not known. set: of the skin pictures of that tone
struct Head { int tone = 0; bool own = false; };                                             // own: Lucia's or Jason's own face
struct Halves { std::uint32_t upper = 0, lower = 0; bool operator==(const Halves&) const = default; }; // 0: this half is not asked for
struct Choice { Fit fit = Fit::None; Halves kits; };

Head head(std::uint32_t kit);
Body body(std::uint32_t kit);
// The body that takes the place of `now`, in this tone. Both halves are chosen together, so that their skin pictures belong together.
// A half that has the tone already stays. usable: can it be loaded
Choice in_tone(Halves now, int tone, bool own, const std::function<bool(std::uint32_t)>& usable);
// The same with the nearest tone when there is none in the tone of the head
Choice choose(Halves now, Head head, const std::function<bool(std::uint32_t)>& usable);
std::vector<int> near_tones(int tone);
// Two bodies on one person: all pairs of an upper and a lower half, the one to start from first
std::vector<Halves> pairs(const std::vector<std::uint32_t>& upper, const std::vector<std::uint32_t>& lower);

} // namespace ace::actions::skin
