// Everything this plugin can do with the game: ask for one outfit of a person and give it back, look, and ask what is going on.
// There is nothing here that puts something on, changes a list or a save, or writes memory. Script tick only.
#pragma once
#include "ace/live/natives.hpp" // only the numbers of the natives and the way to pack a call
#include <algorithm>
#include <optional>

namespace ace::index {
using live::Call;
using live::Handle;
namespace n = live::n;

// Addresses of the game's own variables (build 1.0.2.1). README.md says how each was checked
struct Tables {
    uint64_t residents = 0;     // u32 groups, u32 used, pointer to the groups        +0AB56D50
    uint64_t pieces = 0;        // pointer to the lists of loaded pieces              +0AB566C0
    uint64_t outfits = 0;       // pointer to the lists of loaded outfits             +0AB56730
    uint64_t lists = 0;         // pointer to the table of all wardrobes' outfits     +078A9640
    uint64_t buckets = 0;       // the models: 0x58 bytes each, how many at +4        +076D5CD0
    uint64_t pool = 0, stride = 0, valid = 0; // their descriptions                   +076D5C98, +076D5CA0, +076D5CC0
    uint64_t piece_lock = 0;    // held while the lists of pieces and outfits change   +098D4618
    uint64_t home_lock = 0;     // held while the loaded wardrobes change              +098D45F8
    uint64_t image = 0, image_end = 0;
    bool all() const { return residents && pieces && outfits && lists && buckets && pool && stride && valid && piece_lock && home_lock && image && image_end; }
};

// the only natives this plugin ever calls
constexpr uint64_t kQuestions[] = {n::kPlayerPed, n::kPlayerCharacter, n::kSaving, n::kAutosaveQueued, n::kLoadingScreen, n::kFadedOut, n::kFadingOut, n::kCutscene, n::kSwitching, n::kMission, n::kInVehicle, n::kDead};
constexpr uint64_t kActions[] = {n::kModelOutfit, n::kRequestLoaded, n::kReleaseRequest};
inline bool allowed(uint64_t hash) { return std::ranges::find(kQuestions, hash) != std::end(kQuestions) || std::ranges::find(kActions, hash) != std::end(kActions); }

class Game {
public:
    virtual ~Game() = default;
    virtual const Tables& tables() const = 0;
    virtual bool read(uint64_t at, void* to, uint32_t bytes) = 0;         // false: nothing read
    virtual uint64_t outfit_list(uint64_t model) = 0;                     // the game's list of a model's outfits, 0 = it has none
    virtual double now_us() = 0;                                          // a clock for the plugin's own work

    template <class T, class... A> std::optional<T> ask(uint64_t hash, const A&... args)
    {
        Packer p{this};
        return p.ask<T>(hash, args...);
    }
    bool tell(uint64_t hash, const Handle& h) { Packer p{this}; return p.tell(hash, h); }

protected:
    virtual bool call(Call& c) = 0; // false: the native did not answer
private:
    struct Packer final : live::Natives {
        Game* game;
        explicit Packer(Game* g) : game(g) {}
        bool call(Call& c) override { return allowed(c.hash) && game->call(c); }
        int outfits(uint64_t, uint32_t*, int) override { return -1; }
    };
};
} // namespace ace::index
