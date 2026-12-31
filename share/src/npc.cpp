// The lines Kerosene keeps for its saved NPCs. How such a line is read follows Save Garage's charlooksadd.py.
// Based on Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0.
#include "internal.hpp"
#include <charconv>

namespace ace::share {
namespace {
bool blank(char c) noexcept { return static_cast<unsigned char>(c) <= ' '; }
bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
bool word(char c) noexcept { return digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
std::string_view trim(std::string_view s) noexcept
{
    while (!s.empty() && blank(s.front())) s.remove_prefix(1);
    while (!s.empty() && blank(s.back())) s.remove_suffix(1);
    return s;
}
// exactly eight hex digits: a shorter one is a cut one
bool hash_of(std::string_view s, std::uint32_t& out) noexcept
{
    if (s.size() != 8) return false;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out, 16);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() && out;
}
// ":864B03AE" ends right before `at`: two lines copied without anything between them
bool after_piece(std::string_view s, std::size_t at) noexcept
{
    std::uint32_t none = 0;
    return at >= 9 && s[at - 9] == ':' && hash_of(s.substr(at - 8, 8), none);
}
// "npc.22=" from `from` on: where it begins, and where what follows it begins
struct Mark { std::size_t at, next; std::string_view number; };
bool next_mark(std::string_view s, std::size_t from, Mark& m) noexcept
{
    for (std::size_t i = from; i + 4 < s.size(); ++i) {
        if ((s[i] | 32) != 'n' || (s[i + 1] | 32) != 'p' || (s[i + 2] | 32) != 'c' || s[i + 3] != '.' || (i && word(s[i - 1]) && !after_piece(s, i))) continue;
        std::size_t n = i + 4;
        while (n < s.size() && digit(s[n])) ++n;
        const std::string_view number = s.substr(i + 4, n - i - 4);
        while (n < s.size() && (s[n] == ' ' || s[n] == '\t')) ++n;
        if (number.empty() || number.size() > 6 || n >= s.size() || s[n] != '=') continue;
        m = {i, n + 1, number};
        return true;
    }
    return false;
}
NpcCode read_one(std::string_view s, std::string_view number)
{
    NpcCode c;
    c.number = number;
    if (const auto bar = s.find('|'); bar != std::string_view::npos) {
        std::string_view model = trim(s.substr(0, bar));
        while (!model.empty() && !word(model.back())) model.remove_suffix(1);
        std::size_t from = model.size();
        while (from && word(model[from - 1])) --from; // what stands in front of it in a chat is no part of it
        c.model = model.substr(from, 80);
        s.remove_prefix(bar + 1);
    }
    std::size_t seen = 0;
    while (!s.empty() && seen < kMaxNpcPieces) {
        const std::size_t end = std::min(s.find(','), s.size());
        std::string_view t = trim(s.substr(0, end));
        s.remove_prefix(end == s.size() ? end : end + 1);
        if (t.empty() || t[0] != '=') continue; // "look:4", "44E21C905CCB4186:00000000", "?DA8EC39A"
        ++seen;
        t.remove_prefix(1);
        std::uint32_t piece = 0, kind = 0;
        const auto colon = t.find(':');
        std::string_view last = colon == std::string_view::npos ? std::string_view{} : t.substr(colon + 1);
        while (last.size() > 8 && !word(last[8])) last = last.substr(0, 8); // the end of a chat message
        if (colon == std::string_view::npos || !hash_of(t.substr(0, colon), piece) || (last != "00000000" && !hash_of(last, kind))) { ++c.unreadable; continue; }
        if (std::find(c.pieces.begin(), c.pieces.end(), piece) == c.pieces.end()) c.pieces.push_back(piece);
    }
    return c;
}
} // namespace

std::vector<NpcCode> read_npcs(std::string_view text) noexcept
{
    std::vector<NpcCode> out;
    try {
        text = text.substr(0, 200'000);
        Mark m{};
        if (!next_mark(text, 0, m)) { // the line without its beginning
            NpcCode c = read_one(text, {});
            if (c.pieces.size() >= 3 || (!c.model.empty() && !c.pieces.empty())) out.push_back(std::move(c));
            return out;
        }
        for (bool more = true; more && out.size() < kMaxNpcCodes;) {
            Mark after{};
            const Mark is = m;
            more = next_mark(text, is.next, after);
            out.push_back(read_one(text.substr(is.next, (more ? after.at : text.size()) - is.next), is.number));
            m = after;
        }
    } catch (...) { out.clear(); }
    return out;
}

} // namespace ace::share
