#include "real_game.hpp"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace ace::index {
namespace {
constexpr uint32_t kStamp = 0x6af783d4; // game 1.0.2.1

std::vector<int16_t> parse(const char* text) // "41 ? 57": -1 for ?
{
    std::vector<int16_t> out;
    for (const char* p = text; *p;) {
        if (*p == ' ') { ++p; continue; }
        out.push_back(*p == '?' ? int16_t{-1} : static_cast<int16_t>(std::strtol(p, nullptr, 16)));
        while (*p && *p != ' ') ++p;
    }
    return out;
}
bool matches(const uint8_t* at, const int16_t* pattern, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i) if (pattern[i] >= 0 && at[i] != static_cast<uint8_t>(pattern[i])) return false;
    return true;
}
const uint8_t* find_once(const uint8_t* begin, const uint8_t* end, const int16_t* pattern, std::size_t size, int& count)
{
    const uint8_t* found = nullptr;
    __try {
        for (const uint8_t* p = begin; p + size <= end; ++p) if (*p == static_cast<uint8_t>(pattern[0]) && matches(p, pattern, size)) { ++count; found = p; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { count = -1; }
    return found;
}
bool copy_guarded(void* to, const void* from, std::size_t bytes)
{
    __try { std::memcpy(to, from, bytes); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uint64_t list_guarded(OutfitList fn, uint64_t model)
{
    __try { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(fn(model))); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

// Each pattern was searched in the program file and is there exactly once (test/locate_test.cpp does it again)
struct Code { const char* name; const char* pattern; };
constexpr Code kList{"the outfit lists", "56 57 53 48 83 EC 20 48 8B 3D ? ? ? ? 48 85 FF 0F 94 C0 48 85 C9 0F 94 C2 08 C2 0F 85 9B 00 00 00 31 D2 45 31 C0 31 F6 E8 ? ? ? ? 48 85 C0 0F 84 88 00 00 00 8A"};                          // 00FB4C70
constexpr Code kBucket{"the models", "56 57 55 53 48 85 C9 74 4B 44 8B 15 ? ? ? ? 4D 85 D2 74 3F 49 89 D1 48 89 C8 31 D2 49 F7 F2 4C 8D 15 ? ? ? ? 48 6B D2 58 42 8B 44 12 0C 48 85 C0 74 1F 4A 8D 54 12 08 48 C1 E0 03 4C 8B 52 08 "
    "4D 89 D3 49 39 0B 74 11 49 83 C3 08 48 83 C0 F8 75 F1 31 C0 5B 5D 5F 5E C3 48 8B 42 18 4D 29 D3 B9 03 20 00 00 C4 C2 F0 F7 CB 8B 0C 88 45 84 C0 75 5E 8B 42 24 48 85 C0 74 56 41 89 CA 48 8B 52 28 41 B8 FF FF 3F 00 "
    "41 81 E2 FF FF 3F 00 41 81 FA FF FF 3F 00 41 0F 95 C3 48 C1 E0 02 31 F6 8B 1C 32 31 FF 45 39 C2 40 0F 94 C7 44 21 C3 41 39 DA 40 0F 94 C5 44 20 DD 44 39 C3 40 0F B6 DD 0F 45 FB 40 84 FF 75 8B 48 83 C6 04 48 39 F0 "
    "75 CF 4D 85 C9 74 03 41 89 09 5B 5D 5F 5E E9 ? ? ? ?"};                                                                                                                                                                      // 000BF810
constexpr Code kPool{"the descriptions of the models", "81 E1 FF FF 3F 00 81 F9 FF FF 3F 00 74 3B 48 8B 05 ? ? ? ? 89 CA 41 89 C9 C1 EA 03 41 83 E1 07 44 0F B6 04 10 48 8B 05 ? ? ? ? 48 85 C0 0F 94 C2 45 0F A3 C8 73 17 84 D2 75 17 0F AF 0D ? ? ? ? 48 8B 04 08 C3"}; // 04E929D0
constexpr Code kResident{"the loaded wardrobes", "56 48 83 EC 20 89 CE 48 8D 0D ? ? ? ? E8 ? ? ? ? 8B 05 ? ? ? ? 85 C0 74 72 41 89 F0 48 8B 15 ? ? ? ? 89 F1 FF C8 41 80 E0 7F C1 E9 07"};                                                        // 03E4C500
constexpr Code kOutfits{"the loaded outfits", "41 57 41 56 41 54 56 57 55 53 48 83 EC 40 89 CB 48 8D 0D ? ? ? ? 48 89 D6 E8 ? ? ? ? 4C 8B 35 ? ? ? ? 0F B6 C3 8B 2E 48 8D 7C 24 28 4C 8D 44 24 24 4C 8D 3C 40 48 89 FA 41 C1 E7 04"};        // 0076AE80
constexpr Code kPieces{"the loaded pieces", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 68 C5 F8 29 7C 24 50 C5 F8 29 74 24 40 89 CB 48 8D 0D ? ? ? ? 48 89 D6 E8 ? ? ? ? 48 8B 05 ? ? ? ? 0F B6 CB 44 8B 3E C4 E2 79 78 3D ? ? ? ? 31 ED 48 8D 0C 49 C1 E1 04 4C 8D 34 08"}; // 03E4A090
} // namespace

Located locate(const uint8_t* base, uint64_t size, uint32_t stamp)
{
    Located out;
    if (stamp != kStamp) { out.why = "this is not the game version Ace was made for"; return out; }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto in_code = [&](const uint8_t* p) {
        const auto* s = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if ((s->Characteristics & IMAGE_SCN_MEM_EXECUTE) && p >= base + s->VirtualAddress && p < base + s->VirtualAddress + s->Misc.VirtualSize) return true;
        return false;
    };
    const auto find = [&](const Code& c) -> const uint8_t* {
        const auto pattern = parse(c.pattern);
        const uint8_t* at = nullptr;
        int count = 0;
        const auto* s = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            int here = 0;
            if (const uint8_t* p = find_once(base + s->VirtualAddress, base + s->VirtualAddress + s->Misc.VirtualSize, pattern.data(), pattern.size(), here)) at = p;
            count = here < 0 || count < 0 ? -1 : count + here;
        }
        if (count != 1 && out.why.empty()) out.why = std::string("the game's code for ") + c.name + " looks different";
        return count == 1 ? at : nullptr;
    };
    const uint8_t *list = find(kList), *bucket = find(kBucket), *pool = find(kPool), *resident = find(kResident), *outfits = find(kOutfits), *pieces = find(kPieces);
    if (!out.why.empty()) return out;
    const auto target = [](const uint8_t* at) { int32_t jump = 0; std::memcpy(&jump, at, sizeof jump); return at + 4 + jump; };
    // these functions have to call each other, and the numbers beside each other have to be beside each other
    if (target(list + 0x2A) != bucket || target(bucket + 0xDF) != pool || target(bucket + 0x0C) != target(bucket + 0x23) + 4 || target(resident + 0x23) != target(resident + 0x15) + 8 || target(outfits + 0x13) != target(pieces + 0x21)) {
        out.why = "the game's code leads somewhere odd";
        return out;
    }
    bool fine = true;
    const auto data = [&](const uint8_t* p, unsigned align) {
        fine = fine && p > base && p + 0x20 <= base + size && reinterpret_cast<uintptr_t>(p) % align == 0 && !in_code(p);
        return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p));
    };
    Tables t;
    t.residents = data(target(resident + 0x15), 8);
    t.pieces = data(target(pieces + 0x30), 8);
    t.outfits = data(target(outfits + 0x22), 8);
    t.lists = data(target(list + 0x0A), 8);
    t.buckets = data(target(bucket + 0x23), 8);
    t.pool = data(target(pool + 0x29), 8);
    t.stride = data(target(pool + 0x40), 4);
    t.valid = data(target(pool + 0x11), 8);
    t.piece_lock = data(target(pieces + 0x21), 8);
    t.home_lock = data(target(resident + 0x0A), 8);
    t.image = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(base));
    t.image_end = t.image + size;
    if (!fine) { out.why = "the game's tables are at odd places"; return out; }
    out.tables = t;
    out.outfits = reinterpret_cast<OutfitList>(reinterpret_cast<uintptr_t>(list));
    return out;
}

std::string ViseGame::bind(vise::Host host)
{
    host_ = host;
    found_ = {};
    vise_target_image_info_v1 image{};
    image.size = sizeof image;
    if (host.target_image(&image) != VISE_OK || !image.base_address) return found_.why = "the game image is not known";
    char b[96];
    std::snprintf(b, sizeof b, "%08x-%llx", image.coff_timestamp, static_cast<unsigned long long>(image.image_size));
    build_ = b;
    found_ = locate(reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(image.base_address)), image.image_size, image.coff_timestamp);
    return found_.why;
}

bool ViseGame::read(uint64_t at, void* to, uint32_t bytes)
{
    return found_.outfits && at >= 0x10000 && at < 0x7FFF'0000'0000 && bytes <= 0x10000 && copy_guarded(to, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), bytes);
}
uint64_t ViseGame::outfit_list(uint64_t model) { return found_.outfits ? list_guarded(found_.outfits, model) : 0; }
double ViseGame::now_us()
{
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) * 1e6 / static_cast<double>(f.QuadPart);
}
bool ViseGame::call(Call& c)
{
    if (!static_cast<bool>(host_) || !host_.has_natives()) return false;
    vise::NativeCall nc{};
    for (uint32_t i = 0; i < c.count; ++i) if (!nc.push_u64(c.args[i])) return false;
    if (host_.invoke_native(c.hash, nc) != VISE_OK) return false;
    for (uint32_t i = 0; i < 4; ++i) c.returns[i] = i < nc.ctx.return_count ? nc.ctx.returns[i] : 0;
    return true;
}
} // namespace ace::index
