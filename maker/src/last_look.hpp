// The game's natives as the maker calls them, with one addition: directly before the game stores or empties a place, Ace asks
// once more if the game is saving and what stands in that place. Nothing else comes in between, also not the many reads that
// live/ makes before it stores. The save writer copies the places on other threads without a lock (stored-definitions.md
// section 4), so nothing may be stored or emptied under its hands. Belongs into live/ later.
#pragma once
#include "ace/live/natives.hpp"

namespace ace::maker {
class LastLook final : public live::Natives {
public:
    enum class No : uint8_t { None, Saving, Place }; // Place: it is not empty, or holds something that is not Ace's
    explicit LastLook(live::Natives& game) : game_(game) {}
    void mine(uint32_t a, uint32_t b) { a_ = a; b_ = b; no_ = No::None; } // only these may be taken out of a place
    No refused() const { return no_; }                    // about the last store or clear

    bool call(live::Call& c) override
    {
        const bool store = c.hash == live::n::kStore;
        if (!store && c.hash != live::n::kClearStored) return game_.call(c);
        no_ = No::None;
        const auto there = game_.ask<uint32_t>(live::n::kGetStored, static_cast<uint32_t>(c.args[0]), static_cast<int32_t>(c.args[store ? 2 : 1]));
        if (!there || (store ? *there != 0 : !*there || (*there != a_ && *there != b_))) { no_ = No::Place; return false; }
        const auto queued = game_.ask<bool>(live::n::kAutosaveQueued), saving = game_.ask<bool>(live::n::kSaving);
        if (queued.value_or(true) || saving.value_or(true)) { no_ = No::Saving; return false; } // no answer: better wait
        return game_.call(c);
    }
    int outfits(uint64_t model, uint32_t* out, int limit) override { return game_.outfits(model, out, limit); }
    live::Memory memory(live::PlacesAt& out) override { return game_.memory(out); }
    uint64_t definition(uint32_t kit) override { return game_.definition(kit); }
    bool read_memory(uint64_t at, void* to, uint32_t bytes) override { return game_.read_memory(at, to, bytes); }
    bool write_memory(uint64_t at, const void* from, uint32_t bytes) override { return game_.write_memory(at, from, bytes); }
private:
    live::Natives& game_;
    uint32_t a_ = 0, b_ = 0;
    No no_ = No::None;
};
} // namespace ace::maker
