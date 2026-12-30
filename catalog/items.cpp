// Layout of ace-items.bin, all little endian (written by build_items.py):
//   "ACEITEMS", version, file size, CRC-32 of everything after this header, number of sections
//   per section: offset from the start of the file, number of rows. Every section starts at a multiple of 8.
#include "items.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <new>
#include <type_traits>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ace::items {
namespace {
static_assert(std::endian::native == std::endian::little);

constexpr std::uint32_t kVersion = 4, kHeader = 24, kMaxItems = 1u << 17, kMaxFile = 64u << 20, kMaxWords = 16;

enum : std::uint32_t { s_items, s_shown, s_states, s_carriers, s_models, s_outfits, s_kinds, s_tabs, s_labels, s_reasons,
                       s_words, s_word_text, s_posts, s_fold, s_colors, s_access, s_families, s_family_items, s_pool };

struct Row {
    std::uint32_t id, name, states, carriers, slot;
    std::uint16_t carrier_count;
    std::uint8_t state_count, kind, who, fit, label, reason, place, name_from;
    std::uint16_t known; // 1: the states, 2: loaded in the scans, 4: the kind only probably, 8: for a bigger body, 16: for animals
    std::uint32_t family;
    std::uint8_t color, access, known_from, not_listed_for;
};
struct CarrierRow { std::uint16_t model, outfit; };
struct ModelRow { std::uint32_t low, high, name, person; };
struct OutfitRow { std::uint32_t hash, is, name; };
struct KindRow { std::uint32_t name, one, tab, first, count, hidden; };
struct FamilyRow { std::uint32_t first, count; };
struct ReasonRow { std::uint32_t code, text, label; };
struct WordRow { std::uint32_t text, posts, count; };
static_assert(sizeof(Row) == 40 && sizeof(CarrierRow) == 4 && sizeof(ModelRow) == 16 && sizeof(OutfitRow) == 12);
static_assert(sizeof(KindRow) == 24 && sizeof(FamilyRow) == 8 && sizeof(ReasonRow) == 12 && sizeof(WordRow) == 12);

constexpr std::uint32_t kRowSize[] = {40, 4, 4, 4, 16, 12, 24, 4, 4, 12, 12, 1, 1, 2, 4, 4, 8, 4, 1};
constexpr std::uint32_t kFoldFirst = 0xC0, kFoldEnd = 0x180;

template <class T> T load(const std::uint8_t* base, std::uint32_t at, std::uint32_t n = 0) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    T out;
    std::memcpy(&out, base + at + std::size_t{n} * sizeof(T), sizeof(T));
    return out;
}

std::uint32_t crc32(const std::uint8_t* p, std::size_t n) noexcept {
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

// Calls f(place in the order to show, where the word is from) for each entry of one word's list. An entry is the distance to the one before, and two
// bits for the place. False when the list is broken.
template <class F> bool each_post(const std::uint8_t* p, const std::uint8_t* end, std::uint32_t count, std::uint32_t items, F f) noexcept {
    std::uint64_t next = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint64_t step = 0;
        for (int shift = 0;; shift += 7) {
            if (p == end || shift > 28) return false;
            const std::uint8_t b = *p++;
            step |= std::uint64_t{b & 0x7Fu} << shift;
            if (!(b & 0x80)) break;
        }
        next += step >> 2;
        if (next >= items) return false;
        f(static_cast<std::uint32_t>(next), static_cast<std::uint32_t>(step & 3));
        ++next;
    }
    return true;
}

bool is_word(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

// The typed text in the same simple letters as the word list: a-z, 0-9, everything else a space.
struct Typed {
    char text[256];
    std::uint32_t size = 0;
    void put(char c) noexcept { if (size < sizeof text) text[size++] = c; }
};

void fold(std::string_view in, const std::uint8_t* table, Typed& out) noexcept {
    for (std::size_t i = 0; i < in.size();) {
        const auto b = static_cast<std::uint8_t>(in[i++]);
        if (b < 0x80) {
            const char c = b >= 'A' && b <= 'Z' ? static_cast<char>(b + 32) : static_cast<char>(b);
            out.put(is_word(c) ? c : ' ');
            continue;
        }
        const std::uint32_t code = (b & 0xE0) == 0xC0 && i < in.size() ? (b & 0x1Fu) << 6 | (static_cast<std::uint8_t>(in[i]) & 0x3Fu) : 0;
        while (i < in.size() && (static_cast<std::uint8_t>(in[i]) & 0xC0) == 0x80) ++i;
        const std::uint8_t* plain = code >= kFoldFirst && code < kFoldEnd ? table + (code - kFoldFirst) * 2 : nullptr;
        if (!plain || !plain[0]) { out.put(' '); continue; }
        out.put(static_cast<char>(plain[0]));
        if (plain[1]) out.put(static_cast<char>(plain[1]));
    }
}

// Which hit is better: search.py says why, and queries.tsv checks that both do the same. [where the word is from][whole, start, inside]
constexpr std::uint8_t kPoints[4][3] = {{0, 4, 7}, {1, 5, 8}, {3, 6, 9}, {10, 11, 12}}, kNone = 255;
static_assert(kMaxWords * 12 < kNone);

// One letter is wrong, missing, too many, or two have changed places. The first one has to be right.
bool one_wrong(std::string_view a, std::string_view b) noexcept {
    if (a.size() > b.size()) std::swap(a, b);
    if (a.empty() || b.size() - a.size() > 1 || a[0] != b[0]) return false;
    std::size_t n = 0;
    while (n < a.size() && a[n] == b[n]) ++n;
    if (a.size() != b.size()) return a.substr(n) == b.substr(n + 1);
    if (n == a.size()) return false;
    return a.substr(n + 1) == b.substr(n + 1) || (n + 1 < a.size() && a[n] == b[n + 1] && a[n + 1] == b[n] && a.substr(n + 2) == b.substr(n + 2));
}

// 8 hex digits, with or without 0x
bool as_id(std::string_view word, std::uint32_t& id) noexcept {
    if (word.size() == 10 && word.substr(0, 2) == "0x") word.remove_prefix(2);
    if (word.size() != 8) return false;
    id = 0;
    for (const char c : word) {
        if (c > 'f') return false;
        id = id << 4 | static_cast<std::uint32_t>(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    return true;
}
} // namespace

const char* text(Error error) noexcept {
    switch (error) {
    case Error::none: return "ok";
    case Error::no_file: return "ace-items.bin is missing or cannot be read";
    case Error::too_big: return "ace-items.bin is far too big";
    case Error::no_memory: return "not enough memory for the item list";
    case Error::not_an_index: return "ace-items.bin is not an Ace item list";
    case Error::wrong_version: return "ace-items.bin belongs to another version of Ace";
    case Error::damaged: return "ace-items.bin is damaged";
    }
    return "unknown error";
}

Error Index::open(const wchar_t* path) noexcept {
    if (!path) return Error::no_file;
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return Error::no_file;
    LARGE_INTEGER size{};
    Error error = Error::none;
    std::unique_ptr<std::uint8_t[]> bytes;
    if (!GetFileSizeEx(file, &size)) error = Error::no_file;
    else if (size.QuadPart > kMaxFile) error = Error::too_big;
    else if (bytes.reset(new (std::nothrow) std::uint8_t[static_cast<std::size_t>(size.QuadPart) + 1]); !bytes) error = Error::no_memory;
    else {
        DWORD got = 0;
        if (!ReadFile(file, bytes.get(), static_cast<DWORD>(size.QuadPart), &got, nullptr) || got != size.QuadPart) error = Error::no_file;
    }
    CloseHandle(file);
    return error != Error::none ? error : open(bytes.get(), static_cast<std::size_t>(size.QuadPart));
}

Error Index::open(const void* data, std::size_t size) noexcept {
    data_.reset();
    count_ = 0;
    if (!data || size < 8 || std::memcmp(data, "ACEITEMS", 8) != 0) return Error::not_an_index;
    if (size > kMaxFile) return Error::too_big;
    if (size < kHeader + 8 * kSections) return Error::damaged;
    std::unique_ptr<std::uint8_t[]> copy(new (std::nothrow) std::uint8_t[size]);
    if (!copy) return Error::no_memory;
    std::memcpy(copy.get(), data, size);
    const std::uint8_t* d = copy.get();
    if (load<std::uint32_t>(d, 8) != kVersion) return Error::wrong_version;
    if (load<std::uint32_t>(d, 12) != size || load<std::uint32_t>(d, 20) != kSections || load<std::uint32_t>(d, 16) != crc32(d + kHeader, size - kHeader))
        return Error::damaged;
    data_ = std::move(copy);
    if (check(size)) return Error::none;
    data_.reset();
    count_ = 0;
    return Error::damaged;
}

bool Index::check(std::size_t size) noexcept {
    const std::uint8_t* d = data_.get();
    std::uint64_t free_from = kHeader + 8 * kSections;
    for (std::uint32_t s = 0; s < kSections; ++s) {
        section_[s] = {load<std::uint32_t>(d, kHeader + 8 * s), load<std::uint32_t>(d, kHeader + 8 * s + 4)};
        if (section_[s].at % 8 || section_[s].at < free_from) return false;
        free_from = section_[s].at + std::uint64_t{section_[s].count} * kRowSize[s];
        if (free_from > size) return false;
    }
    const auto rows = [&](std::uint32_t s) { return section_[s].count; };
    const auto is_text = [&](std::uint32_t offset) { return offset < rows(s_pool); };
    const std::uint32_t n = rows(s_items);
    if (!n || n > kMaxItems || rows(s_shown) != n || rows(s_tabs) != kTabs || rows(s_labels) != 5 || rows(s_fold) != kFoldEnd - kFoldFirst) return false;
    if (!rows(s_colors) || rows(s_colors) > 256 || rows(s_access) != 4 || !rows(s_families)) return false;
    if (!rows(s_pool) || d[section_[s_pool].at + rows(s_pool) - 1] != 0) return false;     // so every text in the pool ends

    for (const std::uint32_t s : {s_tabs, s_labels, s_colors, s_access})
        for (std::uint32_t i = 0; i < rows(s); ++i)
            if (!is_text(load<std::uint32_t>(d, section_[s].at, i))) return false;
    for (std::uint32_t i = 0; i < rows(s_models); ++i)
        if (const auto r = load<ModelRow>(d, section_[s_models].at, i); !is_text(r.name) || !is_text(r.person)) return false;
    for (std::uint32_t i = 0; i < rows(s_outfits); ++i)
        if (const auto r = load<OutfitRow>(d, section_[s_outfits].at, i); r.is > 2 || !is_text(r.name)) return false;
    for (std::uint32_t i = 0; i < rows(s_reasons); ++i)
        if (const auto r = load<ReasonRow>(d, section_[s_reasons].at, i); r.label > 4 || !is_text(r.code) || !is_text(r.text)) return false;

    std::uint32_t last_id = 0;
    for (std::uint32_t i = 0; i < n; ++i) {
        const auto r = load<Row>(d, section_[s_items].at, i);
        if (r.id <= last_id || !is_text(r.name) || std::uint64_t{r.states} + r.state_count > rows(s_states) || !r.state_count ||
            std::uint64_t{r.carriers} + r.carrier_count > rows(s_carriers) || r.kind >= rows(s_kinds) || r.who > 3 || r.fit > 2 || r.label > 4 ||
            r.reason >= rows(s_reasons) || r.place > 2 || r.name_from > 4 || r.known > 31 || r.family >= rows(s_families) || r.color >= rows(s_colors) || r.access > 3 || r.known_from > 2 || (r.known_from && r.who != 3) || r.not_listed_for > 2 || (r.not_listed_for && r.who != 3) ||
             load<ReasonRow>(d, section_[s_reasons].at, r.reason).label != r.label)
            return false;
        last_id = r.id;
    }
    for (std::uint32_t i = 0; i < rows(s_carriers); ++i)
        if (const auto r = load<CarrierRow>(d, section_[s_carriers].at, i); r.model >= rows(s_models) || r.outfit >= rows(s_outfits)) return false;

    // the families split their list of items without gaps, and a listed item names its family
    std::uint32_t family_first = 0;
    for (std::uint32_t f = 0; f < rows(s_families); ++f) {
        const auto r = load<FamilyRow>(d, section_[s_families].at, f);
        if (r.first != family_first || r.count > rows(s_family_items) - family_first || (f == 0) != (r.count == 0)) return false;
        for (std::uint32_t i = 0; i < r.count; ++i)
            if (const auto item = load<std::uint32_t>(d, section_[s_family_items].at, r.first + i); item >= n || load<Row>(d, section_[s_items].at, item).family != f) return false;
        family_first += r.count;
    }
    if (family_first != rows(s_family_items)) return false;

    // the kinds split the order to show into ranges without gaps, tab by tab
    std::uint32_t first = 0, tab = 0;
    std::unique_ptr<std::uint8_t[]> seen(new (std::nothrow) std::uint8_t[n]());
    if (!seen) return false;
    for (std::uint32_t k = 0; k < rows(s_kinds); ++k) {
        const auto r = load<KindRow>(d, section_[s_kinds].at, k);
        if (!is_text(r.name) || !is_text(r.one) || r.tab < tab || r.tab >= kTabs || r.hidden > 1 || r.first != first || r.count > n - first) return false;
        tab = r.tab;
        first += r.count;
        for (std::uint32_t i = r.first; i < first; ++i) {
            const auto item = load<std::uint32_t>(d, section_[s_shown].at, i);
            if (item >= n || seen[item]++ || load<Row>(d, section_[s_items].at, item).kind != k) return false;
        }
    }
    if (first != n) return false;

    // each word starts after a line feed and ends before the next word's start
    const std::uint32_t words = section_[s_word_text].at, words_size = rows(s_word_text);
    if (!words_size || d[words] != '\n' || d[words + words_size - 1] != '\n') return false;
    std::uint32_t last_text = 0;
    for (std::uint32_t w = 0; w < rows(s_words); ++w) {
        const auto r = load<WordRow>(d, section_[s_words].at, w);
        if (r.text <= last_text || r.text >= words_size || d[words + r.text - 1] != '\n' || r.posts > rows(s_posts)) return false;
        last_text = r.text;
        const std::uint8_t* posts = d + section_[s_posts].at;
        if (!each_post(posts + r.posts, posts + rows(s_posts), r.count, n, [](std::uint32_t, std::uint32_t) {})) return false;
    }
    count_ = n;
    return true;
}

std::string_view Index::text_at(std::uint32_t offset) const noexcept {
    return reinterpret_cast<const char*>(data_.get() + section_[s_pool].at + offset);
}

Item Index::at(std::uint32_t index) const noexcept {
    Item out;
    if (index >= count_) return out;
    const std::uint8_t* d = data_.get();
    const auto r = load<Row>(d, section_[s_items].at, index);
    const auto kind = load<KindRow>(d, section_[s_kinds].at, r.kind);
    const auto reason = load<ReasonRow>(d, section_[s_reasons].at, r.reason);
    out.id = r.id;
    out.slot = r.slot;
    out.name = text_at(r.name);
    out.kind_name = text_at(kind.name);
    out.reason = text_at(reason.code);
    out.reason_text = text_at(reason.text);
    out.label_text = text_at(load<std::uint32_t>(d, section_[s_labels].at, r.label));
    out.kind = r.kind;
    out.who = r.who;
    out.tab = static_cast<Tab>(kind.tab);
    out.label = static_cast<Label>(r.label);
    out.place = static_cast<Place>(r.place);
    out.fit = static_cast<Fit>(r.fit);
    out.name_from = static_cast<NameFrom>(r.name_from);
    out.states_known = (r.known & 1) != 0;
    out.loaded = (r.known & 2) != 0;
    out.states = reinterpret_cast<const std::uint32_t*>(d + section_[s_states].at) + r.states;     // sections start at multiples of 8
    out.state_count = r.state_count;
    out.carrier_count = r.carrier_count;
    out.family = r.family;
    out.color = text_at(load<std::uint32_t>(d, section_[s_colors].at, r.color));
    out.access_text = text_at(load<std::uint32_t>(d, section_[s_access].at, r.access));
    out.color_no = r.color;
    out.access = static_cast<Access>(r.access);
    out.probably = (r.known & 4) != 0;
    out.big_body = (r.known & 8) != 0;
    out.animal = (r.known & 16) != 0;
    out.known_from = r.known_from;
    out.not_listed_for = r.not_listed_for;
    return out;
}

std::int64_t Index::find(std::uint32_t id) const noexcept {
    const std::int64_t at = row(id);
    const std::uint32_t from = at < 0 ? made_from(id) : 0;
    return from ? row(from) : at;
}

std::int64_t Index::row(std::uint32_t id) const noexcept {
    std::uint32_t low = 0, high = count_;
    while (low < high) {
        const std::uint32_t mid = low + (high - low) / 2;
        const auto here = load<std::uint32_t>(data_.get(), section_[s_items].at + mid * std::uint32_t{sizeof(Row)});
        if (here == id) return mid;
        if (here < id) low = mid + 1;
        else high = mid;
    }
    return -1;
}

Carrier Index::carrier(std::uint32_t index, std::uint32_t n) const noexcept {
    Carrier out;
    if (index >= count_) return out;
    const std::uint8_t* d = data_.get();
    const auto r = load<Row>(d, section_[s_items].at, index);
    if (n >= r.carrier_count) return out;
    const auto c = load<CarrierRow>(d, section_[s_carriers].at, r.carriers + n);
    const auto m = load<ModelRow>(d, section_[s_models].at, c.model);
    const auto o = load<OutfitRow>(d, section_[s_outfits].at, c.outfit);
    out.model = std::uint64_t{m.high} << 32 | m.low;
    out.model_name = text_at(m.name);
    out.person = text_at(m.person);
    out.outfit = o.hash;
    out.outfit_is = static_cast<OutfitIs>(o.is);
    out.outfit_name = text_at(o.name);
    return out;
}

std::uint32_t Index::kind_count() const noexcept { return ready() ? section_[s_kinds].count : 0; }

Kind Index::kind(std::uint32_t n) const noexcept {
    if (n >= kind_count()) return {};
    const auto r = load<KindRow>(data_.get(), section_[s_kinds].at, n);
    return {text_at(r.name), text_at(r.one), static_cast<Tab>(r.tab), r.count, r.hidden != 0};
}

std::uint32_t Index::color_count() const noexcept { return ready() ? section_[s_colors].count : 0; }

std::string_view Index::color(std::uint32_t n) const noexcept {
    return n < color_count() ? text_at(load<std::uint32_t>(data_.get(), section_[s_colors].at, n)) : std::string_view{};
}

std::uint32_t Index::family_size(std::uint32_t family) const noexcept {
    return ready() && family < section_[s_families].count ? load<FamilyRow>(data_.get(), section_[s_families].at, family).count : 0;
}

std::int64_t Index::family_member(std::uint32_t family, std::uint32_t n) const noexcept {
    if (n >= family_size(family)) return -1;
    return load<std::uint32_t>(data_.get(), section_[s_family_items].at, load<FamilyRow>(data_.get(), section_[s_families].at, family).first + n);
}

std::string_view Index::tab_name(Tab tab) const noexcept {
    const auto n = static_cast<std::uint32_t>(tab);
    return ready() && n < kTabs ? text_at(load<std::uint32_t>(data_.get(), section_[s_tabs].at, n)) : std::string_view{};
}

std::uint32_t Index::search(const Query& query, std::uint32_t* out, std::uint32_t room, std::uint32_t skip) const noexcept {
    if (!ready()) return 0;
    const std::uint8_t* d = data_.get();

    // the kind and the tab are one range of the order to show. A hidden kind in it is skipped below
    bool skip_kind[256] = {};
    std::uint32_t begin = count_, end = 0;
    for (std::uint32_t k = 0; k < kind_count(); ++k) {
        const auto r = load<KindRow>(d, section_[s_kinds].at, k);
        if (k < 256) skip_kind[k] = r.hidden && !query.hidden;
        if (!r.count || (r.hidden && !query.hidden) || (query.kind >= 0 && static_cast<std::uint32_t>(query.kind) != k) || (query.tab >= 0 && static_cast<std::uint32_t>(query.tab) != r.tab)) continue;
        if (r.first < begin) begin = r.first;
        end = r.first + r.count;
    }

    Typed typed;
    fold(query.words, d + section_[s_fold].at, typed);
    std::string_view words[kMaxWords];
    std::uint32_t word_count = 0;
    for (std::uint32_t i = 0; i < typed.size && word_count < kMaxWords;) {
        if (typed.text[i] == ' ') { ++i; continue; }
        std::uint32_t stop = i;
        while (stop < typed.size && typed.text[stop] != ' ') ++stop;
        words[word_count++] = {typed.text + i, stop - i};
        i = stop;
    }
    if (!word_count)
        for (const char c : query.words)
            if (c != ' ' && (c < '\t' || c > '\r')) return 0;     // something was typed, but nothing in it can be searched for

    // for every place in the order to show: the points of all words so far, of one word, and of all with one more. kNone: it does not fit
    std::unique_ptr<std::uint8_t[]> room_for(new (std::nothrow) std::uint8_t[std::size_t{count_} * 3]);
    if (!room_for) return 0;
    std::uint8_t *all = room_for.get(), *one = all + count_, *more = one + count_;
    const auto start_over = [&] {
        std::memset(all, kNone, count_);
        for (std::uint32_t n = begin; n < end; ++n) {
            const auto r = load<Row>(d, section_[s_items].at, load<std::uint32_t>(d, section_[s_shown].at, n));
            if (!((query.who && r.who && !(r.who & query.who)) || (query.label >= 0 && static_cast<std::uint32_t>(query.label) != r.label) || skip_kind[r.kind] ||
                  (query.color >= 0 && static_cast<std::uint32_t>(query.color) != r.color) || (query.access && !(query.access >> r.access & 1)))) all[n] = 0;
        }
    };
    const std::string_view list(reinterpret_cast<const char*>(d + section_[s_word_text].at), section_[s_word_text].count);
    const auto look_up = [&](std::string_view word) { // fills `one`; false when nothing has the word at all
        bool any = false;
        std::memset(one, kNone, count_);
        std::uint32_t w = 0;
        for (std::size_t hit = list.find(word); hit != std::string_view::npos;) {
            // the word of the list that holds the hit: the last one that starts at or before it
            std::uint32_t high = section_[s_words].count;
            while (high - w > 1) {
                const std::uint32_t mid = w + (high - w) / 2;
                (load<WordRow>(d, section_[s_words].at, mid).text <= hit ? w : high) = mid;
            }
            const auto r = load<WordRow>(d, section_[s_words].at, w);
            const std::size_t next = list.find('\n', hit);
            const std::string_view rest = list.substr(hit + word.size(), next - hit - word.size());
            const int how = hit != r.text ? 2 : rest.empty() || rest == "s" || rest == "es" ? 0 : 1;
            const std::uint8_t* posts = d + section_[s_posts].at;
            if (!query.whole || !how) each_post(posts + r.posts, posts + section_[s_posts].count, r.count, count_, [&](std::uint32_t n, std::uint32_t from) { one[n] = (std::min)(one[n], kPoints[from][how]); });
            any = true;
            hit = next == std::string_view::npos ? next : list.find(word, next);
        }
        if (std::uint32_t id = 0; as_id(word, id))
            if (const std::int64_t at = find(id); at >= 0)
                for (std::uint32_t n = 0; n < count_; ++n)
                    if (load<std::uint32_t>(d, section_[s_shown].at, n) == static_cast<std::uint32_t>(at)) { one[n] = 0; any = true; break; }
        return any;
    };
    const auto nearly = [&](std::string_view word) { // the same for the words of the list with one other letter
        for (std::uint32_t w = 0; w < section_[s_words].count; ++w) {
            const auto r = load<WordRow>(d, section_[s_words].at, w);
            if (!one_wrong(word, list.substr(r.text, list.find('\n', r.text) - r.text))) continue;
            const std::uint8_t* posts = d + section_[s_posts].at;
            each_post(posts + r.posts, posts + section_[s_posts].count, r.count, count_, [&](std::uint32_t n, std::uint32_t from) { one[n] = (std::min)(one[n], kPoints[from][1]); });
        }
    };
    const auto add = [&](std::string_view word, bool wrong) { // fills `more`; false when no piece is left
        const bool known = look_up(word) || (word.size() > 3 && word.back() == 's' && look_up(word.substr(0, word.size() - 1))); // "heels" also finds "heel", when nothing has "heels"
        if (!known && wrong && word.size() > 3 && word.find_first_of("0123456789") == std::string_view::npos) nearly(word);
        bool any = false;
        for (std::uint32_t n = 0; n < count_; ++n) {
            more[n] = all[n] == kNone || one[n] == kNone ? kNone : static_cast<std::uint8_t>(all[n] + one[n]);
            any = any || more[n] != kNone;
        }
        return any;
    };
    bool found = false;
    for (int wrong = 0; wrong <= (query.closest && word_count ? 1 : 0) && !found; ++wrong) {
        start_over();
        found = true;
        for (std::uint32_t w = 0; w < word_count && found; ++w) {
            found = add(words[w], wrong != 0);
            std::swap(all, more);
        }
    }
    if (!found && query.closest && word_count > 1) { // the last word names the thing ("belly piercing"), so it goes first
        start_over();
        for (std::uint32_t w = word_count; w-- > 0;)
            if (add(words[w], true)) { std::swap(all, more); found = true; }
    }
    if (!found) return 0;

    // the fewest points first, then what Ace can bring in, then the order to show. Without words that is the order to show alone
    std::uint32_t before[2 * kNone + 1] = {};
    const auto key = [&](std::uint32_t n, std::uint32_t item) { return word_count ? all[n] * 2u + (load<Row>(d, section_[s_items].at, item).access > 1) : 0u; };
    for (std::uint32_t n = begin; n < end; ++n)
        if (all[n] != kNone) ++before[key(n, load<std::uint32_t>(d, section_[s_shown].at, n)) + 1];
    for (std::uint32_t k = 1; k <= 2 * kNone; ++k) before[k] += before[k - 1];
    const std::uint32_t total = before[2 * kNone];
    if (out)
        for (std::uint32_t n = begin; n < end; ++n) {
            if (all[n] == kNone) continue;
            const auto item = load<std::uint32_t>(d, section_[s_shown].at, n);
            if (const std::uint32_t place = before[key(n, item)]++; place >= skip && place - skip < room) out[place - skip] = item;
        }
    return total;
}

} // namespace ace::items
