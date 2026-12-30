// Ace share codes: outfits. Reads SaveGarage's SG1 and SG2 outfit codes and .sgoutfit.json files, writes SG2 codes and
// files, the same text SaveGarage writes. Follows docs/outfit-share.md and engine/outfitshare.py of SaveGarage 1.69.1.
//
// No function throws, keeps state or touches the game. All of them may be called from any thread.
//
// What is read here is well-formed, not necessarily wearable: whether a character may wear a garment, and which flag
// and label the destination slot accepts, is for the import step to decide.
#pragma once

#include "bits.hpp"

namespace ace::codes {

inline constexpr std::size_t kMaxOutfitGarments = 60;
inline constexpr std::uint32_t kMaxOutfitFlag = 999;
inline constexpr std::size_t kMaxOutfitCode = 1500;          // characters, without the chat's spaces
inline constexpr std::size_t kMaxOutfitPaste = 4 * kMaxOutfitCode;
inline constexpr std::size_t kMaxOutfitFile = 256 * 1024;    // bytes
inline constexpr std::size_t kMaxFileOutfits = 50;
inline constexpr std::size_t kMaxDisplayName = 100;          // characters

enum class Character : std::uint8_t { lucia, jason };

struct Garment {
    std::uint32_t item = 0;    // the garment's hash, never 0
    std::uint32_t state = 0;   // its StateName's hash, how it is worn, never 0

    bool operator==(const Garment&) const = default;
};

// Valid when: at most 60 garments, each item once, no zero hash, flag at most 999, a label when there are garments, and
// no flag when there are none.
struct Outfit {
    Character character = Character::lucia;
    std::uint32_t label = 0;   // the outfit's name (WardrobeName), 0 for none
    std::uint32_t flag = 0;
    std::vector<Garment> garments;

    bool operator==(const Outfit&) const = default;
};

// ---------------------------------------------------------------- codes
// Where a code is in a pasted text. Words after a code can look like part of it, so there may be several ways to read
// it: the first ends[i] bytes of `text` for each i, the most likely first. There is always at least one.
struct FoundCode {
    std::string text;                  // "SG2-L-...", without spaces, line breaks and markdown
    std::vector<std::uint16_t> ends;

    std::string_view candidate(std::size_t i) const noexcept { return std::string_view(text).substr(0, ends[i]); }
};

// Finds the code in a pasted chat message (UTF-8; damaged UTF-8 reads as U+FFFD). share_empty, share_too_long.
[[nodiscard]] Result<FoundCode> find_outfit_code(std::string_view pasted) noexcept;

// The outfit in a pasted code or chat message. share_empty, share_too_long, share_not_code, share_version,
// share_checksum, share_bad_code.
[[nodiscard]] Result<Outfit> read_outfit_code(std::string_view pasted) noexcept;

// The outfit as an SG2 code. share_bad_code when it is not valid (see Outfit).
[[nodiscard]] Result<std::string> write_outfit_code(const Outfit& outfit) noexcept;

// ---------------------------------------------------------------- files
struct PieceName {
    std::uint32_t item = 0;
    std::optional<std::string> name;   // none when the file says null

    bool operator==(const PieceName&) const = default;
};

// The names are what the sender saw: plain text for people, checked for length, control characters and < >.
struct FileOutfit {
    Outfit outfit;
    std::string name;                  // empty when the file has none
    std::vector<PieceName> pieces;

    bool operator==(const FileOutfit&) const = default;
};

// The 1 to 50 outfits of a .sgoutfit.json file's bytes. share_bad_file, share_version, share_too_big.
[[nodiscard]] Result<std::vector<FileOutfit>> read_outfit_file(std::string_view bytes) noexcept;

// The file's text. The same errors: nothing is written that read_outfit_file would not read.
[[nodiscard]] Result<std::string> write_outfit_file(std::span<const FileOutfit> outfits) noexcept;

// ---------------------------------------------------------------- tables (for the codec and its tests)
struct OutfitTables {
    struct Set {                       // how many of each table's first entries a code of this set may use
        std::uint32_t garments, states, labels;
    };
    RefTable garments, states, labels;
    std::span<const std::uint32_t> sets;   // three numbers a set, as in Set

    std::size_t set_count() const noexcept { return sets.size() / 3; }
    Set set(std::size_t i) const noexcept { return {sets[3 * i], sets[3 * i + 1], sets[3 * i + 2]}; }
};
const OutfitTables& outfit_tables() noexcept;
[[nodiscard]] Result<Outfit> read_outfit_code(std::string_view pasted, const OutfitTables& tables) noexcept;
[[nodiscard]] Result<std::string> write_outfit_code(const Outfit& outfit, const OutfitTables& tables) noexcept;

// ---------------------------------------------------------------- JSON
// A small strict JSON reader for share files, not tied to outfits. It accepts what Python's json.loads accepts, except
// NaN and Infinity, and keeps the document as one flat list, so it needs no recursion and its work is linear.
namespace json {

enum class Kind : std::uint8_t { null, boolean, integer, real, string, array, object };

struct Node {
    Kind kind = Kind::null;
    bool truth = false;                // a boolean's value
    std::uint32_t count = 0;           // an array's elements or an object's members
    std::uint32_t next = 0;            // the node after this one and all it holds
    std::uint32_t text_at = 0;         // a string's decoded text, or a number as written, in Document::text
    std::uint32_t text_size = 0;
};

struct Document {
    // The value is nodes[0]. An array's elements start at the next node; an object's members are a string node (the
    // key) and then the value. Step from one to the following with Node::next. A repeated key is kept: the last counts.
    std::vector<Node> nodes;
    std::string text;                  // valid UTF-8; half a surrogate pair (\ud800) is kept as U+FFFD

    std::string_view text_of(std::uint32_t node) const noexcept {
        return std::string_view(text).substr(nodes[node].text_at, nodes[node].text_size);
    }
    bool is_string(std::uint32_t node, std::string_view value) const noexcept {
        return nodes[node].kind == Kind::string && text_of(node) == value;
    }
    // An integer from 0 to 999,999,999, or nothing. 5.0 is not an integer.
    std::optional<std::uint32_t> small_integer(std::uint32_t node) const noexcept;
    // Whether the value equals 1 the way Python compares it: 1, 1.0 and true do.
    bool equals_one(std::uint32_t node) const noexcept;
};

// Cap the size of `source` before calling: at most 4 GB, and about 24 bytes of memory for each byte read. Returns
// false when it is not JSON. May throw std::bad_alloc.
bool parse(std::string_view source, Document& out);

// Whether the bytes are valid UTF-8 (no surrogates, no overlong forms).
bool valid_utf8(std::string_view bytes) noexcept;

}  // namespace json
}  // namespace ace::codes
