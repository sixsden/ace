// Clothes of the pretend game whose hide masks and links are only in their templates, as in the real game. The jacket has the numbers, the versions
// and the counts of the scan; what is in the lists is made up
#pragma once
#include "pretend.hpp"

namespace coats {
using namespace pretend;
constexpr uint32_t kJacket = 0x4c919e47, kNear = 0xddd0a6f5, kFar = 0xde52b0c9;
constexpr uint32_t kCoat = 0x61000001;   // no version of its own, and the nearer template has them all without lists
constexpr uint32_t kOddCoat = 0x61000002;    // a template has extra textures of a kind Ace doesn't know
constexpr uint32_t kOwnOdd = 0x61000003; // the piece itself has them
constexpr uint32_t kFull = 0x61000004;   // has a template, and lacks nothing
constexpr uint32_t kAlone = 0x61000005;  // no template
constexpr uint32_t kMarked = 0x61000006; // a752f342
constexpr uint32_t kRunning = 0x61000007;// holds data the game makes while it runs
constexpr uint32_t kChild = 0x61000008;
constexpr uint32_t kRest = 0x61000009;   // a version of the nearer template can't be copied, and lacks a layer: the normal way has to fill that in
constexpr uint32_t kOnlyOdd = 0x6100000a;// only such a version would lose something
const std::vector<uint32_t> kStates{kBaseState, 0x0ca9532a, 0x3b218482, 0xdaff4881, 0x668eb5c3};

inline std::vector<Mask> masks(uint32_t from, int n) { std::vector<Mask> l; for (int i = 0; i < n; ++i) l.push_back({from + static_cast<uint32_t>(i) * 0x1111, {1u + from, 2, 3, 4, 5, 6, 7, static_cast<uint32_t>(i)}}); return l; }
inline std::vector<uint32_t> links(uint32_t from, int n) { std::vector<uint32_t> l; for (int i = 0; i < n; ++i) l.push_back((from + static_cast<uint32_t>(i) * 0x7777) ^ (i & 1 ? 0x80000000 : 0)); return l; } // in no order: it has to stay as it is
inline Ver files(uint32_t id, uint64_t shape, uint32_t layer = 0) { Ver v; v.id = id; v.shape = shape; v.tex_a = shape ^ 0x1111; v.tex_b = shape ^ 0x2222; v.material = shape ^ 0x3333; v.layer = layer; return v; }
inline Def piece(uint32_t id, uint32_t link, uint32_t category) { Def d; d.id = id; d.link = link; d.category = category; d.tints = {255, 255, 255, 0}; d.tags = {{0x002f77d9, {0x17259839, 0x4fb8605e}}, {0x1630a5bc, {id ^ 3}}}; return d; }

// far away: everything. In the middle: an extra texture, two tags, no layer. The piece: files only
inline void chain(World& g, uint32_t id, uint32_t near_id, uint32_t far_id, uint32_t category, uint32_t salt)
{
    Def far_one = piece(far_id, 0, category), near_one = piece(near_id, far_id, 0), d = piece(id, near_id, 0);
    const int m[]{14, 11, 9, 10, 0}, l[]{10, 10, 13, 12, 3};
    for (std::size_t i = 0; i < kStates.size(); ++i) {
        Ver v = files(kStates[i], 0xF000 + i + salt, 0x64b4d967);
        v.masks = masks(0x01000000 + salt, m[i]); v.links = links(0x02000000 + salt, l[i]);
        v.tags = {{0x10000000, {1, salt}}, {0x2d497cdb, {salt, 9}}};
        v.marks = static_cast<uint8_t>((m[i] ? kMasksSorted : 0) | kTagsSorted);
        v.own = 0;
        far_one.vers.push_back(std::move(v));
    }
    Ver n = files(kBaseState, 0xE000 + salt);
    n.extras = {{0x0e0e0001, 1, 0, {0x1234'5678'0000'0000ull + salt}}}; n.marks = kExtrasSorted | kTagsSorted;
    n.tags = {{0x0f000000, {5}}, {0x20000000, {7, 8}}};
    n.color = 0xff112233;
    near_one.vers = {n};
    near_one.palette = 0x5a5a5a5a; near_one.tints = {10, 20, 30, 0};
    d.vers = {files(kBaseState, 0xD000 + salt)};
    d.tints = {255, 255, 255, 0};
    for (Def* x : {&far_one, &near_one, &d}) g.files[x->id] = std::move(*x);
    g.allowed.insert(id);
}
inline void add(World& g)
{
    chain(g, kJacket, kNear, kFar, 0x9a000001, 0);
    chain(g, kCoat, 0x61001001, 0x61002001, 0x9a000002, 0x100);
    { Def& d = g.files.at(kCoat); d.vers.clear(); Def& n = g.files.at(0x61001001); for (std::size_t i = 1; i < 4; ++i) { n.vers.push_back(files(kStates[i], 0xE100 + i)); if (i == 2) n.vers.back().masks = masks(0x03000000, 2), n.vers.back().marks = kMasksSorted; } }
    chain(g, kOddCoat, 0x61001002, 0x61002002, 0x9a000003, 0x200);
    { Def& f = g.files.at(0x61002002); f.vers[2].extras = {{0x0e0e0009, 3, 0, {}}}; f.vers[3].extras = {{0x0e0e0009, 3, 0, {}}}; Def& n = g.files.at(0x61001002); n.vers.push_back(f.vers[2]); n.vers.back().masks.clear(); n.vers.back().extras.clear(); n.vers.back().marks = kTagsSorted; }
    chain(g, kOwnOdd, 0x61001003, 0x61002003, 0x9a000004, 0x300);
    g.files.at(kOwnOdd).vers[0].extras = {{0x0e0e0009, 3, 0, {}}};
    chain(g, kFull, 0x61001004, 0x61002004, 0x9a000005, 0x400);
    { Def full = g.seen(kFull, false); full.id = kFull; g.files[kFull] = full; }
    { Def d = piece(kAlone, 0, 0x9a000006); d.vers = {files(kBaseState, 0xC000, 0x64b4d967)}; g.files[kAlone] = d; g.allowed.insert(kAlone); }
    chain(g, kMarked, 0x61001006, 0x61002006, 0x9a000007, 0x600);
    g.files.at(kMarked).tags.push_back({0xa752f342, {}});
    chain(g, kRunning, 0x61001007, 0x61002007, 0x9a000008, 0x700);
    g.files.at(kRunning).vers[0].own = 2;
    chain(g, kRest, 0x61001009, 0x61002009, 0x9a000009, 0x900);
    { Ver v = files(kStates[1], 0xE900); v.extras = {{0x0e0e0009, 3, 0, {}}}; g.files.at(0x61001009).vers.push_back(v); }
    chain(g, kOnlyOdd, 0x6100100a, 0x6100200a, 0x9a00000a, 0xa00);
    { Def full = g.seen(kOnlyOdd, false); full.id = kOnlyOdd; Ver v = files(kStates[1], 0xEA00); v.extras = {{0x0e0e0009, 3, 0, {}}}; g.files.at(0x6100100a).vers.push_back(v); g.files[kOnlyOdd] = full; }
}
// The game loads the piece with what it needs, the templates first. A number that is there already keeps its first content
inline void bring(World& g, uint32_t id)
{
    std::vector<uint32_t> all;
    for (uint32_t up = id; up; up = g.files.at(up).link) all.insert(all.begin(), up);
    for (const uint32_t k : all) { const uint64_t copy = g.mem.take(0x58); g.mem.write(copy, g.files.at(k)); g.game_add(copy); g.mem.empty(copy); g.mem.give(copy); }
}
inline Def in_order(Def d) { std::sort(d.vers.begin(), d.vers.end(), [](const Ver& a, const Ver& b) { return a.id < b.id; }); return d; } // whose version comes first says nothing
} // namespace coats
