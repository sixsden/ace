// Storing a piece with all its lists. The game's own way gives a storage place only what stands in the piece itself; lists that only a template has
// (hide masks 35ff19d7, links 83698d93, ...) are not in the save then, and after a restart a shirt pokes through the jacket.
// The one who can do it is maker/whole.hpp. Without one, or when it says NotNeeded or NotDone, Live::store() does what it always did.
#pragma once
#include "ace/swap/live_steps.hpp"
#include <cstdint>
#include <string>

namespace ace::live {
class WholeStore {
public:
    enum class End : uint8_t {
        NotNeeded, // nothing would be lost, or it is no piece for this: the place is as it was
        NotDone,   // it could not be done, and the place is empty as before
        Done,      // the piece is in the place, under its own number, with everything
        Broken     // it went wrong and can't be put right: don't save
    };
    struct Result {
        End end = End::NotNeeded;
        std::string text;  // for the log: why not, or what was added
        bool rest = false; // Done, but a version that only a template has could not be brought along: fill in there what the normal way fills in
    };
    virtual ~WholeStore() = default;
    virtual Result store(swap::Who who, int place, uint32_t kit) = 0; // script tick only
};
} // namespace ace::live
