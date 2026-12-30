// Pieces the way the game keeps them: in real memory, with the real layout, with
// templates, versions and values that are only in the template. Written from the report, not from live/src/stored.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace pretend {

struct Ver { // one version (0xB8 bytes)
    uint32_t id = 0, flags = 0; uint64_t shape = 0, tex_a = 0, tex_b = 0, material = 0; uint32_t layer = 0, links = 0, masks = 0;
    bool operator==(const Ver&) const = default;
};
struct Def { // one piece (0x58 bytes and its versions)
    uint32_t id = 0, link = 0, category = 0, palette = 0, number = 0; uint8_t colours[3]{255, 255, 255}, byte = 0; // 255: "no colour", what the game writes there by itself
    std::vector<Ver> vers;
    bool operator==(const Def&) const = default;
    const Ver* find(uint32_t v) const { for (auto& x : vers) if (x.id == v) return &x; return nullptr; }
};

class Memory { // blocks that can be read; everything else is a crash that __try catches
public:
    uint64_t take(std::size_t bytes)
    {
        auto block = std::make_unique<uint64_t[]>(bytes / 8 + 1);
        const uint64_t at = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(block.get()));
        blocks_[at] = {std::move(block), bytes};
        return at;
    }
    void give(uint64_t at) { blocks_.erase(at); }
    bool has(uint64_t at, std::size_t bytes) const
    {
        auto i = blocks_.upper_bound(at);
        if (i == blocks_.begin()) return false;
        --i;
        return at + bytes <= i->first + i->second.bytes;
    }
    template <class T> static T get(uint64_t at) { T v; std::memcpy(&v, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), sizeof v); return v; }
    template <class T> static void put(uint64_t at, T v) { std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(at)), &v, sizeof v); }

    // writes d at `at` (0x58 bytes that exist) with versions in memory of their own; empty() frees those again
    void write(uint64_t at, const Def& d)
    {
        empty(at);
        const uint32_t n = static_cast<uint32_t>(d.vers.size());
        put(at, d.id); put(at + 0x04, d.link); put(at + 0x08, n + 1); put(at + 0x0C, n);
        const uint64_t v = take(0xB8 * std::size_t{n + 1});
        put(at + 0x10, v); put(at + 0x18, d.category); put(at + 0x1C, d.palette);
        for (uint32_t i = 0; i < 3; ++i) put(at + 0x20 + i, d.colours[i]);
        put(at + 0x23, d.byte); put(at + 0x24, d.number);
        for (uint32_t i = 0; i < n; ++i) {
            const Ver& x = d.vers[i];
            const uint64_t b = v + 0xB8 * uint64_t{i};
            put(b, x.id); put(b + 0x04, x.flags); put(b + 0x08, x.shape); put(b + 0x10, x.tex_a); put(b + 0x18, x.tex_b); put(b + 0x20, x.material); put(b + 0x40, x.layer);
            // lists of their own, with keys 1, 2, 3...: so the longer one has what the shorter one lacks
            const uint64_t links = x.links ? take(4 * std::size_t{x.links}) : 0, masks = x.masks ? take(0x24 * std::size_t{x.masks}) : 0;
            for (uint32_t k = 0; k < x.links; ++k) put(links + 4 * uint64_t{k}, k + 1);
            for (uint32_t k = 0; k < x.masks; ++k) put(masks + 0x24 * uint64_t{k}, k + 1);
            put(b + 0x48, x.links); put(b + 0x4C, x.links); put(b + 0x50, links);
            put(b + 0x90, masks); put(b + 0x98, static_cast<uint16_t>(x.masks)); put(b + 0x9A, static_cast<uint16_t>(x.masks));
        }
    }
    // never more than fit into their own block: a test can write a count that is too high
    uint32_t versions(uint64_t at, uint64_t v) const { const auto b = blocks_.find(v); const uint32_t n = get<uint32_t>(at + 0x0C); return b == blocks_.end() ? n : std::min(n, static_cast<uint32_t>(b->second.bytes / 0xB8)); }
    void empty(uint64_t at)
    {
        if (const uint64_t v = get<uint64_t>(at + 0x10)) {
            for (uint32_t i = 0; blocks_.contains(v) && i < versions(at, v); ++i) { give(get<uint64_t>(v + 0xB8 * uint64_t{i} + 0x50)); give(get<uint64_t>(v + 0xB8 * uint64_t{i} + 0x90)); }
            give(v);
        }
        for (uint32_t i = 0; i < 0x58; i += 8) put(at + i, uint64_t{0});
    }
    Def read(uint64_t at) const
    {
        Def d;
        d.id = get<uint32_t>(at); d.link = get<uint32_t>(at + 0x04); d.category = get<uint32_t>(at + 0x18); d.palette = get<uint32_t>(at + 0x1C);
        for (uint32_t i = 0; i < 3; ++i) d.colours[i] = get<uint8_t>(at + 0x20 + i);
        d.byte = get<uint8_t>(at + 0x23); d.number = get<uint32_t>(at + 0x24);
        const uint64_t v = get<uint64_t>(at + 0x10);
        for (uint32_t i = 0; v && i < versions(at, v); ++i) {
            const uint64_t b = v + 0xB8 * uint64_t{i};
            d.vers.push_back({get<uint32_t>(b), get<uint32_t>(b + 4), get<uint64_t>(b + 8), get<uint64_t>(b + 0x10), get<uint64_t>(b + 0x18), get<uint64_t>(b + 0x20), get<uint32_t>(b + 0x40), get<uint32_t>(b + 0x4C), get<uint16_t>(b + 0x98)});
        }
        return d;
    }
private:
    struct Block { std::unique_ptr<uint64_t[]> data; std::size_t bytes; };
    std::map<uint64_t, Block> blocks_;
};

constexpr uint32_t kBase = 0x44e21c90, kOther = 0x337b1e77, kLucia = 0xD058819F, kJason = 0x072B3FF4;
constexpr uint64_t value(uint32_t id, uint32_t salt) { return ((uint64_t{id} * 0x9E3779B97F4A7C15ull) ^ (uint64_t{salt} * 0xC2B2AE3D27D4EB4Full)) | 1; }

enum class Kin { Eyes, Skin, Whole, Flat }; // what a piece takes from its template: textures, material and layer; the layer; nothing. Flat: no shape, like a hair colour
// A piece as the game's own files have it. templates: every piece it takes something from, the nearest first
inline Def from_files(uint32_t id, Kin kin, std::vector<Def>* templates = nullptr)
{
    Def d;
    d.id = id; d.category = 0x100 + id % 7; d.number = id % 3;
    Ver v;
    v.id = kBase; v.flags = 5; v.shape = value(id, 1);
    if (id == 0x39c2df7a) v.shape = 0x8c39c6c927b0ac12;
    if (kin == Kin::Whole || kin == Kin::Flat) {
        v.layer = static_cast<uint32_t>(value(id, 5));
        if (kin == Kin::Flat) v.shape = 0; else { v.tex_a = value(id, 2); v.tex_b = value(id, 3); v.material = value(id, 4); }
        d.vers.push_back(v);
        return d;
    }
    const bool strip = id == 0x39c2df7a;
    Def t, top;
    t.id = id ^ 0x5A5A5A5A;
    d.link = t.id;
    t.category = 0x99; t.palette = id % 2 ? 0 : 0x77; t.colours[0] = 9; t.byte = 3;
    Ver w = v;
    w.shape = value(t.id, 1); w.flags = 0; w.links = 2;
    if (kin == Kin::Skin) { v.tex_a = value(id, 2); v.tex_b = value(id, 3); v.material = value(id, 4); }
    if (strip) { // the way the real game has it (log): no version of its own, the shape in its template, the rest in the next one
        Ver o;
        o.id = kOther; o.tex_a = 0x429453b7a2eb9980; o.tex_b = 0x010a3a958f93af6e; o.material = 0x47118317ed833067; o.layer = 0xc31870ed;
        w = o; w.id = kBase; w.flags = 5;
        d.category = 0; d.link = t.id = 0x36efdec6; t.palette = 0; t.link = 0xc850c527; t.vers = {v};
        top.id = 0xc850c527; top.category = 0xea24b45e; top.vers = {w, o};
        if (templates) { templates->push_back(t); templates->push_back(top); }
        return d;
    }
    { w.tex_a = value(t.id, 2); w.tex_b = value(t.id, 3); w.material = value(t.id, 4); w.layer = static_cast<uint32_t>(value(t.id, 5)); }
    if (kin == Kin::Eyes) { // two templates, one above the other: the material and the layer are only in the top one
        top = t;
        top.id = id ^ 0xA5A5A5A5; top.vers = {w};
        t.link = top.id;
        w.material = 0; w.layer = 0;
    }
    Ver o;
    o.id = kOther; o.tex_a = value(t.id, 6); o.tex_b = value(t.id, 7); o.material = value(t.id, 8); o.layer = static_cast<uint32_t>(value(t.id, 9)); // a version only the template has: no shape
    d.vers = {v};
    t.vers = {w, o};
    if (kin == Kin::Eyes && id % 2) { d.vers.clear(); t.vers[0].shape = v.shape; t.vers[0].flags = v.flags; } // these too have no version of their own
    if (templates) { templates->push_back(t); if (top.id) templates->push_back(top); }
    return d;
}

} // namespace pretend
