// Ace share codes: cars. See cars.hpp. Mirrors SaveGarage's engine/vehicleshare.py and engine/sharecode2.py.
#include "cars.hpp"

#include <charconv>

#include "outfits.hpp"                                  // the JSON reader

namespace ace::codes {
namespace {

#include "generated/car_builds.inc"
#include "generated/car_names.inc"
#include "generated/car_tables.inc"
#include "generated/outfit_digits.inc"

constexpr CarTables kTables{
    {car_models_values, car_models_order},
    {car_presets_values, car_presets_order},
    {car_words_values, car_words_order},
    {car_items_values, car_items_order},
    car_suffixes,
    car_rowitem_words,
    car_rowitem_items,
    car_rowitem_suffixes,
    car_rowitem_order,
    car_sets,
};
constexpr RefTable kNames{car_names_values, car_names_order};
constexpr std::uint32_t kNameCount = std::size(car_names_values);
constexpr std::string_view kPlateLetters = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::uint32_t kNoWord = 0xffffffff;

static_assert(kNameCount < 128 && car_sgv1_items <= 1u << 13 && car_sgv1_suffixes <= 1u << 7);

// Runs a function that may run out of memory and turns that into an error.
template <class F>
auto guarded(F&& work) noexcept -> decltype(work()) {
    try {
        return work();
    } catch (...) {
        return Error::no_memory;
    }
}

template <class Range, class T>
bool contains(const Range& range, const T& value) noexcept {
    return std::find(std::begin(range), std::end(range), value) != std::end(range);
}

// Whether a value is in the list twice.
bool has_repeat(std::vector<std::uint32_t> values) noexcept {
    std::sort(values.begin(), values.end());
    return std::adjacent_find(values.begin(), values.end()) != values.end();
}

// Bits for a place among `count`.
constexpr unsigned place_width(std::size_t count) noexcept {
    return count == 0 ? 0 : static_cast<unsigned>(std::bit_width(count - 1));
}
constexpr std::size_t gamma_bits(std::size_t n) noexcept { return 2 * static_cast<std::size_t>(std::bit_width(n + 1)) - 1; }

// ---------------------------------------------------------------- models and their builds
// A model's place in car_models_values, or nothing.
std::optional<std::uint32_t> find_model(std::uint32_t model) noexcept {
    return kTables.models.find(model, static_cast<std::uint32_t>(kTables.models.values.size()));
}
bool has_police_spec(std::uint32_t model) noexcept { return contains(car_police_models, model); }

// The slot of each suffix on a model: joaat("slotid_vmod_<model>_base_<suffix>"). Empty for a model without a name.
std::vector<std::uint32_t> mod_slots(std::uint32_t model_place, std::span<const std::string_view> suffixes) {
    std::vector<std::uint32_t> slots;
    const std::uint32_t start = car_model_slots[model_place];
    if (start == 0) return slots;
    for (const std::string_view suffix : suffixes) {
        std::uint32_t h = start;
        for (const char c : suffix) {
            h += static_cast<unsigned char>(c);
            h += h << 10;
            h ^= h >> 6;
        }
        h += h << 3;
        h ^= h >> 11;
        slots.push_back(h + (h << 15));
    }
    return slots;
}

// How a code writes the words: as a list, or as the changes from a build SaveGarage has.
enum BuildKind : std::uint32_t { kList = 0, kStock = 1, kDonor = 2, kRecipe = 3 };

std::vector<std::uint32_t> build_words(std::size_t build) {
    std::vector<std::uint32_t> words;
    words.reserve(car_build_starts[build + 1] - car_build_starts[build]);
    for (std::size_t i = car_build_starts[build]; i < car_build_starts[build + 1]; ++i) {
        const std::size_t place = car_build_words[i];
        words.push_back(place < std::size(car_words_values) ? car_words_values[place]
                                                            : car_build_extra[place - std::size(car_words_values)]);
    }
    return words;
}
std::uint32_t fingerprint(std::span<const std::uint32_t> words) noexcept {
    Crc32 crc;
    for (const std::uint32_t w : words)
        for (int shift = 0; shift < 32; shift += 8) crc.add(static_cast<std::uint8_t>(w >> shift));
    return crc.value() & 0xffff;
}

// ---------------------------------------------------------------- the car
bool is_plate(std::string_view plate) noexcept {
    if (plate == kNoPlate || plate == kNoPlateSpace) return true;
    return plate.size() == 8 && plate.find_first_not_of(kPlateLetters) == std::string_view::npos;
}

bool is_valid(const Car& car) {
    if (car.model == 0 || (car.police && !has_police_spec(car.model)) || !is_plate(car.plate)) return false;
    for (const std::uint32_t n : car.name)
        if (n != 0 && !kNames.find(n, kNameCount)) return false;
    if (car.words.empty() || car.words.size() > kMaxCarWords || car.rows.size() > kMaxCarRows) return false;
    if (contains(car.words, 0u) || contains(car.words, kNoWord) || has_repeat(car.words)) return false;
    std::vector<std::uint32_t> slots;
    for (const CarRow& row : car.rows) {
        if (row.item == 0 || row.slot == 0 || contains(car_never_slots, row.slot)) return false;
        if (row.quantity < 1 || row.quantity > kMaxCarQuantity) return false;
        slots.push_back(row.slot);
    }
    return !has_repeat(std::move(slots));
}

// ---------------------------------------------------------------- the fields SGV1 and SGV2 share
// A part word: a 0 bit and one of the first 256 places, 10 and one of the next 4,096, 110 and one of the next 32,768, or
// 111 and the word.
struct Tier {
    std::uint32_t prefix;
    unsigned prefix_bits, place_bits;
    std::uint32_t first;
};
constexpr Tier kTiers[] = {{0b0, 1, 8, 0}, {0b10, 2, 12, 256}, {0b110, 3, 15, 256 + 4096}};

const Tier* word_tier(std::optional<std::uint32_t> place) noexcept {
    if (place)
        for (const Tier& tier : kTiers)
            if (*place - tier.first < 1u << tier.place_bits) return &tier;
    return nullptr;
}
std::size_t word_bits(const RefTable& table, std::uint32_t count, std::uint32_t word) noexcept {
    const Tier* tier = word_tier(table.find(word, count));
    return tier != nullptr ? tier->prefix_bits + tier->place_bits : 3 + 32;
}
void put_word(BitWriter& out, const RefTable& table, std::uint32_t count, std::uint32_t word) {
    const auto place = table.find(word, count);
    if (const Tier* tier = word_tier(place)) {
        out.put(tier->prefix, tier->prefix_bits);
        out.put(*place - tier->first, tier->place_bits);
    } else {
        out.put(0b111, 3);
        out.put(word, 32);
    }
}
std::uint32_t get_word(BitReader& in, const RefTable& table, std::uint32_t count) noexcept {
    for (const Tier& tier : kTiers) {
        if (in.get(1) != 0) continue;
        const std::uint32_t place = tier.first + in.get(tier.place_bits);
        if (!in.ok() || place >= count) {
            in.fail();
            return 0;
        }
        return table.values[place];
    }
    return in.get(32);
}

void put_name_and_plate(BitWriter& out, const Car& car) {
    const bool named = car.name[0] != 0 || car.name[1] != 0;
    out.put(named, 1);
    if (named)                                          // 1-based places, 0 for no word
        for (const std::uint32_t n : car.name) out.put(n != 0 ? *kNames.find(n, kNameCount) + 1 : 0, 7);
    if (car.plate == kNoPlate) {
        out.put(0, 2);
    } else if (car.plate == kNoPlateSpace) {
        out.put(1, 2);
    } else {
        out.put(2, 2);
        for (const char c : car.plate) out.put(static_cast<std::uint32_t>(kPlateLetters.find(c)), 6);
    }
}
void get_name_and_plate(BitReader& in, Car& car) {
    if (in.get(1) != 0) {
        for (std::uint32_t& n : car.name) {
            const std::uint32_t place = in.get(7);
            if (place > kNameCount) return in.fail();
            n = place != 0 ? car_names_values[place - 1] : 0;
        }
        if (car.name[0] == 0 && car.name[1] == 0) return in.fail();
    }
    const std::uint32_t kind = in.get(2);
    if (kind == 3) return in.fail();
    car.plate = kind == 0 ? kNoPlate : kNoPlateSpace;
    if (kind != 2) return;
    for (char& c : car.plate) {
        const std::uint32_t place = in.get(6);
        if (place >= kPlateLetters.size()) return in.fail();
        c = kPlateLetters[place];
    }
}

// The words, after how they are written (`kind`) and the build's key. `count` is how many of the words table's entries the
// code may name. An SGV1 list may come with an unknown model: its reader checks that afterwards.
Error get_words(BitReader& in, std::uint32_t kind, std::uint32_t key, std::optional<std::uint32_t> model,
                const RefTable& table, std::uint32_t count, std::vector<std::uint32_t>& words) {
    if (kind == kList) {
        const std::uint32_t size = in.gamma() + 1;
        if (!in.ok() || size > kMaxCarWords) return Error::share_bad_code;
        for (std::uint32_t i = 0; i < size; ++i) words.push_back(get_word(in, table, count));
        return in.ok() ? Error::none : Error::share_bad_code;
    }
    const std::uint32_t want = in.get(16);
    if (!in.ok()) return Error::share_bad_code;
    if (!model) return Error::share_unknown_model;
    std::size_t build = car_build_first[*model];
    const std::size_t end = car_build_first[*model + 1];
    while (build < end && (car_build_kinds[build] != kind || (kind == kRecipe && car_build_keys[build] != key))) ++build;
    if (build == end) return Error::share_base_changed;
    const std::vector<std::uint32_t> base = build_words(build);
    if (fingerprint(base) != want) return Error::share_base_changed;
    std::size_t at = 0;
    do {                                                // each round reads at least 3 bits
        const std::size_t copy = in.gamma(), skip = in.gamma(), added = in.gamma();
        if (!in.ok() || copy + skip > base.size() - at || words.size() + copy + added > kMaxCarWords)
            return Error::share_bad_code;
        const auto from = base.begin() + static_cast<std::ptrdiff_t>(at);
        words.insert(words.end(), from, from + static_cast<std::ptrdiff_t>(copy));
        at += copy + skip;
        for (std::size_t i = 0; i < added; ++i) words.push_back(get_word(in, table, count));
    } while (at != base.size());
    return in.ok() ? Error::none : Error::share_bad_code;
}

// A row's slot: a 0 bit and the place of its suffix, 10 the trunk, 110 the registration, or 111 and the slot. `slots` are
// the model's mod slots, as many as the code may name.
void put_slot(BitWriter& out, std::span<const std::uint32_t> slots, unsigned width, std::uint32_t slot) {
    const auto it = std::find(slots.begin(), slots.end(), slot);
    if (it != slots.end()) {
        out.put(0, 1);
        out.put(static_cast<std::uint32_t>(it - slots.begin()), width);
    } else if (slot == car_trunk_slot) {
        out.put(0b10, 2);
    } else if (slot == car_registration_slot) {
        out.put(0b110, 3);
    } else {
        out.put(0b111, 3);
        out.put(slot, 32);
    }
}
std::uint32_t get_slot(BitReader& in, std::span<const std::uint32_t> slots, unsigned width) noexcept {
    if (in.get(1) == 0) {
        const std::uint32_t place = in.get(width);
        if (place < slots.size()) return slots[place];
        in.fail();                                      // past the table, or a model without mod slots
        return 0;
    }
    if (in.get(1) == 0) return car_trunk_slot;
    if (in.get(1) == 0) return car_registration_slot;
    return in.get(32);
}

void put_equipped_and_quantity(BitWriter& out, const CarRow& row) {
    out.put(row.equipped, 1);
    out.put(row.quantity != 1, 1);
    if (row.quantity != 1) out.gamma(row.quantity - 2);
}
void get_equipped_and_quantity(BitReader& in, CarRow& row) noexcept {
    row.equipped = in.get(1) != 0;
    row.quantity = in.get(1) != 0 ? in.gamma() + 2 : 1;
}

// ---------------------------------------------------------------- the items the car's own part words name
// A row's item is most often the mod-shop item of one of the car's part words, so SGV2 writes it as a choice among those.
class RowChoices {
public:
    // `slots`: the model's slot of every suffix, empty for none. `count`: how many row items the code may use.
    RowChoices(std::span<const std::uint32_t> words, std::span<const std::uint32_t> slots, const CarTables& tables,
               std::uint32_t count) {
        const auto all_words = static_cast<std::uint32_t>(tables.words.values.size());
        for (const std::uint32_t word : words) {
            const auto place = tables.words.find(word, all_words);
            if (!place) continue;
            auto it = std::lower_bound(tables.row_order.begin(), tables.row_order.end(), *place,
                                       [&](std::uint16_t row, std::uint32_t p) { return tables.row_words[row] < p; });
            for (; it != tables.row_order.end() && tables.row_words[*it] == *place; ++it) {
                if (*it >= count) continue;
                const std::uint32_t item = tables.items.values[tables.row_items[*it]];
                own_.push_back({0, item});
                if (!slots.empty()) fitting_.push_back({slots[tables.row_suffixes[*it]], item});
            }
        }
        keep_first(own_);
        keep_first(fitting_);
        std::stable_sort(fitting_.begin(), fitting_.end(), [](const Choice& a, const Choice& b) { return a.slot < b.slot; });
    }

    // An item: 0 and its place among those whose word goes at this slot, 10 and its place among all of the car's, or 11
    // and its place in the table. A choice that has nothing in it is not written.
    void put(BitWriter& out, std::uint32_t slot, std::uint32_t item, const RefTable& items, std::uint32_t count) const {
        for (const std::span<const Choice> choices : {at(slot), std::span<const Choice>(own_)}) {
            if (choices.empty()) continue;
            const auto it = std::find_if(choices.begin(), choices.end(), [&](const Choice& c) { return c.item == item; });
            out.put(it == choices.end(), 1);
            if (it == choices.end()) continue;
            out.put(static_cast<std::uint32_t>(it - choices.begin()), place_width(choices.size()));
            return;
        }
        put_ref(out, items, count, item);
    }
    std::uint32_t get(BitReader& in, std::uint32_t slot, const RefTable& items, std::uint32_t count) const noexcept {
        for (const std::span<const Choice> choices : {at(slot), std::span<const Choice>(own_)}) {
            if (choices.empty() || in.get(1) != 0) continue;
            const std::uint32_t place = in.get(place_width(choices.size()));
            if (place < choices.size()) return choices[place].item;
            in.fail();
            return 0;
        }
        return get_ref(in, items, count);
    }

private:
    struct Choice {
        std::uint32_t slot, item;

        auto operator<=>(const Choice&) const = default;
    };

    std::span<const Choice> at(std::uint32_t slot) const noexcept {
        const auto first = std::lower_bound(fitting_.begin(), fitting_.end(), slot,
                                            [](const Choice& c, std::uint32_t s) { return c.slot < s; });
        auto last = first;
        while (last != fitting_.end() && last->slot == slot) ++last;
        return {first, last};
    }
    // Drops every choice that is in the list before, keeping the order.
    static void keep_first(std::vector<Choice>& choices) {
        std::vector<std::pair<Choice, std::size_t>> sorted;
        for (std::size_t i = 0; i < choices.size(); ++i) sorted.emplace_back(choices[i], i);
        std::sort(sorted.begin(), sorted.end());
        std::vector<bool> repeated(choices.size());
        for (std::size_t i = 1; i < sorted.size(); ++i) repeated[sorted[i].second] = sorted[i].first == sorted[i - 1].first;
        std::size_t kept = 0;
        for (std::size_t i = 0; i < choices.size(); ++i)
            if (!repeated[i]) choices[kept++] = choices[i];
        choices.resize(kept);
    }

    std::vector<Choice> own_;                           // the items of all part words, in the words' order; slot 0
    std::vector<Choice> fitting_;                       // the same with the slot each goes in, sorted by slot
};

// ---------------------------------------------------------------- writing
// `copy` words of the build as they are, `skip` left out, then `added` new ones.
struct Change {
    std::size_t copy = 0, skip = 0;
    std::span<const std::uint32_t> added;
};

// The changes that turn `base` into `words` (each word once), exactly as Python's difflib.SequenceMatcher finds them: the
// longest run both have, the first one of equals, then the same before it and after it.
std::vector<Change> find_changes(std::span<const std::uint32_t> base, std::span<const std::uint32_t> words) {
    std::vector<std::pair<std::uint32_t, std::size_t>> sorted;
    for (std::size_t i = 0; i < words.size(); ++i) sorted.emplace_back(words[i], i);
    std::sort(sorted.begin(), sorted.end());
    std::vector<std::size_t> where;                     // each base word's place in `words`, or words.size()
    for (const std::uint32_t w : base) {
        const auto it = std::lower_bound(sorted.begin(), sorted.end(), std::pair{w, std::size_t{0}});
        where.push_back(it != sorted.end() && it->first == w ? it->second : words.size());
    }

    struct Range {
        std::size_t base_from, base_to, from, to;
    };
    struct Run {
        std::size_t base_at, at, size;
    };
    std::vector<Run> runs;
    std::vector<Range> open{{0, base.size(), 0, words.size()}};
    while (!open.empty()) {                             // at most one run for each word of the base
        const Range r = open.back();
        open.pop_back();
        Run best{0, 0, 0};
        std::size_t size = 0;                           // of the run that ends at base word i
        for (std::size_t i = r.base_from; i < r.base_to; ++i) {
            if (where[i] < r.from || where[i] >= r.to) {
                size = 0;
                continue;
            }
            size = size > 0 && where[i] == where[i - 1] + 1 ? size + 1 : 1;
            if (size > best.size) best = {i + 1 - size, where[i] + 1 - size, size};
        }
        if (best.size == 0) continue;
        runs.push_back(best);
        open.push_back({r.base_from, best.base_at, r.from, best.at});
        open.push_back({best.base_at + best.size, r.base_to, best.at + best.size, r.to});
    }
    std::sort(runs.begin(), runs.end(), [](const Run& a, const Run& b) { return a.base_at < b.base_at; });
    runs.push_back({base.size(), words.size(), 0});

    std::vector<Change> changes;
    Change now;
    std::size_t base_at = 0, at = 0;
    for (const Run& run : runs) {
        if (run.base_at > base_at || run.at > at) {     // words between two runs end the change
            now.skip = run.base_at - base_at;
            now.added = words.subspan(at, run.at - at);
            changes.push_back(now);
            now = {};
        }
        now.copy += run.size;
        base_at = run.base_at + run.size;
        at = run.at + run.size;
    }
    if (now.copy > 0) changes.push_back(now);           // the base ends with words that are kept
    return changes;
}

struct Plan {                                           // the words as changes from one build
    std::uint32_t kind, key, fingerprint;
    std::vector<Change> changes;
};

// The fields of an SGV2 code, written with table set `set` (0 for set 1).
Bits write_fields(const Car& car, std::uint32_t model, std::span<const Plan> plans, const CarTables& tables, std::size_t set) {
    const CarTables::Set counts = tables.set(set);
    BitWriter out;
    out.gamma(static_cast<std::uint32_t>(set));
    put_ref(out, tables.models, counts.models, car.model);
    out.put(car.preset != 0, 1);
    if (car.preset != 0) put_ref(out, tables.presets, counts.presets, car.preset);
    put_name_and_plate(out, car);

    const auto cost = [&](std::span<const std::uint32_t> words) {
        std::size_t bits = 0;
        for (const std::uint32_t w : words) bits += word_bits(tables.words, counts.words, w);
        return bits;
    };
    std::size_t fewest = gamma_bits(car.words.size() - 1) + cost(car.words);
    const Plan* best = nullptr;                         // none: as a list
    for (const Plan& plan : plans) {
        std::size_t bits = 2 + 16;
        if (plan.kind == kRecipe)
            bits += std::bit_width(counts.presets) + (tables.presets.find(plan.key, counts.presets) ? 0u : 32u);
        for (const Change& c : plan.changes)
            bits += gamma_bits(c.copy) + gamma_bits(c.skip) + gamma_bits(c.added.size()) + cost(c.added);
        if (bits < fewest) {
            fewest = bits;
            best = &plan;
        }
    }
    const auto put_words = [&](std::span<const std::uint32_t> words) {
        for (const std::uint32_t w : words) put_word(out, tables.words, counts.words, w);
    };
    if (best == nullptr) {
        out.put(kList, 2);
        out.gamma(static_cast<std::uint32_t>(car.words.size() - 1));
        put_words(car.words);
    } else {
        out.put(best->kind, 2);
        if (best->kind == kRecipe) put_ref(out, tables.presets, counts.presets, best->key);
        out.put(best->fingerprint, 16);
        for (const Change& c : best->changes) {
            out.gamma(static_cast<std::uint32_t>(c.copy));
            out.gamma(static_cast<std::uint32_t>(c.skip));
            out.gamma(static_cast<std::uint32_t>(c.added.size()));
            put_words(c.added);
        }
    }

    const std::vector<std::uint32_t> slots = mod_slots(model, tables.suffixes);
    const auto named_slots = std::span(slots).first(std::min<std::size_t>(slots.size(), counts.suffixes));
    const RowChoices choices(car.words, slots, tables, counts.row_items);
    out.gamma(static_cast<std::uint32_t>(car.rows.size()));
    for (const CarRow& row : car.rows) {
        put_slot(out, named_slots, place_width(counts.suffixes), row.slot);
        choices.put(out, row.slot, row.item, tables.items, counts.items);
        put_equipped_and_quantity(out, row);
    }
    if (car.police) out.put(1, 1);
    return out.take();
}

Result<std::string> write_code(const Car& car, const CarTables& tables) {
    if (!is_valid(car)) return Error::share_bad_code;
    const auto model = find_model(car.model);
    if (!model) return Error::share_unknown_model;
    std::vector<Plan> plans;
    for (std::size_t b = car_build_first[*model]; b < car_build_first[*model + 1]; ++b) {
        const std::vector<std::uint32_t> base = build_words(b);
        plans.push_back({car_build_kinds[b], car_build_keys[b], fingerprint(base), find_changes(base, car.words)});
    }
    std::optional<Bits> best;
    for (std::size_t set = 0; set < tables.set_count(); ++set) {
        Bits bits = write_fields(car, *model, plans, tables, set);
        if (!best || bits.count < best->count) best = std::move(bits);
    }
    if (!best) return Error::share_bad_code;
    const std::string text = to_base62("SGV2", *best);
    if (text.empty()) return Error::share_too_long;
    return "SGV2-" + text;
}

// ---------------------------------------------------------------- reading
Result<Car> read_sgv2(std::string_view data, const CarTables& tables) {
    Bits bits;
    if (!from_base62("SGV2", data, bits)) return Error::share_checksum;
    BitReader in(bits);
    const std::size_t set = in.gamma();
    if (!in.ok()) return Error::share_bad_code;
    if (set >= tables.set_count()) return Error::share_version;
    const CarTables::Set counts = tables.set(set);
    Car car;
    car.model = get_ref(in, tables.models, counts.models);
    if (in.get(1) != 0) car.preset = get_ref(in, tables.presets, counts.presets);
    get_name_and_plate(in, car);
    if (!in.ok()) return Error::share_bad_code;
    const auto model = find_model(car.model);
    if (!model) return Error::share_unknown_model;

    const std::uint32_t kind = in.get(2);
    const std::uint32_t key = kind == kRecipe ? get_ref(in, tables.presets, counts.presets) : 0;
    const Error error = get_words(in, kind, key, model, tables.words, counts.words, car.words);
    if (error != Error::none) return error;

    const std::vector<std::uint32_t> slots = mod_slots(*model, tables.suffixes);
    const auto named_slots = std::span(slots).first(std::min<std::size_t>(slots.size(), counts.suffixes));
    const RowChoices choices(car.words, slots, tables, counts.row_items);
    const std::uint32_t rows = in.gamma();
    if (!in.ok() || rows > kMaxCarRows) return Error::share_bad_code;
    for (std::uint32_t i = 0; i < rows && in.ok(); ++i) {
        CarRow row;
        row.slot = get_slot(in, named_slots, place_width(counts.suffixes));
        row.item = choices.get(in, row.slot, tables.items, counts.items);
        get_equipped_and_quantity(in, row);
        car.rows.push_back(row);
    }
    if (in.left() > 0) {                                // one 1 bit: the police spec
        car.police = in.get(1) != 0;
        if (!car.police || in.left() > 0) return Error::share_bad_code;
    }
    if (!in.ok() || !is_valid(car)) return Error::share_bad_code;
    return car;
}

Result<Car> read_sgv1(std::string_view data) {
    Bits body;
    if (!from_base64url(data, body.bytes) || body.bytes.size() < 5) return Error::share_checksum;
    std::uint32_t want = 0;
    for (std::size_t i = body.bytes.size() - 4; i < body.bytes.size(); ++i) want = (want << 8) | body.bytes[i];
    body.bytes.resize(body.bytes.size() - 4);
    body.count = body.bytes.size() * 8;
    Crc32 crc;
    crc.add("SGV1");
    crc.add(body.bytes);
    if (crc.value() != want) return Error::share_checksum;

    BitReader in(body);
    Car car;
    car.model = in.get(32);
    if (in.get(1) != 0) car.preset = in.get(32);
    get_name_and_plate(in, car);
    const std::uint32_t kind = in.get(2);
    const std::uint32_t key = kind == kRecipe ? in.get(32) : 0;
    if (!in.ok()) return Error::share_bad_code;
    const auto model = find_model(car.model);
    const Error error = get_words(in, kind, key, model, kTables.words, car_sgv1_words, car.words);
    if (error != Error::none) return error;
    if (!model) return Error::share_unknown_model;

    const std::vector<std::uint32_t> slots = mod_slots(*model, std::span(car_suffixes).first(car_sgv1_suffixes));
    const std::uint32_t rows = in.gamma();
    if (!in.ok() || rows > kMaxCarRows) return Error::share_bad_code;
    for (std::uint32_t i = 0; i < rows && in.ok(); ++i) {
        CarRow row;
        if (in.get(1) != 0) {
            row.item = in.get(32);
        } else {
            const std::uint32_t place = in.get(13);
            if (place >= car_sgv1_items) return Error::share_bad_code;
            row.item = car_items_values[place];
        }
        row.slot = get_slot(in, slots, 7);
        get_equipped_and_quantity(in, row);
        car.rows.push_back(row);
    }
    // Only zero bits left, fewer than a byte.
    if (in.left() >= 8 || in.get(static_cast<unsigned>(in.left())) != 0 || !in.ok()) return Error::share_bad_code;
    if (!is_valid(car)) return Error::share_bad_code;
    return car;
}

// ---------------------------------------------------------------- the pasted text
struct Decoded {
    char32_t c = 0;
    std::size_t size = 1;              // bytes used
};

// The character at `at` (inside the text). Damaged bytes give U+FFFD for the longest start of a character there, as
// Python and browsers do.
Decoded decode_utf8(std::string_view s, std::size_t at) noexcept {
    const auto byte = [&](std::size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
    const unsigned lead = byte(at);
    if (lead < 0x80) return {lead, 1};
    if (lead < 0xc2 || lead > 0xf4) return {U'\ufffd', 1};
    const unsigned extra = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
    char32_t c = lead & (0x3f >> extra);
    // The first following byte's range: no overlong forms, no surrogates, nothing past U+10FFFF.
    unsigned low = lead == 0xe0 ? 0xa0 : lead == 0xf0 ? 0x90 : 0x80;
    unsigned high = lead == 0xed ? 0x9f : lead == 0xf4 ? 0x8f : 0xbf;
    for (std::size_t i = 1; i <= extra; ++i) {
        const unsigned next = byte(at + i);
        if (next < low || next > high) return {U'\ufffd', i};
        c = (c << 6) | (next & 0x3f);
        low = 0x80;
        high = 0xbf;
    }
    return {c, extra + 1};
}

constexpr bool is_space(char32_t c) noexcept {          // Python's \s
    return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f) || c == 0x85 || c == 0xa0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
constexpr bool is_invisible(char32_t c) noexcept {
    return c == 0xad || (c >= 0x200b && c <= 0x200d) || c == 0x2060 || c == 0xfeff;
}
constexpr bool is_dash(char32_t c) noexcept {
    return (c >= 0x2010 && c <= 0x2015) || c == 0x2212 || c == 0xfe58 || c == 0xfe63 || c == 0xff0d;
}
constexpr bool is_quote(char32_t c) noexcept {
    return c == '`' || c == '\'' || c == '"' || c == '<' || c == '>' || c == 0x201c || c == 0x201d || c == 0x2018 || c == 0x2019;
}
int digit_value(char32_t c) noexcept {                  // any script's digits, as Python's \d
    const auto after = std::upper_bound(std::begin(outfit_digit_zeros), std::end(outfit_digit_zeros), c);
    if (after == std::begin(outfit_digit_zeros)) return -1;
    const char32_t zero = *(after - 1);
    return c - zero < 10 ? static_cast<int>(c - zero) : -1;
}

Result<Car> read_code(std::string_view pasted, const CarTables& tables) {
    if (pasted.size() > 4 * kMaxCarPaste) return Error::share_too_long;
    std::u32string text;
    std::size_t length = 0;
    for (std::size_t at = 0; at < pasted.size();) {
        const Decoded d = decode_utf8(pasted, at);
        at += d.size;
        if (++length > kMaxCarPaste) return Error::share_too_long;
        if (!is_invisible(d.c) && !is_space(d.c)) text += is_dash(d.c) ? U'-' : d.c;
    }
    std::u32string_view t = text;
    while (!t.empty() && is_quote(t.front())) t.remove_prefix(1);
    while (!t.empty() && is_quote(t.back())) t.remove_suffix(1);
    if (t.empty()) return Error::share_empty;
    if (t.size() > kMaxCarCode) return Error::share_too_long;

    // "SGV", 1 to 3 digits, "-" and the data; or "SG", 1 to 3 digits, "-L-" or "-J-" for an outfit. Any case, and U+017F
    // is an s for SaveGarage's patterns.
    const auto is = [&](std::size_t at, char32_t upper) { return at < t.size() && (t[at] == upper || t[at] == upper + 32); };
    if ((!is(0, 'S') && t[0] != 0x17f) || !is(1, 'G')) return Error::share_not_code;
    const bool vehicle = is(2, 'V');
    std::size_t at = vehicle ? 3 : 2;
    const std::size_t first = at;
    int version = 0;
    for (; at < t.size() && at - first < 3 && digit_value(t[at]) >= 0; ++at) version = version * 10 + digit_value(t[at]);
    if (at == first || at == t.size() || t[at] != '-') return Error::share_not_code;
    ++at;
    if (!vehicle) {
        const bool outfit = (is(at, 'L') || is(at, 'J')) && at + 1 < t.size() && t[at + 1] == '-';
        return outfit ? Error::share_outfit_code : Error::share_not_code;
    }
    if (version != 1 && version != 2) return Error::share_version;
    std::string data;
    for (const char32_t c : t.substr(at)) {
        if (c >= 0x80) return Error::share_checksum;
        data += static_cast<char>(c);
    }
    return version == 1 ? read_sgv1(data) : read_sgv2(data, tables);
}

// ---------------------------------------------------------------- the file
constexpr std::string_view kFormat = "save-garage-vehicles";

// The members of an object that have one of `names`: where each value is, 0 for none. The last of a repeated key counts,
// as in Python. False when there is a member with another name.
template <std::size_t N>
bool members(const json::Document& doc, std::uint32_t object, const std::array<std::string_view, N>& names,
             std::array<std::uint32_t, N>& found) noexcept {
    bool only_these = true;
    std::uint32_t at = object + 1;
    for (std::uint32_t i = 0; i < doc.nodes[object].count; ++i) {
        const auto name = std::find(names.begin(), names.end(), doc.text_of(at));
        if (name == names.end()) {
            only_these = false;
        } else {
            found[static_cast<std::size_t>(name - names.begin())] = at + 1;
        }
        at = doc.nodes[at + 1].next;
    }
    return only_these;
}

bool get_hex8(const json::Document& doc, std::uint32_t node, std::uint32_t& value) noexcept {
    if (doc.nodes[node].kind != json::Kind::string) return false;
    const std::string_view text = doc.text_of(node);
    if (text.size() != 8) return false;
    const auto [end, error] = std::from_chars(text.data(), text.data() + 8, value, 16);
    return error == std::errc{} && end == text.data() + 8;
}

// A label or a note: none, or at most 100 characters, no control characters, no < or >.
bool get_note(const json::Document& doc, std::uint32_t node, std::string& out) {
    if (node == 0 || doc.nodes[node].kind == json::Kind::null) return true;
    if (doc.nodes[node].kind != json::Kind::string) return false;
    const std::string_view text = doc.text_of(node);
    std::size_t length = 0;
    for (const char c : text) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20 || b == 0x7f || b == '<' || b == '>') return false;
        length += (b & 0xc0) != 0x80;
    }
    out = text;
    return length <= kMaxCarNote;
}

bool read_file_car(const json::Document& doc, std::uint32_t object, FileCar& out) {
    using json::Kind;
    enum { kModel, kPreset, kName, kPlate, kWords, kRows, kSpec, kLabel, kNote, kCount };
    constexpr std::array<std::string_view, kCount> kFields{"model", "preset", "name",  "plate", "words",
                                                           "rows",  "spec",   "label", "note"};
    std::array<std::uint32_t, kCount> at{};
    if (doc.nodes[object].kind != Kind::object || !members(doc, object, kFields, at)) return false;
    if (std::any_of(at.begin(), at.begin() + kSpec, [](std::uint32_t n) { return n == 0; })) return false;
    const auto is_array = [&](std::uint32_t node) { return doc.nodes[node].kind == Kind::array; };

    Car& car = out.car;
    if (at[kSpec] != 0 && !doc.is_string(at[kSpec], "police")) return false;
    car.police = at[kSpec] != 0;
    if (!get_hex8(doc, at[kModel], car.model) || !get_hex8(doc, at[kPreset], car.preset)) return false;
    if (!is_array(at[kName]) || doc.nodes[at[kName]].count != 2) return false;
    if (!get_hex8(doc, at[kName] + 1, car.name[0]) || !get_hex8(doc, at[kName] + 2, car.name[1])) return false;
    if (doc.nodes[at[kPlate]].kind != Kind::string) return false;
    car.plate = doc.text_of(at[kPlate]);

    if (!is_array(at[kWords]) || doc.nodes[at[kWords]].count > kMaxCarWords) return false;
    std::uint32_t node = at[kWords] + 1;
    car.words.resize(doc.nodes[at[kWords]].count);
    for (std::uint32_t& word : car.words)
        if (!get_hex8(doc, node++, word)) return false;   // a string is one node

    if (!is_array(at[kRows]) || doc.nodes[at[kRows]].count > kMaxCarRows) return false;
    node = at[kRows] + 1;
    car.rows.resize(doc.nodes[at[kRows]].count);
    for (CarRow& row : car.rows) {
        if (!is_array(node) || doc.nodes[node].count != 4) return false;
        if (!get_hex8(doc, node + 1, row.item) || !get_hex8(doc, node + 2, row.slot)) return false;
        if (doc.nodes[node + 3].kind != Kind::boolean) return false;
        row.equipped = doc.nodes[node + 3].truth;
        const auto quantity = doc.small_integer(node + 4);
        if (!quantity) return false;
        row.quantity = *quantity;                       // its limits are checked by is_valid
        node = doc.nodes[node].next;
    }
    return is_valid(car) && get_note(doc, at[kLabel], out.label) && get_note(doc, at[kNote], out.note);
}

Result<std::vector<FileCar>> read_file(std::string_view bytes) {
    using json::Kind;
    constexpr std::string_view kMark = "\xef\xbb\xbf";  // the byte order mark some editors put in front
    if (bytes.size() > kMaxCarFile) return Error::share_too_big;
    if (!json::valid_utf8(bytes)) return Error::share_bad_file;
    while (bytes.starts_with(kMark)) bytes.remove_prefix(kMark.size());
    json::Document doc;
    if (!json::parse(bytes, doc) || doc.nodes[0].kind != Kind::object) return Error::share_bad_file;

    std::array<std::uint32_t, 3> at{};
    const bool only_known = members(doc, 0, std::array<std::string_view, 3>{"format", "version", "vehicles"}, at);
    const auto [format, version, list] = at;
    if (format == 0 || !doc.is_string(format, kFormat)) return Error::share_bad_file;
    if (version == 0 || !doc.equals_one(version)) return Error::share_version;
    if (!only_known) return Error::share_bad_file;
    if (list == 0 || doc.nodes[list].kind != Kind::array || doc.nodes[list].count == 0) return Error::share_bad_file;
    if (doc.nodes[list].count > kMaxFileCars) return Error::share_too_big;
    std::vector<FileCar> cars(doc.nodes[list].count);
    std::uint32_t object = list + 1;
    for (FileCar& car : cars) {
        if (!read_file_car(doc, object, car)) return Error::share_bad_file;
        object = doc.nodes[object].next;
    }
    return cars;
}

void append_hex8(std::string& out, std::uint32_t value) {
    for (int shift = 28; shift >= 0; shift -= 4) out += "0123456789abcdef"[(value >> shift) & 15];
}
void append_quoted(std::string& out, std::string_view text) {
    out += '"';
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {  // the NUL of kNoPlate
                out += "\\u00";
                out += "0123456789abcdef"[(c >> 4) & 15];
                out += "0123456789abcdef"[c & 15];
            } else {
                out += c;
            }
        }
    }
    out += '"';
}

// The text Python's json.dumps(indent=1, ensure_ascii=False) gives.
Result<std::string> write_file(std::span<const FileCar> cars) {
    for (const FileCar& f : cars)
        if (!is_valid(f.car)) return Error::share_bad_file;
    if (cars.empty()) return Error::share_bad_file;
    std::string out = "{\n \"format\": \"";
    out += kFormat;
    out += "\",\n \"version\": 1,\n \"vehicles\": [";
    const auto put_hash = [&](std::string_view before, std::uint32_t value) {
        out += before;
        out += '"';
        append_hex8(out, value);
        out += '"';
    };
    for (const FileCar& f : cars) {
        const Car& car = f.car;
        out += &f == cars.data() ? "\n  {\n" : ",\n  {\n";
        put_hash("   \"model\": ", car.model);
        put_hash(",\n   \"preset\": ", car.preset);
        put_hash(",\n   \"name\": [\n    ", car.name[0]);
        put_hash(",\n    ", car.name[1]);
        out += "\n   ],\n   \"plate\": ";
        append_quoted(out, car.plate);
        out += ",\n   \"words\": [";
        for (std::size_t i = 0; i < car.words.size(); ++i) put_hash(i == 0 ? "\n    " : ",\n    ", car.words[i]);
        out += "\n   ],\n   \"rows\": [";
        for (std::size_t i = 0; i < car.rows.size(); ++i) {
            put_hash(i == 0 ? "\n    [\n     " : ",\n    [\n     ", car.rows[i].item);
            put_hash(",\n     ", car.rows[i].slot);
            out += car.rows[i].equipped ? ",\n     true,\n     " : ",\n     false,\n     ";
            out += std::to_string(car.rows[i].quantity) + "\n    ]";
        }
        out += car.rows.empty() ? "]" : "\n   ]";
        if (car.police) out += ",\n   \"spec\": \"police\"";
        for (const auto& [field, text] : {std::pair<std::string_view, const std::string&>{",\n   \"label\": ", f.label},
                                          std::pair<std::string_view, const std::string&>{",\n   \"note\": ", f.note}}) {
            if (text.empty()) continue;
            if (text.size() > kMaxCarFile) return Error::share_too_big;
            out += field;
            append_quoted(out, text);
        }
        out += "\n  }";
        if (out.size() > kMaxCarFile) return Error::share_too_big;
    }
    out += "\n ]\n}";
    const auto read = read_file(out);                   // never a file this library would not read back
    if (!read) return read.error();
    return out;
}

// ---------------------------------------------------------------- the summary
// String i of a generated block of strings.
std::string_view text_at(const char* text, const std::uint16_t* at, std::size_t i) noexcept {
    return {text + at[i], static_cast<std::size_t>(at[i + 1] - at[i])};
}

// The paint finish: a car's three paint layers each hold one type word, all three of the same finish.
std::string_view finish_name(std::span<const std::uint32_t> words) noexcept {
    std::array<int, 3> finish{-1, -1, -1};
    for (const std::uint32_t word : words) {
        const auto it = std::lower_bound(std::begin(car_paint_words), std::end(car_paint_words), word);
        if (it == std::end(car_paint_words) || *it != word) continue;
        const auto i = it - std::begin(car_paint_words);
        int& layer = finish[car_paint_layers[i]];
        if (layer >= 0) return {};
        layer = car_paint_finishes[i];
    }
    if (finish[0] < 0 || finish[0] != finish[1] || finish[0] != finish[2]) return {};
    return text_at(car_finish_names_text, car_finish_names_at, static_cast<std::size_t>(finish[0]));
}

CarSummary summarize(const Car& car) {
    CarSummary out;
    if (const auto model = find_model(car.model)) {
        out.known_model = true;
        out.model = text_at(car_model_names_text, car_model_names_at, *model);
    } else {
        append_hex8(out.model, car.model);
    }
    out.police = car.police;
    if (car.plate != kNoPlate && car.plate != kNoPlateSpace && is_plate(car.plate))
        out.plate = car.plate.substr(0, car.plate.find_last_not_of(' ') + 1);
    for (const std::uint32_t n : car.name) {
        const auto place = kNames.find(n, kNameCount);
        if (!place) continue;
        if (!out.app_name.empty()) out.app_name += ' ';
        out.app_name += text_at(car_name_words_text, car_name_words_at, *place);
    }
    out.parts = car.words.size();
    out.rows = car.rows.size();
    if (const std::string_view finish = finish_name(car.words); !finish.empty()) out.paint.push_back({"Paint", finish});
    for (const std::uint32_t word : car.words) {
        const auto it = std::lower_bound(std::begin(car_look_words), std::end(car_look_words), word);
        if (it == std::end(car_look_words) || *it != word) continue;
        const auto i = it - std::begin(car_look_words);
        out.paint.push_back({text_at(car_look_slots_text, car_look_slots_at, car_look_word_slots[i]),
                             text_at(car_look_names_text, car_look_names_at, car_look_word_names[i])});
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------- the API
const CarTables& car_tables() noexcept { return kTables; }

Result<Car> read_car_code(std::string_view pasted) noexcept { return read_car_code(pasted, kTables); }
Result<Car> read_car_code(std::string_view pasted, const CarTables& tables) noexcept {
    return guarded([&] { return read_code(pasted, tables); });
}
Result<std::string> write_car_code(const Car& car) noexcept { return write_car_code(car, kTables); }
Result<std::string> write_car_code(const Car& car, const CarTables& tables) noexcept {
    return guarded([&] { return write_code(car, tables); });
}
Result<std::vector<FileCar>> read_car_file(std::string_view bytes) noexcept {
    return guarded([&] { return read_file(bytes); });
}
Result<std::string> write_car_file(std::span<const FileCar> cars) noexcept {
    return guarded([&] { return write_file(cars); });
}
Result<CarSummary> summarize_car(const Car& car) noexcept {
    return guarded([&] { return Result<CarSummary>(summarize(car)); });
}

}  // namespace ace::codes
