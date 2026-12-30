#include "pattern_rows.hpp"

#include <algorithm>
#include <cstdio>

namespace ace {
namespace {
using patterns::Level;
using patterns::Offer;
std::string lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c += 32;
    return out;
}
std::vector<std::string> split(std::string_view words)
{
    std::vector<std::string> out;
    for (std::size_t at = 0; at < words.size();) {
        const std::size_t end = std::min(words.find(' ', at), words.size());
        if (end > at) {
            std::string w = lower(words.substr(at, end - at));
            if (w == "grey") // the list writes it the other way
                w = "gray";
            if (w.starts_with("0x") && w.size() == 10)
                w.erase(0, 2);
            out.push_back(std::move(w));
        }
        at = end + 1;
    }
    return out;
}
bool found(const std::string& text, const std::vector<std::string>& words)
{
    return std::all_of(words.begin(), words.end(), [&](const std::string& w) { return text.find(w) != std::string::npos; });
}
void count(std::vector<PatternWord>& in, std::string_view word)
{
    const auto it = std::find_if(in.begin(), in.end(), [&](const PatternWord& w) { return w.word == word; });
    if (it == in.end())
        in.push_back({std::string(word), 1});
    else
        ++it->count;
}
void sort(std::vector<PatternWord>& words)
{
    std::stable_sort(words.begin(), words.end(), [](const PatternWord& a, const PatternWord& b) { return a.count > b.count; });
}
constexpr struct { std::string_view word; std::uint32_t rgb; } kWords[] = { // as in connect_lists.cpp, so that a color looks the same on every page
    {"white", 0xFFFFFF}, {"silver", 0xC3C9D1}, {"gray", 0x85888C}, {"black", 0x101010}, {"cream", 0xF6EBCB}, {"beige", 0xDCC6A0}, {"khaki", 0xB5A273}, {"brown", 0x7B4A2A},
    {"gold", 0xD9A520}, {"yellow", 0xFFDD2E}, {"orange", 0xFF8A1F}, {"red", 0xE8202E}, {"pink", 0xFF7DB4}, {"purple", 0x8D45D6}, {"navy", 0x1F2F6E}, {"blue", 0x2F7DF0},
    {"teal", 0x1F9E9A}, {"green", 0x2FA84F}, {"olive", 0x727531}, {"many colors", kManyColours}};
constexpr std::string_view kNotKnown = "not known";
} // namespace

std::uint32_t rgb_of(std::string_view word)
{
    for (const auto& w : kWords)
        if (w.word == word)
            return w.rgb;
    return 0x808080;
}
std::string shown_word(std::string_view word)
{
    std::string out(word);
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z')
        out[0] -= 32;
    return out;
}
std::string about(const patterns::Pattern& p)
{
    std::string colors;
    for (int i = 0; i < 3; ++i)
        if (!p.colors[i].empty())
            colors += (i == 0 ? "" : i == 2 || p.colors[2].empty() ? " and " : ", ") + std::string(p.colors[i]);
    std::string out;
    for (const std::string& part : {p.look == kNotKnown ? std::string() : std::string(p.look), std::string(p.fabric), colors})
        if (!part.empty())
            out += (out.empty() ? "" : ", ") + part;
    return shown_word(out);
}
LevelText level_text(Level level)
{
    switch (level) {
    case Level::proven: return {"Works", "We saw it on this very piece in the real game."};
    case Level::in_the_game: return {"The game has it", "The game has this shape with this pattern. Ace has not tried it yet."};
    case Level::likely: return {"Likely", "The game has it on pieces like this one, but nobody has tried it here."};
    case Level::untested: return {"Untested", "Nobody has tried it on this piece. It may look wrong or not show at all. Undo takes it off."};
    case Level::does_not_work: return {"Doesn't show here", "We tried it in the real game, here or on a piece that is drawn the same. It doesn't show."};
    case Level::has_it: return {"Its own", "The piece has this one from the game."};
    case Level::not_possible: break;
    }
    return {"Not possible", "Ace can't change this piece."};
}

PatternRows pattern_rows(const patterns::List& list, std::uint32_t piece, const PatternFilter& f)
{
    PatternRows out;
    const std::vector<std::string> words = split(f.words);
    std::vector<Offer> bad;
    for (const Offer& o : list.offers(piece, Level::does_not_work)) {
        const patterns::Pattern p = list.pattern(o.pattern);
        if (!p.clothing) // known from nails and piercings only
            continue;
        ++out.all;
        bool fits = words.empty();
        if (!fits) {
            char id[12];
            std::snprintf(id, sizeof id, " %08x", p.id);
            std::string text = lower(p.name) + ' ' + (p.look == kNotKnown ? std::string() : std::string(p.look)) + ' ' + std::string(p.fabric) + id;
            for (const std::string_view c : p.colors)
                text += ' ' + std::string(c);
            fits = found(text, words);
        }
        const bool look = f.look.empty() || p.look == f.look;
        const bool color = f.color.empty() || std::find(std::begin(p.colors), std::end(p.colors), f.color) != std::end(p.colors);
        const bool chance = !f.good_chance || o.level >= Level::likely;
        out.without_words += look && color && chance;
        out.without_chance += fits && look && color;
        if (fits && color && chance && p.look != kNotKnown)
            count(out.looks, p.look);
        if (fits && look && chance)
            for (const std::string_view c : p.colors)
                if (!c.empty())
                    count(out.colors, c);
        if (!fits || !look || !color || !chance)
            continue;
        if (o.level == Level::does_not_work)
            bad.push_back(o);
        else if (p.id == kPurpleCamo && o.level >= Level::likely)
            out.rows.insert(out.rows.begin(), o);
        else
            out.rows.push_back(o);
    }
    out.rows.insert(out.rows.end(), bad.begin(), bad.end());
    sort(out.looks);
    sort(out.colors);
    return out;
}
std::vector<patterns::Color> color_rows(const patterns::List& list, std::uint32_t piece, std::string_view typed, std::string_view color)
{
    const std::vector<std::string> words = split(typed);
    std::vector<patterns::Color> out = list.colors(piece);
    std::erase_if(out, [&](const patterns::Color& c) { return (!color.empty() && c.word != color) || !found(lower(c.name), words); });
    std::stable_sort(out.begin(), out.end(), [](const patterns::Color& a, const patterns::Color& b) { return (a.level == Level::proven) > (b.level == Level::proven); });
    return out;
}

} // namespace ace
