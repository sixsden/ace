#include "pattern_code.hpp"

#include "ace/maker/maker.hpp"

#include <cstdio>

namespace ace {
namespace {
constexpr std::string_view kBegins = "ACE-LOOK";
constexpr std::size_t kLongest = 200; // more than any code, so that a pasted book is not walked through
std::uint32_t check_of(const NewLook& l) { return maker::id_of({.original = l.original, .pattern = l.pattern, .palette = l.palette, .numbers = l.numbers}); }
std::optional<std::uint32_t> hex_of(std::string_view s, std::size_t digits)
{
    if (s.size() != digits)
        return std::nullopt;
    std::uint32_t v = 0;
    for (const char c : s) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0)
            return std::nullopt;
        v = v << 4 | static_cast<std::uint32_t>(d);
    }
    return v;
}
} // namespace

std::string write_look_code(const NewLook& l)
{
    const std::uint32_t check = l.any() && !(l.pattern && l.palette) ? check_of(l) : 0;
    if (!check)
        return {};
    char text[80];
    if (l.pattern)
        std::snprintf(text, sizeof text, "ACE-LOOK-1-P-%08X-%08X-%08X", l.original, l.pattern, check);
    else
        std::snprintf(text, sizeof text, "ACE-LOOK-1-C-%08X-%08X-%02X%02X%02X-%08X", l.original, l.palette, l.numbers[0], l.numbers[1], l.numbers[2], check);
    return text;
}

LookCode read_look_code(std::string_view pasted)
{
    LookCode out;
    constexpr std::string_view blank = " \t\r\n";
    const std::size_t from = pasted.find_first_not_of(blank);
    if (from == std::string_view::npos)
        return out;
    pasted = pasted.substr(from, pasted.find_last_not_of(blank) - from + 1);
    std::string s(pasted.substr(0, kLongest));
    for (char& c : s)
        if (c >= 'a' && c <= 'z')
            c -= 32;
    if (!s.starts_with(kBegins))
        return out;
    out.ours = true;
    out.problem = "This Ace code is damaged or not complete. Copy the whole code again.";
    std::vector<std::string_view> parts;
    for (std::string_view rest = s;;) {
        const std::size_t dash = rest.find('-');
        parts.push_back(rest.substr(0, dash));
        if (dash == std::string_view::npos || parts.size() > 8)
            break;
        rest = rest.substr(dash + 1);
    }
    if (parts.size() < 3 || parts[1] != "LOOK" || pasted.size() > kLongest)
        return out;
    if (parts[2] != "1") { // only a real number is a newer one. Everything else is damage
        const std::string_view v = parts[2];
        if (!v.empty() && v.size() <= 3 && v[0] != '0' && v.find_first_not_of("0123456789") == std::string_view::npos)
            out.problem = "This code is from a newer Ace. Get the newest version to use it.";
        return out;
    }
    const bool pattern = parts.size() == 7 && parts[3] == "P", color = parts.size() == 8 && parts[3] == "C";
    if (!pattern && !color)
        return out;
    const auto piece = hex_of(parts[4], 8), look = hex_of(parts[5], 8), check = hex_of(parts.back(), 8), numbers = color ? hex_of(parts[6], 6) : std::optional<std::uint32_t>(0);
    if (!piece || !look || !check || !numbers || !*piece || !*look || !*check)
        return out;
    NewLook l{.original = *piece};
    (pattern ? l.pattern : l.palette) = *look;
    for (int i = 0; i < 3; ++i)
        l.numbers[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(*numbers >> (16 - 8 * i));
    if (check_of(l) != *check)
        return out;
    out.look = l;
    out.problem.clear();
    return out;
}

} // namespace ace
