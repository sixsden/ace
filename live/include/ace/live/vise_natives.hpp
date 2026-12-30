// The real table: natives through VISE, and the game's own list of a model's outfits.
#pragma once
#include "ace/live/natives.hpp"
#include <string>
#include <vise.hpp>

namespace ace::live {

class ViseNatives final : public Natives {
public:
    // Finds the outfit list too. text() says how that went: without it no person can be loaded by outfit
    void bind(vise::Host host);
    const std::string& text() const { return text_; }
    const std::string& build() const { return build_; } // which game build this is, for the file of known outfits
    bool call(Call& c) override;
    int outfits(uint64_t model, uint32_t* out, int limit) override;
    Memory memory(PlacesAt& out) override;
    uint64_t definition(uint32_t kit) override;
    bool read_memory(uint64_t at, void* to, uint32_t bytes) override;
    bool write_memory(uint64_t at, const void* from, uint32_t bytes) override;
    const std::string& memory_text() const { return memory_text_; } // for the log: found, or why not

    using OutfitList = const void*(__fastcall*)(uint64_t model);
    void use_outfit_list(OutfitList fn) { outfits_ = fn; } // when the caller knows it already
    using Lookup = const void*(__fastcall*)(uint8_t catalogue, uint32_t kit);
    void use_memory(PlacesAt at, Lookup fn) { places_ = at; lookup_ = fn; memory_text_ = "given by the caller"; } // the same
private:
    void find_memory(const uint8_t* base, uint64_t size, uint32_t stamp);
    PlacesAt places_;
    Lookup lookup_ = nullptr;
    uint64_t image_ = 0, image_end_ = 0;          // nothing is ever written into the program itself
    std::string memory_text_ = "not looked for yet";
    vise::Host host_{nullptr};
    OutfitList outfits_ = nullptr;
    std::string text_ = "not looked for yet", build_ = "unknown";
};

} // namespace ace::live
