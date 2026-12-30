// Reads ace-hash.bin, made by tools/make_hash_tables.py. All little endian:
//   "ACEHASHT", version, file size, CRC-32 of everything after this header, number of sections
//   per section: offset from the start of the file, number of rows. Every section starts at a multiple of 8.
// open() checks every number in it once, so nothing read later can point outside the file.
#include "internal.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>

namespace ace::hash {
namespace {
static_assert(std::endian::native == std::endian::little);
constexpr std::uint32_t kVersion = 1, kHeader = 24, kMaxFile = 32u << 20, kMaxRows = 1u << 18, kPickSlots = 18, kNone = 255;
constexpr std::uint32_t kPubicColour = 0xceaa17c8, kScalpColour = 0x83bc550a;
enum : std::uint32_t { s_rows, s_lists, s_states, s_wheres, s_codes, s_slots, s_areas, s_piercings, s_parts, s_whats, s_pool };
struct ListRow { std::uint32_t first, count; };
struct WhereRow { std::uint32_t category, label, slot; std::uint8_t part, layer; std::uint16_t spot; }; // layer: 0 no layer row, else the Part, + 128 = many. spot: of a layer row, swap::Group
struct SlotRow { std::uint32_t id, name; std::uint8_t area, pick; std::uint16_t pad; };
struct PiercingRow { std::uint32_t state, name; };
constexpr std::uint32_t kRowSize[] = {24, 8, 4, 16, 4, 12, 4, 8, 4, 4, 1};
static_assert(sizeof(ListRow) == 8 && sizeof(WhereRow) == 16 && sizeof(SlotRow) == 12 && sizeof(PiercingRow) == 8);

template <class T> T load(const std::uint8_t* d, std::uint32_t at, std::uint32_t n = 0) noexcept
{
    static_assert(std::is_trivially_copyable_v<T>);
    T out;
    std::memcpy(&out, d + at + std::size_t{n} * sizeof(T), sizeof(T));
    return out;
}
std::uint32_t crc32(const std::uint8_t* p, std::size_t n) noexcept
{
    std::uint32_t table[256];
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
        table[i] = c;
    }
    std::uint32_t c = ~0u;
    for (std::size_t i = 0; i < n; ++i) c = c >> 8 ^ table[(c ^ p[i]) & 0xFF];
    return ~c;
}
int at(Who who) noexcept { return who == Who::Jason ? 1 : 0; }
} // namespace

struct Table::Row {
    enum : std::uint16_t { Known = 1, Cache = 2, FixedSlot = 4, Clothing = 8, Child = 16, Head = 32, Own = 128, For = 512, Body = 2048, Bare = 8192 }; // from Head to Body: Lucia, the next bit Jason
    std::uint32_t id = 0, name = 0;
    std::uint16_t list = 0, where = 0, parts = 0, flags = 0;
    std::uint8_t what = 0, slot = 0, area = 0, groups = 0, fits[2] = {};
    std::uint16_t layer = 0; // a row of s_wheres too
    bool has(int flag) const noexcept { return (flags & flag) != 0; }
    bool has(int flag, Who who) const noexcept { return (flags & flag << at(who)) != 0; }
};

const char* text(FileError error) noexcept
{
    switch (error) {
    case FileError::None: return "ok";
    case FileError::NoFile: return "ace-hash.bin is missing or cannot be read";
    case FileError::TooBig: return "ace-hash.bin is far too big";
    case FileError::NoMemory: return "not enough memory for the hash list";
    case FileError::NotATable: return "ace-hash.bin is not an Ace hash list";
    case FileError::WrongVersion: return "ace-hash.bin belongs to another version of Ace";
    case FileError::Damaged: return "ace-hash.bin is damaged";
    }
    return "unknown error";
}

FileError Table::open(const wchar_t* path) noexcept
{
    data_.reset();
    for (auto& s : section_) s = {};
    std::FILE* f = nullptr;
    if (!path || _wfopen_s(&f, path, L"rb") != 0 || !f) return FileError::NoFile;
    FileError error = FileError::None;
    std::unique_ptr<std::uint8_t[]> bytes;
    long size = -1;
    if (std::fseek(f, 0, SEEK_END) != 0 || (size = std::ftell(f)) < 0 || std::fseek(f, 0, SEEK_SET) != 0) error = FileError::NoFile;
    else if (static_cast<unsigned long>(size) > kMaxFile) error = FileError::TooBig;
    else if (bytes.reset(new (std::nothrow) std::uint8_t[static_cast<std::size_t>(size) + 1]); !bytes) error = FileError::NoMemory;
    else if (std::fread(bytes.get(), 1, static_cast<std::size_t>(size), f) != static_cast<std::size_t>(size)) error = FileError::NoFile;
    std::fclose(f);
    return error != FileError::None ? error : open(bytes.get(), static_cast<std::size_t>(size));
}

FileError Table::open(const void* data, std::size_t size) noexcept
{
    data_.reset();
    for (auto& s : section_) s = {};
    if (!data || size < 8 || std::memcmp(data, "ACEHASHT", 8) != 0) return FileError::NotATable;
    if (size > kMaxFile) return FileError::TooBig;
    if (size < kHeader + 8 * kSections) return FileError::Damaged;
    std::unique_ptr<std::uint8_t[]> copy(new (std::nothrow) std::uint8_t[size]);
    if (!copy) return FileError::NoMemory;
    std::memcpy(copy.get(), data, size);
    const std::uint8_t* d = copy.get();
    if (load<std::uint32_t>(d, 8) != kVersion) return FileError::WrongVersion;
    if (load<std::uint32_t>(d, 12) != size || load<std::uint32_t>(d, 20) != kSections || load<std::uint32_t>(d, 16) != crc32(d + kHeader, size - kHeader))
        return FileError::Damaged;
    data_ = std::move(copy);
    if (check_file(size)) return FileError::None;
    data_.reset();
    for (auto& s : section_) s = {};
    return FileError::Damaged;
}

bool Table::check_file(std::size_t size) noexcept
{
    static_assert(sizeof(Row) == 24);
    const std::uint8_t* d = data_.get();
    std::uint64_t free_from = kHeader + 8 * kSections;
    for (std::uint32_t s = 0; s < kSections; ++s) {
        section_[s] = {load<std::uint32_t>(d, kHeader + 8 * s), load<std::uint32_t>(d, kHeader + 8 * s + 4)};
        if (section_[s].at % 8 || section_[s].at < free_from) return false;
        free_from = section_[s].at + std::uint64_t{section_[s].count} * kRowSize[s];
        if (free_from > size) return false;
    }
    const auto n = [&](std::uint32_t s) { return section_[s].count; };
    const auto is_text = [&](std::uint32_t offset) { return offset < n(s_pool); };
    if (!n(s_rows) || n(s_rows) > kMaxRows || !n(s_lists) || !n(s_wheres) || n(s_slots) <= kPickSlots || n(s_slots) > 32 || !n(s_areas) || !n(s_piercings)) return false;
    if (n(s_parts) != static_cast<std::uint32_t>(Part::None) || n(s_whats) != static_cast<std::uint32_t>(What::Item) + 1) return false;
    if (!n(s_pool) || d[section_[s_pool].at] != 0 || d[section_[s_pool].at + n(s_pool) - 1] != 0) return false; // so every text ends

    for (const std::uint32_t s : {s_parts, s_whats})
        for (std::uint32_t i = 0; i < n(s); ++i) if (!is_text(load<std::uint32_t>(d, section_[s].at, i))) return false;
    for (std::uint32_t i = 0; i < n(s_lists); ++i)
        if (const auto r = load<ListRow>(d, section_[s_lists].at, i); std::uint64_t{r.first} + r.count > n(s_states)) return false;
    for (std::uint32_t i = 0; i < n(s_wheres); ++i)
        if (const auto r = load<WhereRow>(d, section_[s_wheres].at, i); !is_text(r.label) || (r.part != kNone && r.part >= n(s_parts)) || (r.layer && !is_layer(static_cast<Part>(r.layer & 127))) || r.spot > static_cast<int>(swap::Group::Body)) return false;
    for (std::uint32_t i = 1; i < n(s_codes); ++i)
        if (load<std::uint32_t>(d, section_[s_codes].at, i - 1) >= load<std::uint32_t>(d, section_[s_codes].at, i)) return false;
    for (std::uint32_t i = 0; i < n(s_slots); ++i)
        if (const auto r = load<SlotRow>(d, section_[s_slots].at, i); !is_text(r.name) || r.area >= n(s_areas) || (r.id == 0) != (i == 0) || (r.pick != 0) != (i >= 1 && i <= kPickSlots)) return false;
    for (std::uint32_t i = 0; i < n(s_piercings); ++i)
        if (!is_text(load<PiercingRow>(d, section_[s_piercings].at, i).name)) return false;
    std::uint32_t last = 0;
    for (std::uint32_t i = 0; i < n(s_rows); ++i) {
        const auto r = load<Row>(d, section_[s_rows].at, i);
        if (r.id <= last || !is_text(r.name) || r.list >= n(s_lists) || r.where >= n(s_wheres) || r.layer >= n(s_wheres) || r.parts >> n(s_parts) || r.what >= n(s_whats) ||
            r.slot >= n(s_slots) || r.area >= n(s_areas) || (r.groups & 15) > 3 || r.groups >> 4 > 3) return false;
        last = r.id;
    }
    return true;
}

std::string_view Table::text_at(std::uint32_t offset) const noexcept { return reinterpret_cast<const char*>(data_.get() + section_[s_pool].at + offset); }
std::uint32_t Table::id_at(std::uint32_t n) const noexcept { return n < size() ? load<Row>(data_.get(), section_[s_rows].at, n).id : 0; }

Table::Row Table::row(std::uint32_t kit) const noexcept
{
    Row r = listed(kit);
    if (r.id || !made_from_ || !kit) return r;
    if (const std::uint32_t from = made_from_(made_of_, kit)) r = listed(from);
    r.flags = static_cast<std::uint16_t>(r.flags & ~(Row::Own | Row::Own << 1)); // the game does not have it ready for its owner, as it has the original
    return r;
}
Table::Row Table::listed(std::uint32_t kit) const noexcept
{
    std::uint32_t low = 0, high = size();
    while (low < high) {
        const std::uint32_t mid = low + (high - low) / 2, id = id_at(mid);
        if (id == kit) return load<Row>(data_.get(), section_[s_rows].at, mid);
        if (id < kit) low = mid + 1; else high = mid;
    }
    return {};
}

Known Table::known(Who who, std::uint32_t kit) const noexcept
{
    const Row r = row(kit);
    Known k;
    k.known = r.has(Row::Known);
    k.parts = static_cast<std::uint16_t>(who == Who::Lucia ? r.parts & ~bit(Part::Beard) : r.parts);
    k.what = static_cast<What>(r.what);
    k.body = static_cast<std::uint8_t>((r.has(Row::Body, Who::Lucia) ? 1 : 0) | (r.has(Row::Body, Who::Jason) ? 2 : 0));
    return k;
}
Verdict Table::verdict(Who who, Part part, std::uint32_t kit) const noexcept
{
    const Known k = known(who, kit);
    if (is_layer(part)) return k.body == (who == Who::Lucia ? 2 : 1) ? Verdict::OtherBody : Verdict::Ok;
    if (!k.known) return Verdict::Unknown;
    if (part >= Part::None || !(k.parts & bit(part))) return Verdict::WrongPart;
    return k.body == (who == Who::Lucia ? 2 : 1) ? Verdict::OtherBody : Verdict::Ok;
}
std::string_view Table::name(std::uint32_t kit) const noexcept { return ready() ? text_at(row(kit).name) : std::string_view{}; }
std::span<const std::uint32_t> Table::versions(std::uint32_t kit) const noexcept
{
    if (!ready()) return {};
    const auto l = load<ListRow>(data_.get(), section_[s_lists].at, row(kit).list);
    return {reinterpret_cast<const std::uint32_t*>(data_.get() + section_[s_states].at) + l.first, l.count}; // sections start at multiples of 8
}
std::string_view Table::version_name(std::uint32_t kit, std::uint32_t state) const noexcept
{
    if (kit == kBodyPiercings) for (std::uint32_t i = 0; i < piercing_count(); ++i) if (piercing(i).state == state) return piercing(i).name;
    return {};
}
bool Table::is_version(std::uint32_t kit) const noexcept
{
    std::uint32_t low = 0, high = section_[s_codes].count;
    while (low < high) {
        const std::uint32_t mid = low + (high - low) / 2, id = load<std::uint32_t>(data_.get(), section_[s_codes].at, mid);
        if (id == kit) return true;
        if (id < kit) low = mid + 1; else high = mid;
    }
    return false;
}
Where Table::where(std::uint32_t kit) const noexcept
{
    const Row r = row(kit);
    if (!r.where) return {};
    const auto w = load<WhereRow>(data_.get(), section_[s_wheres].at, r.where);
    return {true, w.category, text_at(w.label), w.part == kNone ? Part::None : static_cast<Part>(w.part), w.slot};
}
namespace {
Layer as_layer(const WhereRow& w) noexcept { return w.layer ? Layer{w.category, static_cast<Part>(w.layer & 127), (w.layer & 128) != 0, static_cast<swap::Group>(w.spot)} : Layer{}; }
}
Layer Table::layer(std::uint32_t kit) const noexcept
{
    const Row r = row(kit);
    return r.layer ? as_layer(load<WhereRow>(data_.get(), section_[s_wheres].at, r.layer)) : Layer{};
}
Layer Table::layer_named(std::uint32_t category) const noexcept
{
    if (category) for (std::uint32_t i = 1; i < section_[s_wheres].count; ++i)
        if (const auto w = load<WhereRow>(data_.get(), section_[s_wheres].at, i); w.layer && w.category == category) return as_layer(w);
    return {};
}
std::uint32_t Table::slot_index(std::uint32_t id) const noexcept
{
    if (id) for (std::uint32_t i = 1; i < section_[s_slots].count; ++i) if (load<SlotRow>(data_.get(), section_[s_slots].at, i).id == id) return i;
    return 0;
}
std::uint32_t Table::piece_slot(std::uint32_t kit, std::uint32_t slot) const noexcept
{
    if (!ready()) return 0;
    if (const Row r = row(kit); r.has(Row::FixedSlot)) return load<SlotRow>(data_.get(), section_[s_slots].at, r.slot).id;
    const std::uint32_t i = slot_index(slot);
    return i && i <= kPickSlots ? slot : 0;
}
bool Table::has_drawing_data(std::uint32_t kit) const noexcept { return row(kit).has(Row::Cache); }
bool Table::is_child(std::uint32_t kit) const noexcept { return row(kit).has(Row::Child); }
bool Table::is_bare(Who who, std::uint32_t kit) const noexcept
{
    const Row r = row(kit);
    // the color of pubic hair too: the older lists call it a hair color, and it would take the place of the character's own
    return (r.has(Row::Bare) || layer(kit).id == kPubicColour) && !r.has(Row::Own, who);
}
bool Table::is_own(Who who, std::uint32_t kit) const noexcept { return row(kit).has(Row::Own, who); }
bool Table::is_head(Who who, std::uint32_t kit) const noexcept { return row(kit).has(Row::Head, who); }
bool Table::fits(Who who, std::uint32_t kit, Part part) const noexcept
{
    if (part >= Part::Piece || !(row(kit).fits[at(who)] & bit(part))) return false;
    // The older lists call the colors of armpits, legs, brows and beards a hair color as well. The game has a layer for each of them
    if (part == Part::HairColour) if (const Layer l = layer(kit); l.id && l.id != kScalpColour) return false;
    return true;
}
swap::Group Table::group(Who who, std::uint32_t kit) const noexcept { return static_cast<swap::Group>(row(kit).groups >> 4 * at(who) & 15); }

std::uint32_t Table::slot_count() const noexcept { return ready() ? kPickSlots : 0; }
Slot Table::slot(std::uint32_t n) const noexcept
{
    if (n >= slot_count()) return {0, {}};
    const auto s = load<SlotRow>(data_.get(), section_[s_slots].at, n + 1);
    return {s.id, text_at(s.name)};
}
std::string_view Table::slot_name(std::uint32_t id) const noexcept
{
    const std::uint32_t i = slot_index(id);
    return i ? text_at(load<SlotRow>(data_.get(), section_[s_slots].at, i).name) : std::string_view{};
}
std::string_view Table::part_name(Part p) const noexcept { return ready() && p < Part::None ? text_at(load<std::uint32_t>(data_.get(), section_[s_parts].at, static_cast<std::uint32_t>(p))) : std::string_view{}; }
std::string_view Table::what_name(What w) const noexcept { return ready() && w <= What::Item ? text_at(load<std::uint32_t>(data_.get(), section_[s_whats].at, static_cast<std::uint32_t>(w))) : std::string_view{}; }
std::uint32_t Table::piercing_count() const noexcept { return section_[s_piercings].count; }
Version Table::piercing(std::uint32_t n) const noexcept
{
    if (n >= piercing_count()) return {0, {}};
    const auto p = load<PiercingRow>(data_.get(), section_[s_piercings].at, n);
    return {p.state, text_at(p.name)};
}

std::uint32_t Table::item_slot(Who who, std::uint32_t kit) const noexcept
{
    const Row r = row(kit);
    return r.slot && r.has(Row::For, who) ? load<SlotRow>(data_.get(), section_[s_slots].at, r.slot).id : 0;
}
bool Table::is_clothing(Who who, std::uint32_t kit) const noexcept { const Row r = row(kit); return r.has(Row::Clothing) && r.has(Row::For, who); }
bool Table::clears(const Entry& e, std::uint32_t slot) const noexcept
{
    const std::uint32_t s = slot_index(slot);
    if (!s || e.part != Part::Piece) return false;
    const Row r = row(e.kit);
    if (!r.has(Row::Cache)) return false; // one the game may not draw uncovers nothing
    const std::uint32_t on = e.slot ? slot_index(e.slot) : r.has(Row::FixedSlot) ? r.slot : 0;
    std::uint32_t area = load<SlotRow>(data_.get(), section_[s_slots].at, on).area;
    if (!area) area = r.area;
    return load<std::uint32_t>(data_.get(), section_[s_areas].at, area) >> s & 1;
}

// ---- the answer for the page ------------------------------------------------------------------------------------------
Check Table::check(Who who, Part part, std::string_view typed, std::uint32_t slot) const noexcept
{
    Check c;
    if (!ready() || (part != Part::None && !offered(who, part))) { c.verdict = Verdict::BadRequest; return c; }
    Parsed p = parse_line(typed);
    if (!p.hash) p = parse(typed);
    if (!p.hash) return c;
    c.hash = p.hash; c.how = p.how; c.line_state = p.state;
    c.known = known(who, p.hash);
    c.where = where(p.hash);
    c.child = is_child(p.hash);
    c.bare = is_bare(who, p.hash);
    if (c.where.part != Part::None && offered(who, c.where.part)) { c.go_part = c.where.part; c.go_slot = c.where.part == Part::Piece ? c.where.slot : 0; }
    if (part == Part::None) { // pick it: where the game puts it, unless the item list says something else
        if (c.go_part != Part::None && (!c.known.known || c.known.parts & bit(c.go_part))) { part = c.go_part; slot = c.go_slot; }
        else for (int i = 0; i < static_cast<int>(Part::None) && part == Part::None; ++i) if (c.known.parts >> i & 1) part = static_cast<Part>(i);
    }
    c.part = part;
    c.verdict = verdict(who, part, p.hash);
    c.name = name(p.hash);
    c.drawing_data = has_drawing_data(p.hash);
    c.worn = goes_on_worn(who, part);
    c.versions = versions(p.hash);
    c.version_code = c.verdict == Verdict::Unknown && is_version(p.hash);
    if (part == Part::Piece) c.slot = piece_slot(p.hash, slot);
    return c;
}

bool offered(Who who, Part part) noexcept { return (part < Part::None || is_layer(part)) && (part != Part::Beard || who == Who::Jason); }
bool goes_on_worn(Who who, Part part) noexcept
{
    switch (part) {
    case Part::Head: case Part::Hair: case Part::Overlay: case Part::Tattoo: case Part::Piece: return true;
    case Part::Brows: case Part::Beard: return who == Who::Jason;
    default: return is_layer(part);
    }
}

} // namespace ace::hash
