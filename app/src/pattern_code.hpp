// Ace's own code for one piece with another pattern or color. A SaveGarage outfit code only holds the numbers of pieces, and the number of
// a piece Ace has made means nothing on another PC. This one holds what it is made from.
//
//   ACE-LOOK-1-P-858EAA22-F5DC2C7D-<check>             piece, pattern
//   ACE-LOOK-1-C-3EB23070-05317603-9C9C9C-<check>      piece, palette, its three numbers
//
// <check> is the number the made piece gets (maker::id_of), so one wrong letter is always noticed. Reading only says that the text is whole.
// If the piece may have this look is another question: PatternDesk::why_not.
#pragma once

#include "pattern_desk.hpp"

namespace ace {

std::string write_look_code(const NewLook& look); // empty: the look makes no sense
struct LookCode {
    bool ours = false;       // it begins like one of these: nobody else has to look at it
    NewLook look;            // any(): the code is good
    std::string problem;     // else why not, for the player
};
LookCode read_look_code(std::string_view pasted);

} // namespace ace
