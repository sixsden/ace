#include "tables.hpp"
#include "text.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <thread>

namespace ace::maker {
namespace {
constexpr uint32_t kIdGroup = 0xD0, kPatternGroup = 0xB10, kPieceBytes = 0x58, kVersionBytes = 0xB8;
constexpr uint32_t kMostGroups = 1u << 16, kMostItems = 200'000, kMostVersions = 128, kMostEntries = 256, kMostValues = 1024;
template <class T> T get(const uint8_t* raw, uint32_t at) { T v; std::memcpy(&v, raw + at, sizeof v); return v; }
bool good(uint64_t at, uint32_t align = 8) { return at >= 0x10000 && at < 0x7FFF'0000'0000 && at % align == 0; }
bool groups_make_sense(uint32_t groups) { return groups && groups <= kMostGroups && std::has_single_bit(groups); }
} // namespace

bool for_a_child(const Piece& p)
{
    constexpr uint32_t kPedType = 0x3a57a0fc, kKid = 0xdf3d37b1, kInfant = 0x63c8ca33; // the game's own words: pedtype, kid, infant
    bool child = false, everybody = false;
    for (auto& t : p.tags) if (t.key == kPedType) for (const uint32_t v : t.values) {
        child |= v == kKid || v == kInfant;
        everybody |= v == 0xec8426cf || v == 0x69bf94f9 || v == 0x581034ce || v == 0x5c0bdd1f; // no known piece of a child has one of these
    }
    return child && !everybody;
}
bool marked(const Piece& p) { return std::any_of(p.tags.begin(), p.tags.end(), [](const Tag& t) { return t.key == 0xa752f342; }); }

bool odd_extras(const Piece& p) { return std::any_of(p.versions.begin(), p.versions.end(), [](const Version& v) { return std::any_of(v.extras.begin(), v.extras.end(), [](const Extra& e) { return e.kind == 255; }); }); }

std::string difference(const Piece& a, const Piece& b)
{
    std::string s;
    const auto say = [&](const char* what, bool same) { if (!same) s += (s.empty() ? "" : ", ") + std::string(what); };
    say("id", a.id == b.id); say("template", a.link == b.link); say("category", a.category == b.category); say("palette", a.palette == b.palette);
    say("pattern", a.pattern == b.pattern); say("tints", a.bytes == b.bytes); say("tags", a.tags == b.tags && a.second == b.second); say("number of versions", a.versions.size() == b.versions.size());
    say("extra files of an unknown kind", !odd_extras(a) && !odd_extras(b));
    for (std::size_t i = 0; a.versions.size() == b.versions.size() && i < a.versions.size(); ++i) say(("version " + hex(a.versions[i].id)).c_str(), a.versions[i] == b.versions[i]);
    return s;
}

Got Tables::bad(std::string why) { why_ = std::move(why); return Got::Bad; }

// The game's lock is 8 bytes, the upper half is the thread that holds it: all ones when nobody does (00004B40, 04D9DAB0)
bool Tables::held()
{
    uint64_t word = 0;
    return !read(e_.addresses().lock, &word, 8) || word >> 32 != 0xFFFF'FFFF;
}

template <class T, class F> Got Tables::twice(T& out, F&& once)
{
    if (!e_.addresses().all()) return bad("the game's tables are not known");
    T again{};
    Got a = Got::Moved;
    for (int left = 100;; --left) { // the game holds it for a few steps only
        out = {};
        a = once(out);
        if (!held()) break;
        if (!left) { why_ = "the game was busy with its list of pieces"; return Got::Moved; }
        std::this_thread::yield();
    }
    const std::string first = a == Got::Bad ? why_ : std::string();
    const Got b = once(again);
    if (a != b || (a == Got::Yes && !(out == again)) || (a == Got::Bad && first != why_)) { why_ = "it changed while it was read"; return Got::Moved; }
    return a;
}

// The list of the main characters: an array, and a hash table from id to place in the array
Got Tables::list(List& out)
{
    uint64_t first = 0;
    uint8_t raw[0x30];
    if (!read(e_.addresses().pieces, &first, 8) || !good(first)) return bad("the list of pieces is at an odd address");
    if (!read(first, raw, sizeof raw)) return bad("the list of pieces can't be read");
    out = {get<uint32_t>(raw, 0x08), get<uint32_t>(raw, 0x0C), get<uint32_t>(raw, 0x18), get<uint32_t>(raw, 0x1C), get<uint64_t>(raw, 0x10), get<uint64_t>(raw, 0x20)};
    if (raw[0x28] != 1) return bad("the list of pieces is not ready");
    if (out.count > out.capacity || out.capacity > kMostItems) return bad("the list of pieces has an odd length");
    if (!out.count || !good(out.items) || !good(out.table) || !groups_make_sense(out.groups)) return bad("the list of pieces makes no sense");
    return Got::Yes;
}

// The game's way to look something up (03E4A090, 035E0000): 16 marks, 16 entries, on to the next group while a group is full
Got Tables::slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry_bytes, uint32_t id, uint64_t& at)
{
    for (uint32_t i = 0, g = (id >> 7) & (groups - 1); i < groups; ++i, g = (g + 1) & (groups - 1)) {
        const uint64_t group = groups_at + uint64_t{g} * stride;
        uint8_t marks[16];
        if (!read(group, marks, sizeof marks)) return bad("a table can't be read");
        bool full = true;
        for (uint32_t k = 0; k < 16; ++k) {
            if (marks[k] & 0x80) { full = full && marks[k] != 0x80; continue; } // as the game: only 0x80 ends the search
            if (marks[k] != (id & 0x7F)) continue;
            uint32_t key = 0;
            const uint64_t entry = group + 16 + uint64_t{k} * entry_bytes;
            if (!read(entry, &key, 4)) return bad("a table can't be read");
            if (key == id) { at = entry; return Got::Yes; }
        }
        if (!full) return Got::No;
    }
    return Got::No;
}
Got Tables::entry(uint32_t id, List& l, uint64_t& at)
{
    if (const Got g = list(l); g != Got::Yes) return g;
    return slot(l.table, l.groups, kIdGroup, 12, id, at);
}

Got Tables::room(Room& out)
{
    return twice(out, [&](Room& r) { List l; const Got g = list(l); r = {l.capacity, l.count, l.used, static_cast<uint32_t>(uint64_t{l.groups} * 1392 / 100)}; return g; }); // 0026AA50: groups * 0x570 / 100
}
Got Tables::users(uint32_t id, uint32_t& out)
{
    return twice(out, [&](uint32_t& u) {
        List l; uint64_t at = 0; uint16_t n = 0;
        if (const Got g = entry(id, l, at); g != Got::Yes) return g;
        if (!read(at + 8, &n, 2)) return bad("a table can't be read");
        u = n;
        return Got::Yes;
    });
}

Got Tables::head(uint32_t id, Head& out)
{
    return twice(out, [&](Head& h) {
        List l; uint64_t at = 0; uint32_t place = 0;
        uint8_t raw[kPieceBytes];
        if (const Got g = entry(id, l, at); g != Got::Yes) return g;
        if (!read(at + 4, &place, 4) || place >= l.count || !read(l.items + uint64_t{place} * kPieceBytes, raw, sizeof raw)) return bad("piece " + hex(id) + " can't be read");
        if (get<uint32_t>(raw, 0) != id) return bad("another piece is in the place of " + hex(id));
        h = {get<uint32_t>(raw, 0x04), get<uint32_t>(raw, 0x18)};
        return Got::Yes;
    });
}

Got Tables::pattern_table(uint32_t& groups, uint32_t& used, uint64_t& from)
{
    uint64_t object = 0;
    uint8_t raw[0x40];
    if (!read(e_.addresses().patterns, &object, 8)) return bad("the pattern table can't be read");
    if (!object) return bad("the game has no pattern table right now");
    if (!good(object) || !read(object, raw, sizeof raw)) return bad("the pattern table is at an odd address");
    groups = get<uint32_t>(raw, 0x30); used = get<uint32_t>(raw, 0x34); from = get<uint64_t>(raw, 0x38);
    if (!groups_make_sense(groups) || !good(from) || !used || used > groups * 16) return bad("the pattern table makes no sense");
    return Got::Yes;
}
Got Tables::patterns(Patterns& out)
{
    return twice(out, [&](Patterns& p) {
        uint64_t from = 0;
        if (const Got g = pattern_table(p.groups, p.used, from); g != Got::Yes) return g;
        std::vector<uint8_t> raw(kPatternGroup);
        for (uint32_t g = 0; g < p.groups; ++g) {
            if (!read(from + uint64_t{g} * kPatternGroup, raw.data(), kPatternGroup)) return bad("the pattern table can't be read");
            for (uint32_t k = 0; k < 16; ++k) if (!(raw[k] & 0x80)) {
                const uint32_t key = get<uint32_t>(raw.data(), 16 + k * 0xB0);
                if ((key & 0x7F) != raw[k]) return bad("the pattern table has a number with a wrong mark");
                p.numbers.push_back(key);
            }
        }
        std::sort(p.numbers.begin(), p.numbers.end());
        p.found = static_cast<uint32_t>(p.numbers.size());
        if (p.found != p.used) return bad("the pattern table says " + std::to_string(p.used) + " and has " + std::to_string(p.found));
        return std::adjacent_find(p.numbers.begin(), p.numbers.end()) == p.numbers.end() ? Got::Yes : bad("the pattern table has a number twice");
    });
}
Got Tables::pattern(uint32_t number)
{
    uint32_t found = 0;
    return twice(found, [&](uint32_t& f) {
        uint32_t groups = 0, used = 0;
        uint64_t from = 0, at = 0;
        if (const Got g = pattern_table(groups, used, from); g != Got::Yes) return g;
        const Got g = slot(from, groups, kPatternGroup, 0xB0, number, at);
        f = g == Got::Yes;
        return g;
    });
}

Got Tables::numbers(uint64_t at, uint32_t count, uint32_t most, std::vector<uint32_t>& out)
{
    if (count > most) return bad("a list has an odd length");
    out.assign(count, 0);
    if (!count) return Got::Yes;
    if (!good(at, 4)) return bad("a list is at an odd address");
    return read(at, out.data(), count * 4) ? Got::Yes : bad("a list can't be read");
}
// the small sorted lists inside a piece: pointer at +8, u16 count at +10, u16 room at +12
Got Tables::tags(const uint8_t* raw, uint32_t at, std::vector<Tag>& out)
{
    const uint64_t from = get<uint64_t>(raw, at + 8);
    const uint16_t count = get<uint16_t>(raw, at + 0x10);
    if (count > get<uint16_t>(raw, at + 0x12) || count > kMostEntries || (count && !good(from))) return bad("tags that make no sense");
    out.resize(count);
    if (!count) return Got::Yes;
    std::vector<uint8_t> all(0x18u * count);
    if (!read(from, all.data(), 0x18u * count)) return bad("tags can't be read");
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* e = all.data() + 0x18u * i;
        out[i].key = get<uint32_t>(e, 0);
        if (get<uint32_t>(e, 0x0C) > get<uint32_t>(e, 0x08)) return bad("a tag that makes no sense");
        if (const Got g = numbers(get<uint64_t>(e, 0x10), get<uint32_t>(e, 0x0C), kMostValues, out[i].values); g != Got::Yes) return g;
    }
    return Got::Yes;
}
template <std::size_t N> Got Tables::rows(const uint8_t* raw, uint32_t at, std::vector<Row<N>>& out)
{
    static_assert(sizeof(Row<N>) == 4 + 4 * N);
    const uint64_t from = get<uint64_t>(raw, at + 8);
    const uint16_t count = get<uint16_t>(raw, at + 0x10);
    if (count > get<uint16_t>(raw, at + 0x12) || count > kMostEntries || (count && !good(from, 4))) return bad("masks that make no sense");
    out.resize(count);
    return !count || read(from, out.data(), static_cast<uint32_t>(sizeof(Row<N>) * count)) ? Got::Yes : bad("masks can't be read");
}

Got Tables::version(const uint8_t* raw, Version& v)
{
    std::memcpy(v.raw.bytes.data(), raw, kVersionBytes);
    v.id = get<uint32_t>(raw, 0x00);
    v.color = get<uint32_t>(raw, 0x04);
    for (uint32_t i = 0; i < 4; ++i) v.files[i] = get<uint64_t>(raw, 0x08 + 8 * i);
    v.layer = get<uint32_t>(raw, 0x40);
    const uint16_t extras = get<uint16_t>(raw, 0x38);
    const uint64_t from = get<uint64_t>(raw, 0x30);
    if (extras > get<uint16_t>(raw, 0x3A) || extras > kMostEntries || (extras && !good(from))) return bad("extra files that make no sense");
    std::vector<uint8_t> extra(0x10u * extras);
    if (extras && !read(from, extra.data(), 0x10u * extras)) return bad("extra files can't be read");
    v.extras.resize(extras);
    for (uint32_t i = 0; i < extras; ++i) {
        Extra& e = v.extras[i];
        e.key = get<uint32_t>(extra.data(), 0x10 * i);
        const uint64_t object = get<uint64_t>(extra.data(), 0x10 * i + 8);
        if (!object) continue;
        uint64_t kind = 0, value = 0, list = 0;
        uint16_t count = 0;
        if (!good(object) || !read(object, &kind, 8)) return bad("an extra file can't be read");
        if (kind && kind == e_.addresses().one_value) { // the same bytes the game itself copies (00A02380), and no others
            e.kind = 1;
            if (!read(object + 8, &value, 8)) return bad("an extra file can't be read");
            e.values = {value};
        } else if (kind && kind == e_.addresses().a_list) {
            e.kind = 2;
            if (!read(object + 8, &e.byte, 1) || !read(object + 0x10, &list, 8) || !read(object + 0x18, &count, 2)) return bad("an extra file can't be read");
            if (count > kMostEntries || (count && !good(list, 4))) return bad("an extra file that makes no sense");
            e.values.resize(count);
            if (count && !read(list, e.values.data(), 8u * count)) return bad("an extra file can't be read");
        } else e.kind = 255;
    }
    if (get<uint32_t>(raw, 0x4C) > get<uint32_t>(raw, 0x48)) return bad("links that make no sense");
    if (const Got g = numbers(get<uint64_t>(raw, 0x50), get<uint32_t>(raw, 0x4C), kMostEntries, v.links); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x58, v.masks); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x70, v.own); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x88, v.more); g != Got::Yes) return g;
    return tags(raw, 0xA0, v.tags);
}
Got Tables::piece_once(uint64_t at, uint32_t id, Piece& p)
{
    uint8_t raw[kPieceBytes];
    if (!good(at) || !read(at, raw, sizeof raw)) return bad("piece " + hex(id) + " can't be read");
    std::memcpy(p.raw.bytes.data(), raw, sizeof raw);
    p.id = get<uint32_t>(raw, 0x00);
    if (p.id != id) return bad(p.id ? "another piece is in the place of " + hex(id) : "the place of " + hex(id) + " is empty");
    p.link = get<uint32_t>(raw, 0x04);
    p.category = get<uint32_t>(raw, 0x18);
    p.palette = get<uint32_t>(raw, 0x1C);
    std::memcpy(p.bytes.data(), raw + 0x20, 4);
    p.pattern = get<uint32_t>(raw, 0x24);
    const uint32_t count = get<uint32_t>(raw, 0x0C);
    const uint64_t from = get<uint64_t>(raw, 0x10);
    if (count > get<uint32_t>(raw, 0x08) || count > kMostVersions || (count && !good(from))) return bad("piece " + hex(id) + " has odd versions");
    if (const Got g = tags(raw, 0x28, p.tags); g != Got::Yes) return g;
    if (const Got g = tags(raw, 0x40, p.second); g != Got::Yes) return g;
    std::vector<uint8_t> all(kVersionBytes * std::size_t{count});
    if (count && !read(from, all.data(), kVersionBytes * count)) return bad("the versions of " + hex(id) + " can't be read");
    p.versions.resize(count);
    for (uint32_t i = 0; i < count; ++i) if (const Got g = version(all.data() + kVersionBytes * std::size_t{i}, p.versions[i]); g != Got::Yes) return bad(why_ + " in " + hex(id));
    return Got::Yes;
}
Got Tables::piece_at(uint64_t at, uint32_t id, Piece& out) { return twice(out, [&](Piece& p) { return piece_once(at, id, p); }); }
Got Tables::piece(uint32_t id, Piece& out)
{
    return twice(out, [&](Piece& p) {
        List l; uint64_t at = 0; uint32_t place = 0;
        if (const Got g = entry(id, l, at); g != Got::Yes) return g;
        if (!read(at + 4, &place, 4)) return bad("a table can't be read");
        if (place >= l.count) return bad("the table names a place outside the list");
        return piece_once(l.items + uint64_t{place} * kPieceBytes, id, p);
    });
}
} // namespace ace::maker
