// The reader against the generator: every answer in expected.txt (test_data.py), the cases we know from the real game, and damaged files.
#include "../patterns.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>

using namespace ace::patterns;
namespace {
int wrong = 0, checks = 0;
void check(bool ok, const std::string& what) {
    ++checks;
    if (!ok && ++wrong <= 30) std::printf("WRONG %s\n", what.c_str());
}
std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xffffffff;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; ++i) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1))); }
    return ~c;
}
std::string hex(std::uint32_t v) { char b[9]; std::snprintf(b, sizeof b, "%08x", v); return b; }
std::uint32_t num(const std::string& s) { return static_cast<std::uint32_t>(std::strtoul(s.c_str(), nullptr, 16)); }
using Bytes = std::vector<std::uint8_t>;
// an exact copy on the heap, so that the address checker sees a step past the end
const char* open_copy(List& l, const Bytes& b, std::unique_ptr<std::uint8_t[]>& keep) {
    keep = std::make_unique<std::uint8_t[]>(b.size() ? b.size() : 1);
    if (!b.empty()) std::memcpy(keep.get(), b.data(), b.size());
    return l.open(keep.get(), b.size());
}
void use(const List& l) {       // read everything a menu could read
    std::size_t sum = 0;
    for (std::size_t i = 0; i < l.count(); i += 37) { const Pattern p = l.pattern(i); sum += p.name.size() + p.look.size() + p.fabric.size() + p.kind.size(); }
    for (const std::uint32_t k : {0x858eaa22u, 0x3d087751u, 0x3eb23070u, 0x052e6d72u, 0u, 0xffffffffu}) sum += l.offers(k, Level::untested, 50).size() + l.colors(k).size() + static_cast<std::size_t>(l.fit(k, 0xf5dc2c7d).level);
    if (sum == 1) std::printf(" ");
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::ifstream f(argv[1], std::ios::binary);
    const Bytes bytes((std::istreambuf_iterator<char>(f)), {});
    List l;
    std::unique_ptr<std::uint8_t[]> keep;
    const char* e = open_copy(l, bytes, keep);
    check(!e, std::string("open: ") + (e ? e : ""));
    if (e) return 1;

    std::ifstream x(argv[2]);
    std::string line, kind;
    std::size_t answers = 0;
    while (std::getline(x, line)) {
        std::istringstream in(line);
        std::string id;
        in >> kind >> id;
        const auto piece = num(id);
        ++answers;
        if (kind == "F") {
            std::string pat; int level, alike;
            in >> pat >> level >> alike;
            const Fit got = l.fit(piece, num(pat));
            check(static_cast<int>(got.level) == level && got.alike == alike, line + " got " + std::to_string(static_cast<int>(got.level)) + " " + std::to_string(got.alike));
            check((got.level == Level::not_possible) == (got.no != No::fine), "no reason: " + line);
        } else if (kind == "O") {
            std::size_t all, good; std::string sum;
            in >> all >> good >> sum;
            const auto list = l.offers(piece, Level::untested);
            Bytes b;
            for (const auto& o : list) for (const int v : {o.pattern & 255, o.pattern >> 8, static_cast<int>(o.level), o.alike & 255, o.alike >> 8}) b.push_back(static_cast<std::uint8_t>(v));
            check(list.size() == all && hex(crc32(b.data(), b.size())) == sum, line + " got " + std::to_string(list.size()));
            const auto best = l.offers(piece);
            check(best.size() == good, "likely and better: " + line + " got " + std::to_string(best.size()));
            for (std::size_t i = 0; i < best.size(); ++i) check(best[i].pattern == list[i].pattern && best[i].level >= Level::likely, "order: " + line);
            check(l.offers(piece, Level::untested, 5).size() == std::min<std::size_t>(5, all), "limit");
        } else if (kind == "C") {
            std::size_t n; in >> n;
            const auto c = l.colors(piece);
            check(c.size() == n, line.substr(0, 40) + " colors " + std::to_string(c.size()));
            std::string want;
            for (std::size_t i = 0; i < n && i < c.size() && in >> want; ++i) {
                const std::string got = hex(c[i].palette) + "," + std::to_string(c[i].numbers[0]) + "," + std::to_string(c[i].numbers[1]) + "," + std::to_string(c[i].numbers[2]) + "," + std::to_string(static_cast<int>(c[i].level)) + "," + c[i].name;
                for (char& ch : want) if (ch == '_') ch = ' ';
                check(got == want, want + " got " + got);
            }
        } else if (kind == "P") {
            const std::size_t i = l.find(piece);
            check(i < l.count(), line);
            const Pattern p = l.pattern(i);
            std::string got = std::string(p.name) + "|" + std::string(p.look) + "|" + std::string(p.fabric) + "|";
            for (int k = 0; k < 3; ++k) if (!p.colors[k].empty()) got += (k ? "," : "") + std::string(p.colors[k]);
            got += "|" + std::string(p.kind) + "|" + hex(p.on_jason) + "|" + hex(p.on_lucia) + "|" + std::to_string(p.shapes) + "|" + std::to_string(p.pieces);
            check(line.substr(11) == got, line + " got " + got);
            check(p.has_rgb == (p.measured || !p.colors[0].empty()), "dot without a color");
        } else check(false, "unknown line " + line);
    }
    check(answers > 30000, "too few answers: " + std::to_string(answers));

    // what was seen in the real game
    const auto is = [&](std::uint32_t a, std::uint32_t b, Level v) { check(l.fit(a, b).level == v, hex(a) + " with " + hex(b)); };
    for (const std::uint32_t k : {0x858eaa22u, 0x3d087751u, 0x052e6d72u}) is(k, 0xf5dc2c7d, Level::proven);
    is(0x858eaa22, 0x0e666096, Level::proven); is(0x4146e0e7, 0x0e666096, Level::proven); is(0x052e6d72, 0x826b2ca0, Level::proven); is(0x052e6d72, 0xa27d45e6, Level::proven);
    is(0x3d087751, 0x0e666096, Level::does_not_work); is(0x052e6d72, 0x0e666096, Level::does_not_work);
    check(l.fit(0x858eaa22, 0x12345678).level == Level::untested && l.fit(0x12345678, 0xf5dc2c7d).no == No::unknown_piece, "unknown numbers");
    check(l.offers(0x858eaa22).size() > 2 && l.offers(0x858eaa22)[0].level == Level::proven, "the vest's best offer");
    for (const auto& o : l.offers(0x3d087751, Level::untested)) check(l.pattern(o.pattern).id != 0x0e666096, "offers what does not work");
    check(l.colors(0x858eaa22).empty() && !l.colors(0x3eb23070).empty(), "colors only without a pattern");
    // hats and the like: the maker refuses them, so the list says why and offers nothing
    for (const std::uint32_t k : {0xfffa49a7u, 0xff8811c0u, 0xffac5c27u, 0xe8162d66u}) {
        check(l.piece(k).no == No::game_moves_it && l.fit(k, 0xf5dc2c7d).no == No::game_moves_it && l.fit(k, 0x12345678).no == No::game_moves_it, hex(k) + " can't be changed");
        check(l.offers(k, Level::untested).empty() && l.colors(k).empty(), hex(k) + " gets no offers");
    }
    // a pattern nobody knows may let the skin show
    check(l.piece(0x0021373e).underwear && l.fit(0x0021373e, 0x12345678).no == No::underwear && l.fit(0x0021373e, 0x7720c4c2).no == No::see_through, "underwear with an unknown and a see-through pattern");
    // the game itself has such pairs. Ace makes none of them
    for (const auto& [piece, pattern] : {std::pair{0x02e4bec3u, 0x7730659eu}, {0x02541ae6u, 0xc107e670u}, {0x00aad5dbu, 0x7730659eu}, {0x00410e74u, 0xc107e670u}}) check(l.piece(piece).must_cover && l.fit(piece, pattern).level == Level::not_possible && l.fit(piece, pattern).no == No::see_through, "a lace pattern on underwear or swimwear");
    std::size_t thin_offers = 0, cover = 0;
    for (std::size_t n = 0; n < l.count(); ++n) if (l.pattern(n).maybe_see_through) for (const std::uint32_t k : {0x02e4bec3u, 0x02541ae6u, 0x00aad5dbu, 0x056ee44fu, 0x00410e74u}) ++cover, thin_offers += l.fit(k, l.pattern(n).id).no != No::see_through && l.fit(k, l.pattern(n).id).level != Level::has_it;
    check(cover > 500 && !thin_offers, "see-through patterns on five pieces that have to cover");
    // what stayed in a save, and what was only seen
    check(l.kept(0x052e6d72, 0xf5dc2c7d) && l.kept(0xfffc9516, 0x826b2ca0) && !l.kept(0x858eaa22, 0xf5dc2c7d) && !l.kept(0x858eaa22, 0x0e666096) && !l.kept(0x052e6d72, 0x826b2ca0), "which pairs stayed in a save");
    // the navy try could not show anything, so nothing is proven by it
    for (const auto& c : l.colors(0x3eb23070)) check(c.level != Level::proven || c.palette == 0x05317603, "only purple is proven on the gloves: " + c.name);
    bool purple = false;
    for (const auto& c : l.colors(0x3eb23070)) purple |= c.palette == 0x05317603 && c.numbers[0] == 156 && c.numbers[1] == 156 && c.word == "purple" && c.level == Level::proven;
    check(purple, "purple gloves are proven");
    for (int i = 0; i <= 8; ++i) check((i >= 7 || *text(static_cast<Level>(i)) != 0) && (i == 0 || *text(static_cast<No>(i)) != 0), "a text is missing");

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) (void)l.offers(0x052e6d72, Level::untested);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 20;

    // damaged files: refused, or (with a right check sum) refused or harmless
    int refused = 0, harmless = 0;
    for (std::size_t n : {std::size_t{0}, std::size_t{7}, std::size_t{23}, std::size_t{103}, std::size_t{104}, bytes.size() / 2, bytes.size() - 1}) {
        List d; std::unique_ptr<std::uint8_t[]> k;
        check(open_copy(d, Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(n)), k) != nullptr, "a cut file was taken"); use(d);
    }
    std::uint32_t seed = 12345;
    const auto rnd = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
    for (int i = 0; i < 300; ++i) {
        Bytes b = bytes;
        const std::size_t at = i % 3 == 0 ? 24 + rnd() % 80 : 24 + rnd() % (b.size() - 24);
        const auto v = static_cast<std::uint8_t>(rnd() | 1);
        b[at] ^= v;
        List d; std::unique_ptr<std::uint8_t[]> k;
        if (i % 2) check(open_copy(d, b, k) != nullptr, "a changed file was taken");
        else {
            const std::uint32_t c = crc32(b.data() + 24, b.size() - 24);        // somebody made the check sum right again
            std::memcpy(b.data() + 16, &c, 4);
            (open_copy(d, b, k) ? refused : harmless)++;
        }
        use(d);
    }
    std::printf("%zu patterns, %zu answers compared, %d checks, one full list %.1f ms, broken files: %d refused, %d harmless\n", l.count(), answers, checks, ms, refused, harmless);
    std::printf("test_patterns: %d wrong\n", wrong);
    return wrong != 0;
}
