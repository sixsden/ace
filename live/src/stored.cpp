#include "ace/live/stored.hpp"
#include <algorithm>
#include <cstring>
#include <set>
#include <utility>

namespace ace::live {
namespace {
constexpr uint32_t kVersionSize = 0xB8, kPlaceSize = 0x58, kCharacterSize = 0x948, kFirstPlace = 0x68;
constexpr uint32_t kMostVersions = 128, kMostLinks = 16, kMostCharacters = 1024;
// in a piece
constexpr uint32_t kId = 0x00, kLink = 0x04, kRoom = 0x08, kCount = 0x0C, kVersions = 0x10, kCategory = 0x18, kPalette = 0x1C, kColours = 0x20, kByte = 0x23, kNumber = 0x24;
// in a version of it
constexpr uint32_t kFlags = 0x04, kShape = 0x08, kTextureA = 0x10, kTextureB = 0x18, kMaterial = 0x20, kLayer = 0x40;
struct List { uint32_t count, size, entries, bytes; }; // where the number is and how wide, where the address is, bytes of one entry. Each begins with its key
constexpr List kLists[]{{0x38, 2, 0x30, 0x10}, {0x4C, 4, 0x50, 4}, {0x68, 2, 0x60, 0x24}, {0x80, 2, 0x78, 0x20}, {0x98, 2, 0x90, 0x24}, {0xB0, 2, 0xA8, 0x18}}; // extras, links, hide masks, tags...
constexpr const char* kListNames[]{"extra textures", "links", "hide masks", "3b7601de", "7e43b9a9", "tags"};
constexpr std::size_t kLinks = 1, kMasks = 2, kOwn = 3, kMore = 4;
constexpr std::size_t kExtras = 0; // the game takes the first of these lists that is not empty. The others can come from several pieces
constexpr uint32_t kMostEntries = 256;
// they have a shape and lack a texture in the game's own data too
constexpr uint32_t kFineAsTheyAre[]{0x405bd1e3, 0x4b362f87, 0x76b12825, 0x8dc6400b, 0x7ad74ac5, 0xc3a149b8};

template <class T, std::size_t N> T get(const std::array<uint8_t, N>& raw, uint32_t at) { T v; std::memcpy(&v, raw.data() + at, sizeof v); return v; }
uint32_t entries(const StoredPieces::Version& v, List l) { return l.size == 2 ? get<uint16_t>(v.raw, l.count) : get<uint32_t>(v.raw, l.count); }
uint32_t id_of(const StoredPieces::Version& v) { return get<uint32_t>(v.raw, 0); }
bool same_versions(const StoredPieces::Definition& a, const StoredPieces::Definition& b) { return std::equal(a.versions.begin(), a.versions.end(), b.versions.begin(), b.versions.end(), [](auto& x, auto& y) { return x.raw == y.raw; }); }
bool fine_as_it_is(uint32_t id) { return std::find(std::begin(kFineAsTheyAre), std::end(kFineAsTheyAre), id) != std::end(kFineAsTheyAre); }
const StoredPieces::Version* version(const StoredPieces::Definition& d, uint32_t id)
{
    for (auto& v : d.versions) if (id_of(v) == id) return &v;
    return nullptr;
}
bool good_address(uint64_t at) { return at >= 0x10000 && at < 0x7FFF'0000'0000 && at % 8 == 0; }
std::string hex(uint64_t v, int digits = 8) { char b[24]; std::snprintf(b, sizeof b, "%0*llx", digits, static_cast<unsigned long long>(v)); return b; }

// what the game would find for one version: each value on its own, from the nearest piece that has it
// from: the first piece of the chain to ask
template <class T> T inherited(const StoredPieces::Chain& c, uint32_t version_id, uint32_t at, bool farthest = false, std::size_t from = 1)
{
    T r{};
    for (std::size_t i = from; i < c.all.size(); ++i) if (const auto* v = version(c.all[i], version_id)) if (const T x = get<T>(v->raw, at)) { r = x; if (!farthest) return r; }
    return r;
}
template <class T> T inherited_top(const StoredPieces::Chain& c, uint32_t at)
{
    for (std::size_t i = 1; i < c.all.size(); ++i) if (const T x = get<T>(c.all[i].raw, at)) return x;
    return T{};
}
} // namespace

bool StoredPieces::ready()
{
    PlacesAt at;
    return n_.memory(at) == Memory::Ready || no("the game's memory can't be read here");
}

bool StoredPieces::read(uint64_t at, uint32_t id, Definition& out)
{
    const std::string name = "piece " + hex(id);
    if (!good_address(at)) return no(name + " has an odd address");
    const auto once = [&](Definition& d) {
        d.at = at;
        if (!n_.read_memory(at, d.raw.data(), kPlaceSize)) return no(name + " can't be read");
        if (get<uint32_t>(d.raw, kId) != id) return no(name + " is another piece in the game's memory");
        const uint32_t room = get<uint32_t>(d.raw, kRoom), count = get<uint32_t>(d.raw, kCount);
        if (count > kMostVersions || count > room) return no(name + " has an odd number of versions");
        d.versions_at = get<uint64_t>(d.raw, kVersions);
        d.versions.assign(count, {});
        if (!count) return true;
        if (!good_address(d.versions_at)) return no(name + " has versions at an odd address");
        std::set<uint32_t> ids;
        for (uint32_t i = 0; i < count; ++i) {
            Version& v = d.versions[i];
            if (!n_.read_memory(d.versions_at + uint64_t{i} * kVersionSize, v.raw.data(), kVersionSize)) return no(name + " has a version that can't be read");
            if (!id_of(v) || !ids.insert(id_of(v)).second) return no(name + " has versions that make no sense");
            for (List l : kLists) if (l.size == 2 ? get<uint16_t>(v.raw, l.count) > get<uint16_t>(v.raw, l.count + 2) : get<uint32_t>(v.raw, l.count) > get<uint32_t>(v.raw, l.count - 4)) return no(name + " has a list that makes no sense");
        }
        return true;
    };
    Definition again;
    if (!once(out) || !once(again)) return false;
    // other threads can move the game's list while it is read
    if (out.raw != again.raw || !std::equal(out.versions.begin(), out.versions.end(), again.versions.begin(), again.versions.end(), [](auto& a, auto& b) { return a.raw == b.raw; })) return no(name + " changed while it was read");
    return true;
}

bool StoredPieces::walk(Definition first, Chain& out)
{
    out.ok = false;
    out.all.clear();
    std::set<uint32_t> seen{get<uint32_t>(first.raw, kId)};
    uint32_t link = get<uint32_t>(first.raw, kLink);
    out.all.push_back(std::move(first));
    while (link) {
        if (out.all.size() > kMostLinks || !seen.insert(link).second) return no("the templates of " + hex(get<uint32_t>(out.all[0].raw, kId)) + " go round in a circle");
        const uint64_t at = n_.definition(link);
        if (!at) return no("template " + hex(link) + " is not loaded");
        Definition d;
        if (!read(at, link, d)) return false;
        if (n_.definition(link) != at) return no("template " + hex(link) + " moved while it was read");
        link = get<uint32_t>(d.raw, kLink);
        out.all.push_back(std::move(d));
    }
    return out.ok = true;
}

StoredPieces::Chain StoredPieces::before(uint32_t kit)
{
    Chain c;
    why_.clear();
    if (!ready()) return c;
    const uint64_t at = n_.definition(kit);
    if (!at) { no("piece " + hex(kit) + " is not loaded"); return c; }
    Definition d;
    if (!read(at, kit, d)) return c;
    if (n_.definition(kit) != at) { no("piece " + hex(kit) + " moved while it was read"); return c; }
    walk(std::move(d), c);
    return c;
}

uint64_t StoredPieces::place_at(uint32_t character, int place)
{
    PlacesAt at;
    if (place < 0 || place >= swap::kPlaces || n_.memory(at) != Memory::Ready) return no("the game's memory can't be read here"), 0;
    const auto where = [&](uint64_t& table, uint16_t& count) { return n_.read_memory(at.table, &table, 8) && n_.read_memory(at.count, &count, 2); };
    uint64_t table = 0, table_again = 0, found = 0;
    uint16_t count = 0, count_again = 0;
    if (!where(table, count)) return no("the stored pieces can't be read"), 0;
    if (!good_address(table) || !count || count > kMostCharacters) return no("the stored pieces are at an odd address"), 0;
    uint32_t last = 0;
    for (uint32_t i = 0; i < count; ++i) { // sorted by the character's number
        const uint64_t entry = table + uint64_t{i} * kCharacterSize;
        uint32_t key = 0;
        if (!n_.read_memory(entry, &key, 4)) return no("the characters can't be read"), 0;
        if (i && key <= last) return no("the characters are in an odd order"), 0;
        last = key;
        if (key == character) found = entry + kFirstPlace + static_cast<uint64_t>(place) * kPlaceSize;
    }
    if (!found) return no("the character is not in the game's memory"), 0;
    if (!where(table_again, count_again) || table_again != table || count_again != count) return no("the stored pieces moved while they were read"), 0;
    return found;
}

bool StoredPieces::stored(uint32_t character, int place, Definition& out)
{
    const uint64_t at = place_at(character, place);
    if (!at) return false;
    uint32_t id = 0;
    if (!n_.read_memory(at, &id, 4)) return no("place " + std::to_string(place) + " can't be read");
    return id ? read(at, id, out) : no("place " + std::to_string(place) + " is empty");
}

bool StoredPieces::keys(const Version& v, std::size_t list, std::vector<uint32_t>& out)
{
    const List l = kLists[list];
    const uint32_t n = entries(v, l);
    const uint64_t at = get<uint64_t>(v.raw, l.entries);
    if (n > kMostEntries || (n && (at < 0x10000 || at >= 0x7FFF'0000'0000 || at % 4))) return false;
    out.assign(n, 0);
    for (uint32_t i = 0; i < n; ++i) if (!n_.read_memory(at + uint64_t{i} * l.bytes, &out[i], 4)) return false;
    return true;
}

bool StoredPieces::complete(uint32_t character, int place, uint32_t kit, const Chain& chain)
{
    filled_ = filled_above_ = 0;
    note_.clear();
    if (!chain.ok || chain.all.empty()) return true; // before() has said why; look() judges what is in the place
    why_.clear();
    Definition d;
    const uint64_t at = place_at(character, place);
    const Definition& from = chain.all[0];
    // Is this really the game's fresh copy of that piece? If not, nothing is written
    if (!at || !read(at, kit, d)) return true;
    if (get<uint32_t>(d.raw, kLink) != get<uint32_t>(from.raw, kLink)) return no("the stored " + hex(kit) + " has another template"), true;
    if (d.versions.size() != from.versions.size() || !std::equal(d.versions.begin(), d.versions.end(), from.versions.begin(), [](auto& a, auto& b) { return id_of(a) == id_of(b); })) return no("the stored " + hex(kit) + " has other versions"), true;
    for (auto& c : chain.all) if (c.at == d.at || (d.versions_at && c.versions_at == d.versions_at)) return no("the stored " + hex(kit) + " is not a copy of its own"), true;

    // The templates once more, as they stand now: the save takes whole versions from them (below)
    Chain up;
    if (!walk(d, up)) return true;
    if (up.all.size() != chain.all.size()) return no("the templates of " + hex(kit) + " changed while it was stored"), true;
    for (std::size_t i = 1; i < up.all.size(); ++i) if (up.all[i].raw != chain.all[i].raw || !same_versions(up.all[i], chain.all[i])) return no("the templates of " + hex(kit) + " changed while it was stored"), true;
    return fill(character, place, kit, d, up);
}

// Minutes can go by until the save. Most pieces hold their templates in the game's list, but one with the mark a752f342
// does not (03E4AE00): then the template can leave and come back as it was
bool StoredPieces::keep(uint32_t character, int place, uint32_t kit)
{
    filled_ = filled_above_ = 0;
    note_.clear();
    why_.clear();
    Definition d;
    Chain up;
    if (!stored(character, place, d)) return false;
    if (get<uint32_t>(d.raw, kId) != kit) return no("place " + std::to_string(place) + " holds another piece now");
    return walk(d, up) && fill(character, place, kit, d, up);
}

bool StoredPieces::fill(uint32_t character, int place, uint32_t kit, const Definition& d, const Chain& up)
{
    const uint64_t at = d.at;
    struct Write { uint64_t at; uint32_t bytes; uint64_t value, was; std::size_t piece; }; // piece: 0 is the place, 1 the template...
    std::vector<Write> writes;
    Definition want = d;
    std::size_t piece = 0;
    const auto put = [&](auto& raw, uint64_t base, uint32_t offset, auto value) {
        using T = decltype(value);
        if (!value || get<T>(raw, offset)) return; // only what is empty, only what the game itself would find
        uint64_t v = 0;
        std::memcpy(&v, &value, sizeof value);
        writes.push_back({base + offset, static_cast<uint32_t>(sizeof value), v, 0, piece});
        std::memcpy(raw.data() + offset, &value, sizeof value);
    };
    put(want.raw, at, kCategory, inherited_top<uint32_t>(up, kCategory));
    put(want.raw, at, kNumber, inherited_top<uint32_t>(up, kNumber));
    put(want.raw, at, kByte, inherited_top<uint8_t>(up, kByte));
    if (!get<uint32_t>(want.raw, kPalette)) for (std::size_t i = 1; i < up.all.size(); ++i) if (const uint32_t palette = get<uint32_t>(up.all[i].raw, kPalette)) {
        // A palette brings its three colours. What the piece itself has there without one is never used by the game, and is
        // mostly 255, 255, 255: "no colour" (03E4ABD6 in the program, and 104 of 106 pieces without a palette in real saves)
        for (uint32_t c = kColours; c < kColours + 3; ++c) if (const uint8_t was = get<uint8_t>(want.raw, c), now = get<uint8_t>(up.all[i].raw, c); was != now) {
            writes.push_back({at + c, 1, now, was, 0});
            want.raw[c] = now;
        }
        put(want.raw, at, kPalette, palette);
        break;
    }
    // A version the place lacks is saved the way the nearest template that has it holds it, zeros and all (027CA870). The eyes
    // 39c2df7a have no version of their own: the shape is in their template, the textures in the template's template. So those
    // zeros are filled in where they are. Nobody sees a difference: whoever asks for this value finds a zero there today, goes
    // on along the same chain and gets the very same one (03E4AB30). The place holds the template, so it is there until the save.
    std::vector<Definition> now_want{want};
    for (std::size_t i = 1; i < up.all.size(); ++i) now_want.push_back(up.all[i]);
    std::set<uint32_t> done;
    for (piece = 0; piece < now_want.size(); ++piece) {
        Definition& in = now_want[piece];
        for (std::size_t i = 0; i < in.versions.size(); ++i) {
            auto& v = in.versions[i];
            const uint64_t base = in.versions_at + i * kVersionSize;
            const uint32_t id = id_of(v);
            if (!done.insert(id).second) continue; // the save already has it from a nearer piece
            for (uint32_t offset : {kTextureA, kTextureB, kMaterial, kShape}) put(v.raw, base, offset, inherited<uint64_t>(up, id, offset, false, piece + 1));
            const uint32_t flags = inherited<uint32_t>(up, id, kFlags, true, piece + 1), own_flags = get<uint32_t>(v.raw, kFlags);
            if (!piece) put(v.raw, base, kFlags, flags); // never in a template: one reader has another rule for flags than drawing has (03E23AB0)
            else if (flags && !own_flags) note_ += (note_.empty() ? "" : "; ") + ("flags in " + hex(id) + " are only in a farther template: " + hex(flags));
            if (flags && own_flags && flags != own_flags) note_ += (note_.empty() ? "" : "; ") + ("flags in " + hex(id) + " are " + hex(own_flags) + ", a template has " + hex(flags) + ": left alone");
            put(v.raw, base, kLayer, inherited<uint32_t>(up, id, kLayer, false, piece + 1));
        }
    }
    for (const Write& w : writes) {
        // The game can empty a place by itself (02F1F6C0). Then its memory is somebody else's: look again, every time
        std::array<uint8_t, kCategory> head{};
        if (!n_.read_memory(at, head.data(), kCategory) || !std::equal(head.begin(), head.end(), d.raw.begin())) return no("the place of " + hex(kit) + " changed while it was filled in");
        if (w.piece) { // and the template: the game's list moves when somebody else's outfit comes or goes
            const Definition& t = up.all[w.piece];
            if (n_.definition(get<uint32_t>(t.raw, kId)) != t.at || !n_.read_memory(t.at, head.data(), kCategory) || !std::equal(head.begin(), head.end(), t.raw.begin())) return no("a template of " + hex(kit) + " moved while it was filled in");
        }
        uint64_t now = 0;
        if (!n_.read_memory(w.at, &now, w.bytes) || now != w.was) return no("a value of " + hex(kit) + " changed before it was filled in");
        if (!n_.write_memory(w.at, &w.value, w.bytes)) return no("a value of " + hex(kit) + " could not be filled in");
        ++filled_;
        filled_above_ += w.piece != 0;
    }
    // everything as planned, and nothing else touched
    Definition got;
    const uint64_t still = place_at(character, place);
    if (still != at) return no(still ? "the stored pieces moved while " + hex(kit) + " was filled in" : why_);
    if (!read(at, kit, got)) return false;
    if (got.raw != now_want[0].raw || !same_versions(got, now_want[0])) return no("the stored " + hex(kit) + " is not what was filled in");
    if (!filled_above_) return true;
    Chain after;
    if (!walk(std::move(got), after)) return false;
    if (after.all.size() != now_want.size()) return no("the templates of " + hex(kit) + " changed while they were filled in");
    for (std::size_t i = 1; i < after.all.size(); ++i) if (after.all[i].raw != now_want[i].raw || !same_versions(after.all[i], now_want[i])) return no("a template of " + hex(kit) + " is not what was filled in");
    return true;
}

swap::Stored StoredPieces::drawn(swap::Kit piece)
{
    using swap::Stored;
    why_.clear();
    PlacesAt where;
    if (n_.memory(where) != Memory::Ready) return Stored::Unknown;
    const uint64_t at = n_.definition(piece.id);
    Definition d;
    if (!at || !read(at, piece.id, d)) return Stored::Unknown;
    if (get<uint32_t>(d.raw, kLink) || fine_as_it_is(piece.id)) return Stored::Unknown; // the game's own copy: a template can bring the rest
    const Version* v = version(d, piece.state);
    if (!v) v = version(d, swap::kBaseState);
    if (!v || !get<uint64_t>(v->raw, kShape)) return Stored::Whole;
    for (uint32_t offset : {kTextureA, kTextureB, kMaterial}) if (!get<uint64_t>(v->raw, offset)) return no("the loaded copy of " + hex(piece.id) + " has a shape and no textures"), Stored::WontShow;
    return Stored::Whole;
}

// What a save made now would hold: the versions in the place, and versions only a template has, as they stand there. The
// save writer adds those in whole and drops the link.
swap::Stored StoredPieces::look(uint32_t character, int place, swap::Kit piece)
{
    using swap::Stored;
    why_.clear();
    PlacesAt where;
    if (const Memory m = n_.memory(where); m != Memory::Ready) return m == Memory::None ? Stored::Unknown : (no("the game's memory can't be read here"), Stored::Unreadable);
    const uint64_t at = place_at(character, place);
    if (!at) return Stored::Unreadable;
    uint32_t id = 0;
    if (!n_.read_memory(at, &id, 4)) return no("place " + std::to_string(place) + " can't be read"), Stored::Unreadable;
    if (id != piece.id) return no("place " + std::to_string(place) + (id ? " holds " + hex(id) : std::string(" is empty"))), Stored::Unknown;
    Definition d;
    if (!read(at, id, d)) return Stored::Unreadable;
    Chain c;
    const bool linked = get<uint32_t>(d.raw, kLink) != 0;
    const bool whole_chain = walk(std::move(d), c);
    std::string chain_trouble = whole_chain ? std::string() : why_;

    struct Kept { const Version* v; std::size_t from; }; // from: 0 the piece itself, 1 its template...
    std::vector<Kept> saved;
    for (std::size_t i = 0; i < c.all.size(); ++i) for (auto& v : c.all[i].versions)
        if (std::none_of(saved.begin(), saved.end(), [&](const Kept& k) { return id_of(*k.v) == id_of(v); })) saved.push_back({&v, i});
    if (saved.empty()) return no(chain_trouble.empty() ? hex(id) + " has no versions" : chain_trouble), Stored::WontShow;
    uint32_t used = piece.state;
    const auto has = [&](uint32_t v) { return std::any_of(saved.begin(), saved.end(), [&](const Kept& k) { return id_of(*k.v) == v; }); };
    if (!has(used)) used = has(swap::kBaseState) ? swap::kBaseState : id_of(*saved.front().v);

    const bool exception = fine_as_it_is(id);
    std::string gaps, broken;
    for (auto [offset, word] : {std::pair{kPalette, "palette"}, std::pair{kCategory, "category"}, std::pair{kNumber, "number"}}) if (!get<uint32_t>(c.all[0].raw, offset) && inherited_top<uint32_t>(c, offset)) gaps += std::string("; ") + word;
    for (const Kept& k : saved) {
        const auto& v = *k.v;
        const uint32_t vid = id_of(v);
        const std::string in = " in " + hex(vid);
        if (!get<uint32_t>(v.raw, kLayer)) gaps += "; layer" + in;
        if (const uint64_t shape = get<uint64_t>(v.raw, kShape); shape && !exception) {
            std::string lost;
            bool would_be_there = false; // something further up has it, and the save would not
            for (auto [offset, word] : {std::pair{kTextureA, "texture 1"}, std::pair{kTextureB, "texture 2"}, std::pair{kMaterial, "material"}}) if (!get<uint64_t>(v.raw, offset)) {
                lost += std::string(lost.empty() ? "" : ", ") + word;
                would_be_there = would_be_there || inherited<uint64_t>(c, vid, offset);
            }
            // With its templates all there and none of them having it, the game draws the piece without it right now too
            if (!lost.empty()) (vid == used && (would_be_there || !whole_chain || !linked) ? broken : gaps) += "; " + lost + in;
        } else if (!shape && inherited<uint64_t>(c, vid, kShape)) (vid == used ? broken : gaps) += "; shape" + in;
        for (std::size_t l = 0; l < std::size(kLists); ++l) {
            if (exact_ && l == kOwn) continue;
            std::vector<uint32_t> mine, theirs;
            bool asked = false;
            for (std::size_t i = k.from + 1; i < c.all.size(); ++i) if (const Version* t = version(c.all[i], vid); t && entries(*t, kLists[l])) {
                if (!entries(v, kLists[l])) { gaps += std::string("; a list (") + kListNames[l] + ")" + in; break; }
                if (l == kExtras || (exact_ && (l == kLinks || l == kMasks || l == kMore))) break;
                if (!std::exchange(asked, true) && !keys(v, l, mine)) { gaps += "; a list can't be compared" + in; break; }
                if (!keys(*t, l, theirs)) { gaps += "; a list can't be compared" + in; break; }
                if (std::any_of(theirs.begin(), theirs.end(), [&](uint32_t x) { return std::find(mine.begin(), mine.end(), x) == mine.end(); })) { gaps += std::string("; a part of a list (") + kListNames[l] + ")" + in; break; }
            }
        }
    }
    if (!whole_chain) gaps += "; " + chain_trouble;
    why_ = broken + gaps;
    if (why_.starts_with("; ")) why_.erase(0, 2);
    return !broken.empty() ? Stored::WontShow : !gaps.empty() ? Stored::Gaps : Stored::Whole;
}

std::string StoredPieces::masks_and_links(uint32_t character, int place)
{
    Definition d;
    const std::string before = why_;
    if (!stored(character, place, d)) { why_ = before; return {}; }
    const bool linked = get<uint32_t>(d.raw, kLink) != 0;
    Chain c;
    const bool whole_chain = walk(std::move(d), c);
    why_ = before;
    std::string s, lost, main;
    std::set<uint32_t> once;
    std::size_t states = 0, with[2]{};
    bool base[2]{};
    constexpr std::size_t asked[2]{kMasks, kLinks};
    for (std::size_t i = 0; i < c.all.size(); ++i) for (auto& v : c.all[i].versions) { // what a save takes: the nearest one that has the version
        if (!once.insert(id_of(v)).second) continue;
        ++states;
        for (std::size_t k = 0; k < 2; ++k) {
            const List l = kLists[asked[k]];
            if (entries(v, l)) { ++with[k]; base[k] = base[k] || id_of(v) == swap::kBaseState; continue; }
            for (std::size_t up = i + 1; up < c.all.size(); ++up) if (const Version* t = version(c.all[up], id_of(v)); t && entries(*t, l)) {
                lost += std::string(lost.empty() ? "" : ", ") + kListNames[asked[k]] + " in " + hex(id_of(v)) + " (0 of " + std::to_string(entries(*t, l)) + ")";
                break;
            }
        }
    }
    for (std::size_t k = 0; k < 2; ++k) s += (k ? ", links in " : "hide masks in ") + std::to_string(with[k]) + " of " + std::to_string(states) + " states";
    if (!lost.empty()) return s + ": NOT COMPLETE, a save loses " + lost;
    if (!whole_chain) return s + ": can't be compared, a template can't be read";
    if (linked) return s + ": complete";
    // It came out of a save, or never had a template. The game has nothing to compare it with
    for (std::size_t k = 0; k < 2; ++k) if (with[k] && !base[k] && once.contains(swap::kBaseState)) main += std::string(main.empty() ? "" : " and ") + kListNames[asked[k]];
    if (main.empty() && base[0] && base[1]) return s + ": the main state has both";
    return s + (main.empty() ? ": no template to compare with" : ": MAYBE NOT COMPLETE, the main state has no " + main + " and others do. If Ace stored it before: take it off, save, start the game again, put it on");
}

std::string StoredPieces::templates(const Chain& c)
{
    std::string s;
    for (std::size_t i = 0; i < c.all.size(); ++i) {
        s += (i ? " > " : "") + hex(get<uint32_t>(c.all[i].raw, kId));
        for (auto& v : c.all[i].versions) {
            s += " [" + hex(id_of(v)) + " ";
            for (auto [offset, letter] : {std::pair{kShape, 's'}, std::pair{kTextureA, 'a'}, std::pair{kTextureB, 'b'}, std::pair{kMaterial, 'm'}}) s += get<uint64_t>(v.raw, offset) ? letter : '-';
            s += get<uint32_t>(v.raw, kLayer) ? "l]" : "-]";
        }
    }
    return s;
}

std::string StoredPieces::fields(uint32_t character, int place)
{
    Definition d;
    if (!stored(character, place, d)) return {};
    std::string s = hex(get<uint32_t>(d.raw, kId)) + " template " + hex(get<uint32_t>(d.raw, kLink)) + " category " + hex(get<uint32_t>(d.raw, kCategory)) + " palette " + hex(get<uint32_t>(d.raw, kPalette));
    // what a save made now would take, and where from
    Chain c;
    const std::string before = why_;
    walk(d, c);
    why_ = before;
    std::set<uint32_t> once;
    for (std::size_t i = 0; i < c.all.size(); ++i) for (auto& v : c.all[i].versions) {
        if (!once.insert(id_of(v)).second) continue;
        s += " | " + hex(id_of(v)) + (i ? " from " + hex(get<uint32_t>(c.all[i].raw, kId)) : "") + ": shape " + hex(get<uint64_t>(v.raw, kShape), 16) + ", textures " + hex(get<uint64_t>(v.raw, kTextureA), 16) + " " + hex(get<uint64_t>(v.raw, kTextureB), 16)
           + ", material " + hex(get<uint64_t>(v.raw, kMaterial), 16) + ", layer " + hex(get<uint32_t>(v.raw, kLayer)) + ", lists";
        for (List l : kLists) s += " " + std::to_string(entries(v, l));
    }
    return s;
}

} // namespace ace::live
