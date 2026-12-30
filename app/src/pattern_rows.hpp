// Which patterns the page shows for a piece, in which order and with which words. No drawing, no game: any thread.
#pragma once

#include "pattern_desk.hpp"

namespace ace {

inline constexpr std::uint32_t kPurpleCamo = 0xF5DC2C7D; // seen on three pieces in the real game, and after a restart: the first card wherever it has a good chance

struct PatternFilter {
    std::string words;          // every word has to be found: in the name, look, fabric, colors, or the number typed as hex
    std::string look, color;    // words of the list, "camo", "purple". Empty: all
    bool good_chance = false;   // leaves "Untested" out, and what doesn't show
    bool operator==(const PatternFilter&) const = default;
};
struct PatternWord { std::string word; int count = 0; }; // count: how many there are with the other filters as they are
struct PatternRows {
    std::vector<patterns::Offer> rows;       // proven, in the game, likely, untested, and last what doesn't show
    std::vector<PatternWord> looks, colors;  // to filter by, the most used first
    int all = 0, without_words = 0, without_chance = 0; // of the piece; and how many there would be without the words, and without "Good chance"
};
PatternRows pattern_rows(const patterns::List& list, std::uint32_t piece, const PatternFilter& filter);

std::vector<patterns::Color> color_rows(const patterns::List& list, std::uint32_t piece, std::string_view words, std::string_view color); // the same for a piece without a pattern

std::uint32_t rgb_of(std::string_view color_word); // for a dot. kManyColours: more than one. 0x808080 for a word nobody knows
std::string shown_word(std::string_view word);     // "many colors" -> "Many colors"
std::string about(const patterns::Pattern& p);     // the second line of a card: "Camo, purple, orange and navy". Only what is known
struct LevelText { const char* name; const char* says; };
LevelText level_text(patterns::Level level);       // the label, and one sentence for the panel
constexpr bool can_try(patterns::Level l) { return l >= patterns::Level::untested && l != patterns::Level::has_it; }

} // namespace ace
