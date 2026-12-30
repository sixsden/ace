#include "patterns.hpp"

#include <algorithm>
#include <cstring>

namespace ace::patterns {
namespace {
constexpr std::size_t kSize[]{44, 20, 2, 2, 8, 20, 16, 28, 4, 1};       // of one entry; the layout is in make_patterns.py, pack()
constexpr std::uint8_t kMoves = 1, kOwnPicture = 2, kHasPrint = 8, kCovers = 16, kMustCover = 32;
constexpr std::uint8_t kYes = 1, kKept = 2, kAverage = 4, kUnclear = 8;
constexpr std::size_t kHead = 8 + 4 + 4 + 4 + 4, kBody = kHead + 10 * 8;

std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xffffffff;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; ++i) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}
template <class T> T load(const std::uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
} // namespace

const char* text(Level l) {
    switch (l) {
    case Level::not_possible: return "Not possible";
    case Level::does_not_work: return "Doesn't show on this piece";
    case Level::untested: return "Untested";
    case Level::likely: return "Likely";
    case Level::in_the_game: return "The game has it";
    case Level::proven: return "Works";
    case Level::has_it: return "On it now";
    }
    return "";
}
const char* text(No n) {
    switch (n) {
    case No::fine: return "";
    case No::no_drawing: return "Ace doesn't know this piece well enough";
    case No::nobody_has_it: return "Ace can't get this piece";
    case No::not_kept: return "The game doesn't keep a copy of this piece. Pick another piece under All clothing";
    case No::has_a_pattern: return "This piece has a pattern, and that keeps its own colors";
    case No::underwear: return "Underwear only takes patterns the game uses on underwear";
    case No::unknown_piece: return "Ace doesn't know this piece";
    case No::game_moves_it: return "The game moves these between storage places by itself";
    case No::see_through: return "This pattern may be see-through, so it doesn't go on underwear or swimwear";
    }
    return "";
}

template <class T> T List::get(int part, std::size_t offset) const { return load<T>(body_ + parts_[part].at + offset); }

const char* List::open(const void* bytes, std::size_t size) {
    *this = List{};
    const auto* p = static_cast<const std::uint8_t*>(bytes);
    if (!p || size < kBody) return "The pattern list is too short";
    if (std::memcmp(p, "ACEPATT1", 8) != 0) return "This is not a pattern list";
    if (load<std::uint32_t>(p + 8) != 2 || load<std::uint32_t>(p + 20) != kParts) return "This pattern list is for another version of Ace";
    if (load<std::uint32_t>(p + 12) != size - kBody) return "The pattern list is not complete";
    if (load<std::uint32_t>(p + 16) != crc32(p + kHead, size - kHead)) return "The pattern list is damaged";
    List l;
    l.body_ = p + kBody;
    const std::size_t body = size - kBody;
    for (int i = 0; i < kParts; ++i) {
        l.parts_[i] = {load<std::uint32_t>(p + kHead + 8 * i), load<std::uint32_t>(p + kHead + 8 * i + 4)};
        if (l.parts_[i].at > body || l.parts_[i].count > (body - l.parts_[i].at) / kSize[i]) return "The pattern list is damaged (part)";
    }
    const auto n = [&](int part) { return std::size_t{l.parts_[part].count}; };
    if (n(kText) == 0 || l.get<std::uint8_t>(kText, n(kText) - 1) != 0) return "The pattern list is damaged (text)";
    std::size_t lens[4]{}, at = 0;
    for (int i = 0; i < 4; ++i) {       // kinds, colors, looks, fabrics
        if (at >= n(kWords)) return "The pattern list is damaged (words)";
        lens[i] = l.get<std::uint32_t>(kWords, 4 * at++);
        if (lens[i] > n(kWords) - at || lens[i] > 255) return "The pattern list is damaged (words)";
        l.lists_[i] = static_cast<std::uint32_t>(at);
        for (std::size_t k = 0; k < lens[i]; ++k) if (l.get<std::uint32_t>(kWords, 4 * at++) >= n(kText)) return "The pattern list is damaged (words)";
    }
    if (lens[0] == 0 || lens[0] > 64 || n(kPatterns) >= kNone || n(kGroups) >= kNone) return "The pattern list is damaged (size)";
    for (std::size_t i = 0; i < n(kPatterns); ++i) {
        const std::size_t o = i * kSize[kPatterns];
        const auto color = [&](std::size_t k) { const auto c = l.get<std::uint8_t>(kPatterns, o + 36 + k); return c == 255 || c < lens[1]; };
        if (l.get<std::uint32_t>(kPatterns, o + 4) >= n(kText) || l.get<std::uint8_t>(kPatterns, o + 32) >= lens[2] || l.get<std::uint8_t>(kPatterns, o + 33) > 4 || l.get<std::uint8_t>(kPatterns, o + 34) >= lens[3]
            || l.get<std::uint8_t>(kPatterns, o + 35) > 4 || !color(0) || !color(1) || !color(2) || l.get<std::uint32_t>(kPatterns, o + 40) >= lens[0]) return "The pattern list is damaged (pattern)";
    }
    for (std::size_t i = 0; i < n(kGroups); ++i) {
        const std::size_t o = i * kSize[kGroups];
        const int part[]{kOwn, kNear, kColorings};
        for (std::size_t k = 0; k < 3; ++k) {
            const std::size_t first = l.get<std::uint32_t>(kGroups, o + 4 * k), many = l.get<std::uint16_t>(kGroups, o + 12 + 2 * k);
            if (first > n(part[k]) || many > n(part[k]) - first) return "The pattern list is damaged (group)";
        }
    }
    for (std::size_t i = 0; i < n(kOwn); ++i) if (l.get<std::uint16_t>(kOwn, 2 * i) >= n(kPatterns)) return "The pattern list is damaged (own)";
    for (std::size_t i = 0; i < n(kNear); ++i) if (l.get<std::uint16_t>(kNear, 2 * i) >= n(kGroups)) return "The pattern list is damaged (alike)";
    std::uint32_t last = 0;
    for (std::size_t i = 0; i < n(kPieces); ++i) {
        const std::size_t o = i * kSize[kPieces];
        const auto id = l.get<std::uint32_t>(kPieces, o);
        const auto group = l.get<std::uint16_t>(kPieces, o + 8), pattern = l.get<std::uint16_t>(kPieces, o + 10);
        const auto no = l.get<std::uint8_t>(kPieces, o + 16);
        if (id <= last || (pattern != kNone && pattern >= n(kPatterns)) || (no > 3 && no != 7) || (group >= n(kGroups) && !(group == kNone && (no == 1 || no == 7)))) return "The pattern list is damaged (piece)";
        last = id;
    }
    for (std::size_t i = 0; i < n(kTable); ++i) if (l.get<std::uint8_t>(kTable, i * kSize[kTable] + 9) >= lens[1]) return "The pattern list is damaged (color)";
    for (std::size_t i = 0; i < n(kTries); ++i) if (l.get<std::uint32_t>(kTries, i * kSize[kTries] + 12) >= n(kText) || l.get<std::uint32_t>(kTries, i * kSize[kTries] + 16) >= n(kText)) return "The pattern list is damaged (try)";
    l.patterns_ = l.parts_[kPatterns].count;
    l.kinds_ = static_cast<std::uint32_t>(lens[0]);
    *this = l;
    return nullptr;
}

std::string_view List::words(std::size_t at) const { return reinterpret_cast<const char*>(body_ + parts_[kText].at + get<std::uint32_t>(kWords, 4 * at)); }
std::string_view List::kind(std::size_t n) const { return n < kinds_ ? words(lists_[0] + n) : std::string_view{}; }

Pattern List::pattern(std::size_t n) const {
    Pattern p;
    if (n >= patterns_) return p;
    const std::size_t o = n * kSize[kPatterns];
    const auto byte = [&](std::size_t k) { return get<std::uint8_t>(kPatterns, o + k); };
    p.id = get<std::uint32_t>(kPatterns, o);
    p.name = reinterpret_cast<const char*>(body_ + parts_[kText].at + get<std::uint32_t>(kPatterns, o + 4));
    p.on_jason = get<std::uint32_t>(kPatterns, o + 8);
    p.on_lucia = get<std::uint32_t>(kPatterns, o + 12);
    p.rgb = get<std::uint32_t>(kPatterns, o + 16);
    p.kinds = get<std::uint64_t>(kPatterns, o + 20);
    p.shapes = get<std::uint16_t>(kPatterns, o + 28);
    p.pieces = get<std::uint16_t>(kPatterns, o + 30);
    p.look = words(lists_[2] + byte(32));
    p.look_from = static_cast<From>(byte(33));
    p.fabric = words(lists_[3] + byte(34));
    p.color_from = static_cast<From>(byte(35));
    for (std::size_t k = 0; k < 3; ++k) if (byte(36 + k) != 255) p.colors[k] = words(lists_[1] + byte(36 + k));
    p.measured = byte(39) & 1;
    p.clothing = byte(39) & 2;
    p.maybe_see_through = byte(39) & 4;
    p.has_rgb = p.measured || !p.colors[0].empty();
    p.kind = kind(get<std::uint32_t>(kPatterns, o + 40));
    return p;
}
std::size_t List::find(std::uint32_t id) const {
    std::size_t i = 0;
    while (i < patterns_ && get<std::uint32_t>(kPatterns, i * kSize[kPatterns]) != id) ++i;
    return i;
}
std::size_t List::row(std::uint32_t piece) const {
    std::size_t a = 0, b = parts_[kPieces].count;
    while (a < b) {
        const std::size_t m = (a + b) / 2;
        const auto id = get<std::uint32_t>(kPieces, m * kSize[kPieces]);
        if (id == piece) return m;
        if (id < piece) a = m + 1; else b = m;
    }
    return parts_[kPieces].count;
}
Piece List::piece(std::uint32_t id) const {
    Piece p;
    p.id = id;
    const std::size_t r = row(id);
    if (r == parts_[kPieces].count) return p;
    const std::size_t o = r * kSize[kPieces];
    const auto byte = [&](std::size_t k) { return get<std::uint8_t>(kPieces, o + k); };
    p.palette = get<std::uint32_t>(kPieces, o + 4);
    p.pattern = get<std::uint16_t>(kPieces, o + 10);
    for (std::size_t k = 0; k < 3; ++k) p.numbers[k] = byte(12 + k);
    p.jason = byte(15) & 1;
    p.lucia = byte(15) & 2;
    p.no = static_cast<No>(byte(16));
    p.game_moves_it = byte(17) & kMoves;
    p.own_picture = byte(17) & kOwnPicture;
    p.has_print = byte(17) & kHasPrint;
    p.underwear = byte(17) & kCovers;
    p.must_cover = byte(17) & (kCovers | kMustCover);
    return p;
}

bool List::group_has(std::size_t group, std::uint16_t pattern) const {
    std::size_t a = get<std::uint32_t>(kGroups, group * kSize[kGroups]), b = a + get<std::uint16_t>(kGroups, group * kSize[kGroups] + 12);
    while (a < b) {
        const std::size_t m = (a + b) / 2;
        const auto v = get<std::uint16_t>(kOwn, 2 * m);
        if (v == pattern) return true;
        if (v < pattern) a = m + 1; else b = m;
    }
    return false;
}
// The same shape and pictures, the same palette and numbers: once both have one pattern, only a print can differ.
bool List::drawn_the_same(std::size_t a, std::size_t b) const {
    a *= kSize[kPieces]; b *= kSize[kPieces];
    if (get<std::uint16_t>(kPieces, a + 8) != get<std::uint16_t>(kPieces, b + 8) || get<std::uint32_t>(kPieces, a + 4) != get<std::uint32_t>(kPieces, b + 4)) return false;
    return get<std::uint32_t>(kPieces, a + 4) == 0 || (get<std::uint32_t>(kPieces, a + 12) & 0xffffff) == (get<std::uint32_t>(kPieces, b + 12) & 0xffffff);
}
Fit List::judge(std::size_t r, std::uint16_t pattern) const {
    const std::size_t o = r * kSize[kPieces];
    if (const auto no = static_cast<No>(get<std::uint8_t>(kPieces, o + 16)); no != No::fine) return {Level::not_possible, no, 0};
    if (get<std::uint16_t>(kPieces, o + 10) == pattern) return {Level::has_it, No::fine, 0};
    // whatever the game itself does: no exception for a pair it has, or one somebody has tried
    if ((get<std::uint8_t>(kPieces, o + 17) & (kCovers | kMustCover)) && (get<std::uint8_t>(kPatterns, pattern * kSize[kPatterns] + 39) & 4)) return {Level::not_possible, No::see_through, 0};
    const auto id = get<std::uint32_t>(kPieces, o), wanted = get<std::uint32_t>(kPatterns, pattern * kSize[kPatterns]);
    bool worked = false, failed = false;
    for (std::size_t i = 0; i < parts_[kTries].count; ++i) {
        const std::size_t t = i * kSize[kTries];
        const auto flags = get<std::uint8_t>(kTries, t + 23);
        if (get<std::uint32_t>(kTries, t + 4) != wanted || get<std::uint32_t>(kTries, t + 8) != 0 || (flags & (kAverage | kUnclear))) continue;
        const auto on = get<std::uint32_t>(kTries, t);
        if (on == id && (flags & kYes)) return {Level::proven, No::fine, 0};
        const std::size_t other = row(on);
        if (other < parts_[kPieces].count && drawn_the_same(other, r)) (flags & kYes ? worked : failed) = true;
    }
    if (failed) return {Level::does_not_work, No::fine, 0};
    const std::size_t group = get<std::uint16_t>(kPieces, o + 8), g = group * kSize[kGroups];
    if (group_has(group, pattern)) return {Level::in_the_game, No::fine, 0};
    std::uint16_t alike = 0;
    const std::size_t first = get<std::uint32_t>(kGroups, g + 4), many = get<std::uint16_t>(kGroups, g + 14);
    for (std::size_t i = first; i < first + many; ++i) alike += group_has(get<std::uint16_t>(kNear, 2 * i), pattern) ? 1 : 0;
    if ((get<std::uint8_t>(kPieces, o + 17) & kCovers) && alike == 0) return {Level::not_possible, No::underwear, 0};
    if (alike != 0 || worked) return {Level::likely, No::fine, alike};
    return {Level::untested, No::fine, 0};
}
Fit List::fit(std::uint32_t piece, std::uint32_t pattern) const {
    const std::size_t r = row(piece), p = find(pattern);
    if (r == parts_[kPieces].count) return {Level::not_possible, No::unknown_piece, 0};
    if (p == patterns_) { // a pattern no known piece has: nobody knows if it lets the skin show
        const std::size_t o = r * kSize[kPieces];
        const auto no = static_cast<No>(get<std::uint8_t>(kPieces, o + 16));
        if (no != No::fine) return {Level::not_possible, no, 0};
        if (get<std::uint8_t>(kPieces, o + 17) & (kCovers | kMustCover)) return {Level::not_possible, No::underwear, 0};
        return {Level::untested, No::fine, 0};
    }
    return judge(r, static_cast<std::uint16_t>(p));
}
std::vector<Offer> List::offers(std::uint32_t piece, Level at_least, std::size_t limit) const {
    std::vector<Offer> out;
    const std::size_t r = row(piece);
    if (r == parts_[kPieces].count || get<std::uint8_t>(kPieces, r * kSize[kPieces] + 16) != 0) return out;
    for (std::uint16_t i = 0; i < patterns_; ++i) {
        const Fit f = judge(r, i);
        if (f.level == Level::has_it || f.level == Level::not_possible || f.level < at_least) continue;
        out.push_back({i, f.level, f.alike});
    }
    std::stable_sort(out.begin(), out.end(), [](const Offer& a, const Offer& b) { return a.level != b.level ? a.level > b.level : a.alike > b.alike; });
    if (limit != 0 && out.size() > limit) out.resize(limit);
    return out;
}
bool List::kept(std::uint32_t piece, std::uint32_t pattern, std::uint32_t palette, const std::uint8_t* numbers) const {
    for (std::size_t i = 0; i < parts_[kTries].count; ++i) {
        const std::size_t t = i * kSize[kTries];
        const auto flags = get<std::uint8_t>(kTries, t + 23);
        if ((flags & (kYes | kKept | kAverage | kUnclear)) != (kYes | kKept) || get<std::uint32_t>(kTries, t) != piece || get<std::uint32_t>(kTries, t + 4) != pattern || get<std::uint32_t>(kTries, t + 8) != palette) continue;
        bool same = !palette || numbers;
        for (std::size_t k = 0; same && palette && k < 3; ++k) same = get<std::uint8_t>(kTries, t + 20 + k) == numbers[k];
        if (same) return true;
    }
    return false;
}
std::vector<Color> List::colors(std::uint32_t piece) const {
    std::vector<Color> out;
    const std::size_t r = row(piece);
    if (r == parts_[kPieces].count) return out;
    const std::size_t o = r * kSize[kPieces];
    if (get<std::uint8_t>(kPieces, o + 16) != 0 || get<std::uint16_t>(kPieces, o + 10) != kNone) return out;
    const auto mine = get<std::uint32_t>(kPieces, o + 4);
    const std::size_t g = get<std::uint16_t>(kPieces, o + 8) * kSize[kGroups];
    const std::size_t first = get<std::uint32_t>(kGroups, g + 8), end = first + get<std::uint16_t>(kGroups, g + 16);
    const auto pal = [&](std::size_t i) { return get<std::uint32_t>(kColorings, i * 8); };
    const auto num = [&](std::size_t i, std::size_t k) { return get<std::uint8_t>(kColorings, i * 8 + 4 + k); };
    for (std::size_t t = 0; t < parts_[kTable].count; ++t) {
        const std::size_t c = t * kSize[kTable];
        Color x;
        x.palette = get<std::uint32_t>(kTable, c);
        x.rgb = get<std::uint32_t>(kTable, c + 4);
        const auto n = get<std::uint8_t>(kTable, c + 8);
        x.word = words(lists_[1] + get<std::uint8_t>(kTable, c + 9));
        x.sure = get<std::uint8_t>(kTable, c + 10);
        x.measured = get<std::uint8_t>(kTable, c + 11) != 0;
        int nth = 1;        // the how-manieth dot of this word in this palette
        for (std::size_t i = 0; i < t; ++i) nth += get<std::uint32_t>(kTable, i * kSize[kTable]) == x.palette && get<std::uint8_t>(kTable, i * kSize[kTable] + 9) == get<std::uint8_t>(kTable, c + 9);
        x.name = (x.palette == 0x3b8b3457 ? "pale " : x.palette == 0x1a5e6fbf ? "bright " : "") + std::string(x.word);
        if (!x.name.empty() && x.name[0] >= 'a' && x.name[0] <= 'z') x.name[0] = static_cast<char>(x.name[0] - 'a' + 'A');
        if (nth > 1) x.name += " " + std::to_string(nth);
        if (x.palette == 0x2071bb12) x.name += ", leather or metal";
        std::size_t same = end;
        int last = -1, different = 0;
        for (std::size_t i = first; i < end; ++i) {     // sorted by palette and numbers
            if (pal(i) != x.palette) continue;
            if (num(i, 0) != last) { last = num(i, 0); ++different; }
            if (num(i, 0) == n && same == end) same = i;
        }
        if (mine != x.palette && different == 0) continue;
        for (auto& v : x.numbers) v = n;
        std::size_t tried = parts_[kTries].count;
        for (std::size_t i = 0; i < parts_[kTries].count && tried == parts_[kTries].count; ++i) {
            const std::size_t y = i * kSize[kTries];
            if (get<std::uint32_t>(kTries, y) == piece && get<std::uint32_t>(kTries, y + 4) == 0 && get<std::uint32_t>(kTries, y + 8) == x.palette && get<std::uint8_t>(kTries, y + 20) == n && (get<std::uint8_t>(kTries, y + 23) & kYes)) tried = i;
        }
        if (mine == x.palette && get<std::uint8_t>(kPieces, o + 12) == n) {
            for (std::size_t k = 0; k < 3; ++k) x.numbers[k] = get<std::uint8_t>(kPieces, o + 12 + k);
            x.level = Level::has_it;
        } else if (tried < parts_[kTries].count) {
            for (std::size_t k = 0; k < 3; ++k) x.numbers[k] = get<std::uint8_t>(kTries, tried * kSize[kTries] + 20 + k);
            x.level = Level::proven;
        } else if (same < end) {
            for (std::size_t k = 0; k < 3; ++k) x.numbers[k] = num(same, k);
            x.level = Level::in_the_game;
        } else x.level = x.sure >= 2 && different >= 2 ? Level::likely : Level::untested;
        out.push_back(x);
    }
    return out;
}

} // namespace ace::patterns
