// Reads Ace's item index, catalog/generated/ace-items.bin (made by build_items.py; what the labels mean: README.md).
//
//   ace::items::Index index;
//   if (auto e = index.open(L"...\\ace-items.bin"); e != ace::items::Error::none) log(ace::items::text(e));
//   std::uint32_t page[50];
//   std::uint32_t total = index.search({.words = "biker jacket", .who = ace::items::kJason}, page, 50);
//   for (std::uint32_t n = 0; n < 50 && n < total; ++n) draw(index.at(page[n]).name);
//
// open() reads the file once and checks every number in it, so nothing read later can point outside the file.
// Nothing here throws. After open() the index never changes, and any number of threads may read it at once.
// The texts belong to the index, are UTF-8 and end with a zero byte.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace ace::items {

inline constexpr std::uint8_t kJason = 1, kLucia = 2;       // bits of Item::who
inline constexpr std::uint32_t kBaseState = 0x44E21C90;

enum class Tab : std::uint8_t { clothing, hair, tattoos, body, nails, other };
inline constexpr std::uint32_t kTabs = 6;
enum class Label : std::uint8_t { saves, should_save, uses_place, untested, cannot };   // should_save: pieces like it stayed, this one was not tested
enum class Place : std::uint8_t { no, yes, unknown };       // does it have to be stored in one of the 23 places to stay
enum class Fit : std::uint8_t { unknown, tag_only, made_for };  // how sure Item::who is
enum class NameFrom : std::uint8_t { game, described, wearer, shape, code };   // code: nothing known, the name ends in the id
enum class Access : std::uint8_t { loaded, can_ask, may_not_ask, nothing }; // can Ace bring it into the game now (the rule of actions/src/under.cpp):
                                                            // the game has it ready by itself; somebody Ace may ask for wears it; only others do; nobody known has it
enum class OutfitIs : std::uint8_t { unknown, first, known };   // unknown and first: ask the game for the model's outfits

struct Item {
    std::uint32_t id = 0;
    std::uint32_t slot = 0;             // the game's clothing slot, 0 when not known
    std::string_view name, kind_name;
    std::string_view reason;            // short code, for logs
    std::string_view reason_text;       // the same as a sentence for the player
    std::string_view label_text;        // "Saves", "Should save", "Saves, uses 1 of 23 places", "Untested", "Can't be saved"
    std::uint8_t kind = 0;
    std::uint8_t who = 0;               // kJason | kLucia, 0 when not known
    Tab tab = Tab::other;
    Label label = Label::untested;
    Place place = Place::unknown;
    Fit fit = Fit::unknown;
    NameFrom name_from = NameFrom::code;
    bool states_known = false;          // false: the only state listed is kBaseState, as a guess
    bool loaded = false;                // the game had it ready in every scan. `access` says what that is worth: a few were there only because the
                                        // loaded save had them stored
    const std::uint32_t* states = nullptr;
    std::uint32_t state_count = 0;
    std::uint32_t carrier_count = 0;    // 0: no person known who wears it
    std::uint32_t family = 0;           // pieces of one model (other colors, other sides) share it: see Index::family. 0: it is alone
    std::string_view color;             // "blue", empty when not known. Say nothing then: it does not mean "no color"
    std::string_view access_text;       // "Ready in the game", "Ace can ask for somebody who wears it", ...
    std::uint8_t color_no = 0;          // for Query::color and Index::color. 0: not known
    Access access = Access::nothing;
    bool probably = false;              // the kind is a good guess, not certain: show it as "probably"
    bool big_body = false;              // made only for the bigger bodies of the game (bodybuilders, xxl), not for Jason or Lucia as they are
    bool animal = false;                // made for animals only
    std::uint8_t known_from = 0;        // fits both by the game's own data, but was known for one character only before: kJason or kLucia. Worth a word to
                                        // the other one ("Fits both. Known from Jason."). 0: nothing to say
    std::uint8_t not_listed_for = 0;    // the game lists the piece for the other kind of body only, but people of this one wear it: kJason or kLucia, or 0
};

struct Carrier {                        // a person whose model and outfit bring the piece into the game
    std::uint64_t model = 0;
    std::uint32_t outfit = 0;           // 0 unless outfit_is is known
    OutfitIs outfit_is = OutfitIs::unknown;
    std::string_view model_name, outfit_name, person;   // model_name is empty when only the number is known
};

struct Kind {
    std::string_view name, one;         // "Shoes", and what a single unnamed one is called
    Tab tab = Tab::other;
    std::uint32_t count = 0;
    bool hidden = false;                // the animal parts: leave this kind out of every normal list
};

struct Query {
    std::string_view words = {};        // every word has to be part of a word in the name, the kind, the color or the wearers' names, or mean the same; an id works too
    int tab = -1, kind = -1, label = -1;    // -1 for all
    std::uint8_t who = 0;               // kJason, kLucia or 0 for all. Items with an unknown character are always included
    int color = -1;                     // an Item::color_no, -1 for all
    std::uint8_t access = 0;            // bits 1 << Access, 0 for all: 3 is what Ace can bring into the game now
    bool hidden = false;                // true: hidden kinds too. Even with `kind` set to one, nothing of it is found without this
    bool closest = false;               // true: when nothing has every word, one letter of a word may be wrong ("jaket"), or else what has the last words
                                        // ("belly piercing": the piercings). Ask without it first, so that the page can say so
    bool whole = false;                 // true: only whole words, "scar" and "scars" but not "scarlet"
};

enum class Error : std::uint8_t { none, no_file, too_big, no_memory, not_an_index, wrong_version, damaged };
const char* text(Error error) noexcept;

class Index {
public:
    Index() noexcept = default;
    Index(const Index&) = delete;
    Index& operator=(const Index&) = delete;

    Error open(const wchar_t* path) noexcept;
    Error open(const void* data, std::size_t size) noexcept;    // makes its own copy
    bool ready() const noexcept { return data_ != nullptr; }

    // Pieces Ace has made itself are in no list. from(of, id) says which piece of the list one was made from, 0: it was not made. find() then
    // answers with that one. Set once, before anybody asks. It has to work on every thread that reads the index
    using MadeFrom = std::uint32_t (*)(const void* of, std::uint32_t id) noexcept;
    void set_made(MadeFrom from, const void* of) noexcept { made_from_ = from; made_of_ = of; }
    std::uint32_t made_from(std::uint32_t id) const noexcept { return made_from_ && id ? made_from_(made_of_, id) : 0; }

    std::uint32_t size() const noexcept { return count_; }
    Item at(std::uint32_t index) const noexcept;                // 0 .. size()-1, by id. Outside that: an Item with id 0
    std::int64_t find(std::uint32_t id) const noexcept;         // the index for at(), or -1
    Carrier carrier(std::uint32_t index, std::uint32_t n) const noexcept;   // best known first; empty when out of range

    std::uint32_t kind_count() const noexcept;
    Kind kind(std::uint32_t n) const noexcept;                  // grouped by tab, in the order to show
    std::string_view tab_name(Tab tab) const noexcept;

    std::uint32_t color_count() const noexcept;                 // with 0, which is "not known"
    std::string_view color(std::uint32_t n) const noexcept;
    std::uint32_t family_size(std::uint32_t family) const noexcept;             // 0 for family 0 and out of range
    std::int64_t family_member(std::uint32_t family, std::uint32_t n) const noexcept;   // an index for at() in the order to show, or -1

    // Writes up to `room` indexes for at(), leaving out the first `skip`. Returns how many there are in all.
    // Without words: in the order to show. With words: the best hit first (search.py), so show them in the order they come.
    std::uint32_t search(const Query& query, std::uint32_t* out, std::uint32_t room, std::uint32_t skip = 0) const noexcept;

private:
    struct Section { std::uint32_t at = 0, count = 0; };
    static constexpr std::uint32_t kSections = 19;
    std::int64_t row(std::uint32_t id) const noexcept;
    MadeFrom made_from_ = nullptr;
    const void* made_of_ = nullptr;
    bool check(std::size_t size) noexcept;
    std::string_view text_at(std::uint32_t offset) const noexcept;
    std::unique_ptr<std::uint8_t[]> data_;
    Section section_[kSections];
    std::uint32_t count_ = 0;
};

} // namespace ace::items
