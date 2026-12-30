// Reads the list of patterns and colors, generated/ace-patterns.bin (made by make_patterns.py; what the words mean: README.md).
//
//   ace::patterns::List list;
//   if (const char* why = list.open(bytes, size)) log(why);             // copies nothing: keep the bytes as long as the list
//   for (const auto& o : list.offers(0x858eaa22, Level::likely)) draw(list.pattern(o.pattern).name, text(o.level));
//
// open() checks every number in the file, so nothing read later can point outside of it. After open() the list never changes and
// any number of threads may read it at once. Only offers() and colors() ask for memory. It asks the game nothing and changes nothing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ace::patterns {

enum class Level : std::uint8_t {
    not_possible,   // No says why
    does_not_work,  // seen in the game: it doesn't show on this piece, or on one that is drawn the same
    untested,       // nobody knows
    likely,         // the game has it on pieces of the same kind that share patterns with this one, or it worked on one that is drawn the same
    in_the_game,    // the game has this shape with this pattern
    proven,         // seen on this very piece in the real game
    has_it,         // the piece has it now
};
enum class No : std::uint8_t { fine, no_drawing, nobody_has_it, not_kept, has_a_pattern, underwear, unknown_piece, game_moves_it, see_through };
enum class From : std::uint8_t { unknown, shop_name, game_tag, seen, measured };        // how Ace knows a look or a color

const char* text(Level l);      // for the player
const char* text(No n);

inline constexpr std::uint16_t kNone = 0xffff;

struct Pattern {
    std::uint32_t id = 0;
    std::string_view name;                          // no two are the same
    std::string_view look, fabric;                  // look "not known", fabric empty: say so, don't guess
    std::string_view colors[3];                     // empty when there are fewer
    std::string_view kind;                          // the kind of piece the game uses it on most
    std::uint32_t rgb = 0;                          // for the dot, 0xRRGGBB
    bool has_rgb = false;                           // false: draw no dot, the color is not known
    bool measured = false;                          // true: the game's own average color. false: only a stand-in for the color word
    bool clothing = false;                          // false: known from nails, piercings and the like only
    bool maybe_see_through = false;
    From look_from = From::unknown, color_from = From::unknown;
    std::uint32_t on_jason = 0, on_lucia = 0;       // a real piece to put on and see it. 0: none
    std::uint16_t shapes = 0, pieces = 0;           // on how many the game has it
    std::uint64_t kinds = 0;                        // bit n: List::kind(n)
};
struct Piece {
    std::uint32_t id = 0, palette = 0;
    std::uint16_t pattern = kNone;                  // number for List::pattern, kNone for a plain piece
    std::uint8_t numbers[3]{};
    No no = No::unknown_piece;                      // fine: Ace can change it
    bool jason = false, lucia = false;              // both false: not known
    bool game_moves_it = false;                     // hats, glasses, masks, headphones, helmets: the game moves these between places itself. All but some helmets have No::game_moves_it
    bool own_picture = false;                       // its cloth is a picture of its own, not the plain base. Few such pieces have a pattern in the game
    bool has_print = false;                         // the print stays when the pattern changes (seen once, on 052e6d72)
    bool underwear = false;                         // only patterns the game has on underwear
    bool must_cover = false;                        // underwear, bras and swimwear, also swim shorts and bustiers: no pattern that may be see-through
};
struct Fit {
    Level level = Level::not_possible;
    No no = No::fine;
    std::uint16_t alike = 0;                        // for likely: how many other drawings of this kind have it
};
struct Offer { std::uint16_t pattern = kNone; Level level = Level::untested; std::uint16_t alike = 0; };
struct Color {                                      // a plain color for a piece without a pattern: palette and three numbers
    std::uint32_t palette = 0;
    std::uint8_t numbers[3]{};
    std::uint32_t rgb = 0;
    bool measured = false;
    std::string_view word;                          // "purple"
    std::string name;                               // "Purple 2", "Pale purple": no two are the same
    std::uint8_t sure = 0;                          // of the word: 3 good, 2 fair, 1 weak
    Level level = Level::untested;
};

class List {
public:
    const char* open(const void* bytes, std::size_t size);     // nullptr when all is well, else what is wrong
    std::size_t count() const { return patterns_; }
    Pattern pattern(std::size_t n) const;                       // most used first, those of clothing before the others
    std::size_t find(std::uint32_t id) const;                   // count() when the pattern is not in the list
    std::size_t kinds() const { return kinds_; }
    std::string_view kind(std::size_t n) const;
    Piece piece(std::uint32_t id) const;
    Fit fit(std::uint32_t piece, std::uint32_t pattern) const;
    // Best first: proven, in the game, likely (seen on more drawings first), untested. What the piece has now is left out. does_not_work comes only
    // when at_least asks for it. limit 0: all.
    std::vector<Offer> offers(std::uint32_t piece, Level at_least = Level::likely, std::size_t limit = 0) const;
    // This piece with this pattern, or with this palette and numbers, was saved in the real game and was still there after a restart
    bool kept(std::uint32_t piece, std::uint32_t pattern, std::uint32_t palette = 0, const std::uint8_t* numbers = nullptr) const;
    std::vector<Color> colors(std::uint32_t piece) const;       // empty for a piece with a pattern: that keeps its own colors

private:
    struct Part { std::uint32_t at = 0, count = 0; };
    enum : int { kPatterns, kGroups, kOwn, kNear, kColorings, kPieces, kTable, kTries, kWords, kText, kParts };
    template <class T> T get(int part, std::size_t offset) const;
    std::string_view words(std::size_t at) const;               // the text a number in the file stands for
    std::size_t row(std::uint32_t piece) const;                 // of kPieces; its count when unknown
    bool drawn_the_same(std::size_t a, std::size_t b) const;
    bool group_has(std::size_t group, std::uint16_t pattern) const;
    Fit judge(std::size_t row, std::uint16_t pattern) const;

    const std::uint8_t* body_ = nullptr;
    Part parts_[kParts]{};
    std::uint32_t patterns_ = 0, kinds_ = 0;
    std::uint32_t lists_[4]{};                                  // where the names of kinds, colors, looks and fabrics begin in kWords
};

} // namespace ace::patterns
