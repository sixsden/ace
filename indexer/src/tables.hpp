// Reads the game's tables of wardrobes, pieces, outfits and models. Other threads can move these tables at any time. So everything
// is read twice, and in between Ace looks whether the game holds its lock. Twice the same and nobody at work in between: then it
// was right at that moment. Ace never takes the lock. No address is kept from one call to the next.
#pragma once
#include "game.hpp"
#include <array>
#include <string>
#include <vector>

namespace ace::index {
enum class Got : uint8_t { Yes, No, Moved, Bad }; // No: not there. Moved: changed while it was read, try again. Bad: makes no sense

struct Tag { uint32_t key = 0; std::vector<uint32_t> values; bool operator==(const Tag&) const = default; };
template <std::size_t N> struct Row { uint32_t key = 0; std::array<uint32_t, N> data{}; bool operator==(const Row&) const = default; };
struct Extra { uint32_t key = 0; std::array<uint64_t, 3> object{}; bool operator==(const Extra&) const = default; }; // the first 24 bytes of the object
struct Version {
    uint32_t id = 0, color = 0, layer = 0;
    std::array<uint64_t, 4> files{};          // shape, texture, texture, material
    std::vector<Extra> extras;                // b70a22c1
    std::vector<uint32_t> links;              // 83698d93
    std::vector<Row<8>> masks;                // 35ff19d7
    std::vector<Row<7>> own;                  // 3b7601de, 0x20 bytes each
    std::vector<Row<8>> more;                 // 7e43b9a9
    std::vector<Tag> tags;
    bool operator==(const Version&) const = default;
};
struct Piece {
    uint32_t id = 0, link = 0, category = 0, palette = 0, number = 0;
    std::array<uint8_t, 4> bytes{};           // three colours and a41d353b
    std::vector<Tag> tags, second;            // 12f85293, 9a289423
    std::vector<Version> versions;
    bool operator==(const Piece&) const = default;
};
struct Pair { uint32_t piece = 0, state = 0; bool operator==(const Pair&) const = default; };
struct Outfit { uint32_t id = 0; std::vector<Pair> pieces; bool operator==(const Outfit&) const = default; };
struct Wardrobe { uint32_t id = 0, refs = 0; bool ready = false; std::vector<uint32_t> pieces, outfits; bool operator==(const Wardrobe&) const = default; };
struct Model { uint32_t wardrobe = 0, body = 0; bool person = false, described = false; std::vector<uint32_t> outfits; bool operator==(const Model&) const = default; };
struct Room { uint32_t capacity = 0, count = 0; bool operator==(const Room&) const = default; };

constexpr uint32_t kMainBody = 0xF6A70676; // whose pieces go into catalogue 0, the one Jason and Lucia use
constexpr uint32_t kPedType = 0x3a57a0fc, kKid = 0xdf3d37b1, kInfant = 0x63c8ca33; // the game's own words: pedtype, kid, infant
bool for_a_child(const std::vector<Tag>& tags); // marked for a child and not for everybody
const Tag* pedtype(const Piece& p);

class Reader {
public:
    explicit Reader(Game& g) : g_(g) {}
    Got room(uint8_t catalogue, Room& out);
    Got outfit_room(Room& out);                    // of the list of loaded outfits
    Got piece_ids(uint8_t catalogue, std::vector<uint32_t>& out);
    Got piece(uint8_t catalogue, uint32_t id, Piece& out);
    Got outfit(uint8_t catalogue, uint32_t id, Outfit& out);
    Got wardrobe(uint32_t id, Wardrobe& out);
    Got wardrobe_ids(std::vector<uint32_t>& out);
    Got model(uint64_t key, Model& out);
    Got listed_wardrobes(std::vector<Pair>& out);  // every wardrobe the game knows, and how many outfits it has
    const std::string& why() const { return why_; } // after Bad
    uint64_t busy() const { return busy_; }         // how often the game was changing a list while Ace looked
private:
    struct List;
    template <class T, class F> Got twice(T& out, uint64_t lock, F&& once); // lock: 0 for tables the game does not change
    bool held(uint64_t lock);
    Got room_of(uint64_t table, uint8_t catalogue, Room& out);
    Got bad(std::string why);
    Got list_at(uint64_t table, uint8_t catalogue, List& out);
    Got find(const List& l, uint32_t id, uint32_t item_bytes, uint64_t& at);
    Got slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry_bytes, uint32_t id, uint64_t& at);
    Got tags(const uint8_t* raw, uint32_t at, std::vector<Tag>& out);
    template <std::size_t N> Got rows(const uint8_t* raw, uint32_t at, std::vector<Row<N>>& out);
    Got numbers(uint64_t at, uint32_t count, uint32_t most, std::vector<uint32_t>& out);
    Got piece_once(uint8_t catalogue, uint32_t id, Piece& out);
    Got version(const uint8_t* raw, Version& out);
    Got model_once(uint64_t key, Model& out);
    Game& g_;
    std::string why_;
    uint64_t busy_ = 0;
};
std::string hex(uint64_t v, int digits = 8);
} // namespace ace::index
