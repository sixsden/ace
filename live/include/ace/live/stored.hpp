// The game's own copy of a stored piece: is everything in it that a save has to hold, and filling in what is not.
//
// Why: a piece can take its textures, material and layer from another piece, its template. The game saves the 23 stored
// pieces without that link and without those values, so after a restart there is nothing to draw (seen in the real game,
// the eyes 39c2df7a).
//
// A piece can also have no version of its own at all. Then the save copies the version of the nearest template, as it stands.
// So that one is filled in too, in the game's list of loaded pieces: the only thing Ace ever writes there. Only zeros, and
// only with the value the game itself finds one step further along the same chain.
//
// What it never does: write anything else into that list, write a link, a number of entries, an address or a list,
// change a value that is there, or keep an address after the call. One exception: the three colours of a piece without a
// palette. The game never looks at those, and takes the template's palette together with its colours (03E4ABD6).
// Script tick only. The game's own script lock is not taken: VISE has no call for that. So the place is looked at again
// right before every single write.
#pragma once
#include "ace/live/natives.hpp"
#include "ace/swap/live_steps.hpp"
#include <array>
#include <string>
#include <vector>

namespace ace::live {

class StoredPieces {
public:
    explicit StoredPieces(Natives& natives) : n_(natives) {}

    struct Version { std::array<uint8_t, 0xB8> raw{}; };
    struct Definition { uint64_t at = 0, versions_at = 0; std::array<uint8_t, 0x58> raw{}; std::vector<Version> versions; };
    struct Chain { bool ok = false; std::vector<Definition> all; }; // the piece, its template, the template's template...

    // Before the piece is stored: read it and everything it takes values from. ok = false: why() says what is odd
    Chain before(uint32_t kit);
    // Right after the game has said yes, in the same tick. False: something went wrong while writing, take the piece out again
    bool complete(uint32_t character, int place, uint32_t kit, const Chain& chain);
    // The same for a piece that was stored a while ago: usually nothing is left to do. False: why() says what is odd
    bool keep(uint32_t character, int place, uint32_t kit);
    swap::Stored look(uint32_t character, int place, swap::Kit piece); // changes nothing
    // The copy in the game's list of loaded pieces, the one it draws from. WontShow: it came out of a save without its
    // textures, and nobody can see the piece until the game is started again. Unknown: not there, or nobody can say
    swap::Stored drawn(swap::Kit piece);
    std::string fields(uint32_t character, int place); // every value that matters, for the log. Empty: nothing there
    // For the log: would a save made now have the hide masks and links of every version? Empty: nothing there
    std::string masks_and_links(uint32_t character, int place);
    // Judge lists the way the game reads them: 3b7601de is never in a save, and of links and masks the nearest list counts, not all of them
    void judge_lists_exactly(bool on) { exact_ = on; }
    static std::string templates(const Chain& chain);  // for the log: who has which version, and which of its five values
    int filled() const { return filled_; }             // by the last complete()
    int filled_above() const { return filled_above_; } // how many of those in a template
    const std::string& why() const { return why_; }    // of the last call that was not all right
    const std::string& note() const { return note_; }  // by the last complete(): left alone, but worth a line in the log

private:
    bool no(std::string why) { why_ = std::move(why); return false; }
    bool ready();
    bool read(uint64_t at, uint32_t id, Definition& out); // twice, and both times the same
    bool walk(Definition first, Chain& out);              // follows the links through the game's list
    uint64_t place_at(uint32_t character, int place);     // 0 = not found
    bool fill(uint32_t character, int place, uint32_t kit, const Definition& d, const Chain& up); // up: the place's copy and its templates
    bool stored(uint32_t character, int place, Definition& out);
    bool keys(const Version& v, std::size_t list, std::vector<uint32_t>& out); // what a list has entries for

    Natives& n_;
    std::string why_, note_;
    int filled_ = 0, filled_above_ = 0;
    bool exact_ = false;
};

} // namespace ace::live
