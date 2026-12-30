// What the player typed or pasted. The same rules as SaveGarage's parse() and from_line(), which use Python's text functions:
// blank space, lower case and digits of every script count the way they do there.
#include "internal.hpp"
#include <algorithm>
#include <cstdio>

namespace ace::hash {
namespace {
constexpr std::size_t kMaxTyped = 96, kMaxLine = 300; // characters, not bytes

// the zero of every script's digits; the other nine follow it
constexpr char32_t kZeros[] = {0x30, 0x660, 0x6f0, 0x7c0, 0x966, 0x9e6, 0xa66, 0xae6, 0xb66, 0xbe6, 0xc66, 0xce6, 0xd66, 0xde6, 0xe50, 0xed0, 0xf20,
    0x1040, 0x1090, 0x17e0, 0x1810, 0x1946, 0x19d0, 0x1a80, 0x1a90, 0x1b50, 0x1bb0, 0x1c40, 0x1c50, 0xa620, 0xa8d0, 0xa900, 0xa9d0, 0xa9f0, 0xaa50, 0xabf0,
    0xff10, 0x104a0, 0x10d30, 0x11066, 0x110f0, 0x11136, 0x111d0, 0x112f0, 0x11450, 0x114d0, 0x11650, 0x116c0, 0x11730, 0x118e0, 0x11950, 0x11c50, 0x11d50,
    0x11da0, 0x11f50, 0x16a60, 0x16ac0, 0x16b50, 0x1d7ce, 0x1d7d8, 0x1d7e2, 0x1d7ec, 0x1d7f6, 0x1e140, 0x1e2f0, 0x1e4f0, 0x1e950, 0x1fbf0};
int digit(char32_t c) noexcept
{
    for (const char32_t z : kZeros) if (c >= z && c <= z + 9) return static_cast<int>(c - z);
    return -1;
}
bool blank(char32_t c) noexcept
{
    return (c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x20) || c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
        c == 0x202f || c == 0x205f || c == 0x3000;
}
int hex_digit(char32_t c) noexcept { return c >= '0' && c <= '9' ? static_cast<int>(c - '0') : c >= 'a' && c <= 'f' ? static_cast<int>(c - 'a' + 10) : -1; }
bool letter_or_digit(char32_t c) noexcept { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); }

struct Text { // the characters, in lower case
    char32_t c[kMaxText + 1];
    std::size_t n = 0, characters = 0;
    bool ok = false;
};
void read(std::string_view in, Text& t) noexcept
{
    if (in.size() > kMaxText) return;
    for (std::size_t i = 0; i < in.size();) {
        const auto b = static_cast<std::uint8_t>(in[i++]);
        const int more = b < 0x80 ? 0 : b >= 0xc2 && b < 0xe0 ? 1 : (b & 0xf0) == 0xe0 ? 2 : b >= 0xf0 && b < 0xf5 ? 3 : -1;
        if (more < 0) return;
        char32_t c = more == 0 ? b : b & (0x3f >> more);
        for (int k = 0; k < more; ++k) {
            if (i == in.size() || (static_cast<std::uint8_t>(in[i]) & 0xc0) != 0x80) return;
            c = c << 6 | (static_cast<std::uint8_t>(in[i++]) & 0x3f);
        }
        if ((more == 2 && c < 0x800) || (more == 3 && c < 0x10000) || (c >= 0xd800 && c < 0xe000) || c > 0x10ffff) return;
        ++t.characters;
        if (c >= 'A' && c <= 'Z') c += 32;
        else if (c == 0x212a) c = 'k';                       // the Kelvin sign
        else if (c == 0x130) { t.c[t.n++] = 'i'; c = 0x307; } // two bytes in, two characters out: it always fits
        t.c[t.n++] = c;
    }
    t.ok = true;
}
} // namespace

Parsed parse(std::string_view typed) noexcept
{
    Text t;
    read(typed, t);
    if (!t.ok) return {};
    const char32_t* s = t.c;
    std::size_t n = t.n, characters = t.characters;
    while (n && blank(*s)) { ++s; --n; --characters; }
    while (n && blank(s[n - 1])) { --n; --characters; }
    if (!n || characters > kMaxTyped) return {};

    const auto all_hex = [&](std::size_t from) { return std::all_of(s + from, s + n, [](char32_t c) { return hex_digit(c) >= 0; }); };
    const auto as_hex = [&](std::size_t from) { std::uint32_t v = 0; for (std::size_t i = from; i < n; ++i) v = v << 4 | static_cast<std::uint32_t>(hex_digit(s[i])); return v; };
    if (n >= 2 && s[0] == '0' && s[1] == 'x') { // anything else behind 0x is a typo, never a name
        if (n < 3 || n > 10 || !all_hex(2)) return {};
        return {as_hex(2), How::Hex};
    }
    if (n == 8 && all_hex(0)) return {as_hex(0), How::Hex};
    const std::size_t sign = s[0] == '-' ? 1 : 0;
    if (n - sign >= 1 && n - sign <= 10 && std::all_of(s + sign, s + n, [](char32_t c) { return digit(c) >= 0; })) {
        std::int64_t v = 0;
        for (std::size_t i = sign; i < n; ++i) v = v * 10 + digit(s[i]);
        if (sign) v = -v;
        if (v < INT32_MIN || v > UINT32_MAX) return {};
        return {static_cast<std::uint32_t>(v), How::Decimal};
    }
    std::uint32_t h = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const char32_t c = s[i];
        if (!letter_or_digit(c) && c != '_' && (i == 0 || (c != '.' && c != '-' && c != '/'))) return {};
        h += static_cast<std::uint32_t>(c); h += h << 10; h ^= h >> 6;
    }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return {h, How::Name};
}

Parsed Table::parse_line(std::string_view pasted) const noexcept
{
    Text t;
    read(pasted, t);
    if (!t.ok || t.characters > kMaxLine) return {};
    std::uint32_t found[kMaxLine / 8];
    std::size_t n = 0;
    for (std::size_t i = 0; i < t.n; ++i) {
        if (i && letter_or_digit(t.c[i - 1])) continue;
        const std::size_t from = i + 1 < t.n && t.c[i] == '0' && t.c[i + 1] == 'x' ? i + 2 : i;
        std::uint32_t v = 0;
        std::size_t e = from;
        while (e < t.n && e < from + 8 && hex_digit(t.c[e]) >= 0) v = v << 4 | static_cast<std::uint32_t>(hex_digit(t.c[e++]));
        if (e != from + 8 || (e < t.n && letter_or_digit(t.c[e])) || n == std::size(found)) continue;
        found[n++] = v;
        i = e - 1;
    }
    if (n < 2) return {};
    for (std::size_t i = 0; i < n; ++i) {
        if (!found[i] || !has_drawing_data(found[i])) continue;
        const auto states = versions(found[i]);
        for (std::size_t k = i + 1; k < n; ++k) if (std::find(states.begin(), states.end(), found[k]) != states.end()) return {found[i], How::Line, found[k]};
        return {found[i], How::Line};
    }
    return {};
}

std::string hex(std::uint32_t v) noexcept
{
    char b[12];
    std::snprintf(b, sizeof b, "0x%08X", v);
    return b; // 10 letters: kept inside the string, no memory needed
}

} // namespace ace::hash
