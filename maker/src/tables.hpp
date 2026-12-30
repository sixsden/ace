// Reads whole pieces and the table of patterns out of the running game. Taken from indexer/src/tables.*, plus: a piece at any
// address (a storage place), the count of users of a piece, how much room the list has, the patterns.
// Other threads can move these tables at any time. So everything is read twice, and in between Ace looks whether the game holds
// its lock. Ace never takes the lock and keeps no address from one call to the next. Nothing is written here.
#pragma once
#include "ace/live/natives.hpp"
#include "ace/maker/engine.hpp"
#include <array>
#include <string>
#include <vector>

namespace ace::maker {
enum class Got : uint8_t { Yes, No, Moved, Bad }; // No: not there. Moved: changed while it was read, try again. Bad: makes no sense

struct Tag { uint32_t key = 0; std::vector<uint32_t> values; bool operator==(const Tag&) const = default; };
template <std::size_t N> struct Row { uint32_t key = 0; std::array<uint32_t, N> data{}; bool operator==(const Row&) const = default; };
// The bytes as they stand in the game, for a copy in memory of our own. Addresses are in them, so they never count in a comparison
template <std::size_t N> struct Raw { std::array<uint8_t, N> bytes{}; bool operator==(const Raw&) const { return true; } };
struct Extra { // an extra file by its content: every copy of a piece has objects of its own
    uint32_t key = 0;
    uint8_t kind = 0, byte = 0;               // kind: 0 there is no object, 1 one value, 2 a list, 255 one that Ace doesn't know
    std::vector<uint64_t> values;
    bool operator==(const Extra&) const = default;
};
struct Version {
    uint32_t id = 0, color = 0, layer = 0;    // color: the average color, +04
    std::array<uint64_t, 4> files{};          // shape, texture, texture, material
    std::vector<Extra> extras;
    std::vector<uint32_t> links;
    std::vector<Row<8>> masks;
    std::vector<Row<7>> own;                  // hide data the game makes while it runs
    std::vector<Row<8>> more;
    std::vector<Tag> tags;
    Raw<0xB8> raw;
    bool operator==(const Version&) const = default;
};
struct Piece {
    uint32_t id = 0, link = 0, category = 0, palette = 0, pattern = 0;
    std::array<uint8_t, 4> bytes{};           // three tints and one more
    std::vector<Tag> tags, second;
    std::vector<Version> versions;
    Raw<0x58> raw;
    bool operator==(const Piece&) const = default;
};
struct Head { uint32_t link = 0, category = 0; bool operator==(const Head&) const = default; };
struct Room { uint32_t capacity = 0, count = 0, used = 0, most = 0; bool operator==(const Room&) const = default; // most: with more the id table grows
    bool enough(uint32_t more) const { return capacity >= count && capacity - count >= more && used + more <= most; } };
struct Patterns { uint32_t used = 0, found = 0, groups = 0; std::vector<uint32_t> numbers; bool operator==(const Patterns&) const = default; };

bool for_a_child(const Piece& p);             // marked for a child and not for everybody
bool marked(const Piece& p);                  // a752f342: the game never adds such a piece
bool odd_extras(const Piece& p);              // extra files Ace doesn't know: then nobody can say if two copies are the same
std::string difference(const Piece& a, const Piece& b); // empty: the same. For the log

class Tables {
public:
    Tables(live::Natives& n, const Engine& e) : n_(n), e_(e) {}
    Got room(Room& out);
    Got piece(uint32_t id, Piece& out);                     // in the list of loaded pieces
    Got head(uint32_t id, Head& out);                       // only what stands in the piece itself: works where a whole piece makes no sense to Ace
    Got users(uint32_t id, uint32_t& out);                  // how many hold it there
    Got piece_at(uint64_t at, uint32_t id, Piece& out);     // in a storage place
    Got patterns(Patterns& out);                            // all of them
    Got pattern(uint32_t number);                           // Yes: the game has it
    const std::string& why() const { return why_; }         // after Bad or Moved
private:
    struct List { uint32_t capacity = 0, count = 0, groups = 0, used = 0; uint64_t items = 0, table = 0; };
    template <class T, class F> Got twice(T& out, F&& once);
    bool read(uint64_t at, void* to, uint32_t bytes) { return n_.read_memory(at, to, bytes); }
    bool held();
    Got bad(std::string why);
    Got list(List& out);
    Got slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry_bytes, uint32_t id, uint64_t& at);
    Got entry(uint32_t id, List& l, uint64_t& at);
    Got pattern_table(uint32_t& groups, uint32_t& used, uint64_t& from);
    Got tags(const uint8_t* raw, uint32_t at, std::vector<Tag>& out);
    template <std::size_t N> Got rows(const uint8_t* raw, uint32_t at, std::vector<Row<N>>& out);
    Got numbers(uint64_t at, uint32_t count, uint32_t most, std::vector<uint32_t>& out);
    Got version(const uint8_t* raw, Version& out);
    Got piece_once(uint64_t at, uint32_t id, Piece& out);
    live::Natives& n_;
    const Engine& e_;
    std::string why_;
};
} // namespace ace::maker
