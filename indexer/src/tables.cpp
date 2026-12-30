#include "tables.hpp"
#include <bit>
#include <cstdio>
#include <cstring>

namespace ace::index {
namespace {
constexpr uint32_t kIdGroup = 0xD0, kHomeGroup = 0x310, kPieceBytes = 0x58, kOutfitBytes = 0x50, kVersionBytes = 0xB8;
constexpr uint32_t kMostGroups = 1u << 16, kMostItems = 200'000, kMostVersions = 128, kMostEntries = 256, kMostValues = 1024, kMostInWardrobe = 60'000;
template <class T> T get(const uint8_t* raw, uint32_t at) { T v; std::memcpy(&v, raw + at, sizeof v); return v; }
bool good(uint64_t at, uint32_t align = 8) { return at >= 0x10000 && at < 0x7FFF'0000'0000 && at % align == 0; }
bool groups_make_sense(uint32_t groups) { return groups && groups <= kMostGroups && std::has_single_bit(groups); }
} // namespace

std::string hex(uint64_t v, int digits) { char b[24]; std::snprintf(b, sizeof b, "%0*llx", digits, static_cast<unsigned long long>(v)); return b; }

bool for_a_child(const std::vector<Tag>& tags)
{
    bool child = false, everybody = false;
    for (auto& t : tags) if (t.key == kPedType) for (const uint32_t v : t.values) {
        child |= v == kKid || v == kInfant;
        everybody |= v == 0xec8426cf || v == 0x69bf94f9 || v == 0x581034ce || v == 0x5c0bdd1f; // no known piece of a child has one of these
    }
    return child && !everybody;
}
const Tag* pedtype(const Piece& p)
{
    for (auto& t : p.tags) if (t.key == kPedType && !t.values.empty()) return &t;
    return nullptr;
}

struct Reader::List { uint32_t capacity = 0, count = 0, groups = 0; uint64_t items = 0, table = 0; };

Got Reader::bad(std::string why) { why_ = std::move(why); return Got::Bad; }

// The game's lock is 8 bytes, the upper half is the thread that holds it: all ones when nobody does (00004B40, 04D9DAB0)
bool Reader::held(uint64_t lock)
{
    uint64_t word = 0;
    return !g_.read(lock, &word, 8) || word >> 32 != 0xFFFF'FFFF;
}

template <class T, class F> Got Reader::twice(T& out, uint64_t lock, F&& once)
{
    T again;
    Got a = Got::Moved;
    for (int left = 3;; --left) { // the game holds it for a few steps only
        out = {};
        a = once(out);
        if (!lock || !held(lock)) break;
        ++busy_;
        if (!left) return Got::Moved;
    }
    const std::string first = a == Got::Bad ? why_ : std::string();
    const Got b = once(again);
    if (a != b || (a == Got::Yes && !(out == again))) return Got::Moved;
    if (a == Got::Bad && first != why_) return Got::Moved;
    return a;
}

// one of the game's growing lists: an array, and a hash table from id to place in the array
Got Reader::list_at(uint64_t table, uint8_t catalogue, List& out)
{
    uint64_t first = 0;
    uint8_t raw[0x30];
    if (!g_.read(table, &first, 8) || !good(first)) return bad("a list is at an odd address");
    if (!g_.read(first + uint64_t{catalogue} * 0x30, raw, sizeof raw)) return bad("a list can't be read");
    out = {get<uint32_t>(raw, 0x08), get<uint32_t>(raw, 0x0C), get<uint32_t>(raw, 0x18), get<uint64_t>(raw, 0x10), get<uint64_t>(raw, 0x20)};
    if (raw[0x28] != 1) return bad("a list is not ready");
    if (out.count > out.capacity || out.capacity > kMostItems) return bad("a list has an odd length");
    if (!out.count) return Got::Yes;
    if (!good(out.items) || !good(out.table) || !groups_make_sense(out.groups)) return bad("a list makes no sense");
    return Got::Yes;
}

// The game's way to look something up (03E4C500, 03E4A090): 16 marks, 16 entries, on to the next group while a group is full
Got Reader::slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry_bytes, uint32_t id, uint64_t& at)
{
    for (uint32_t i = 0, g = (id >> 7) & (groups - 1); i < groups; ++i, g = (g + 1) & (groups - 1)) {
        const uint64_t group = groups_at + uint64_t{g} * stride;
        uint8_t marks[16];
        if (!g_.read(group, marks, sizeof marks)) return bad("a table can't be read");
        bool full = true;
        for (uint32_t k = 0; k < 16; ++k) {
            if (marks[k] & 0x80) { full = full && marks[k] != 0x80; continue; } // as the game: only 0x80 ends the search
            if (marks[k] != (id & 0x7F)) continue;
            uint32_t key = 0;
            const uint64_t entry = group + 16 + uint64_t{k} * entry_bytes;
            if (!g_.read(entry, &key, 4)) return bad("a table can't be read");
            if (key == id) { at = entry; return Got::Yes; }
        }
        if (!full) return Got::No;
    }
    return Got::No;
}

Got Reader::find(const List& l, uint32_t id, uint32_t item_bytes, uint64_t& at)
{
    if (!l.count) return Got::No;
    uint64_t entry = 0;
    if (const Got g = slot(l.table, l.groups, kIdGroup, 12, id, entry); g != Got::Yes) return g;
    uint32_t place = 0;
    if (!g_.read(entry + 4, &place, 4)) return bad("a table can't be read");
    if (place >= l.count) return bad("the table names a place outside the list");
    at = l.items + uint64_t{place} * item_bytes;
    return Got::Yes;
}

Got Reader::room_of(uint64_t table, uint8_t catalogue, Room& out)
{
    return twice(out, g_.tables().piece_lock, [&](Room& r) { List l; const Got g = list_at(table, catalogue, l); r = {l.capacity, l.count}; return g; });
}
Got Reader::room(uint8_t catalogue, Room& out) { return room_of(g_.tables().pieces, catalogue, out); }
Got Reader::outfit_room(Room& out) { return room_of(g_.tables().outfits, 0, out); }

Got Reader::piece_ids(uint8_t catalogue, std::vector<uint32_t>& out)
{
    return twice(out, g_.tables().piece_lock, [&](std::vector<uint32_t>& ids) {
        List l;
        if (const Got g = list_at(g_.tables().pieces, catalogue, l); g != Got::Yes || !l.count) return g;
        ids.reserve(l.count);
        std::vector<uint8_t> raw(0xD000); // 256 groups at a time
        for (uint32_t g = 0; g < l.groups; g += 256) {
            const uint32_t many = std::min(256u, l.groups - g);
            if (!g_.read(l.table + uint64_t{g} * kIdGroup, raw.data(), many * kIdGroup)) return bad("the table of pieces can't be read");
            for (uint32_t i = 0; i < many * 16; ++i) {
                const uint8_t* group = raw.data() + (i / 16) * kIdGroup;
                if (!(group[i % 16] & 0x80)) ids.push_back(get<uint32_t>(group, 16 + (i % 16) * 12));
            }
        }
        return ids.size() == l.count ? Got::Yes : bad("the table of pieces and the list differ: " + std::to_string(ids.size()) + " and " + std::to_string(l.count));
    });
}

Got Reader::numbers(uint64_t at, uint32_t count, uint32_t most, std::vector<uint32_t>& out)
{
    if (count > most) return bad("a list has an odd length");
    out.assign(count, 0);
    if (!count) return Got::Yes;
    if (!good(at, 4)) return bad("a list is at an odd address");
    for (uint32_t i = 0; i < count; i += 0x4000) if (!g_.read(at + uint64_t{i} * 4, out.data() + i, std::min(0x4000u, count - i) * 4)) return bad("a list can't be read");
    return Got::Yes;
}

// the small sorted lists inside a piece: pointer at +8, u16 count at +10, u16 room at +12
Got Reader::tags(const uint8_t* raw, uint32_t at, std::vector<Tag>& out)
{
    const uint64_t from = get<uint64_t>(raw, at + 8);
    const uint16_t count = get<uint16_t>(raw, at + 0x10);
    if (count > get<uint16_t>(raw, at + 0x12) || count > kMostEntries || (count && !good(from))) return bad("tags that make no sense");
    out.resize(count);
    if (!count) return Got::Yes;
    std::array<uint8_t, 0x18 * kMostEntries> all;
    if (!g_.read(from, all.data(), 0x18u * count)) return bad("tags can't be read");
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* e = all.data() + 0x18u * i;
        out[i].key = get<uint32_t>(e, 0);
        if (get<uint32_t>(e, 0x0C) > get<uint32_t>(e, 0x08)) return bad("a tag that makes no sense");
        if (const Got g = numbers(get<uint64_t>(e, 0x10), get<uint32_t>(e, 0x0C), kMostValues, out[i].values); g != Got::Yes) return g;
    }
    return Got::Yes;
}
template <std::size_t N> Got Reader::rows(const uint8_t* raw, uint32_t at, std::vector<Row<N>>& out)
{
    static_assert(sizeof(Row<N>) == 4 + 4 * N);
    const uint64_t from = get<uint64_t>(raw, at + 8);
    const uint16_t count = get<uint16_t>(raw, at + 0x10);
    if (count > get<uint16_t>(raw, at + 0x12) || count > kMostEntries || (count && !good(from, 4))) return bad("masks that make no sense");
    out.resize(count);
    return !count || g_.read(from, out.data(), static_cast<uint32_t>(sizeof(Row<N>) * count)) ? Got::Yes : bad("masks can't be read");
}

Got Reader::version(const uint8_t* raw, Version& v)
{
    v.id = get<uint32_t>(raw, 0x00);
    v.color = get<uint32_t>(raw, 0x04);
    for (uint32_t i = 0; i < 4; ++i) v.files[i] = get<uint64_t>(raw, 0x08 + 8 * i);
    v.layer = get<uint32_t>(raw, 0x40);
    std::vector<uint8_t> extra;
    const uint16_t extras = get<uint16_t>(raw, 0x38);
    const uint64_t from = get<uint64_t>(raw, 0x30);
    if (extras > get<uint16_t>(raw, 0x3A) || extras > kMostEntries || (extras && !good(from))) return bad("extra files that make no sense");
    extra.resize(0x10u * extras);
    if (extras && !g_.read(from, extra.data(), 0x10u * extras)) return bad("extra files can't be read");
    v.extras.resize(extras);
    for (uint32_t i = 0; i < extras; ++i) {
        v.extras[i].key = get<uint32_t>(extra.data(), 0x10 * i);
        const uint64_t object = get<uint64_t>(extra.data(), 0x10 * i + 8);
        if (object && (!good(object) || !g_.read(object, v.extras[i].object.data(), 24))) return bad("an extra file can't be read");
        // the first number says what kind of object it is: an address in the program, written as its distance from the start
        if (uint64_t& kind = v.extras[i].object[0]; kind >= g_.tables().image && kind < g_.tables().image_end) kind -= g_.tables().image;
    }
    if (get<uint32_t>(raw, 0x4C) > get<uint32_t>(raw, 0x48)) return bad("links that make no sense");
    if (const Got g = numbers(get<uint64_t>(raw, 0x50), get<uint32_t>(raw, 0x4C), kMostEntries, v.links); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x58, v.masks); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x70, v.own); g != Got::Yes) return g;
    if (const Got g = rows(raw, 0x88, v.more); g != Got::Yes) return g;
    return tags(raw, 0xA0, v.tags);
}

Got Reader::piece_once(uint8_t catalogue, uint32_t id, Piece& p)
{
    List l;
    uint64_t at = 0;
    if (const Got g = list_at(g_.tables().pieces, catalogue, l); g != Got::Yes) return g;
    if (const Got g = find(l, id, kPieceBytes, at); g != Got::Yes) return g;
    uint8_t raw[kPieceBytes];
    if (!g_.read(at, raw, sizeof raw)) return bad("piece " + hex(id) + " can't be read");
    p.id = get<uint32_t>(raw, 0x00);
    if (p.id != id) return bad("another piece is in the place of " + hex(id));
    p.link = get<uint32_t>(raw, 0x04);
    p.category = get<uint32_t>(raw, 0x18);
    p.palette = get<uint32_t>(raw, 0x1C);
    std::memcpy(p.bytes.data(), raw + 0x20, 4);
    p.number = get<uint32_t>(raw, 0x24);
    const uint32_t count = get<uint32_t>(raw, 0x0C);
    const uint64_t from = get<uint64_t>(raw, 0x10);
    if (count > get<uint32_t>(raw, 0x08) || count > kMostVersions || (count && !good(from))) return bad("piece " + hex(id) + " has odd versions");
    if (const Got g = tags(raw, 0x28, p.tags); g != Got::Yes) return g;
    if (const Got g = tags(raw, 0x40, p.second); g != Got::Yes) return g;
    std::vector<uint8_t> all(kVersionBytes * std::size_t{count});
    if (count && !g_.read(from, all.data(), kVersionBytes * count)) return bad("the versions of " + hex(id) + " can't be read");
    p.versions.resize(count);
    for (uint32_t i = 0; i < count; ++i) if (const Got g = version(all.data() + kVersionBytes * std::size_t{i}, p.versions[i]); g != Got::Yes) return bad(why_ + " in " + hex(id));
    return Got::Yes;
}
Got Reader::piece(uint8_t catalogue, uint32_t id, Piece& out) { return twice(out, g_.tables().piece_lock, [&](Piece& p) { return piece_once(catalogue, id, p); }); }

Got Reader::outfit(uint8_t catalogue, uint32_t id, Outfit& out)
{
    return twice(out, g_.tables().piece_lock, [&](Outfit& o) {
        List l;
        uint64_t at = 0;
        if (const Got g = list_at(g_.tables().outfits, catalogue, l); g != Got::Yes) return g;
        if (const Got g = find(l, id, kOutfitBytes, at); g != Got::Yes) return g;
        uint8_t raw[kOutfitBytes];
        if (!g_.read(at, raw, sizeof raw)) return bad("outfit " + hex(id) + " can't be read");
        o.id = get<uint32_t>(raw, 0);
        const uint32_t count = get<uint32_t>(raw, 0x3C);
        const uint64_t from = get<uint64_t>(raw, 0x40);
        if (o.id != id || count > get<uint32_t>(raw, 0x38) || count > kMostValues || (count && !good(from, 4))) return bad("outfit " + hex(id) + " makes no sense");
        o.pieces.resize(count);
        return !count || g_.read(from, o.pieces.data(), count * 8) ? Got::Yes : bad("outfit " + hex(id) + " can't be read");
    });
}

Got Reader::wardrobe(uint32_t id, Wardrobe& out)
{
    return twice(out, g_.tables().home_lock, [&](Wardrobe& w) {
        uint8_t head[16];
        if (!g_.read(g_.tables().residents, head, sizeof head)) return bad("the loaded wardrobes can't be read");
        const uint32_t groups = get<uint32_t>(head, 0);
        const uint64_t from = get<uint64_t>(head, 8);
        if (!groups) return Got::No;
        if (!groups_make_sense(groups) || !good(from)) return bad("the loaded wardrobes make no sense");
        uint64_t at = 0;
        if (const Got g = slot(from, groups, kHomeGroup, 0x30, id, at); g != Got::Yes) return g;
        uint8_t raw[0x30];
        if (!g_.read(at, raw, sizeof raw)) return bad("wardrobe " + hex(id) + " can't be read");
        if (get<uint32_t>(raw, 0) != id) return bad("another wardrobe is in the place of " + hex(id));
        w.id = id;
        w.refs = get<uint32_t>(raw, 0x28);
        w.ready = raw[0x2D] != 0;
        if (!w.ready) return Got::Yes; // its lists are being filled
        if (get<uint32_t>(raw, 0x0C) > get<uint32_t>(raw, 0x08) || get<uint32_t>(raw, 0x1C) > get<uint32_t>(raw, 0x18)) return bad("wardrobe " + hex(id) + " makes no sense");
        if (const Got g = numbers(get<uint64_t>(raw, 0x10), get<uint32_t>(raw, 0x0C), kMostInWardrobe, w.pieces); g != Got::Yes) return g;
        return numbers(get<uint64_t>(raw, 0x20), get<uint32_t>(raw, 0x1C), kMostInWardrobe, w.outfits);
    });
}

Got Reader::wardrobe_ids(std::vector<uint32_t>& out)
{
    return twice(out, g_.tables().home_lock, [&](std::vector<uint32_t>& ids) {
        uint8_t head[16];
        if (!g_.read(g_.tables().residents, head, sizeof head)) return bad("the loaded wardrobes can't be read");
        const uint32_t groups = get<uint32_t>(head, 0), used = get<uint32_t>(head, 4);
        const uint64_t from = get<uint64_t>(head, 8);
        if (!groups) return Got::Yes;
        if (!groups_make_sense(groups) || !good(from)) return bad("the loaded wardrobes make no sense");
        uint8_t raw[kHomeGroup];
        for (uint32_t g = 0; g < groups; ++g) {
            if (!g_.read(from + uint64_t{g} * kHomeGroup, raw, sizeof raw)) return bad("the loaded wardrobes can't be read");
            for (uint32_t k = 0; k < 16; ++k) if (!(raw[k] & 0x80)) ids.push_back(get<uint32_t>(raw, 16 + 0x30 * k));
        }
        return ids.size() == used ? Got::Yes : bad("the loaded wardrobes don't add up");
    });
}

Got Reader::listed_wardrobes(std::vector<Pair>& out)
{
    return twice(out, 0, [&](std::vector<Pair>& all) {
        uint64_t table = 0, from = 0;
        uint32_t room = 0;
        if (!g_.read(g_.tables().lists, &table, 8)) return bad("the list of wardrobes can't be read");
        if (!table) return Got::No;
        if (!good(table) || !g_.read(table, &room, 4) || !g_.read(table + 8, &from, 8)) return bad("the list of wardrobes can't be read");
        if (!room || room > kMostGroups || !std::has_single_bit(room) || !good(from)) return bad("the list of wardrobes makes no sense");
        std::vector<uint8_t> raw(0x18 * std::size_t{0x800});
        for (uint32_t i = 0; i < room; i += 0x800) {
            const uint32_t many = std::min(0x800u, room - i);
            if (!g_.read(from + 0x18 * uint64_t{i}, raw.data(), many * 0x18)) return bad("the list of wardrobes can't be read");
            for (uint32_t k = 0; k < many; ++k) if (const uint32_t id = get<uint32_t>(raw.data(), k * 0x18)) all.push_back({id, get<uint32_t>(raw.data(), k * 0x18 + 0x0C)});
        }
        return Got::Yes;
    });
}

// The outfits come from the game's own function. The description of the model says the same wardrobe a second time, and the body
Got Reader::model_once(uint64_t key, Model& m)
{
    const Tables& t = g_.tables();
    uint32_t described = 0;
    [&] { // 000BF810 and 04E929D0: bucket, place, description
        uint32_t buckets = 0, index = 0, stride = 0;
        uint8_t raw[0x58], bit = 0;
        if (!g_.read(t.buckets + 4, &buckets, 4) || !buckets || buckets > 1'000'000 || !g_.read(t.buckets + key % buckets * 0x58, raw, sizeof raw)) return;
        const uint32_t count = get<uint32_t>(raw, 0x0C);
        const uint64_t keys = get<uint64_t>(raw, 0x10), places = get<uint64_t>(raw, 0x20);
        if (!count || count > 65'536 || !good(keys) || !good(places, 4)) return;
        uint32_t i = 0;
        for (uint64_t k = 0; i < count; ++i) { if (!g_.read(keys + 8 * uint64_t{i}, &k, 8)) return; if (k == key) break; }
        if (i == count || !g_.read(places + 4 * uint64_t{i}, &index, 4)) return;
        index &= 0x3FFFFF;
        uint64_t valid = 0, pool = 0, info = 0;
        if (index == 0x3FFFFF || !g_.read(t.valid, &valid, 8) || !g_.read(t.pool, &pool, 8) || !g_.read(t.stride, &stride, 4) || !good(valid, 1) || !good(pool) || !stride || stride > 0x10000) return;
        if (!g_.read(valid + index / 8, &bit, 1) || !(bit >> (index % 8) & 1) || !g_.read(pool + uint64_t{index} * stride, &info, 8) || !good(info)) return;
        uint8_t type = 0;
        if (!g_.read(info + 0x99, &type, 1) || !g_.read(info + 0x21C, &described, 4) || !g_.read(info + 0x264, &m.body, 4)) return;
        m.described = true;
        m.person = (type & 7) == 6;
    }();
    const uint64_t list = g_.outfit_list(key);
    if (!list) return Got::No;
    uint8_t raw[0x18];
    if (!good(list) || !g_.read(list - 8, raw, sizeof raw)) return bad("the outfits of " + hex(key, 16) + " can't be read");
    m.wardrobe = get<uint32_t>(raw, 0);
    const uint32_t count = get<uint32_t>(raw, 0x0C);
    const uint64_t from = get<uint64_t>(raw, 0x10);
    if (!m.wardrobe || count > 4096 || (count && !good(from, 4))) return bad("the outfits of " + hex(key, 16) + " make no sense");
    if (m.described && described != m.wardrobe) return bad("the game gives two wardrobes for " + hex(key, 16) + ": " + hex(described) + " and " + hex(m.wardrobe));
    std::vector<uint8_t> rows(0x20 * std::size_t{count});
    for (uint32_t i = 0; i < count; i += 0x400) if (!g_.read(from + 0x20 * uint64_t{i}, rows.data() + 0x20 * std::size_t{i}, 0x20 * std::min(0x400u, count - i))) return bad("the outfits of " + hex(key, 16) + " can't be read");
    for (uint32_t i = 0; i < count; ++i) if (const uint32_t id = get<uint32_t>(rows.data(), 0x20 * i)) m.outfits.push_back(id);
    return Got::Yes;
}
Got Reader::model(uint64_t key, Model& out) { return twice(out, 0, [&](Model& m) { return model_once(key, m); }); }

} // namespace ace::index
