#include "own_copy.hpp"
#include <cstring>

namespace ace::maker {
namespace {
template <class T> void set(uint8_t* at, T v) { std::memcpy(at, &v, sizeof v); }
void set_address(uint8_t* at, const void* p) { set(at, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p))); }
} // namespace

uint8_t* OwnCopy::take(std::size_t bytes)
{
    if (!bytes) return nullptr;
    blocks_.push_back(std::make_unique<uint64_t[]>((bytes + 7) / 8));
    return reinterpret_cast<uint8_t*>(blocks_.back().get());
}
void OwnCopy::tags(uint8_t* where, const std::vector<Tag>& l) // address +8, count +10, room +12
{
    const auto n = static_cast<uint16_t>(l.size());
    uint8_t* const all = take(0x18 * l.size());
    set_address(where + 8, all); set(where + 0x10, n); set(where + 0x12, n);
    for (std::size_t i = 0; i < l.size(); ++i) {
        uint8_t* const e = all + 0x18 * i;
        const auto m = static_cast<uint32_t>(l[i].values.size());
        uint8_t* const v = take(4 * l[i].values.size());
        if (m) std::memcpy(v, l[i].values.data(), 4 * l[i].values.size());
        set(e, l[i].key); set(e + 0x08, m); set(e + 0x0C, m); set_address(e + 0x10, v);
    }
}
template <std::size_t N> void OwnCopy::rows(uint8_t* where, const std::vector<Row<N>>& l)
{
    const auto n = static_cast<uint16_t>(l.size());
    uint8_t* const all = take(sizeof(Row<N>) * l.size());
    if (n) std::memcpy(all, l.data(), sizeof(Row<N>) * l.size());
    set_address(where + 8, all); set(where + 0x10, n); set(where + 0x12, n);
}
OwnCopy::OwnCopy(const Piece& p, const Addresses& kinds)
{
    uint8_t* const d = take(0x58);
    std::memcpy(d, p.raw.bytes.data(), 0x58); // the few bytes nobody has a name for stay as they are
    const auto n = static_cast<uint32_t>(p.versions.size());
    uint8_t* const all = take(0xB8 * p.versions.size());
    set(d, p.id); set(d + 0x04, p.link); set(d + 0x08, n); set(d + 0x0C, n); set_address(d + 0x10, all);
    set(d + 0x18, p.category); set(d + 0x1C, p.palette); std::memcpy(d + 0x20, p.bytes.data(), 4); set(d + 0x24, p.pattern);
    tags(d + 0x28, p.tags); tags(d + 0x40, p.second);
    for (std::size_t i = 0; i < p.versions.size(); ++i) {
        const Version& v = p.versions[i];
        uint8_t* const b = all + 0xB8 * i;
        std::memcpy(b, v.raw.bytes.data(), 0xB8);
        set(b, v.id); set(b + 0x04, v.color);
        for (std::size_t k = 0; k < 4; ++k) set(b + 0x08 + 8 * k, v.files[k]);
        set(b + 0x40, v.layer);
        const auto links = static_cast<uint32_t>(v.links.size());
        uint8_t* const l = take(4 * v.links.size());
        if (links) std::memcpy(l, v.links.data(), 4 * v.links.size());
        set(b + 0x48, links); set(b + 0x4C, links); set_address(b + 0x50, l);
        rows(b + 0x58, v.masks); rows(b + 0x70, v.own); rows(b + 0x88, v.more); tags(b + 0xA0, v.tags);
        const auto extras = static_cast<uint16_t>(v.extras.size());
        uint8_t* const x = take(0x10 * v.extras.size());
        set_address(b + 0x30, x); set(b + 0x38, extras); set(b + 0x3A, extras);
        for (std::size_t k = 0; k < v.extras.size(); ++k) {
            const Extra& e = v.extras[k];
            set(x + 0x10 * k, e.key);
            if (!e.kind) continue;
            uint8_t* const o = take(e.kind == 1 ? 0x10 : 0x20);
            set_address(x + 0x10 * k + 8, o);
            set(o, e.kind == 1 ? kinds.one_value : kinds.a_list);
            if (e.kind == 1) { set(o + 8, e.values.at(0)); continue; }
            const auto m = static_cast<uint16_t>(e.values.size());
            uint8_t* const w = take(8 * e.values.size());
            if (m) std::memcpy(w, e.values.data(), 8 * e.values.size());
            set(o + 8, e.byte); set_address(o + 0x10, w); set(o + 0x18, m); set(o + 0x1A, m);
        }
    }
    at_ = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d));
}
} // namespace ace::maker
