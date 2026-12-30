// What the pattern maker needs from the game beyond ace::live: where two more tables are, and one call, the game's own
// "add this piece" step (03E4AE00 in build 1.0.2.1). The real one is vise_engine.hpp, the tests put a pretend game here.
// Script tick only. Seen in the real game: a new piece from here is in the list, whole, and shows.
//
// What the program file says about the add step (build 1.0.2.1):
// - bool(const piece*), one argument in rcx. The answer is "the id is not 0", NOT "it was added": a piece with the tag
//   a752f342 gets a yes and is not added. So Ace refuses such pieces, and always asks the list afterwards.
// - The list gets a full copy with memory of its own (03E4A090 -> 05449DE0 -> 0544A0E0). The save loader calls the step with
//   a copy it frees right after (027CBDA0). So the entry does not point into the place.
// - A known id: only its count of users goes up. The first content stays.
// - So what it is given only has to live during the call: whole_copies in maker.hpp hands it a piece in Ace's own memory, the way the save
//   loader hands it a copy of its own. That way is Untested in the real game.
// - It then does the same for the template, the template's template and so on.
// - Locks: room (0026A9E0), adding (03E4A090) and letting go (03E4A410) each take 098D4618 for themselves and give it back.
//   The lock belongs to a thread (GetCurrentThreadId) and may be taken twice by the same one. The script lock 0AAD44E0 is
//   not taken here; the native that registers a piece takes it (03E8ED30).
// - Callers: the native that registers a piece (027CB3E0, script thread) and the save loader (027CBDA0). The native refuses a
//   piece that is not in the list yet, so from the script tick the game itself only ever counts a known piece up. A NEW piece from
//   the script tick is something the game does not do in the code we have read: new ones come from the loaders (027A35B0,
//   040C80A0, 027CBDA0). The lock is the same one, and no order of locks was found that could hang. Only step B2 can answer it.
// - Emptying a place (027CBFE0 -> 03E4AF40) lets go once of the id and the templates that stand in the place AT THAT MOMENT.
//   After the id was changed that is the new piece. The original keeps one user too many until the game is closed.
#pragma once
#include <cstdint>
#include <string>

namespace ace::maker {

struct Addresses { // the game's own variables
    uint64_t pieces = 0;   // pointer to the lists of loaded pieces      +0AB566C0
    uint64_t lock = 0;     // held while those lists change              +098D4618
    uint64_t patterns = 0; // pointer to the object with the patterns    +08D47538
    // what the first 8 bytes of an "extra file" (b70a22c1) say about its kind. The copy code (00A02380) knows more kinds than these two
    uint64_t one_value = 0; // 0x10 bytes: 8 bytes at +8                 +0655B780
    uint64_t a_list = 0;    // 0x20 bytes: a byte at +8, 8 bytes each behind the pointer at +10, their number at +18   +0655B820
    bool all() const { return pieces && lock && patterns; }
};
enum class Added : uint8_t {
    Yes,     // the call came back and said yes. That alone proves nothing: look into the list
    No,      // the call came back and said no: there was no id in the place
    Refused, // not called: the code is not what it should be, or an earlier call went wrong
    Fault    // an error inside the call. It may have left the game's lock taken. Never called again in this session
};

class Engine {
public:
    virtual ~Engine() = default;
    virtual const Addresses& addresses() const = 0;     // all 0: not found
    virtual bool ready() = 0;                           // may add() be called? Looks at the code again
    virtual Added add(uint64_t piece) = 0;              // the address of a whole piece
    virtual const std::string& why() const = 0;         // why not, for the log
};

} // namespace ace::maker
