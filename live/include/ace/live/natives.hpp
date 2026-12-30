// The thin table between Ace and the game: one way to call a native, one way to list a model's outfits. The real one
// goes through VISE (vise_natives.hpp), the tests put a pretend game here. Script tick only.
#pragma once
#include <bit>
#include <cstdint>
#include <optional>
#include <type_traits>

namespace ace::live {

struct Handle { // a person or an outfit request: 16 bytes, all zero = none
    uint64_t lo = 0, hi = 0;
    bool valid() const { return lo || hi; }
    bool operator==(const Handle&) const = default;
};
struct Vec3 { float x = 0, y = 0, z = 0; };

struct Call {
    uint64_t hash = 0;
    uint64_t args[16]{};
    uint32_t count = 0;
    uint64_t returns[4]{};
};

// Where the game keeps the 23 stored pieces of each character
struct PlacesAt { uint64_t table = 0, count = 0; }; // the addresses of the pointer to the table, and of its u16 count
enum class Memory : uint8_t {
    None,     // this table of natives has none: a test that does not care, or an older one
    Ready,
    Refused   // looked for and not found, or not the game build Ace knows: nothing may be read or written
};

class Natives {
public:
    virtual ~Natives() = default;
    virtual bool call(Call& c) = 0;                                       // false: the native did not answer
    virtual int outfits(uint64_t model, uint32_t* out, int limit) = 0;    // how many, or -1 when they cannot be read

    // The game's own copies of pieces. Addresses are good for this moment only: never keep one until the next tick
    virtual Memory memory(PlacesAt& /*out*/) { return Memory::None; }
    virtual uint64_t definition(uint32_t /*kit*/) { return 0; }           // in the game's list of loaded pieces, 0 = not there
    virtual bool read_memory(uint64_t /*at*/, void* /*to*/, uint32_t /*bytes*/) { return false; }        // false: nothing read
    virtual bool write_memory(uint64_t /*at*/, const void* /*from*/, uint32_t /*bytes*/) { return false; } // 1, 4 or 8, aligned

    // nothing = not answered. That is never the same as 0, false or an empty list
    template <class T, class... A> std::optional<T> ask(uint64_t hash, const A&... args)
    {
        Call c; c.hash = hash;
        (push(c, args), ...);
        if (!call(c)) return std::nullopt;
        const uint32_t low = static_cast<uint32_t>(c.returns[0]);
        if constexpr (std::is_same_v<T, bool>) return low != 0;
        else if constexpr (std::is_same_v<T, Handle>) return Handle{c.returns[0], c.returns[1]};
        else if constexpr (std::is_same_v<T, Vec3>) return Vec3{std::bit_cast<float>(low), std::bit_cast<float>(static_cast<uint32_t>(c.returns[0] >> 32)), std::bit_cast<float>(static_cast<uint32_t>(c.returns[1]))};
        else if constexpr (std::is_same_v<T, uint64_t>) return c.returns[0];
        else if constexpr (std::is_same_v<T, float>) return std::bit_cast<float>(low); // not static_cast: 0.044 became 1026935680 that way
        else return static_cast<T>(low);
    }
    template <class... A> bool tell(uint64_t hash, const A&... args)
    {
        Call c; c.hash = hash;
        (push(c, args), ...);
        return call(c);
    }

private:
    template <class V> static void push(Call& c, const V& v)
    {
        if constexpr (std::is_same_v<V, Handle>) { c.args[c.count++] = v.lo; c.args[c.count++] = v.hi; }
        else if constexpr (std::is_same_v<V, Vec3>) {
            c.args[c.count++] = std::bit_cast<uint32_t>(v.x) | (uint64_t{std::bit_cast<uint32_t>(v.y)} << 32);
            c.args[c.count++] = std::bit_cast<uint32_t>(v.z);
        }
        else if constexpr (std::is_same_v<V, float>) c.args[c.count++] = std::bit_cast<uint32_t>(v);
        else if constexpr (std::is_pointer_v<V>) c.args[c.count++] = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(v));
        else if constexpr (sizeof(V) == 8) c.args[c.count++] = static_cast<uint64_t>(v);
        else c.args[c.count++] = static_cast<uint32_t>(v);
    }
};

// Every native Ace's live part uses.
namespace n {
constexpr uint64_t
    // outfit collections and requests (MISC, VISE)
    kNewList = 0xF3C87E2F9F2FF6B1, kReleaseList = 0x8D7FC24751107432, kInsert = 0x702229C7017811F7, kTakeOut = 0x015459341C6A1F83,
    kCopyPed = 0xB50C7619AE6B8700, kAppearance = 0xAFA09F8BEEEE7FB7, kRequestLoaded = 0xFCB8DFE9665755DB, kReleaseRequest = 0x73D9CF64D8561193,
    kListItem = 0x564953454F434931, kLoadList = 0x564953454F434C31, kModelOutfit = 0x564953454D4F5231, kApply = 0x33E80177B03DA5B6,
    // the character's records and stored pieces (MISC, PERSCHAR)
    kCopyToRecord = 0xFE3B247C095DE5E5, kRecordHandle = 0x0E21C2761D0FB0EB, kGetActive = 0x191BF9A5317725A0, kSetActive = 0xD6F4C201E1AFE58E,
    kGetStored = 0xABA6395F01117A29, kStore = 0x0FE70805F79483CA, kClearStored = 0x43B461B03BE025BF,
    // the wardrobe (INVENTORY, VISE)
    kInventoryOf = 0x5C09919CEC2DCB5D, kGuidOfItem = 0xE7A37576779202C1, kGetRow = 0x3B546F7668FF1710, kGetChild = 0xD4C7C4BB3265B7A0,
    kRemoveRow = 0x3785B81DE362C478, kWardrobeAdd = 0x5649534557524441,
    // what is going on
    kPlayerPed = 0x6471F11FF69D8A77, kPlayerCharacter = 0x6BB683FC651CCE47, kSaving = 0xF5B05E48C919637E, kAutosaveQueued = 0x0F62045B14D3B3B1,
    kSaveCount = 0x5649534553544F04, kLoadingScreen = 0x6F9A64F38E2B40A7, kFadedOut = 0x20D007B80AB8D37F, kFadingOut = 0x184772FFFD0C6410,
    kCutscene = 0x5729033625EDA6F2, kSwitching = 0xAD6886E212DF34E0, kMission = 0x5649534553544F02, kInVehicle = 0xE2DA35F466854298, kDead = 0x7736AFC7CCE82124,
    // hidden people
    kSpawn = 0x5649534554525031, kSpawnResult = 0x5649534554525231, kSpawnRelease = 0x5649534554525831, kThread = 0x9410969FAAADA3CB,
    kExists = 0xD1F0E9882BD42914, kCoords = 0x6C660BB25792A0F9, kFreeze = 0x294E68AB82610485, kVisible = 0x37B27ED0E86B4B03,
    kNoCollision = 0xB7EC78A51FA7F137, kInvincible = 0x3BD903475A3C78C9, kDeletePed = 0x066C9A3A33F10EBF, kDeleteLater = 0x18DF83E9A16B15F6;
}

} // namespace ace::live
