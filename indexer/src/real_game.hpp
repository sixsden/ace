// The real game: natives through VISE, reads through __try. No write exists in this file or anywhere in the plugin.
#pragma once
#include "game.hpp"
#include <string>
#include <vise.hpp>

namespace ace::index {
using OutfitList = const void*(__fastcall*)(uint64_t model);
struct Located { Tables tables; OutfitList outfits = nullptr; std::string why; }; // why: empty when everything was found

// Looks for the tables by the code that uses them. Anything odd means: nothing is found, never a guess
Located locate(const uint8_t* image, uint64_t size, uint32_t stamp);

class ViseGame final : public Game {
public:
    std::string bind(vise::Host host);  // empty, or why this game can't be read
    void use(const Located& l) { found_ = l; } // for the tests: the pretend game's tables
    const std::string& build() const { return build_; }
    const Tables& tables() const override { return found_.tables; }
    bool read(uint64_t at, void* to, uint32_t bytes) override;
    uint64_t outfit_list(uint64_t model) override;
    double now_us() override;
protected:
    bool call(Call& c) override;
private:
    vise::Host host_{nullptr};
    Located found_;
    std::string build_ = "unknown";
};
} // namespace ace::index
