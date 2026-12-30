// The parts of the page Patterns that need no game: Ace's own code, and which cards there are in which order.
//   patterns_test <folder with ace-patterns.bin and ace-items.bin>
#include "pattern_code.hpp"
#include "pattern_rows.hpp"

#include "items.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

using namespace ace;
using patterns::Level;
namespace {
int failures = 0, checks = 0;
void expect(bool ok, const std::string& what) { ++checks; if (!ok) ++failures, std::printf("FAIL %s\n", what.c_str()); }
bool same(const NewLook& a, const NewLook& b) { return a == b; }

void codes()
{
    const NewLook vest{.original = 0x858EAA22, .pattern = kPurpleCamo}, gloves{.original = 0x3EB23070, .palette = 0x3B8B3457, .numbers = {175, 16, 175}};
    for (const NewLook& l : {vest, gloves}) {
        const std::string code = write_look_code(l);
        std::printf("     %s\n", code.c_str());
        const LookCode back = read_look_code(code);
        expect(back.ours && back.problem.empty() && same(back.look, l), "a code comes back as it was: " + back.problem);
        std::string low = "  \r\n" + code + "\t ";
        for (char& c : low) if (c >= 'A' && c <= 'Z') c += 32;
        expect(same(read_look_code(low).look, l), "small letters and blanks around it do not matter");
        // one letter wrong, one letter less, one more, two changed places: never another look
        int through = 0, tried = 0;
        const auto bad = [&](const std::string& s) { ++tried; const LookCode c = read_look_code(s); through += c.look.any() || (c.ours && c.problem.empty()); };
        for (std::size_t i = 0; i < code.size(); ++i) {
            for (const char c : std::string("0123456789ABCDEFPCGXZ- .\0\xC3", 26)) if (c != code[i]) { std::string s = code; s[i] = c; bad(s); s = code; s.insert(i, 1, c); if (c != ' ' || i) bad(s); }
            std::string s = code;
            s.erase(i, 1), bad(s), bad(code.substr(0, i));
            if (i && code[i] != code[i - 1]) s = code, std::swap(s[i], s[i - 1]), bad(s);
        }
        for (const char* more : {"0", "-", "-00", " x", "\nACE-LOOK-1-P-858EAA22-F5DC2C7D-00000000"}) bad(code + more);
        expect(!through, std::to_string(through) + " of " + std::to_string(tried) + " damaged codes were taken");
    }
    expect(write_look_code({}).empty() && write_look_code({.original = 1}).empty() && write_look_code({.original = 1, .pattern = 2, .palette = 3}).empty(), "no code for something that makes no sense");
    for (const char* s : {"", "   ", "ACE", "SG1:abcdef", "0x858EAA22", "LOOK-ACE-1"}) expect(!read_look_code(s).ours, std::string("not one of ours: ") + s);
    const LookCode newer = read_look_code("ACE-LOOK-2-P-858EAA22-F5DC2C7D-12345678");
    expect(newer.ours && !newer.look.any() && newer.problem.find("newer Ace") != std::string::npos, "a newer code: " + newer.problem);
    for (const char* s : {"ACE-LOOK", "ACE-LOOK-", "ACE-LOOKS-1-P", "ACE-LOOK-0-P-858EAA22-F5DC2C7D-12345678", "ACE-LOOK-1-P-00000000-F5DC2C7D-12345678", "ACE-LOOK--------------------", "ACE-LOOK-1-P-858EAA22-F5DC2C7D-0"}) {
        const LookCode c = read_look_code(s);
        expect(c.ours && !c.look.any() && c.problem.find("damaged") != std::string::npos, std::string("damaged: ") + s);
    }
    expect(!read_look_code("ACE-LOOK-1-" + std::string(1'000'000, 'A')).look.any(), "a very long text");
    std::mt19937 dice(7); // noise behind our own beginning
    int taken = 0;
    for (int i = 0; i < 200'000; ++i) {
        std::string s = "ACE-LOOK-1-P-";
        for (unsigned n = dice() % 40; n--;) s += "0123456789ABCDEF-"[dice() % 17];
        taken += read_look_code(s).look.any();
    }
    expect(!taken, "noise was taken: " + std::to_string(taken));
}

void rows(const patterns::List& list, const items::Index& index)
{
    const auto show = [&](std::uint32_t piece, const PatternFilter& f) { return pattern_rows(list, piece, f); };
    for (const std::uint32_t piece : {0x858EAA22u, 0x3D087751u, 0x052E6D72u}) {
        const PatternRows all = show(piece, {});
        expect(!all.rows.empty() && list.pattern(all.rows[0].pattern).id == kPurpleCamo && all.rows[0].level == Level::proven, "the purple camo is the first card where it was seen");
        bool order = true, clothing = true, own = false;
        int last = 9;
        for (std::size_t i = 1; i < all.rows.size(); ++i) {
            const int level = static_cast<int>(all.rows[i].level);
            order = order && level <= last;
            last = level;
            clothing = clothing && list.pattern(all.rows[i].pattern).clothing;
            own = own || all.rows[i].level == Level::has_it;
        }
        expect(order, "from proven down to untested, what doesn't show comes last");
        expect(clothing && !own, "no pattern from nails, and not the one it has already");
        expect(all.all == static_cast<int>(all.rows.size()), "nothing is left out without a filter");
        const PatternRows good = show(piece, {.good_chance = true});
        expect(!good.rows.empty() && good.rows.size() < all.rows.size() && good.rows.back().level >= Level::likely && good.without_chance == all.all, "Good chance leaves the untested ones out, and says how many");
        const PatternRows camo = show(piece, {.look = "camo", .color = "purple"});
        bool fits = !camo.rows.empty();
        for (const auto& o : camo.rows) { const auto p = list.pattern(o.pattern); fits = fits && p.look == "camo" && (p.colors[0] == "purple" || p.colors[1] == "purple" || p.colors[2] == "purple"); }
        expect(fits, "purple camo is purple and camo");
        const auto of = [](const std::vector<PatternWord>& l, const char* w) { for (const auto& x : l) if (x.word == w) return x.count; return 0; };
        expect(of(show(piece, {.color = "purple"}).looks, "camo") == static_cast<int>(camo.rows.size()) && of(show(piece, {.look = "camo"}).colors, "purple") == static_cast<int>(camo.rows.size()), "the number beside a word is what comes when it is picked");
        const PatternRows words = show(piece, {.words = "Purple  CAMO"}), id = show(piece, {.words = "0xf5dc2c7d"});
        expect(!words.rows.empty() && list.pattern(words.rows[0].pattern).id == kPurpleCamo, "words are found in any order and size");
        expect(id.rows.size() == 1 && list.pattern(id.rows[0].pattern).id == kPurpleCamo, "and the number: " + std::to_string(id.rows.size()));
        const PatternRows none = show(piece, {.words = "qqqqq"});
        expect(none.rows.empty() && none.without_words == all.all, "nothing found: how many there would be");
    }
    const PatternRows plain = show(0x3EB23070, {});
    expect(!plain.rows.empty() && list.pattern(plain.rows[0].pattern).id != kPurpleCamo, "where the purple camo is only untested it does not stand first");
    expect(show(0x12345678, {}).rows.empty(), "a piece nobody knows");
    const auto colors = color_rows(list, 0x3EB23070, {}, {}), red = color_rows(list, 0x3EB23070, {}, "red");
    bool ok = !red.empty() && red.size() < colors.size();
    for (const auto& c : red) ok = ok && c.word == "red";
    expect(ok, "colors by their word: " + std::to_string(red.size()) + " of " + std::to_string(colors.size()));
    expect(color_rows(list, 0x858EAA22, {}, {}).empty(), "no colors for a piece with a pattern");

    // over the whole list: the rule for underwear, and words that a dot is known for
    int underwear = 0, wrong = 0, dots = 0;
    std::size_t longest = 0;
    std::string name;
    for (std::size_t i = 0; i < list.count(); ++i) {
        const auto p = list.pattern(i);
        for (const auto c : p.colors) dots += !c.empty() && rgb_of(c) == 0x808080;
        if (p.name.size() > longest) longest = p.name.size(), name = p.name;
    }
    for (std::uint32_t i = 0; i < index.size(); ++i) {
        const auto p = list.piece(index.at(i).id);
        if (!p.must_cover || p.no != patterns::No::fine || underwear >= 400) continue;
        ++underwear;
        for (const auto& o : list.offers(p.id, Level::untested)) wrong += list.fit(p.id, list.pattern(o.pattern).id).no != patterns::No::fine || list.pattern(o.pattern).maybe_see_through;
    }
    std::printf("     %d pieces of underwear or swimwear looked at, the longest pattern name: %s\n", underwear, name.c_str());
    expect(!dots, "colors without a dot: " + std::to_string(dots));
    expect(underwear > 0 && !wrong, "underwear only gets what the list allows");
    for (const Level l : {Level::not_possible, Level::does_not_work, Level::untested, Level::likely, Level::in_the_game, Level::proven, Level::has_it}) expect(*level_text(l).name && *level_text(l).says && can_try(l) == (l == Level::untested || l == Level::likely || l == Level::in_the_game || l == Level::proven), "every label has its words");
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    std::ifstream in(std::string(argv[1]) + "/ace-patterns.bin", std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>(in), {});
    patterns::List list;
    if (const char* why = list.open(bytes.data(), bytes.size())) return std::printf("FAIL %s\n", why), 1;
    items::Index index;
    if (index.open(std::filesystem::path(std::string(argv[1]) + "/ace-items.bin").c_str()) != items::Error::none) return std::puts("FAIL no item list"), 1;
    codes();
    rows(list, index);
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
