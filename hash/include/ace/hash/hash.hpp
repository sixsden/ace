// Ace custom hash: put any one piece, typed as a hash, on a part of Lucia's or Jason's look.
// Reads what the player typed, says what it is, and works out the new outfit lists. Touches neither the game nor a save.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0. See hash/README.md and hash/NOTICE.
//
// Nothing here throws. A function that builds a list returns false when there is not enough memory. After open() a Table
// never changes and any number of threads may read it. Texts and lists it hands out belong to it.
#pragma once
#include "ace/swap/swap.hpp"
#include <memory>
#include <optional>

namespace ace::hash {

using swap::Kit;
using swap::KitList;
using swap::Who;

inline constexpr std::uint32_t kBodyPiercings = 0x809a989f; // Lucia's, 21 versions
inline constexpr std::size_t kMaxCustom = 32;               // in one change
inline constexpr std::size_t kMaxRemembered = 64;           // hashes written before, per character
inline constexpr std::size_t kMaxText = 1200;               // bytes that are looked at

// Up to Piece: the parts of the hash page. After None: any other piece, by the game's own layer (the category in its definition), and Entry::slot is
// that layer. Everybody in the game wears one piece of a layer at a time. FaceLayer, HairLayer, BodyLayer go into every outfit that holds the look,
// WornLayer into the outfit worn
enum class Part : std::uint8_t { Head, Hair, HairColour, Brows, Beard, Overlay, Skin, Tattoo, Piece, None, FaceLayer, HairLayer, BodyLayer, WornLayer };
constexpr bool is_layer(Part p) noexcept { return p > Part::None && p <= Part::WornLayer; }
constexpr bool has_slot(Part p) noexcept { return p == Part::Piece || is_layer(p); }
enum class What : std::uint8_t { None, Head, Eyes, Hair, HairColour, Brows, Beard, BeardColour, Lashes, Overlay, Skin, Tattoo, Piece,
                                 Hands, Feet, Body, Teeth, Item };
enum class How : std::uint8_t { Hex, Decimal, Name, Line };
enum class Verdict : std::uint8_t { Ok, Unknown, WrongPart, OtherBody, Bad, BadRequest };
enum class Error : std::uint8_t { None, BadRequest, HashBad, WrongPart, OtherBody, Unknown, NoFace, ChildPiece, VersionCode, NoMemory, BareBody };
enum class FileError : std::uint8_t { None, NoFile, TooBig, NoMemory, NotATable, WrongVersion, Damaged };
const char* text(FileError error) noexcept; // for the log
constexpr std::uint16_t bit(Part p) noexcept { return static_cast<std::uint16_t>(1u << static_cast<unsigned>(p)); }

struct Parsed {
    std::uint32_t hash = 0;     // 0: this is not a hash
    How how = How::Hex;
    std::uint32_t state = 0;    // the version a pasted line named, else 0
};
// One hash: 0x and 1 to 8 hex digits, exactly 8 hex digits, a whole number, or a name the game hashes. UTF-8.
Parsed parse(std::string_view typed) noexcept;

struct Known {
    bool known = false;
    std::uint16_t parts = 0;    // bit(Part)
    What what = What::None;
    std::uint8_t body = 0;      // made for: 1 Lucia, 2 Jason, 0 not known
};
struct Where {                  // where the game's own data puts a piece
    bool found = false;
    std::uint32_t category = 0;
    std::string_view label;     // empty: a category nobody has named yet
    Part part = Part::None;     // None: no part of this section takes it (eyes, teeth, nails, a body shape)
    std::uint32_t slot = 0;
};
struct Layer {                  // what goes where a piece of this kind is, for all that has no part on the page
    std::uint32_t id = 0;       // the game's category. 0: not known
    Part part = Part::None;     // which of the four layer parts
    bool many = false;          // several of them can be on together (piercings from the shop)
    swap::Group spot = swap::Group::None; // a tattoo or make-up on the head: Face, on the body: Body. None: something else, or not known
};
struct Slot { std::uint32_t id; std::string_view name; };
struct Version { std::uint32_t state; std::string_view name; };

struct Check {
    // the same answer as SaveGarage's check()
    Verdict verdict = Verdict::Bad;
    Part part = Part::None;             // the part it was checked for. None: Ace could not pick one, ask the player
    std::uint32_t hash = 0;
    How how = How::Hex;
    std::string_view name;              // empty: no name known
    Known known;
    bool drawing_data = false;          // SaveGarage has the game's drawing data. Live it only means: a real piece
    bool worn = false;                  // it also goes into the outfit the character wears
    std::span<const std::uint32_t> versions;
    Where where;
    std::uint32_t line_state = 0;       // the version a pasted line named
    bool version_code = false;          // the code of a version, not of a piece
    std::uint32_t slot = 0;             // for a piece: the slot it takes. 0 = beside the clothes
    // Ace's own
    bool child = false;                 // belongs to a child character: never
    bool bare = false;                  // a layer of the bare body, genitals, pubic hair or its color, and not the character's own: never
    Part go_part = Part::None;          // "Use this part and slot", None: no button
    std::uint32_t go_slot = 0;

    bool needs_anyway() const noexcept { return verdict == Verdict::Unknown && !child && !bare && !version_code; }
    bool can_add(bool anyway) const noexcept { return part != Part::None && !child && !bare && (verdict == Verdict::Ok || (needs_anyway() && anyway)); }
};

struct Entry {                          // one custom hash, checked
    Part part = Part::None;
    std::uint32_t kit = 0;
    std::uint32_t slot = 0;             // a piece: 0 = beside the clothes. A layer part: the layer, 0 = beside what is there
    std::uint32_t state = 0;            // 0 = the base version
    bool anyway = false;                // the player ticked "anyway" for a hash nobody knows
    bool operator==(const Entry&) const = default;
};
struct Remembered {                     // a custom hash that was put on earlier. Keep this list per save and character
    std::uint32_t kit = 0;
    Part part = Part::None;
    std::uint32_t slot = 0;
    bool bare = false;                  // the character's own clothes came off for it
    bool operator==(const Remembered&) const = default;
};

class Table {
public:
    Table() noexcept = default;
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

    FileError open(const wchar_t* path) noexcept;                   // hash/generated/ace-hash.bin
    FileError open(const void* data, std::size_t size) noexcept;    // makes its own copy
    bool ready() const noexcept { return data_ != nullptr; }
    // as in items::Index: which piece of the table one was made from that Ace has made itself
    using MadeFrom = std::uint32_t (*)(const void* of, std::uint32_t id) noexcept;
    void set_made(MadeFrom from, const void* of) noexcept { made_from_ = from; made_of_ = of; }
    bool is_made(std::uint32_t id) const noexcept { return made_from_ && id && made_from_(made_of_, id); }
    std::uint32_t size() const noexcept { return section_[0].count; }
    std::uint32_t id_at(std::uint32_t row) const noexcept;

    // The answer for the page. Part::None: Ace picks the part and the slot itself.
    Check check(Who who, Part part, std::string_view typed, std::uint32_t slot = 0) const noexcept;
    Parsed parse_line(std::string_view pasted) const noexcept;      // a line with two or more hashes; hash 0 = it is not one

    Known known(Who who, std::uint32_t kit) const noexcept;
    Verdict verdict(Who who, Part part, std::uint32_t kit) const noexcept;
    std::string_view name(std::uint32_t kit) const noexcept;
    std::span<const std::uint32_t> versions(std::uint32_t kit) const noexcept;
    std::string_view version_name(std::uint32_t kit, std::uint32_t state) const noexcept; // empty: no name
    bool is_version(std::uint32_t kit) const noexcept;
    Where where(std::uint32_t kit) const noexcept;
    std::uint32_t piece_slot(std::uint32_t kit, std::uint32_t slot) const noexcept;
    bool has_drawing_data(std::uint32_t kit) const noexcept;
    Layer layer(std::uint32_t kit) const noexcept;                  // id 0: not in the data. The running game may know it: layer_named()
    Layer layer_named(std::uint32_t category) const noexcept;       // a category that was read from the running game. id 0: no piece of the list has it
    bool is_child(std::uint32_t kit) const noexcept;
    bool is_bare(Who who, std::uint32_t kit) const noexcept;        // of the bare body (catalog/bare.py), and not one of the character's own layers
    bool is_own(Who who, std::uint32_t kit) const noexcept;
    bool is_head(Who who, std::uint32_t kit) const noexcept;        // a head or eyes: how a look is found
    bool fits(Who who, std::uint32_t kit, Part part) const noexcept;
    swap::Group group(Who who, std::uint32_t kit) const noexcept;

    // for the lists on the page
    std::uint32_t slot_count() const noexcept;                      // the 18 slots a player can pick
    Slot slot(std::uint32_t n) const noexcept;
    std::string_view slot_name(std::uint32_t id) const noexcept;
    std::string_view part_name(Part part) const noexcept;
    std::string_view what_name(What what) const noexcept;
    std::uint32_t piercing_count() const noexcept;                  // 21
    Version piercing(std::uint32_t n) const noexcept;

    // for the clothes rules
    std::uint32_t item_slot(Who who, std::uint32_t kit) const noexcept;     // of a garment in the item list, for this character
    bool is_clothing(Who who, std::uint32_t kit) const noexcept;
    bool clears(const Entry& piece, std::uint32_t slot) const noexcept;     // the piece covers this slot's part of the body

private:
    struct Section { std::uint32_t at = 0, count = 0; };
    struct Row;
    static constexpr std::uint32_t kSections = 11;
    bool check_file(std::size_t size) noexcept;
    Row row(std::uint32_t kit) const noexcept;
    Row listed(std::uint32_t kit) const noexcept;
    MadeFrom made_from_ = nullptr;
    const void* made_of_ = nullptr;
    std::string_view text_at(std::uint32_t offset) const noexcept;
    std::uint32_t slot_index(std::uint32_t id) const noexcept;
    std::unique_ptr<std::uint8_t[]> data_;
    Section section_[kSections];
};

bool offered(Who who, Part part) noexcept;                          // the beard is Jason's only
bool goes_on_worn(Who who, Part part) noexcept;                     // parts that also go into the outfit worn

// ---- the list of picked hashes ----------------------------------------------------------------------------------------
struct Wanted {                         // as the page has it
    Part part = Part::None;
    std::string_view typed;
    std::optional<std::uint32_t> slot, state;
    bool anyway = false;
};
struct Picked { Error error = Error::None; std::uint32_t hash = 0; What what = What::None; std::vector<Entry> list; };
Picked entries(const Table& t, Who who, std::span<const Wanted> wanted) noexcept;   // 1 to 32, one per part or slot
Error check_entries(const Table& t, Who who, std::span<const Entry> list, std::uint32_t* which = nullptr) noexcept; // the same rules once more
Entry entry_from(const Check& c, std::uint32_t state = 0) noexcept;                 // after can_add()
Entry piercing_entry(std::uint32_t state) noexcept;                                 // Lucia's body piercings
std::uint32_t piercing_now(const KitList& worn) noexcept;                           // the version she wears, 0 = none
// a head, eyes, teeth, hair or the skin of the body: without it the character has a hole, so it goes on only when it surely stays
bool must_stay(const Entry& e) noexcept;
// takes the place of the same hash, and of what was picked for the same part or slot. false: 32 are picked already
bool add(std::vector<Entry>& list, const Entry& e) noexcept;
// the newest 64 are kept. false: not enough memory
bool remember(std::vector<Remembered>& list, const Entry& e, bool bare = false) noexcept;

// ---- the outfit lists -------------------------------------------------------------------------------------------------
using Custom = std::span<const Entry>;
using Earlier = std::span<const Remembered>;
// one look outfit with the look parts put in, in the order they were picked
[[nodiscard]] bool record(const Table& t, Who who, const KitList& kits, Custom custom, Earlier earlier, KitList& out) noexcept;
// the outfit worn. bare: the character's own clothes come off where a piece covers that part of the body
[[nodiscard]] bool worn(const Table& t, Who who, const KitList& kits, Custom custom, Earlier earlier, bool bare, KitList& out) noexcept;
// false: this list has no head or eyes anybody knows. The game and Ace find a look by them, so it must not be written
bool face_ok(const Table& t, Who who, const KitList& kits) noexcept;
// SaveGarage's rule after another look went on: hashes of the changed parts (swap::Parts) go, except the look's own pieces.
// Tattoos and make-up by the spot they are on (Layer::spot), not by the part they were put on as.
// own_look: the character's own look came back, so worn pieces go too
[[nodiscard]] bool hashes_out(const Table& t, const KitList& kits, Earlier earlier, const KitList& look, int parts, bool own_look, bool worn, KitList& out) noexcept;
// The kept list as swap::Request::custom wants it. Give it to every look, own look and "Put it back anyway"
std::vector<swap::CustomHash> for_swap(const Table& t, Earlier earlier);
// after such a swap: the hashes that are still in one of the outfits (swap::Job::after()). Keep only these
std::vector<Remembered> still_on(const swap::State& after, Earlier earlier);
// Takes hashes off again, known or not, and puts back what they replaced. original: the same outfit before the first custom
// hash (nullptr: only take off). all: everything remembered, `off` included. An outfit nothing else changed ends up exactly as before.
[[nodiscard]] bool take_out(const Table& t, Who who, const KitList& kits, const KitList* original, Earlier off, Earlier all, bool worn, KitList& out) noexcept;

// ---- what the player reads --------------------------------------------------------------------------------------------
std::vector<std::string> sentences(const Table& t, Who who, const Check& c) noexcept;
std::string sentence(const Table& t, Who who, Error error, std::uint32_t hash = 0, What what = What::None) noexcept;
std::string hex(std::uint32_t hash) noexcept;                                       // "0x809A989F"
std::string version_text(const Table& t, std::uint32_t kit, std::uint32_t state) noexcept;
inline constexpr const char* kWarning = "Experimental: a custom hash may not work. It may not show, show wrongly, or make the character load oddly. Keep a copy of your save.";
inline constexpr const char* kAnyway = "Put it on anyway. I know it may not work.";

} // namespace ace::hash
