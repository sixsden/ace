// What the plugin knows beforehand. The real numbers are made by indexer/make_data.py, the tests bring their own.
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>

namespace ace::index {
// Unknown: nothing says how old. Never asked for, but a wardrobe a grown person uses too stays open
enum class Use : uint8_t { Ask, Held, Child, NotPeople, Unknown };
struct ModelRow { uint64_t key; uint8_t use; const char* name; };
struct NamedRow { uint32_t id; const char* name; };      // no name: one of the other cross pants
struct QuickRow { uint64_t model; std::span<const uint32_t> pieces; }; // what its wardrobe holds as far as we know
struct Data {
    std::span<const ModelRow> models;
    std::span<const uint32_t> known, kids; // sorted
    std::span<const NamedRow> named;
    std::span<const QuickRow> quick;
    std::span<const uint32_t> blank = {}; // sorted, all of them in kids too: empty placeholders that say nothing about a wardrobe
    bool is_known(uint32_t id) const { return std::ranges::binary_search(known, id); }
    bool is_kid(uint32_t id) const { return std::ranges::binary_search(kids, id); }
    bool is_blank(uint32_t id) const { return std::ranges::binary_search(blank, id); }
};
Data real_data();
} // namespace ace::index
