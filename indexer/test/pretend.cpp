#include "pretend.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <utility>

namespace pretend {
namespace {
constexpr uint64_t kReserve = 4ull << 30, kChunk = 16ull << 20;
constexpr uint32_t kIdGroup = 0xD0, kHomeGroup = 0x310;
}

World::World()
{
    arena_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, kReserve, MEM_RESERVE, PAGE_READWRITE));
    used_ = 0x1000;
    if (!arena_ || !VirtualAlloc(arena_, kChunk, MEM_COMMIT, PAGE_READWRITE)) std::abort();
}
World::~World() { VirtualFree(arena_, 0, MEM_RELEASE); }

uint64_t World::make(uint64_t bytes, uint64_t align)
{
    const uint64_t before = (used_ + kChunk - 1) / kChunk;
    used_ = (used_ + align - 1) / align * align;
    const uint64_t at = used_;
    used_ += std::max<uint64_t>(bytes, 8);
    const uint64_t after = (used_ + kChunk - 1) / kChunk;
    if (used_ > kReserve || (after > before && !VirtualAlloc(arena_ + before * kChunk, (after - before) * kChunk, MEM_COMMIT, PAGE_READWRITE))) std::abort();
    return reinterpret_cast<uintptr_t>(arena_) + at;
}
template <class T> void World::put(uint64_t at, T v) { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(at)), &v, sizeof v); }
template <class T> T World::get(uint64_t at) const { T v; std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), sizeof v); return v; }
void World::poke(uint64_t at, uint32_t value) { put(at, value); }
uint32_t World::peek(uint64_t at) { return get<uint32_t>(at); }
uint64_t World::list_of(int catalogue) const { return lists_[catalogue].object; }
void World::freeze(bool on)
{
    if (frozen_ == on) return;
    frozen_ = on;
    DWORD old = 0;
    if (!VirtualProtect(arena_, (used_ + kChunk - 1) / kChunk * kChunk, on ? PAGE_READONLY : PAGE_READWRITE, &old)) std::abort();
}

uint64_t World::numbers(const std::vector<uint32_t>& v)
{
    if (v.empty()) return 0;
    const uint64_t at = make(4 * v.size());
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(at)), v.data(), 4 * v.size());
    return at;
}
uint64_t World::tags(const std::vector<Tag>& t)
{
    if (t.empty()) return 0;
    const uint64_t at = make(0x18 * t.size());
    for (std::size_t i = 0; i < t.size(); ++i) {
        put(at + 0x18 * i, t[i].key);
        put(at + 0x18 * i + 0x08, static_cast<uint32_t>(t[i].values.size() + 1));
        put(at + 0x18 * i + 0x0C, static_cast<uint32_t>(t[i].values.size()));
        put(at + 0x18 * i + 0x10, numbers(t[i].values));
    }
    return at;
}
std::vector<uint8_t> World::item_of(const Piece& p)
{
    std::vector<uint8_t> raw(0x58);
    const auto set = [](std::vector<uint8_t>& r, std::size_t at, auto v) { std::memcpy(r.data() + at, &v, sizeof v); };
    const auto list = [&](std::vector<uint8_t>& r, std::size_t at, uint64_t from, std::size_t n) { r[at] = 1; set(r, at + 8, from); set(r, at + 16, static_cast<uint16_t>(n)); set(r, at + 18, static_cast<uint16_t>(n)); };
    set(raw, 0, p.id); set(raw, 4, p.link);
    set(raw, 0x18, p.category); set(raw, 0x1C, p.palette);
    std::memcpy(raw.data() + 0x20, p.bytes.data(), 4);
    set(raw, 0x24, p.number);
    list(raw, 0x28, tags(p.tags), p.tags.size());
    list(raw, 0x40, tags(p.second), p.second.size());
    std::vector<uint8_t> all;
    for (auto& v : p.versions) {
        std::vector<uint8_t> r(0xB8);
        set(r, 0, v.id); set(r, 4, v.color);
        for (std::size_t i = 0; i < 4; ++i) set(r, 8 + 8 * i, v.files[i]);
        uint64_t extras = 0;
        if (!v.extras.empty()) {
            extras = make(0x10 * v.extras.size());
            for (std::size_t i = 0; i < v.extras.size(); ++i) {
                const uint64_t object = make(24);
                for (std::size_t k = 0; k < 3; ++k) put(object + 8 * k, v.extras[i].object[k] + (k ? 0 : tables_.image));
                put(extras + 0x10 * i, uint64_t{v.extras[i].key});
                put(extras + 0x10 * i + 8, object);
            }
        }
        list(r, 0x28, extras, v.extras.size());
        set(r, 0x40, v.layer);
        set(r, 0x48, static_cast<uint32_t>(v.links.size())); set(r, 0x4C, static_cast<uint32_t>(v.links.size())); set(r, 0x50, numbers(v.links));
        const auto rows = [&](std::size_t at, const auto& t) {
            uint64_t from = 0;
            if (!t.empty()) { from = make(sizeof(t[0]) * t.size()); std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(from)), t.data(), sizeof(t[0]) * t.size()); }
            list(r, at, from, t.size());
        };
        rows(0x58, v.masks); rows(0x70, v.own); rows(0x88, v.more);
        list(r, 0xA0, tags(v.tags), v.tags.size());
        all.insert(all.end(), r.begin(), r.end());
    }
    uint64_t from = 0;
    if (!all.empty()) { from = make(all.size()); std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(from)), all.data(), all.size()); }
    set(raw, 0x08, static_cast<uint32_t>(p.versions.size())); set(raw, 0x0C, static_cast<uint32_t>(p.versions.size())); set(raw, 0x10, from);
    return raw;
}
std::vector<uint8_t> World::item_of(const Outfit& o)
{
    std::vector<uint8_t> raw(0x50);
    std::vector<uint32_t> flat;
    for (auto& p : o.pieces) { flat.push_back(p.piece); flat.push_back(p.state); }
    const auto n = static_cast<uint32_t>(o.pieces.size());
    const uint64_t from = numbers(flat);
    std::memcpy(raw.data(), &o.id, 4); std::memcpy(raw.data() + 0x38, &n, 4); std::memcpy(raw.data() + 0x3C, &n, 4); std::memcpy(raw.data() + 0x40, &from, 8);
    return raw;
}

// ---- the game's hash tables
uint64_t World::slot(uint64_t groups_at, uint32_t groups, uint32_t stride, uint32_t entry, uint32_t id, bool to_add)
{
    for (uint32_t g = (id >> 7) & (groups - 1);; g = (g + 1) & (groups - 1)) {
        const uint64_t group = groups_at + uint64_t{g} * stride;
        bool full = true;
        for (uint32_t k = 0; k < 16; ++k) {
            const uint8_t mark = get<uint8_t>(group + k);
            if (mark & 0x80) { full = false; if (to_add) { put(group + k, static_cast<uint8_t>(id & 0x7F)); return group + 16 + uint64_t{k} * entry; } continue; }
            if (!to_add && mark == (id & 0x7F) && get<uint32_t>(group + 16 + uint64_t{k} * entry) == id) return group + 16 + uint64_t{k} * entry;
        }
        if (!full && !to_add) return 0;
    }
}
void World::rebuild(List& l, uint32_t groups)
{
    const uint64_t old = get<uint64_t>(l.object + 0x20), table = make(uint64_t{groups} * kIdGroup, 16);
    const uint32_t old_groups = get<uint32_t>(l.object + 0x18), count = get<uint32_t>(l.object + 0x0C);
    for (uint32_t g = 0; g < groups; ++g) { std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(table + uint64_t{g} * kIdGroup)), 0, kIdGroup); std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(table + uint64_t{g} * kIdGroup)), 0x80, 16); }
    const uint64_t items = get<uint64_t>(l.object + 0x10);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t id = get<uint32_t>(items + uint64_t{i} * l.item);
        const uint64_t e = slot(table, groups, kIdGroup, 12, id, true);
        put(e, id); put(e + 4, i); put(e + 8, uint32_t{l.refs[id]});
    }
    put(l.object + 0x20, table); put(l.object + 0x18, groups); put(l.object + 0x1C, count);
    if (old) std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(old)), 0xDD, std::size_t{old_groups} * kIdGroup); // whoever still reads there gets rubbish
}
void World::add(List& l, uint32_t id, const std::vector<uint8_t>& item)
{
    if (l.refs[id]++) { put(slot(get<uint64_t>(l.object + 0x20), get<uint32_t>(l.object + 0x18), kIdGroup, 12, id, false) + 8, uint32_t{l.refs[id]}); return; }
    uint32_t capacity = get<uint32_t>(l.object + 0x08);
    const uint32_t count = get<uint32_t>(l.object + 0x0C);
    if (count == capacity) { // the whole list moves
        const uint64_t old = get<uint64_t>(l.object + 0x10);
        capacity = std::max(64u, capacity * 2);
        const uint64_t items = make(uint64_t{capacity} * l.item);
        if (old) { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(items)), reinterpret_cast<void*>(static_cast<uintptr_t>(old)), std::size_t{count} * l.item); std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(old)), 0xDD, std::size_t{count} * l.item); }
        put(l.object + 0x10, items); put(l.object + 0x08, capacity);
    }
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(get<uint64_t>(l.object + 0x10) + uint64_t{count} * l.item)), item.data(), l.item);
    put(l.object + 0x0C, count + 1);
    const uint32_t groups = get<uint32_t>(l.object + 0x18);
    if ((count + 1) * 100 > groups * 16 * 87) return rebuild(l, std::max(4u, groups * 2));
    const uint64_t e = slot(get<uint64_t>(l.object + 0x20), groups, kIdGroup, 12, id, true);
    put(e, id); put(e + 4, count); put(e + 8, uint32_t{1});
    put(l.object + 0x1C, count + 1);
}
void World::drop(List& l, uint32_t id)
{
    const uint64_t table = get<uint64_t>(l.object + 0x20), e = slot(table, get<uint32_t>(l.object + 0x18), kIdGroup, 12, id, false);
    if (--l.refs[id]) { put(e + 8, uint32_t{l.refs[id]}); return; }
    l.refs.erase(id);
    const uint32_t place = get<uint32_t>(e + 4), last = get<uint32_t>(l.object + 0x0C) - 1;
    const uint64_t items = get<uint64_t>(l.object + 0x10), group = table + (e - table) / kIdGroup * kIdGroup;
    if (place != last) { // the last one fills the hole
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(items + uint64_t{place} * l.item)), reinterpret_cast<void*>(static_cast<uintptr_t>(items + uint64_t{last} * l.item)), l.item);
        put(slot(table, get<uint32_t>(l.object + 0x18), kIdGroup, 12, get<uint32_t>(items + uint64_t{last} * l.item), false) + 4, place);
    }
    std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(items + uint64_t{last} * l.item)), 0xDD, l.item);
    put(l.object + 0x0C, last);
    bool full = true;
    for (uint32_t k = 0; k < 16; ++k) full = full && !(get<uint8_t>(group + k) & 0x80);
    put(group + (e - group - 16) / 12, uint8_t{0x80});
    put(l.object + 0x1C, last);
    if (full) rebuild(l, get<uint32_t>(l.object + 0x18)); // others may have passed through this group
}

constexpr uint64_t kFree = 0xFFFF'FFFF'0000'0000, kHeld = 0x0000'1234'0000'0001;
std::vector<uint32_t> World::in_list() const
{
    std::vector<uint32_t> out;
    const uint64_t l = lists_[0].object, items = get<uint64_t>(l + 0x10);
    for (uint32_t i = 0; i < get<uint32_t>(l + 0x0C); ++i) out.push_back(get<uint32_t>(items + uint64_t{i} * 0x58));
    return out;
}
void World::come_late(const Piece& p) { pieces[p.id] = p; auto& item = made_[p.id]; if (item.empty()) item = item_of(p); add(lists_[0], p.id, item); }
void World::add_back(uint32_t id) { add(lists_[0], id, made_.at(id)); }
bool World::begin_move(uint32_t id)
{
    List& l = lists_[0];
    const uint64_t table = get<uint64_t>(l.object + 0x20), items = get<uint64_t>(l.object + 0x10);
    const uint32_t groups = get<uint32_t>(l.object + 0x18), last = get<uint32_t>(l.object + 0x0C) - 1;
    const uint64_t e = slot(table, groups, kIdGroup, 12, id, false), group = table + (e - table) / kIdGroup * kIdGroup;
    const uint32_t place = get<uint32_t>(e + 4);
    if (l.refs.at(id) != 1 || place == last) return false;
    const auto at = [&](uint32_t i) { return reinterpret_cast<void*>(static_cast<uintptr_t>(items + uint64_t{i} * l.item)); };
    put(tables_.piece_lock, kHeld);
    move_.id = id; move_.place = place;
    move_.item.resize(l.item); std::memcpy(move_.item.data(), at(place), l.item);
    move_.mark = group + (e - group - 16) / 12; move_.was = get<uint8_t>(move_.mark);
    move_.other = slot(table, groups, kIdGroup, 12, get<uint32_t>(items + uint64_t{last} * l.item), false);
    put(move_.mark, uint8_t{0x80});
    put(move_.other + 4, place);
    std::memcpy(at(place), at(last), 0x28); // the tags at +28 and +40 are still those of the piece that goes
    return true;
}
void World::end_move()
{
    if (!move_.id) return;
    List& l = lists_[0]; // back, and then the whole thing at once
    put(move_.mark, move_.was);
    put(move_.other + 4, get<uint32_t>(l.object + 0x0C) - 1);
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(get<uint64_t>(l.object + 0x10) + uint64_t{move_.place} * l.item)), move_.item.data(), l.item);
    drop(l, std::exchange(move_.id, 0));
    put(tables_.piece_lock, kFree);
}

void World::residents_rebuild(uint32_t groups)
{
    const uint64_t old = get<uint64_t>(tables_.residents + 8), table = make(uint64_t{groups} * kHomeGroup, 16);
    std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(table)), 0, std::size_t{groups} * kHomeGroup);
    for (uint32_t g = 0; g < groups; ++g) std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(table + uint64_t{g} * kHomeGroup)), 0x80, 16);
    for (auto& [id, at] : entries_) {
        const uint64_t e = slot(table, groups, kHomeGroup, 0x30, id, true);
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(e)), reinterpret_cast<void*>(static_cast<uintptr_t>(at)), 0x30);
        at = e;
    }
    if (old) std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(old)), 0xDD, std::size_t{get<uint32_t>(tables_.residents)} * kHomeGroup);
    put(tables_.residents, groups); put(tables_.residents + 8, table);
}
void World::install(uint32_t id) // 027A35B0: outfits, pieces, their numbers, and only then "ready"
{
    const Home& h = homes.at(id);
    State& s = state_[id];
    std::vector<uint32_t> outfits;
    for (auto& o : h.outfits) { outfits.push_back(o.id); auto& item = made_[o.id]; if (item.empty()) item = item_of(o); add(outfits_[0], o.id, item); }
    for (const uint32_t p : h.pieces) if (const auto at = pieces.find(p); at != pieces.end()) { auto& item = made_[p]; if (item.empty()) item = item_of(at->second); add(lists_[0], p, item); }
    const uint64_t e = entries_.at(id);
    put(e + 0x08, static_cast<uint32_t>(h.pieces.size())); put(e + 0x0C, static_cast<uint32_t>(h.pieces.size())); put(e + 0x10, numbers(h.pieces));
    put(e + 0x18, static_cast<uint32_t>(outfits.size())); put(e + 0x1C, static_cast<uint32_t>(outfits.size())); put(e + 0x20, numbers(outfits));
    put(e + 0x2D, uint8_t{1});
    s.ready = true;
}
// The game gives the memory of a piece that went to something else at once. It still looks like a piece, only with other values
void World::reuse(const std::vector<uint8_t>& item)
{
    uint32_t count = 0;
    uint64_t from = 0;
    std::memcpy(&count, item.data() + 0x0C, 4);
    std::memcpy(&from, item.data() + 0x10, 8);
    for (uint32_t i = 0; i < count; ++i) for (const uint32_t at : {0x04u, 0x08u, 0x20u, 0x40u}) put(from + 0xB8 * uint64_t{i} + at, get<uint32_t>(from + 0xB8 * uint64_t{i} + at) ^ 0x55);
}
void World::remove(uint32_t id) // 027A38F0
{
    const Home& h = homes.at(id);
    if (state_[id].ready) {
        for (const uint32_t p : h.pieces) if (pieces.contains(p)) {
            drop(lists_[0], p);
            if (!lists_[0].refs.contains(p)) if (const auto m = made_.find(p); m != made_.end()) { reuse(m->second); made_.erase(m); }
        }
        for (auto& o : h.outfits) drop(outfits_[0], o.id);
    }
    const uint64_t e = entries_.at(id), table = get<uint64_t>(tables_.residents + 8), group = table + (e - table) / kHomeGroup * kHomeGroup;
    std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(e)), 0xDD, 0x30);
    put(group + (e - group - 16) / 0x30, uint8_t{0x80});
    entries_.erase(id);
    put(tables_.residents + 4, static_cast<uint32_t>(entries_.size()));
    residents_rebuild(get<uint32_t>(tables_.residents));
    state_.erase(id);
}
void World::ambient(uint32_t id, bool in)
{
    State& s = state_[id];
    if (in) {
        if (++s.refs == 1 && !s.entry) {
            s.entry = true;
            if ((entries_.size() + 1) * 100 > get<uint32_t>(tables_.residents) * 16 * 87) residents_rebuild(get<uint32_t>(tables_.residents) * 2);
            const uint64_t e = slot(get<uint64_t>(tables_.residents + 8), get<uint32_t>(tables_.residents), kHomeGroup, 0x30, id, true);
            std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(e)), 0, 0x30);
            put(e, id);
            entries_[id] = e;
            put(tables_.residents + 4, static_cast<uint32_t>(entries_.size()));
            s.ready_at = now + load_ms;
        }
        s.gone_at = -1;
    } else if (--s.refs == 0) s.gone_at = now + gone_ms;
    put(entries_.at(id) + 0x28, static_cast<uint32_t>(s.refs));
}

void World::build()
{
    const uint64_t globals = make(0x400);
    tables_ = {};
    tables_.image = reinterpret_cast<uintptr_t>(arena_); tables_.image_end = tables_.image + 0x1000;
    tables_.residents = globals; tables_.pieces = globals + 0x18; tables_.outfits = globals + 0x28; tables_.lists = globals + 0x30;
    tables_.pool = globals + 0x40; tables_.stride = globals + 0x48; tables_.valid = globals + 0x50;
    tables_.piece_lock = globals + 0x60; tables_.home_lock = globals + 0x90;
    put(tables_.piece_lock, kFree); put(tables_.home_lock, kFree);
    residents_rebuild(4);
    const auto lists = [&](uint64_t variable, List (&l)[2], uint32_t item, uint32_t room) {
        const uint64_t objects = make(0x60);
        put(variable - 4, uint32_t{2}); put(variable, objects);
        for (int i = 0; i < 2; ++i) {
            l[i] = {objects + 0x30 * uint64_t(i), item, {}};
            put(l[i].object + 0x08, room); put(l[i].object + 0x10, make(uint64_t{room} * item)); put(l[i].object + 0x28, uint8_t{1});
            rebuild(l[i], 4);
        }
    };
    lists(tables_.pieces, lists_, 0x58, 1200);
    lists(tables_.outfits, outfits_, 0x50, 64);
    // the outfits of every wardrobe: +0 wardrobe, +0C how many, +10 rows of 0x20
    uint32_t room = 64;
    while (room < homes.size() * 2) room *= 2;
    const uint64_t table = make(16), entries = make(0x18 * uint64_t{room});
    std::map<uint32_t, uint64_t> entry;
    put(tables_.lists, table); put(table, room); put(table + 8, entries);
    for (auto& [id, h] : homes) {
        uint32_t i = id & (room - 1);
        while (get<uint32_t>(entries + 0x18 * uint64_t{i})) i = (i + 1) & (room - 1);
        const uint64_t e = entries + 0x18 * uint64_t{i}, rows = make(0x20 * std::max<std::size_t>(1, h.outfits.size()));
        put(e, id); put(e + 0x0C, static_cast<uint32_t>(h.outfits.size())); put(e + 0x10, rows);
        for (std::size_t k = 0; k < h.outfits.size(); ++k) put(rows + 0x20 * k, h.outfits[k].id);
        entry[id] = e;
    }
    // the models: buckets, places, a bit for every valid place, descriptions
    const uint32_t buckets = 101, stride = 0x18;
    tables_.buckets = make(0x58 * uint64_t{buckets});
    put(tables_.buckets + 4, buckets);
    const uint64_t pool = make(stride * (people.size() + 8)), valid = make(people.size() / 8 + 8);
    put(tables_.pool, pool); put(tables_.stride, stride); put(tables_.valid, valid);
    std::vector<std::vector<uint32_t>> in(buckets);
    for (uint32_t i = 0; i < people.size(); ++i) in[people[i].key % buckets].push_back(i);
    for (uint32_t b = 0; b < buckets; ++b) {
        const uint64_t at = tables_.buckets + 0x58 * uint64_t{b}, keys = make(8 * (in[b].size() + 1)), places = make(4 * (in[b].size() + 1));
        put(at + 0x0C, static_cast<uint32_t>(in[b].size())); put(at + 0x10, keys); put(at + 0x20, places);
        for (std::size_t k = 0; k < in[b].size(); ++k) { put(keys + 8 * k, people[in[b][k]].key); put(places + 4 * k, in[b][k] | 0x01000000u); }
    }
    for (uint32_t i = 0; i < people.size(); ++i) {
        const Person& p = people[i];
        const uint64_t info = make(0x300);
        put(pool + uint64_t{i} * stride, info);
        put(valid + i / 8, static_cast<uint8_t>(get<uint8_t>(valid + i / 8) | (1 << (i % 8))));
        put(info + 0x99, static_cast<uint8_t>(p.person ? 0x0E : 0x05)); put(info + 0x21C, p.home); put(info + 0x264, p.body);
        list_entry_[p.key] = p.person && entry.contains(p.home) ? entry[p.home] + 8 : 0;
    }
    for (auto& [id, h] : homes) if (h.resident) { ambient(id, true); install(id); }
}

Data World::data()
{
    rows_.clear(); known_.clear(); named_.clear(); quick_.clear();
    for (auto& p : people) rows_.push_back({p.key, static_cast<uint8_t>(p.use), p.name.c_str()});
    uint32_t i = 0;
    for (auto& [id, _] : pieces) if (++i % 9) known_.push_back(id); // every ninth is new
    kids_sorted_ = kids;
    std::ranges::sort(kids_sorted_);
    const auto closed = forbidden();
    for (auto& p : people) if (p.use == Use::Ask && !closed.contains(p.home) && !homes.at(p.home).resident && quick_.size() < 3 && std::ranges::none_of(homes.at(p.home).pieces, [&](uint32_t x) { return !pieces.contains(x) || for_a_child(pieces.at(x).tags) || std::ranges::find(kids, x) != kids.end(); })) quick_.push_back({p.key, homes.at(p.home).pieces});
    if (!quick_.empty()) named_ = {{quick_[0].pieces[0], "red hat"}, {0x12345678, "home-made pants"}, {quick_[0].pieces[1], ""}};
    return {rows_, known_, kids_sorted_, named_, quick_, blank};
}

void World::random(uint32_t seed, int homes_wanted, int pieces_each)
{
    std::mt19937 r(seed);
    const auto any = [&](int from, int to) { return from + static_cast<int>(r() % static_cast<uint32_t>(to - from + 1)); };
    std::vector<uint32_t> templates, all;
    const auto words = [&](int most) { std::vector<uint32_t> v(static_cast<std::size_t>(any(0, most))); for (auto& x : v) x = r(); return v; };
    const auto piece = [&](uint32_t link, std::vector<uint32_t> types) {
        Piece p;
        do p.id = r(); while (!p.id || pieces.contains(p.id));
        p.link = link;
        p.category = r(); p.palette = any(0, 1) ? r() : 0; p.number = static_cast<uint32_t>(any(0, 50));
        p.bytes = {static_cast<uint8_t>(r()), static_cast<uint8_t>(r()), static_cast<uint8_t>(r()), static_cast<uint8_t>(any(0, 3))};
        if (!types.empty()) p.tags.push_back({kPedType, std::move(types)});
        for (int i = any(0, 5); i > 0; --i) p.tags.push_back({r() | 0x80000000u, words(4)});
        for (int i = any(0, 2); i > 0; --i) p.second.push_back({r(), {r() & 0xFF}});
        for (int i = any(link ? 0 : 1, 4), k = 0; k < i; ++k) {
            Version v;
            v.id = k ? r() : 0x44e21c90;
            v.color = any(0, 9) ? 0 : r(); v.layer = r();
            for (auto& f : v.files) f = any(0, 5) ? (uint64_t{r()} << 32) | r() : 0;
            for (int n = any(0, 12) ? 0 : any(1, 3); n > 0; --n) v.extras.push_back({r(), {0x100ull + 8 * static_cast<uint64_t>(any(0, 200)), (uint64_t{r()} << 32) | r(), r()}});
            v.links = words(3);
            for (int n = any(0, 2); n > 0; --n) { Row<8> m; m.key = r(); for (auto& x : m.data) x = r(); v.masks.push_back(m); }
            for (int n = any(0, 8) ? 0 : any(1, 3); n > 0; --n) { Row<7> m; m.key = r(); for (auto& x : m.data) x = r(); v.own.push_back(m); }
            for (int n = any(0, 6) ? 0 : 1; n > 0; --n) { Row<8> m; m.key = r(); for (auto& x : m.data) x = r(); v.more.push_back(m); }
            for (int n = any(0, 2); n > 0; --n) v.tags.push_back({r(), words(3)});
            p.versions.push_back(std::move(v));
        }
        const uint32_t id = p.id;
        pieces.emplace(id, std::move(p));
        return id;
    };
    const std::vector<uint32_t> male{0x1c2b2213}, female{0x6d155a1b}, everybody{0x1c2b2213, 0x6d155a1b, 0xec8426cf, kKid, kInfant};
    for (int i = 0; i < std::max(3, homes_wanted / 4); ++i) { templates.push_back(piece(0, any(0, 1) ? male : female)); if (!any(0, 3)) templates.push_back(piece(templates.back(), {})); }
    std::vector<uint32_t> ids;
    for (int h = 0; h < homes_wanted; ++h) {
        Home home;
        do home.id = r(); while (!home.id || homes.contains(home.id));
        for (int i = any(2, pieces_each * 2 - 2); i > 0; --i) {
            const uint32_t link = any(0, 1) ? templates[static_cast<std::size_t>(any(0, static_cast<int>(templates.size()) - 1))] : 0;
            const uint32_t id = !all.empty() && !any(0, 4) ? all[static_cast<std::size_t>(any(0, static_cast<int>(all.size()) - 1))] : piece(link, any(0, 5) ? any(0, 1) ? male : female : any(0, 2) ? everybody : std::vector<uint32_t>{});
            if (std::ranges::find(home.pieces, id) != home.pieces.end()) continue;
            home.pieces.push_back(id);
            all.push_back(id);
            for (uint32_t t = pieces.at(id).link; t && std::ranges::find(home.pieces, t) == home.pieces.end(); t = pieces.at(t).link) home.pieces.push_back(t);
        }
        for (int i = any(1, 4); i > 0; --i) {
            Outfit o;
            do o.id = r(); while (!o.id);
            for (int k = any(1, 6); k > 0; --k) o.pieces.push_back({home.pieces[static_cast<std::size_t>(any(0, static_cast<int>(home.pieces.size()) - 1))], any(0, 2) ? 0x44e21c90 : r()});
            home.outfits.push_back(std::move(o));
        }
        home.resident = h % 7 == 3;
        ids.push_back(home.id);
        homes.emplace(home.id, std::move(home));
    }
    const auto person = [&](uint32_t home, Use use) { Person p; p.key = (uint64_t{r()} << 32) | r(); p.home = home; p.use = use; p.name = "person_" + std::to_string(people.size()); people.push_back(p); return people.size() - 1; };
    for (std::size_t i = 0; i < ids.size(); ++i) {
        Home& h = homes.at(ids[i]);
        if (i % 11 == 5) { // a child's wardrobe, every second one shared with a grown person
            person(h.id, Use::Child);
            if (i % 2) person(h.id, Use::Ask);
            const uint32_t k = piece(0, {kKid, 0x1c2b2213});
            h.pieces.push_back(k);
        } else if (i % 13 == 7) { person(h.id, Use::Held); person(h.id, Use::Ask); }
        else if (i % 19 == 10) person(h.id, Use::Unknown);
        else if (i % 17 == 9) { people[person(h.id, Use::Ask)].body = 0x11223344; }
        else {
            person(h.id, Use::Ask);
            if (i % 3 == 0) person(h.id, Use::Ask);
            if (i % 10 == 6) person(h.id, Use::Unknown); // shares it with somebody who may be asked for
            if (i % 12 == 8) h.pieces.push_back(piece(0, {i % 24 == 8 ? kInfant : kKid})); // nobody said so before, but the game marks it
            if (i % 15 == 11) { const uint32_t k = piece(0, male); kids.push_back(k); h.pieces.push_back(k); } // only our list knows it
        }
    }
    std::ranges::shuffle(people, r);
}

std::set<uint32_t> World::forbidden() const
{
    std::set<uint32_t> out;
    for (auto& p : people) if (p.use == Use::Child || p.use == Use::Held || p.body != kMainBody || !p.person || (p.use == Use::Unknown && std::ranges::none_of(people, [&](auto& o) { return o.home == p.home && o.use == Use::Ask; }))) out.insert(p.home);
    return out;
}
int World::open_requests() const { int n = 0; for (auto& [_, k] : mine_) n += k; return n; }
std::vector<uint64_t> World::open() const { std::vector<uint64_t> out; for (auto& [r, k] : mine_) if (k) out.push_back(r); return out; }
void World::load_a_save()
{
    thrown_away += open_requests();
    for (auto* all : {&mine_, &others_}) { for (auto& [r, k] : *all) for (; k > 0; --k) ambient(static_cast<uint32_t>(r >> 32), false); all->clear(); }
    ++player_;
}
void World::street(uint64_t request) { ++others_[request]; ambient(static_cast<uint32_t>(request >> 32), true); }
uint32_t World::loaded_pieces() const { return get<uint32_t>(lists_[0].object + 0x0C); }

bool World::read(uint64_t at, void* to, uint32_t bytes)
{
    clock_ += 0.05;
    ++reads;
    if (read_every && on_read && !in_hook_ && reads % static_cast<uint64_t>(read_every) == 0) { in_hook_ = true; const bool was = frozen_; freeze(false); on_read(*this); freeze(was); in_hook_ = false; }
    const uint64_t begin = reinterpret_cast<uintptr_t>(arena_);
    if (at < begin || at + bytes > begin + used_ || bytes > 0x10000) return false;
    std::memcpy(to, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), bytes);
    return true;
}
uint64_t World::outfit_list(uint64_t model) { clock_ += 0.2; const auto it = list_entry_.find(model); return it == list_entry_.end() ? 0 : it->second; }
double World::now_us()
{
    if (!real_clock) return clock_ += 0.02;
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * 1e6 / static_cast<double>(f.QuadPart);
}

void World::step(int64_t ms)
{
    now += ms;
    if (settle) settle();
    std::vector<uint32_t> in, out;
    for (auto& [id, s] : state_) {
        if (s.entry && !s.ready && s.ready_at >= 0 && now >= s.ready_at && !never_ready.contains(id)) in.push_back(id);
        else if (s.refs == 0 && s.gone_at >= 0 && now >= s.gone_at && !never_gone.contains(id)) out.push_back(id);
    }
    for (const uint32_t id : in) install(id);
    for (const uint32_t id : out) remove(id);
}

bool World::call(Call& c)
{
    ++calls;
    clock_ += 1;
    struct Thaw { World& w; bool was; ~Thaw() { w.freeze(was); } } thaw{*this, frozen_};
    freeze(false); // the game itself may write
    if (settle) settle();
    if (!allowed(c.hash)) { mistakes.push_back("a native it must not call: " + hex(c.hash, 16)); return false; }
    const Bad how = bad.contains(c.hash) ? bad[c.hash] : Bad::Fine;
    if (how == Bad::Silent) return false;
    if (c.hash == n::kPlayerPed) { c.returns[0] = how == Bad::No ? 0 : player_; return true; }
    if (c.hash == n::kPlayerCharacter) { c.returns[0] = how == Bad::No ? 0 : 0xABCD; return true; }
    if (std::ranges::find(kQuestions, c.hash) != std::end(kQuestions)) { c.returns[0] = flags[c.hash]; return true; }
    if (flags[n::kSaving] && c.hash != n::kRequestLoaded) mistakes.push_back("asked or gave back while the game was saving");
    if (flags[n::kLoadingScreen]) mistakes.push_back("asked or gave back while the game was loading");
    if (c.hash == n::kModelOutfit) {
        const auto outfit = static_cast<uint32_t>(c.args[1]);
        const auto who = std::ranges::find(people, c.args[0], &Person::key);
        if (who == people.end()) { mistakes.push_back("asked for a person nobody knows"); return true; }
        if (who->use != Use::Ask) mistakes.push_back("ASKED FOR SOMEBODY WHO MUST BE LEFT OUT: " + who->name);
        if (forbidden().contains(who->home)) mistakes.push_back("ASKED FOR A WARDROBE THAT MUST BE LEFT OUT: " + hex(who->home));
        ++asked[who->home];
        const Home& h = homes.at(who->home);
        if (how == Bad::No || refuse.contains(h.id) || std::ranges::none_of(h.outfits, [&](auto& o) { return o.id == outfit; })) return true;
        const uint64_t request = (uint64_t{h.id} << 32) | outfit;
        ++mine_[request];
        ++requests;
        most_at_once = std::max(most_at_once, open_requests());
        ambient(h.id, true);
        c.returns[0] = request; c.returns[1] = 4;
        if (on_ask) on_ask(*this, h.id);
        return true;
    }
    const uint64_t request = c.args[0];
    const auto home = static_cast<uint32_t>(request >> 32);
    const bool own = mine_.contains(request) && mine_[request] > 0, somebody = others_.contains(request) && others_[request] > 0;
    if (c.hash == n::kRequestLoaded) {
        if (!own) mistakes.push_back("asked about a request that is not its own");
        c.returns[0] = how == Bad::No || !(own || somebody) ? 0 : state_[home].ready;
        return true;
    }
    if (!own) mistakes.push_back(somebody ? "GAVE BACK SOMEBODY ELSE'S REQUEST" : "gave back a request that is not there");
    if (!own && !somebody) return true;
    --(own ? mine_ : others_)[request];
    released += own;
    ambient(home, false);
    return true;
}
} // namespace pretend
