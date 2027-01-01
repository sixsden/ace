#include "pretend.hpp"
#include "text.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

namespace pretend {
using ace::maker::hex;
namespace {
std::string text(const Def& d) // for a message
{
    std::string t = " link " + hex(d.link) + " category " + hex(d.category) + " palette " + hex(d.palette) + " " + std::to_string(d.tints[3]);
    for (auto& v : d.vers) t += "\n      " + hex(v.id) + " " + hex(v.color) + " " + hex(v.shape, 16) + " " + hex(v.tex_a, 16) + " " + hex(v.tex_b, 16) + " " + hex(v.material, 16) + " " + hex(v.layer) + " tags " + std::to_string(v.tags.size()) + " masks " + std::to_string(v.masks.size()) + " links " + std::to_string(v.links.size()) + " marks " + std::to_string(v.marks);
    return t;
}
constexpr uint32_t kKeys[]{0x00000007, 0x072B3FF4, 0x5E5E5E5E, 0xD058819F, 0xFFFFFFFE}; // sorted; two of them are ours
constexpr uint32_t kCharacterBytes = 0x948, kIdGroup = 0xD0, kPatternGroup = 0xB10;
constexpr uint64_t kPed[2]{0x2A, 0x2B}, kPedHigh = 7;
int at(Who w) { return static_cast<int>(w); }
int who_of(uint64_t h) { return h == 0xD058819F ? 0 : h == 0x072B3FF4 ? 1 : -1; }
bool leg_category(uint32_t c) { return c == kPants || c == kShorts || c == kCoveralls; }
Ver version(uint32_t id, uint64_t shape, uint32_t color) { return {id, color, shape, shape ^ 0x1111, shape ^ 0x2222, shape ^ 0x3333, 0x64b4d967, {id ^ 5, id ^ 6}, 0, {{0x2d497cdb, {id, 9}}}}; }
Def simple(uint32_t id, uint32_t category, uint32_t pattern, uint64_t shape, std::vector<uint32_t> versions = {kBaseState}, uint32_t color = 0)
{
    Def d;
    d.id = id; d.category = category; d.pattern = pattern; d.tints = {255, 255, 255, 0};
    d.tags = {{0x002f77d9, {0x17259839, 0x4fb8605e}}, {0x1630a5bc, {id ^ 3}}};
    for (uint32_t v : versions) d.vers.push_back(version(v, shape + v, color));
    return d;
}
} // namespace

// ---- memory ----------------------------------------------------------------------------------------------------------
uint64_t Memory::take(std::size_t bytes)
{
    auto block = std::make_unique<uint64_t[]>(bytes / 8 + 1);
    const uint64_t a = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(block.get()));
    blocks_[a] = {std::move(block), bytes};
    return a;
}
bool Memory::has(uint64_t a, std::size_t bytes) const
{
    auto i = blocks_.upper_bound(a);
    if (i == blocks_.begin()) return false;
    --i;
    return a + bytes <= i->first + i->second.bytes;
}
void Memory::write(uint64_t a, const Def& d)
{
    empty(a);
    const auto tags = [&](uint64_t where, const std::vector<Tag>& l) { // key at +0, address +8, u16 count +10, u16 room +12
        if (l.empty()) return;
        const uint64_t rows = take(0x18 * l.size());
        for (std::size_t i = 0; i < l.size(); ++i) {
            const uint64_t r = rows + 0x18 * i, v = take(4 * l[i].values.size() + 4);
            const auto m = static_cast<uint32_t>(l[i].values.size());
            for (std::size_t k = 0; k < l[i].values.size(); ++k) put(v + 4 * k, l[i].values[k]);
            put(r, l[i].key); put(r + 8, m); put(r + 0x0C, m); put(r + 0x10, v);
        }
        put(where + 8, rows); put(where + 0x10, static_cast<uint16_t>(l.size())); put(where + 0x12, static_cast<uint16_t>(l.size()));
    };
    const auto m = static_cast<uint32_t>(d.vers.size());
    put(a, d.id); put(a + 0x04, d.link); put(a + 0x08, m + 1); put(a + 0x0C, m);
    const uint64_t v = take(0xB8 * std::size_t{m + 1});
    put(a + 0x10, v); put(a + 0x18, d.category); put(a + 0x1C, d.palette);
    for (uint32_t i = 0; i < 4; ++i) put(a + 0x20 + i, d.tints[i]);
    put(a + 0x24, d.pattern);
    tags(a + 0x28, d.tags);
    for (uint32_t i = 0; i < m; ++i) {
        const Ver& x = d.vers[i];
        const uint64_t b = v + 0xB8 * uint64_t{i};
        put(b, x.id); put(b + 4, x.color); put(b + 8, x.shape); put(b + 0x10, x.tex_a); put(b + 0x18, x.tex_b); put(b + 0x20, x.material); put(b + 0x40, x.layer);
        if (!x.links.empty()) {
            const uint64_t l = take(4 * x.links.size());
            for (std::size_t k = 0; k < x.links.size(); ++k) put(l + 4 * k, x.links[k]);
            put(b + 0x48, static_cast<uint32_t>(x.links.size())); put(b + 0x4C, static_cast<uint32_t>(x.links.size())); put(b + 0x50, l);
        }
        if (x.own) { put(b + 0x78, take(0x20 * std::size_t{x.own})); put(b + 0x80, static_cast<uint16_t>(x.own)); put(b + 0x82, static_cast<uint16_t>(x.own)); }
        tags(b + 0xA0, x.tags);
        put(b + 0x28, static_cast<uint8_t>(x.marks & kExtrasSorted ? 1 : 0)); put(b + 0x58, static_cast<uint8_t>(x.marks & kMasksSorted ? 1 : 0)); put(b + 0xA0, static_cast<uint8_t>(x.marks & kTagsSorted ? 1 : 0));
        if (const auto many = static_cast<uint16_t>(x.masks.size())) {
            const uint64_t l = take(0x24 * std::size_t{many});
            for (std::size_t k = 0; k < many; ++k) { put(l + 0x24 * k, x.masks[k].key); for (std::size_t w = 0; w < 8; ++w) put(l + 0x24 * k + 4 + 4 * w, x.masks[k].data[w]); }
            put(b + 0x60, l); put(b + 0x68, many); put(b + 0x6A, many);
        }
        if (x.extras.empty()) continue;
        const auto c = static_cast<uint16_t>(x.extras.size());
        const uint64_t extra = take(0x10 * std::size_t{c});
        put(b + 0x30, extra); put(b + 0x38, c); put(b + 0x3A, c);
        for (std::size_t k = 0; k < c; ++k) {
            const Extra& e = x.extras[k];
            const uint64_t o = take(e.kind == 1 ? 0x10 : 0x20);
            put(extra + 0x10 * k, e.key); put(extra + 0x10 * k + 8, o);
            put(o, e.kind == 1 ? kOneValue : e.kind == 2 ? kAList : kOdd);
            if (e.kind == 1) { put(o + 8, e.values.at(0)); continue; }
            put(o + 8, 0xCCCC'CCCC'CCCC'CC00ull | e.byte); // behind the byte stands whatever was there before
            if (const auto many = static_cast<uint16_t>(e.values.size())) {
                const uint64_t l = take(8 * std::size_t{many});
                for (std::size_t w = 0; w < many; ++w) put(l + 8 * w, e.values[w]);
                put(o + 0x10, l); put(o + 0x18, many); put(o + 0x1A, many);
            }
        }
    }
}
Def Memory::read(uint64_t a) const
{
    const auto tags = [&](uint64_t where) {
        std::vector<Tag> l;
        const uint64_t rows = get<uint64_t>(where + 8);
        for (uint32_t i = 0; rows && i < get<uint16_t>(where + 0x10); ++i) {
            Tag t{get<uint32_t>(rows + 0x18 * uint64_t{i}), {}};
            const uint64_t v = get<uint64_t>(rows + 0x18 * uint64_t{i} + 0x10);
            for (uint32_t k = 0; k < get<uint32_t>(rows + 0x18 * uint64_t{i} + 0x0C); ++k) t.values.push_back(get<uint32_t>(v + 4 * uint64_t{k}));
            l.push_back(std::move(t));
        }
        return l;
    };
    Def d;
    d.id = get<uint32_t>(a); d.link = get<uint32_t>(a + 4); d.category = get<uint32_t>(a + 0x18); d.palette = get<uint32_t>(a + 0x1C); d.pattern = get<uint32_t>(a + 0x24);
    for (uint32_t i = 0; i < 4; ++i) d.tints[i] = get<uint8_t>(a + 0x20 + i);
    d.tags = tags(a + 0x28);
    const uint64_t v = get<uint64_t>(a + 0x10);
    for (uint32_t i = 0; v && i < get<uint32_t>(a + 0x0C); ++i) {
        const uint64_t b = v + 0xB8 * uint64_t{i};
        Ver x{get<uint32_t>(b), get<uint32_t>(b + 4), get<uint64_t>(b + 8), get<uint64_t>(b + 0x10), get<uint64_t>(b + 0x18), get<uint64_t>(b + 0x20), get<uint32_t>(b + 0x40), {}, get<uint16_t>(b + 0x80), tags(b + 0xA0)};
        for (uint32_t k = 0; k < get<uint32_t>(b + 0x4C); ++k) x.links.push_back(get<uint32_t>(get<uint64_t>(b + 0x50) + 4 * uint64_t{k}));
        for (uint32_t k = 0; k < get<uint16_t>(b + 0x38); ++k) {
            const uint64_t row = get<uint64_t>(b + 0x30) + 0x10 * uint64_t{k}, o = get<uint64_t>(row + 8), kind = get<uint64_t>(o);
            Extra e{get<uint32_t>(row), static_cast<uint8_t>(kind == kOneValue ? 1 : kind == kAList ? 2 : 3), 0, {}};
            if (e.kind == 1) e.values = {get<uint64_t>(o + 8)};
            else { e.byte = get<uint8_t>(o + 8); for (uint32_t w = 0; w < get<uint16_t>(o + 0x18); ++w) e.values.push_back(get<uint64_t>(get<uint64_t>(o + 0x10) + 8 * uint64_t{w})); }
            x.extras.push_back(std::move(e));
        }
        for (uint32_t k = 0; k < get<uint16_t>(b + 0x68); ++k) {
            const uint64_t row = get<uint64_t>(b + 0x60) + 0x24 * uint64_t{k};
            Mask m{get<uint32_t>(row), {}};
            for (uint32_t w = 0; w < 8; ++w) m.data[w] = get<uint32_t>(row + 4 + 4 * uint64_t{w});
            x.masks.push_back(m);
        }
        x.marks = static_cast<uint8_t>((get<uint8_t>(b + 0x28) ? kExtrasSorted : 0) | (get<uint8_t>(b + 0x58) ? kMasksSorted : 0) | (get<uint8_t>(b + 0xA0) ? kTagsSorted : 0));
        d.vers.push_back(std::move(x));
    }
    return d;
}
void Memory::empty(uint64_t a)
{
    const auto tags = [&](uint64_t where) {
        const uint64_t rows = get<uint64_t>(where + 8);
        for (uint32_t i = 0; rows && i < get<uint16_t>(where + 0x10); ++i) give(get<uint64_t>(rows + 0x18 * uint64_t{i} + 0x10));
        give(rows);
    };
    tags(a + 0x28);
    if (const uint64_t v = get<uint64_t>(a + 0x10)) {
        for (uint32_t i = 0; i < get<uint32_t>(a + 0x0C); ++i) { const uint64_t b = v + 0xB8 * uint64_t{i}; give(get<uint64_t>(b + 0x50)); give(get<uint64_t>(b + 0x60)); give(get<uint64_t>(b + 0x78)); tags(b + 0xA0);
            const uint64_t rows = get<uint64_t>(b + 0x30);
            for (uint32_t k = 0; rows && k < get<uint16_t>(b + 0x38); ++k) { const uint64_t o = get<uint64_t>(rows + 0x10 * uint64_t{k} + 8); if (get<uint64_t>(o) != kOneValue) give(get<uint64_t>(o + 0x10)); give(o); }
            give(rows);
        }
        give(v);
    }
    for (uint32_t i = 0; i < 0x58; i += 8) put(a + i, uint64_t{0});
}

// ---- the game --------------------------------------------------------------------------------------------------------
World::World()
{
    const std::vector<uint32_t> many{kBaseState, 0x0ca9532a, 0x3b218482, 0xdaff4881};
    const auto file = [&](Def d, bool always) { if (always) resident.insert(d.id); files[d.id] = std::move(d); };
    Def black = simple(0xfffc9516, kPants, 0x738505bc, 0xbf141c6d1e54b900, many);
    black.vers[0].extras = {{0x0e0e0001, 1, 0, {0x1234'5678'9abc'def0}}, {0x0e0e0002, 2, 1, {7, 0xFFFF'0000'0000'0001}}}; // both kinds
    black.vers[2].extras = {{0x0e0e0003, 2, 0, {}}};
    file(black, true);
    Def khaki = simple(0x984fa1ba, kPants, 0x826b2ca0, 0xbf141c6d1e54b900, many);
    khaki.tints = {46, 46, 0, 0};
    file(khaki, true);
    file(simple(0x84310db5, kPants, 0xa27d45e6, 0xc7c82f3a1afceb00, {kBaseState, 0x0ca9532a}, 0xFFCFC9C1), false);
    file(simple(0x052e6d72, kPants, 0xff4d310d, 0xc7c82f3a1afceb00, {kBaseState, 0x0ca9532a}, 0xFF808182), false);
    uint32_t p = 0x51000001;
    for (uint32_t id : {0x2015500fu, 0x9d8f4b05u, 0x3265f4b0u, 0x449e1924u, 0xaf0a01d1u, 0x67f501ccu, 0xc87c3a47u}) file(simple(id, id == 0xc87c3a47 || id == 0xaf0a01d1 ? kShorts : kPants, p++, 0x1000 + id), true);
    file(simple(kSaveShorts, kShorts, 0x51000010, 0x777700), true);
    file(simple(0xc0e63657, kShorts, 0x51000011, 0x777800), true);
    file(simple(kMyShirt, 0x70d4be6a, 0x4aef8b78, 0x777900), true);
    file(simple(kMyShoes, 0xd7c6badd, 0, 0x777a00), true);
    file(simple(kMySocks, 0x7b420f92, 0, 0x777b00), true);
    file(simple(kMyHead, 0x378ad10c, 0, 0x777c00), true);
    Def skin = simple(0x0a10293e, 0, 0, 0x777d00); // no category of its own, and none in a template
    file(skin, true);
    Def templated = simple(0x7e7874b5, 0, 0, 0x777e00); // takes its category from its template
    templated.link = 0x11aa22bb;
    file(templated, true);
    file(simple(0x11aa22bb, 0x96edae5c, 0, 0x777f00), true);
    file(simple(0x5a5a0001, kCoveralls, 0, 0x888000), true);
    for (uint32_t i = 0; i < 300; ++i) file(simple(0x20000000 + i * 0x01234567, 0x100 + i % 5, i % 3 ? 0x51000001 + i % 40 : 0, 0x9000 + i), true); // everybody else

    // the pieces of round C, as in the scan of the running game: own versions or none, a template with pictures and no layer, and a
    // base with the layer and the lists. The lists are only in the base: a save loses them
    const auto base = [&](uint32_t id, uint32_t category, uint64_t shape, std::vector<uint32_t> versions, uint32_t layer) { Def d = simple(id, category, 0, shape, versions); d.tints = {255, 255, 255, 0}; for (auto& v : d.vers) v.layer = layer; file(std::move(d), true); };
    const auto middle = [&](uint32_t id, uint32_t link, uint32_t category, uint32_t palette, uint64_t shape, std::vector<uint32_t> versions) { Def d = simple(id, category, 0, shape, versions); d.link = link; d.palette = palette; d.tints = {}; for (auto& v : d.vers) { v.layer = 0; v.links.clear(); } file(std::move(d), true); };
    const auto top = [&](uint32_t id, uint32_t link, uint32_t category, uint32_t pattern, uint32_t palette, std::array<uint8_t, 4> tints, uint64_t shape, std::vector<uint32_t> versions, uint32_t color) { Def d = simple(id, category, pattern, shape, versions, color); d.link = link; d.palette = palette; d.tints = tints; for (auto& v : d.vers) { v.layer = 0; v.links.clear(); } file(std::move(d), false); };
    const std::vector<uint32_t> three{kBaseState, 0xeacfba90, 0x5921d4be}, hands{kBaseState, 0x6fa34840, 0xb8ccc339};
    base(0xee68e407, kVest, 0x78738d3c2a101700, three, 0x88b89b4e); middle(0x45be4a85, 0xee68e407, kVest, 0xa7c8d8e0, 0x78738d3c2a101700, three);
    top(0x858eaa22, 0x45be4a85, kVest, 0xa2c76512, 0xa7c8d8e0, {}, 0, {}, 0);
    top(0x6a2f99fe, 0x45be4a85, kVest, 0x2c5d1ddb, 0xa7c8d8e0, {}, 0x78738d3c2a101700, three, 0xff947c56);
    base(0x599417af, kGloves, 0x538b49dd8657d700, hands, 0x40380f06); middle(0x25271890, 0x599417af, kGloves, 0xa7c8d8e0, 0x538b49dd8657d700, hands);
    top(0x3eb23070, 0x25271890, kGloves, 0, 0x05317603, {0x12, 0x2b, 0x12, 0}, 0, {}, 0);
    top(0x1bd029b3, 0x25271890, kGloves, 0, 0x3b8b3457, {175, 16, 175, 0}, 0, {}, 0);
    base(0x8d08dd59, kGloves, 0xaaaa41c7aa834400, hands, 0x40380f06); middle(0x1bdc3d3b, 0x8d08dd59, kGloves, 0xa7c8d8e0, 0xaaaa41c7aa834400, hands);
    top(0x3d087751, 0x1bdc3d3b, kGloves, 0x13fdccc7, 0xa7c8d8e0, {}, 0, {}, 0);
    base(0x86935007, kGloves, 0xa46d1a08173fd500, hands, 0x40380f06); middle(0x90bbfcd1, 0x86935007, kGloves, 0xfcef23e3, 0xa46d1a08173fd500, hands);
    top(0x4146e0e7, 0x90bbfcd1, kGloves, 0xf707f2cd, 0xfcef23e3, {}, 0, {}, 0);

    const uint64_t liquid = 0xefcfd42b948e15c3, hypebeast = 0xe3a0f6a3a5986648, guard = 0x0c97856545cc05f1, bret = 0xda412f9f920173bc;
    models[liquid] = {{0x101, {0x20000000}}, {0x102, {0x84310db5, 0x20000000}}};
    models[hypebeast] = {{0x201, {0x20000000}}, {0x202, {0x20000000}}, {0x203, {0x052e6d72}}};
    models[guard] = {{0x301, {0xfffc9516}}};
    models[bret] = {{0x401, {0x984fa1ba}}};
    models[0x344fa2b9a6aea164] = {{0x501, {0x20000000}}, {0x502, {0x858eaa22}}, {0x503, {0x6a2f99fe, 0x20000000}}};
    models[0x604bdcad272422b4] = {{0x511, {0x858eaa22, 0x6a2f99fe}}};
    models[0xb8728e14ed8561c8] = {{0x521, {0x20000000}}, {0x522, {0x3eb23070}}, {0x523, {0x4146e0e7}}};
    models[0xafc1af61fa615800] = {{0x531, {0x3eb23070}}};
    models[0x932f1943f1af2247] = {{0x541, {0x3d087751}}};
    models[0x0520920fdf951443] = {{0x551, {0x20000000}}, {0x552, {0x3d087751}}};
    models[0x2a46c0f1601b77e7] = {{0x561, {0x4146e0e7}}};
    models[0x78887fe89f963ae0] = {{0x571, {0x20000000}}, {0x572, {0x1bd029b3}}};

    // the variables of the program
    where.pieces = mem.take(8); where.patterns = mem.take(8); where.lock = lock_at = mem.take(0x20);
    where.one_value = kOneValue; where.a_list = kAList;
    hold_lock(false);
    std::vector<uint32_t> numbers{0x738505bc, 0x826b2ca0, 0xa27d45e6, 0xff4d310d, 0x4aef8b78};
    for (uint32_t c_pattern : {0x2c5d1ddbu, 0xf5dc2c7du, 0x0e666096u, 0xa2c76512u, 0x13fdccc7u, 0xf707f2cdu}) numbers.push_back(c_pattern);
    for (uint32_t i = 0; i < 694; ++i) numbers.push_back(0x51000001 + i * (i < 40 ? 1 : 0x00012345));
    set_patterns(numbers);
    table_pointer = mem.take(8); count_at = mem.take(8);
    table = mem.take(kCharacterBytes * std::size(kKeys));
    Memory::put(table_pointer, table); Memory::put(count_at, static_cast<uint16_t>(std::size(kKeys)));
    for (uint32_t i = 0; i < std::size(kKeys); ++i) Memory::put(table + uint64_t{i} * kCharacterBytes, kKeys[i]);
    make_list(4096, 256);
    round_b_save();
}
World::~World() = default;
void World::as_in_the_scan()
{
    const auto put = [&](Def d) { files[d.id] = std::move(d); };
    const auto shared = [&](uint32_t from, uint32_t near, uint32_t far, bool own) {
        Def bottom = files.at(from), between = bottom, &d = files.at(from);
        bottom.id = far; bottom.pattern = bottom.link = 0;
        bottom.vers.push_back(version(0xf75298dc, 0xc7c82f3a1afceb00, 0)); // only the farthest one has it, so only a save brings it into the piece
        for (auto& v : bottom.vers) { v.color = 0; v.extras.clear(); }
        between.id = near; between.link = far; between.pattern = 0;
        for (auto& v : between.vers) { v.color = 0; v.layer = 0; v.links.clear(); }
        d.link = near;
        if (own) for (auto& v : d.vers) { v.layer = 0; v.links.clear(); v.extras.clear(); } else d.vers.clear();
        resident.insert(near); resident.insert(far);
        put(std::move(bottom)); put(std::move(between));
    };
    shared(0xfffc9516, 0xcc16f89e, 0x14156f6c, false);
    shared(0x052e6d72, 0xe5bf4e30, 0xec440259, true);
    Def& plain = files.at(0x84310db5);
    plain.link = 0xe5bf4e30;
    for (auto& v : plain.vers) { v.layer = 0; v.links.clear(); }
}
#include "real_eyes.inc"
void World::real_eyes(bool ready)
{
    for (const Def& d : kRealEyes) { files[d.id] = d; if (ready) resident.insert(d.id); }
    for (const Def& d : kRealEyesTemplates) { files[d.id] = d; resident.insert(d.id); }
}
void World::may_make(const Makes& m) { makes[m.id] = m; allowed.insert(m.from); allowed.insert(m.id); }
Def World::made_from(const Makes& m) const
{
    Def d = files.at(m.from);
    d.id = m.id;
    if (m.pattern) d.pattern = m.pattern;
    if (m.palette) { d.palette = m.palette; for (std::size_t i = 0; i < 3; ++i) d.tints[i] = m.numbers[i]; }
    for (auto& v : d.vers) {
        if (m.average) v.color = m.color;
        for (uint32_t up = d.link; up && !v.layer; up = files.at(up).link) for (auto& x : files.at(up).vers) if (x.id == v.id) v.layer = x.layer; // filled in when it was stored
        if (m.picture && v.tex_a) v.tex_a = m.picture;
    }
    return d;
}
Def World::made_whole(const Makes& m) const
{
    Def d = seen(m.from, true);
    d.id = m.id;
    d.link = files.at(m.from).link;
    if (m.pattern) d.pattern = m.pattern;
    if (m.palette) { d.palette = m.palette; for (std::size_t i = 0; i < 3; ++i) d.tints[i] = m.numbers[i]; }
    for (auto& v : d.vers) { v.color = 0, v.own = 0; if (m.picture && v.tex_a) v.tex_a = m.picture; }
    // extra textures of a kind Ace doesn't know: a farther template's stay out, a version that has them in the nearest template stays there
    const auto odd = [](const Ver& v) { return std::any_of(v.extras.begin(), v.extras.end(), [](const Extra& e) { return e.kind > 2; }); };
    std::erase_if(d.vers, [&](Ver& v) {
        if (!odd(v)) return false;
        for (uint32_t up = m.from; up; up = files.at(up).link) for (const Ver& y : files.at(up).vers) if (y.id == v.id) {
            if (up != m.from && odd(y)) return true;
            v.extras.clear();
            v.marks = static_cast<uint8_t>(v.marks & ~kExtrasSorted);
            return false;
        }
        return false;
    });
    return d;
}
std::string World::half(const Def& d) const
{
    const auto i = makes.find(d.id);
    if (i == makes.end()) return {};
    const Makes& m = i->second;
    const Def& o = files.at(m.from);
    const Def found = seen(m.from, true); // the values a template brings are written into the piece
    if (d.pattern != (m.pattern ? m.pattern : found.pattern)) return "pattern " + hex(d.pattern);
    if (d.palette != (m.palette ? m.palette : found.palette)) return "palette " + hex(d.palette);
    for (std::size_t k = 0; k < 4; ++k) if (d.tints[k] != (m.palette && k < 3 ? m.numbers[k] : found.tints[k])) return "number " + std::to_string(k);
    for (auto& v : d.vers) for (auto& x : o.vers) if (x.id == v.id && v.color != (m.average ? m.color : x.color)) return "average color " + hex(v.color);
    if (m.picture) for (auto& v : found.vers) { // every version is there, with this iris, and with nothing else that is new
        const auto x = std::find_if(d.vers.begin(), d.vers.end(), [&](const Ver& y) { return y.id == v.id; });
        if (x == d.vers.end()) return "number of versions";
        if (x->tex_a != (v.tex_a ? m.picture : 0)) return "iris in " + hex(v.id) + ": " + hex(x->tex_a, 16);
        if (x->shape != v.shape || x->tex_b != v.tex_b || x->material != v.material || x->layer != v.layer) return "file in " + hex(v.id);
    }
    return {};
}
Def World::seen(uint32_t id, bool full) const // worked out from the files, on its own: not the code of whole.cpp
{
    std::vector<const Def*> chain;
    for (uint32_t up = id; up; up = chain.back()->link) chain.push_back(&files.at(up));
    Def d = *chain[0];
    d.vers.clear();
    for (const Def* p : chain) {
        if (!d.category) d.category = p->category;
        if (!d.pattern) d.pattern = p->pattern;
        if (!d.tints[3]) d.tints[3] = p->tints[3];
        if (!d.palette && p->palette) { d.palette = p->palette; for (std::size_t i = 0; i < 3; ++i) d.tints[i] = p->tints[i]; }
    }
    for (std::size_t from = 0; from < chain.size(); ++from) for (const Ver& v : chain[from]->vers) {
        if (std::any_of(d.vers.begin(), d.vers.end(), [&](const Ver& x) { return x.id == v.id; })) continue;
        Ver x{v.id};
        uint32_t far_color = 0;
        bool left_out = false;
        const auto mark = [&](uint8_t bit, const Ver& y) { x.marks = static_cast<uint8_t>((x.marks & ~bit) | (y.marks & bit)); };
        for (std::size_t k = from; k < chain.size(); ++k) for (const Ver& y : chain[k]->vers) if (y.id == v.id) {
            if (y.color) far_color = y.color;
            if (!x.shape) x.shape = y.shape;
            if (!x.tex_a) x.tex_a = y.tex_a;
            if (!x.tex_b) x.tex_b = y.tex_b;
            if (!x.material) x.material = y.material;
            if (!x.layer) x.layer = y.layer;
            if (x.links.empty()) x.links = y.links;
            if (x.masks.empty() && !y.masks.empty()) { x.masks = y.masks; mark(kMasksSorted, y); }
            if (x.extras.empty() && !y.extras.empty() && !left_out) {
                left_out = !full && k != from && std::any_of(y.extras.begin(), y.extras.end(), [](const Extra& e) { return e.kind > 2; }); // Ace can't copy those: not in the place
                if (!left_out) { x.extras = y.extras; mark(kExtrasSorted, y); }
            }
            if (x.tags.empty() && !y.tags.empty()) mark(kTagsSorted, y);
            for (auto& t : y.tags) if (std::find(x.tags.begin(), x.tags.end(), t) == x.tags.end()) x.tags.push_back(t);
        }
        std::stable_sort(x.tags.begin(), x.tags.end(), [](const Tag& a, const Tag& b) { return a.key < b.key; });
        x.color = v.color ? v.color : from ? 0 : far_color;
        if (from && !full && std::any_of(v.extras.begin(), v.extras.end(), [](const Extra& e) { return e.kind > 2; })) continue; // can't be copied: stays with the template
        if (from && !full) { // the save writer brings it by itself, as it is there
            Ver plain = v, found = x;
            plain.own = 0; plain.marks = found.marks = 0;
            if (found == plain) continue;
        }
        d.vers.push_back(std::move(x));
    }
    if (full) d.link = 0;
    return d;
}
Def World::saved_today(uint32_t id) const
{
    Def d = files.at(id);
    for (uint32_t up = d.link; up; up = files.at(up).link) for (auto& v : files.at(up).vers) if (std::none_of(d.vers.begin(), d.vers.end(), [&](const Ver& x) { return x.id == v.id; })) d.vers.push_back(v);
    d.link = 0;
    return d;
}
bool World::filling(uint64_t p, uint64_t a, const void* from, uint32_t bytes, bool only_templates) const
{
    uint64_t is = 0, want = 0;
    std::memcpy(&is, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), bytes);
    std::memcpy(&want, from, bytes);
    for (uint64_t d = p; d; ) {
        const uint64_t v = Memory::get<uint64_t>(d + 0x10), off = a - d, in = a - v;
        const bool colours = off >= 0x20 && off < 0x23 && !Memory::get<uint32_t>(d + 0x1C); // written over, but only without a palette
        const bool head = d == p && !only_templates && ((!is && (off == 0x18 || off == 0x1C || off == 0x23 || off == 0x24)) || colours);
        if (head) return true;
        if (!is && v && a >= v && in < uint64_t{Memory::get<uint32_t>(d + 0x0C)} * 0xB8) {
            const uint64_t field = in % 0xB8;
            const uint32_t id = Memory::get<uint32_t>(a - field);
            const auto made = makes.find(Memory::get<uint32_t>(d));
            const auto own = files.find(made == makes.end() ? Memory::get<uint32_t>(d) : made->second.from);
            if (own == files.end()) return false;
            const Def& mine = own->second;
            for (uint32_t up = mine.link; up; up = files.at(up).link) for (auto& x : files.at(up).vers) if (x.id == id) {
                if ((field == 0x40 && x.layer == want) || (field == 0x08 && x.shape == want) || (field == 0x10 && x.tex_a == want) || (field == 0x18 && x.tex_b == want) || (field == 0x20 && x.material == want)) return true;
            }
        }
        const uint64_t e = Memory::get<uint32_t>(d + 4) ? list_entry(Memory::get<uint32_t>(d + 4)) : 0;
        d = e ? Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(e + 4)} * 0x58 : 0;
    }
    return false;
}

void World::set_patterns(std::vector<uint32_t> numbers, int32_t say_more)
{
    if (const uint64_t old = Memory::get<uint64_t>(where.patterns)) { mem.give(Memory::get<uint64_t>(old + 0x38)); mem.give(old); }
    pattern_numbers = numbers;
    uint32_t groups = 1;
    while (groups * 13 < numbers.size()) groups *= 2;
    const uint64_t object = mem.take(0x40), t = mem.take(std::size_t{groups} * kPatternGroup);
    for (uint32_t g = 0; g < groups; ++g) for (uint32_t k = 0; k < 16; ++k) Memory::put(t + uint64_t{g} * kPatternGroup + k, uint8_t{0x80});
    for (uint32_t id : numbers) for (uint32_t g = (id >> 7) & (groups - 1);; g = (g + 1) & (groups - 1)) {
        bool done = false;
        for (uint32_t k = 0; k < 16 && !done; ++k) if (const uint64_t m = t + uint64_t{g} * kPatternGroup; Memory::get<uint8_t>(m + k) == 0x80) { Memory::put(m + k, static_cast<uint8_t>(id & 0x7F)); Memory::put(m + 16 + uint64_t{k} * 0xB0, id); done = true; }
        if (done) break;
    }
    Memory::put(object + 0x30, groups); Memory::put(object + 0x34, static_cast<uint32_t>(static_cast<int64_t>(numbers.size()) + say_more)); Memory::put(object + 0x38, t);
    Memory::put(where.patterns, object);
}
void World::make_list(uint32_t capacity, uint32_t groups)
{
    list_at = mem.take(0x30 * 4);
    const uint64_t t = mem.take(std::size_t{groups} * kIdGroup);
    for (uint32_t g = 0; g < groups; ++g) for (uint32_t k = 0; k < 16; ++k) Memory::put(t + uint64_t{g} * kIdGroup + k, uint8_t{0x80});
    Memory::put(list_at + 0x08, capacity); Memory::put(list_at + 0x10, mem.take(std::size_t{capacity} * 0x58)); Memory::put(list_at + 0x18, groups); Memory::put(list_at + 0x20, t); Memory::put(list_at + 0x28, uint8_t{1});
    Memory::put(where.pieces, list_at);
}
uint32_t World::count() const { return Memory::get<uint32_t>(list_at + 0x0C); }
uint64_t World::list_entry(uint32_t id) const
{
    const uint32_t groups = Memory::get<uint32_t>(list_at + 0x18);
    const uint64_t t = Memory::get<uint64_t>(list_at + 0x20);
    for (uint32_t i = 0, g = (id >> 7) & (groups - 1); i < groups; ++i, g = (g + 1) & (groups - 1)) {
        const uint64_t m = t + uint64_t{g} * kIdGroup;
        bool full = true;
        for (uint32_t k = 0; k < 16; ++k) {
            const uint8_t mark = Memory::get<uint8_t>(m + k);
            if (mark == 0x80) full = false;
            if (mark == (id & 0x7F) && Memory::get<uint32_t>(m + 16 + 12 * uint64_t{k}) == id) return m + 16 + 12 * uint64_t{k};
        }
        if (!full) return 0;
    }
    return 0;
}
void World::index_put(uint32_t id, uint32_t place, uint16_t users_now)
{
    const uint32_t groups = Memory::get<uint32_t>(list_at + 0x18), used = Memory::get<uint32_t>(list_at + 0x1C);
    if (used >= uint64_t{groups} * 1392 / 100) oops("the id table grew while Ace was adding");
    const uint64_t t = Memory::get<uint64_t>(list_at + 0x20);
    for (uint32_t g = (id >> 7) & (groups - 1);; g = (g + 1) & (groups - 1)) for (uint32_t k = 0; k < 16; ++k) {
        const uint64_t m = t + uint64_t{g} * kIdGroup;
        if (!(Memory::get<uint8_t>(m + k) & 0x80)) continue;
        Memory::put(m + k, static_cast<uint8_t>(id & 0x7F));
        const uint64_t e = m + 16 + 12 * uint64_t{k};
        Memory::put(e, id); Memory::put(e + 4, place); Memory::put(e + 8, users_now);
        Memory::put(list_at + 0x1C, used + 1);
        return;
    }
}
void World::list_add(uint64_t def)
{
    const uint32_t id = Memory::get<uint32_t>(def);
    if (const uint64_t e = list_entry(id)) { Memory::put(e + 8, static_cast<uint16_t>(Memory::get<uint16_t>(e + 8) + 1)); return; } // the first content stays
    const uint32_t c = count();
    if (c >= Memory::get<uint32_t>(list_at + 0x08)) { oops("the list of pieces was full"); return; }
    Def d = mem.read(def);
    if (add_fault == Fault::WrongCopy && !files.contains(id)) (wrong_field == 1 ? d.palette : wrong_field == 2 ? d.link : d.pattern) ^= 1;
    if (add_fault == Fault::WrongCopy && !files.contains(id) && wrong_field > 2) { if (wrong_field == 3 || d.vers.empty()) d.tints[1] ^= 1; else d.vers.back().color ^= 1; }
    mem.write(Memory::get<uint64_t>(list_at + 0x10) + uint64_t{c} * 0x58, d);
    Memory::put(list_at + 0x0C, c + 1);
    index_put(id, c, 1);
}
void World::list_let_go(uint32_t id)
{
    const uint64_t e = list_entry(id);
    if (!e) { if (!quiet_let_go) oops("let go of " + hex(id) + ", which is not in the list"); return; }
    const uint16_t u = Memory::get<uint16_t>(e + 8);
    if (u > 1) { Memory::put(e + 8, static_cast<uint16_t>(u - 1)); return; }
    // the last one moves into the hole
    const uint32_t hole = Memory::get<uint32_t>(e + 4), last = count() - 1;
    const uint64_t items = Memory::get<uint64_t>(list_at + 0x10), a = items + uint64_t{hole} * 0x58, b = items + uint64_t{last} * 0x58;
    mem.empty(a);
    if (hole != last) {
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), reinterpret_cast<const void*>(static_cast<uintptr_t>(b)), 0x58);
        std::memset(reinterpret_cast<void*>(static_cast<uintptr_t>(b)), 0, 0x58);
        Memory::put(list_entry(Memory::get<uint32_t>(a)) + 4, hole);
    }
    Memory::put(list_at + 0x0C, last); Memory::put(list_at + 0x1C, Memory::get<uint32_t>(list_at + 0x1C) - 1);
    const uint64_t t = Memory::get<uint64_t>(list_at + 0x20), off = e - t, group = off / kIdGroup, slot = (off % kIdGroup - 16) / 12;
    Memory::put(t + group * kIdGroup + slot, uint8_t{0xFE}); // used before: the search goes on behind it
}
Def World::listed(uint32_t id) const { const uint64_t e = list_entry(id); return e ? mem.read(Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(e + 4)} * 0x58) : Def{}; }
uint32_t World::users(uint32_t id) const { const uint64_t e = list_entry(id); return e ? Memory::get<uint16_t>(e + 8) : 0; }
uint32_t World::link_of(uint32_t id) const { const uint64_t e = list_entry(id); return e ? Memory::get<uint32_t>(Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(e + 4)} * 0x58 + 4) : 0; }

bool World::game_add(uint64_t def)
{
    const uint32_t id = Memory::get<uint32_t>(def);
    if (!id) return false;
    for (auto& t : mem.read(def).tags) if (t.key == 0xa752f342) return true; // yes, and not added
    if (add_fault == Fault::NotAdded && !files.contains(id)) return true;
    list_add(def);
    for (uint32_t up = Memory::get<uint32_t>(def + 4); up;) {
        const uint64_t e = list_entry(up);
        if (!e) break;
        Memory::put(e + 8, static_cast<uint16_t>(Memory::get<uint16_t>(e + 8) + 1));
        up = link_of(up);
    }
    return true;
}
Added World::add(uint64_t def)
{
    ++adds;
    if (!ready()) { oops("the add step was called although it is off"); return Added::Refused; }
    if (watch) watch(Kind::Any, def);
    if (saving_until > now) oops("called the add step while the game was saving");
    if (add_fault == Fault::SayNo) return Added::No;
    if (add_fault == Fault::Crash) { engine_off = true; if (fault_keeps_lock) hold_lock(true); why_ = "an error happened inside the add step"; return Added::Fault; }
    if (whole_store && !mem.has(def, 0x58)) { // a normal piece as the game knows it, or a helper piece that has everything
        const Def p = mem.read(def);
        if (const auto m = makes.find(p.id); m != makes.end()) { // a new look, with everything its templates have
            Def want = made_whole(m->second);
            if (const Def from = listed(m->second.from); from.id && !from.link) want.link = 0; // out of a save: everything is in it, and no template
            if (!(want == p)) { not_known = p; oops("the add step got a new look that is not complete: " + hex(p.id) + text(p) + "\n   it has to be" + text(want)); return Added::Fault; }
        } else if (const Def l = listed(p.id); !files.contains(p.id) || !l.id) {
            uint32_t of = 0;
            for (const uint32_t id : allowed) if (const auto f = files.find(id); f != files.end() && f->second.link == p.link && p.link) { Def want = seen(id, false); want.id = p.id; if (want == p) of = id; }
            if (!of) { not_known = p; oops("the add step got a new piece that is no complete copy of a normal one: " + hex(p.id)); return Added::Fault; }
            helpers[p.id] = of;
        }
    } else if (!own_memory && !mem.has(def, 0x58)) { oops("the add step got an address of nothing"); return Added::Fault; }
    if (own_memory && mem.has(def, 0x58)) oops("the add step got a piece in the game's memory");
    const Def before = mem.read(def);
    if (const Def l = listed(before.id); before.id && l.id && l != before) oops("the add step was called for a number the game knows with another content");
    const bool yes = game_add(def);
    check();
    return yes ? Added::Yes : Added::No;
}
void World::let_go_of(uint64_t def)
{
    const Def d = mem.read(def);
    if (!d.id) return;
    for (auto& t : d.tags) if (t.key == 0xa752f342) return;
    std::vector<uint32_t> chain{d.id};
    for (uint32_t up = d.link; up && list_entry(up); up = link_of(up)) chain.push_back(up);
    for (uint32_t id : chain) list_let_go(id);
}

uint64_t World::place_address(Who w, int i) const { return table + (w == Who::Jason ? 1u : 3u) * uint64_t{kCharacterBytes} + 0x68 + static_cast<uint64_t>(i) * 0x58; }
void World::set_place(Who w, int i, const Def& d)
{
    if (in_place(w, i)) game_empties(w, i);
    if (!d.id) return;
    mem.write(place_address(w, i), d);
    game_add(place_address(w, i));
}
void World::game_empties(Who w, int i) { let_go_of(place_address(w, i)); mem.empty(place_address(w, i)); }
void World::list_moves()
{
    const uint32_t capacity = Memory::get<uint32_t>(list_at + 0x08);
    const uint64_t old = Memory::get<uint64_t>(list_at + 0x10), fresh = mem.take(std::size_t{capacity} * 0x58);
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(fresh)), reinterpret_cast<const void*>(static_cast<uintptr_t>(old)), std::size_t{capacity} * 0x58);
    Memory::put(list_at + 0x10, fresh);
    mem.give(old);
}
void World::grow_list(uint32_t capacity) { Memory::put(list_at + 0x08, capacity); } // only smaller than it is

void World::round_a_save()
{
    Saved s = save();
    Def cross = files[0x052e6d72];
    cross.id = 0xf743d19b; cross.pattern = 0xa27d45e6;
    for (auto& v : cross.vers) v.color = 0xFFCFC9C1;
    for (int i = 0; i < 27; ++i) s.places[1][static_cast<std::size_t>(i)] = simple(0x30000001 + static_cast<uint32_t>(i) * 0x1111, 0x500, 0, 0xA000 + static_cast<uint64_t>(i));
    s.places[1][18] = cross;
    auto& c = s.chars[1];
    c.records[0x765d2dbe] = {{0xf743d19b}, {kMyShoes}};
    c.records[kWornRecord] = {{kMyHead}, {0x7e7874b5}, {kMyShoes, 0x1e2f0834}, {kMyShirt}, {0xc0e63657}};
    c.active = c.last = kWornRecord;
    load(s, true);
}
void World::round_b_save()
{
    Saved s;
    for (Who w : {Who::Lucia, Who::Jason}) {
        auto& c = s.chars[at(w)];
        for (uint32_t slot : ace::live::record_slots()) c.records[slot] = {};
        c.records[kBaseLook] = {{heads[at(w)]}, {0x7e7874b5}, {0x0a10293e}};
        if (eyes[at(w)]) c.records[kBaseLook].push_back({eyes[at(w)]});
        c.records[kWornRecord] = {{kMyShoes}, {0xc0e63657}};
        c.records[kSavedOutfit] = {{kMySocks}, {kMyShoes, 0x1e2f0834}, {kSaveShorts}, {kMyShirt}};
        if (w == Who::Lucia && !she_wears.empty()) c.records[kWornRecord] = she_wears;
        c.active = c.last = w == Who::Jason ? kSavedOutfit : kWornRecord;
        auto& p = s.places[at(w)];
        for (int i : {0, 1, 2, 3, 4, 5, 12, 13, 14, 15, 16, 17, 18}) p[static_cast<std::size_t>(i)] = simple(0x40000001 + static_cast<uint32_t>(i) * 0x2222 + (w == Who::Lucia ? 0x10000000 : 0), 0x500, 0, 0xB000 + static_cast<uint64_t>(i));
    }
    load(s, true);
}

Saved World::save()
{
    Saved s;
    for (int w = 0; w < 2; ++w) {
        s.chars[w] = chars[w];
        for (int i = 0; i < 23; ++i) {
            Def d = place(static_cast<Who>(w), i);
            for (uint32_t up = d.link; up; up = link_of(up)) for (auto& v : listed(up).vers) if (std::none_of(d.vers.begin(), d.vers.end(), [&](const Ver& x) { return x.id == v.id; })) d.vers.push_back(v);
            d.link = 0;
            s.places[w][static_cast<std::size_t>(i)] = std::move(d);
        }
    }
    return s;
}
void World::load_places(const Saved& s)
{
    for (int w = 0; w < 2; ++w) for (int i = 0; i < 23; ++i) {
        const Who c = static_cast<Who>(w);
        if (in_place(c, i)) game_empties(c, i);
        const Def& d = s.places[w][static_cast<std::size_t>(i)];
        if (!d.id) continue;
        const uint64_t copy = mem.take(0x58); // the loader calls the step with a copy of its own and frees it
        mem.write(copy, d);
        game_add(copy);
        mem.empty(copy); mem.give(copy);
        mem.write(place_address(c, i), d);
    }
}
void World::load(const Saved& s, bool new_process)
{
    lists.clear(); looks.clear(); dress_at = -1;
    if (new_process) {
        for (int w = 0; w < 2; ++w) for (int i = 0; i < 23; ++i) if (in_place(static_cast<Who>(w), i)) mem.empty(place_address(static_cast<Who>(w), i));
        requests.clear();
        make_list(4096, 256);
        engine_off = false;
        for (uint32_t id : resident) { const uint64_t copy = mem.take(0x58); mem.write(copy, files.at(id)); list_add(copy); mem.empty(copy); mem.give(copy); }
        reload = s; reload_at = now + 7'000;
    }
    load_places(s);
    for (int w = 0; w < 2; ++w) {
        chars[w] = s.chars[w];
        auto& body = bodies[w];
        body.clear();
        const auto wear = [&](const KitList& l) { for (Kit k : l) if (list_entry(k.id) && std::none_of(body.begin(), body.end(), [&](Kit x) { return x.id == k.id; })) body.push_back(k); };
        wear(chars[w].records[chars[w].active]);
        wear(chars[w].records[kBaseLook]);
    }
    loading = true;
    loading_until = now + 1'500;
}
void World::let_in(Request& r)
{
    r.in = true;
    for (uint32_t id : r.pieces) if (files.contains(id)) { const uint64_t copy = mem.take(0x58); mem.write(copy, files.at(id)); game_add(copy); mem.empty(copy); mem.give(copy); }
}
void World::step(int64_t ms)
{
    now += ms;
    for (auto& x : emptied) oops(std::move(x.what));
    for (const Who w : {Who::Lucia, Who::Jason}) for (int i = 0; i < 23; ++i) if (helpers.contains(in_place(w, i))) oops("a place holds a helper piece at the end of a tick");
    emptied.clear();
    if (loading && now >= loading_until) loading = false;
    if (reload_at >= 0 && now >= reload_at) { // the same save a second time, and without a loading screen
        reload_at = -1;
        for (int w = 0; w < 2; ++w) for (int i = 0; i < 23; ++i) if (const Def& d = reload.places[w][static_cast<std::size_t>(i)]; d.id && counts_twice_after_start && in_place(static_cast<Who>(w), i) == d.id) game_add(place_address(static_cast<Who>(w), i));
    }
    for (auto& [h, r] : requests) if (!r.in && !never_loads && now - r.at >= outfit_ms) let_in(r);
    if (dress_at >= 0 && now >= dress_at) {
        dress_at = -1;
        KitList on;
        for (Kit k : dress) if (list_entry(k.id)) on.push_back(k); // what is not loaded is dropped without a word
        if (drops) std::erase_if(on, [&](Kit k) { return k.id == drops; });
        if (brings) on.push_back({brings});
        for (Kit& k : on) if (k.id == other_version) k.state = 0x3b218482;
        bodies[at(dressing)] = on;
    }
    for (auto& b : bodies) std::erase_if(b, [&](Kit k) { return !list_entry(k.id); }); // nobody holds it any more: gone from the body too
    check();
}
void World::check()
{
    for (Who w : {Who::Lucia, Who::Jason}) for (int i = 0; i < 23; ++i) if (const auto m = made_pattern.find(in_place(w, i)); m != made_pattern.end() && Memory::get<uint32_t>(place_address(w, i) + 0x24) != m->second) oops("a save made now would hold the new number with the old pattern");
    for (Who w : {Who::Lucia, Who::Jason}) for (int i = 0; i < 23; ++i) if (makes.contains(in_place(w, i))) if (const std::string x = half(place(w, i)); !x.empty()) oops("a save made now would hold " + hex(in_place(w, i)) + " with another " + x);
    if (dress_at < 0 && !body().empty()) {
        int legs = 0, vests = 0, gloves = 0;
        for (Kit k : body()) { if (!list_entry(k.id)) { oops("he wears " + hex(k.id) + ", and the game has let go of it"); continue; } const uint32_t c = Memory::get<uint32_t>(Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(list_entry(k.id) + 4)} * 0x58 + 0x18); legs += leg_category(c); vests += c == kVest; gloves += c == kGloves; }
        if (vests > 1 || gloves > 1) oops("he wears two vests or two pairs of gloves");
        if (!legs) oops("he stands there without pants");
        if (legs > 1) oops("he wears two pants");
    }
}
uint32_t World::pattern_on_legs() const { for (Kit k : body()) if (const Def d = listed(k.id); d.category == kPants) return d.pattern; return 0; }
Def World::worn(uint32_t category) const { for (Kit k : body()) if (Def d = listed(k.id); d.category == category) return d; return {}; }
int World::open_things() const { return static_cast<int>(lists.size() + requests.size()); }
std::string World::snapshot() const
{
    std::string s;
    for (int w = 0; w < 2; ++w) {
        for (auto& [slot, l] : chars[w].records) { s += "\n" + hex(slot); for (Kit k : l) s += " " + hex(k.id) + ":" + hex(k.state); }
        s += "\nactive " + hex(chars[w].active) + " " + hex(chars[w].last) + "\nplaces";
        for (int i = 0; i < 23; ++i) { const Def d = place(static_cast<Who>(w), i); s += " " + hex(d.id) + "/" + hex(d.pattern) + "/" + hex(d.palette); for (uint8_t t : d.tints) s += "." + std::to_string(t); for (auto& v : d.vers) s += "," + hex(v.color); }
        s += "\nbody";
        for (Kit k : bodies[w]) s += " " + hex(k.id) + ":" + hex(k.state);
    }
    s += "\nloaded";
    std::set<uint32_t> ids;
    const uint64_t items = Memory::get<uint64_t>(list_at + 0x10);
    for (uint32_t i = 0; i < count(); ++i) ids.insert(Memory::get<uint32_t>(items + uint64_t{i} * 0x58));
    for (uint32_t id : ids) s += " " + hex(id);
    return s;
}

// ---- natives ---------------------------------------------------------------------------------------------------------
bool World::fails(Kind k, uint64_t what)
{
    if (watch) watch(k, what);
    if (release_lock_after && !--release_lock_after) hold_lock(false);
    if (fail_at < 0 || (armed != Kind::Any && armed != k)) return false;
    const int s = steps++;
    return s >= fail_at && s < fail_at + fail_many;
}
ace::live::Memory World::memory(ace::live::PlacesAt& out) { out = {table_pointer, count_at}; return memory_ok ? ace::live::Memory::Ready : ace::live::Memory::Refused; }
uint64_t World::definition(uint32_t kit) { if (fails(Kind::Lookup, kit)) return 0; const uint64_t e = list_entry(kit); return e ? Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(e + 4)} * 0x58 : 0; }
bool World::read_memory(uint64_t a, void* to, uint32_t bytes)
{
    if (fails(Kind::Read, a)) return false;
    if (!memory_ok || !mem.has(a, bytes)) return false;
    std::memcpy(to, reinterpret_cast<const void*>(static_cast<uintptr_t>(a)), bytes);
    return true;
}
bool World::write_memory(uint64_t a, const void* from, uint32_t bytes)
{
    if (fails(Kind::Write, a)) return fail_silent; // silent: it says yes and nothing is written
    if (!memory_ok || !mem.has(a, bytes)) return false;
    ++memory_writes;
    // Ace may only write single values into a place that holds a piece it has stored there itself, and never into the game's list of pieces
    bool ours = false;
    for (const Who w : {Who::Lucia, Who::Jason}) for (int i = 2; i < 22; ++i) if (const uint64_t p = place_address(w, i); may(in_place(w, i))) {
        if (const auto h = helpers.find(in_place(w, i)); h != helpers.end()) { // one value only: the piece's own number
            uint32_t is = 0;
            std::memcpy(&is, from, std::min<uint32_t>(bytes, 4));
            ours = ours || (a == p && bytes == 4 && is == h->second);
            continue;
        }
        const uint64_t v = Memory::get<uint64_t>(p + 0x10), n_versions = Memory::get<uint32_t>(p + 0x0C), in = (a - v) % 0xB8;
        ours = ours || a == p || (a >= p + 0x18 && a + bytes <= p + 0x28) || (a >= v && a < v + n_versions * 0xB8 && ((in >= 0x04 && in + bytes <= 0x28) || in == 0x40)) || (live_fills && filling(p, a, from, bytes));
    }
    if (live_fills) for (auto& [id, d] : files) if (const uint64_t e = ours ? 0 : list_entry(id)) ours = filling(Memory::get<uint64_t>(list_at + 0x10) + uint64_t{Memory::get<uint32_t>(e + 4)} * 0x58, a, from, bytes, true);
    if (!ours) oops("a write to a place where Ace has nothing to do");
    std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a)), from, bytes);
    check();
    return true;
}
int World::outfits(uint64_t model, uint32_t* out, int limit)
{
    const auto m = models.find(model);
    if (m == models.end()) { if (!anybody) oops("asked for the outfits of a model nobody needs"); return 0; }
    int c = 0;
    for (auto& o : m->second) if (c < limit) out[c++] = o.first;
    return c;
}
bool World::call(Call& c)
{
    ++called[c.hash];
    if (fails(Kind::Native, c.hash)) { for (auto& r : c.returns) r = 0; return fail_silent; } // no answer, or an answer without doing anything
    return answer(c);
}
bool World::answer(Call& c)
{
    const auto say = [&](uint64_t v) { c.returns[0] = v; return true; };
    const auto kit_of = [](uint64_t v) { return Kit{static_cast<uint32_t>(v), static_cast<uint32_t>(v >> 32)}; };
    const auto* a = c.args;
    const auto list = [&](uint64_t h) -> KitList* {
        const auto id = static_cast<int32_t>(static_cast<uint32_t>(h));
        if (const auto i = lists.find(id); i != lists.end()) return &i->second;
        if (id >= 0x10000 && id < 0x10000 + 62) { auto& r = chars[(id - 0x10000) / 31].records; auto i = r.begin(); std::advance(i, (id - 0x10000) % 31); return &i->second; }
        return nullptr;
    };
    if (loading && c.hash != n::kPlayerCharacter && c.hash != n::kPlayerPed && c.hash != n::kLoadingScreen && c.hash != n::kFadedOut && c.hash != n::kFadingOut && c.hash != n::kReleaseList && c.hash != n::kReleaseRequest) oops("a call while the game was loading: " + hex(c.hash, 16));
    const bool writes = c.hash == n::kStore || c.hash == n::kClearStored || c.hash == n::kCopyToRecord || c.hash == n::kSetActive || c.hash == n::kApply || c.hash == n::kTakeOut;
    if (writes && saving_until > now) oops("changed something while the game was saving");
    if (writes && engine_off && !goes_back_after_error) oops("changed something after the error in the add step");
    switch (c.hash) {
    case n::kPlayerPed: c.returns[1] = kPedHigh; return say(kPed[at(who)]);
    case n::kPlayerCharacter: return say(ace::live::hash_of(who));
    case n::kLoadingScreen: return say(loading);
    case n::kFadedOut: case n::kFadingOut: case n::kSwitching: case n::kMission: case n::kDead: case n::kAutosaveQueued: return say(0);
    case n::kCutscene: return say(cutscene);
    case n::kInVehicle: return say(vehicle);
    case n::kSaving: return say(saving_until > now);
    case n::kSaveCount: return say(saves);
    case n::kNewList: lists[next_list] = {}; return say(static_cast<uint32_t>(next_list++));
    case n::kReleaseList:
        if (static_cast<uint32_t>(a[0]) >= 0x10000) { oops("let go of a list that belongs to the game"); return true; }
        lists.erase(static_cast<int32_t>(static_cast<uint32_t>(a[0])));
        return true;
    case n::kListItem: {
        const KitList* l = list(a[0]);
        const auto i = static_cast<uint32_t>(a[1]);
        return say(l && i < l->size() ? uint64_t{(*l)[i].state} << 32 | (*l)[i].id : 0);
    }
    case n::kInsert: {
        KitList* l = list(a[0]);
        const Kit k = kit_of(a[1]);
        if (!l || !list_entry(k.id) || std::any_of(l->begin(), l->end(), [&](Kit x) { return x.id == k.id; })) return say(0);
        l->push_back(k);
        return say(1);
    }
    case n::kTakeOut: { KitList* l = list(a[0]); if (l) std::erase_if(*l, [&](Kit k) { return k.id == static_cast<uint32_t>(a[1]); }); return say(l != nullptr); }
    case n::kCopyPed: { KitList* l = list(a[2]); if (l) *l = body(); return say(l != nullptr); }
    case n::kLoadList: return say(list(a[0]) != nullptr);
    case n::kAppearance: { const uint64_t h = 0x1000'0000 + static_cast<uint32_t>(a[0]); looks[h] = {static_cast<int32_t>(static_cast<uint32_t>(a[0])), now + look_ms}; c.returns[1] = 9; return say(h); }
    case n::kModelOutfit: {
        const auto m = models.find(a[0]);
        if (m == models.end()) { if (!anybody) oops("asked for a person nobody needs"); return say(0); }
        for (auto& o : m->second) if (o.first == static_cast<uint32_t>(a[1])) { requests[next_request] = {o.second, now}; c.returns[1] = 8; return say(next_request++); }
        return say(0);
    }
    case n::kRequestLoaded: {
        if (const auto l = looks.find(a[0]); a[1] == 9 && l != looks.end()) return say(now >= l->second.second);
        const auto r = requests.find(a[0]);
        return say(r != requests.end() && r->second.in);
    }
    case n::kReleaseRequest: {
        const auto r = requests.find(a[0]);
        if (r == requests.end()) return true;
        if (r->second.in) for (uint32_t id : r->second.pieces) if (list_entry(id)) list_let_go(id);
        requests.erase(r);
        return true;
    }
    case n::kApply: {
        const auto l = looks.find(a[2]);
        if (a[0] != kPed[at(who)] || l == looks.end()) { oops("dressed a stranger"); return say(0); }
        if (now < l->second.second) { oops("dressed him before the clothes were ready"); return say(0); }
        if (refuse_apply) return say(0);
        const KitList* from = list(static_cast<uint32_t>(l->second.first));
        if (!from) return say(0);
        dress = *from; dress_at = now + 300; dressing = who;
        return say(1);
    }
    case n::kRecordHandle: { // the game's own lists: 0x10000 and up
        const int w = who_of(a[0]);
        int i = 0;
        if (w >= 0) for (auto& [slot, l] : chars[w].records) { if (slot == static_cast<uint32_t>(a[1])) return say(static_cast<uint32_t>(0x10000 + w * 31 + i)); ++i; }
        return say(0xFFFFFFFF);
    }
    case n::kCopyToRecord: { const int w = who_of(a[0]); const KitList* l = list(a[1]); if (w < 0 || !l || l->empty()) return say(0); const KitList copy = *l; chars[w].records[static_cast<uint32_t>(a[2])] = copy; return say(1); }
    case n::kGetActive: { const int w = who_of(a[0]); return say(w < 0 ? 0 : a[1] ? chars[w].last : chars[w].active); }
    case n::kSetActive: { const int w = who_of(a[0]); if (w >= 0) (a[2] ? chars[w].last : chars[w].active) = static_cast<uint32_t>(a[1]); return true; }
    case n::kGetStored: { const int w = who_of(a[0]); return say(w < 0 || a[1] >= 23 ? 0 : in_place(static_cast<Who>(w), static_cast<int>(a[1]))); }
    case n::kStore: { // 027CB3E0
        const int w = who_of(a[0]), i = static_cast<int>(a[2]);
        const auto kit = static_cast<uint32_t>(a[1]);
        if (w < 0 || i < 2 || i > 21) oops("stored in a place Ace must not use");
        if (!may(kit)) oops("stored another piece");
        if (w < 0 || i > 22) return say(0);
        const Who o = static_cast<Who>(w);
        if (in_place(o, i)) oops("stored over a piece");
        Def d = listed(kit);
        if (!d.id) return say(0);
        if (wrong_store == 0) d.tints[3] ^= 1; else if (wrong_store == 1) d.pattern ^= 1; else if (wrong_store == 2) d.tags.push_back(Tag{}); else if (wrong_store == 3 && !d.vers.empty()) d.vers[0].shape ^= 1;
        for (int k = 0; k < 23; ++k) if (in_place(o, k) == kit) return say(0);
        if (in_place(o, i)) game_empties(o, i);
        mem.write(place_address(o, i), d);
        game_add(place_address(o, i));
        std::erase_if(emptied, [&](const Emptied& x) { return x.who == w && x.id == kit; });
        check();
        return say(1);
    }
    case n::kClearStored: { // 027CBFE0
        const int w = who_of(a[0]), i = static_cast<int>(a[1]);
        if (w < 0 || i > 22) return true;
        const uint32_t id = in_place(static_cast<Who>(w), i);
        if (id && (i < 2 || i > 21 || !may(id))) oops("emptied a place of the player");
        for (auto& [slot, l] : chars[w].records) for (Kit k : l) if (id && k.id == id) emptied.push_back({w, id, "emptied a place an outfit needs: " + hex(id) + " in place " + std::to_string(i) + " at " + std::to_string(now)});
        for (Kit k : bodies[w]) if (id && !files.contains(id) && allowed.contains(id) && k.id == id) emptied.push_back({w, id, "emptied the place of what he wears: " + hex(id) + " in place " + std::to_string(i) + " at " + std::to_string(now)});
        game_empties(static_cast<Who>(w), i);
        return true;
    }
    // the wardrobe: root > character > wardrobe > the row that says whose it is. Nothing else is in it
    case n::kInventoryOf: return say(5);
    case n::kGuidOfItem: { const uint64_t g[2]{100, 0xABCD}; std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(a[4])), g, 16); return say(1); }
    case n::kGetRow: case n::kGetChild: {
        struct Row { uint64_t guid, parent; uint32_t item, slot, kids; };
        static constexpr Row rows[]{{1, 0, 0x11, 0, 2}, {10, 1, 0x4F31C2D3, 0, 1}, {20, 1, 0x4F31C2D3, 0, 1}, {100, 10, 0x350BCC77, 0x3DABBFA7, 1}, {200, 20, 0x350BCC77, 0x3DABBFA7, 1}, {1000, 100, 0xF31883A7, 1, 0}, {2000, 200, 0x28B9713F, 1, 0}};
        const uint64_t guid = *reinterpret_cast<const uint64_t*>(static_cast<uintptr_t>(a[1]));
        const bool child = c.hash == n::kGetChild;
        auto left = child ? static_cast<uint32_t>(a[2]) : 0u;
        for (auto& x : rows) if ((child ? x.parent : x.guid) == guid && !left--) {
            auto* b = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(a[child ? 3 : 2]));
            const uint64_t mine[2]{x.guid, 0xABCD}, up[2]{x.parent, x.parent ? 0xABCDu : 0u};
            std::memset(b, 0, 128); std::memcpy(b, mine, 16); std::memcpy(b + 0x10, &x.item, 4); std::memcpy(b + 0x14, up, 16); std::memcpy(b + 0x24, &x.slot, 4); std::memcpy(b + 0x38, &x.kids, 4);
            return say(1);
        }
        return say(0);
    }
    default: oops("a call this test plugin has no business with: " + hex(c.hash, 16)); return false;
    }
}
} // namespace pretend
