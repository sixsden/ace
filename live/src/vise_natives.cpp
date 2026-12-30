#include "ace/live/vise_natives.hpp"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace ace::live {
namespace {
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
// No objects to unwind here: a bad read ends the search, not the game.
const uint8_t* find_once(const uint8_t* begin, const uint8_t* end, const int16_t* pattern, std::size_t size, int& count)
{
    const uint8_t* found = nullptr;
    __try {
        for (const uint8_t* p = begin; p + size <= end; ++p) if (matches(p, pattern, size)) { ++count; found = p; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { count = -1; }
    return found;
}
int read_list(ViseNatives::OutfitList list_of, uint64_t model, uint32_t* out, int limit)
{
    __try {
        const auto* list = static_cast<const uint8_t*>(list_of(model));
        if (!list) return 0;
        const uint32_t n = *reinterpret_cast<const uint32_t*>(list + 4);
        const uint8_t* rows = *reinterpret_cast<const uint8_t* const*>(list + 8);
        if (!n) return 0;
        if (!rows || n > 4096) return -1;
        int count = 0;
        for (uint32_t i = 0; i < n && count < limit; ++i)
            if (const uint32_t hash = *reinterpret_cast<const uint32_t*>(rows + 0x20 * std::size_t{i})) out[count++] = hash;
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Plain guarded copies. __try catches an address that is not there. It can't catch one that belongs to something else by
// now: that is why stored.cpp checks everything first, in the same tick, and never keeps an address.
bool copy_guarded(void* to, const void* from, std::size_t bytes)
{
    __try { std::memcpy(to, from, bytes); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool store_guarded(uint64_t at, uint64_t value, uint32_t bytes) // one move of the right size: nobody can see half of it
{
    __try {
        if (bytes == 8) *reinterpret_cast<volatile uint64_t*>(static_cast<uintptr_t>(at)) = value;
        else if (bytes == 4) *reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(at)) = static_cast<uint32_t>(value);
        else *reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(at)) = static_cast<uint8_t>(value);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uint64_t look_up_guarded(ViseNatives::Lookup fn, uint32_t kit)
{
    __try { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(fn(0, kit))); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool user_address(uint64_t at, uint32_t bytes) { return at >= 0x10000 && at < 0x7FFF'0000'0000 && bytes <= 0x10000; }
} // namespace

// Three patterns in the game's code (build 1.0.2.1), each checked against the program file. The stamp has to fit too: the
// size of a version inside a piece (0xB8) is in none of them. Anything odd means: no memory at all, never a guess.
void ViseNatives::find_memory(const uint8_t* base, uint64_t size, uint32_t stamp)
{
    if (stamp != 0x6af783d4) { memory_text_ = "stored pieces can't be checked: this is not the game build Ace was made for"; return; }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    static const auto store = parse("41 83 F8 16 0F 87 ? ? ? ? 0F B7 05 ? ? ? ? 48 85 C0 0F 84 ? ? ? ? 89 CB 48 8B 0D ? ? ? ? BE 48 09 00 00");
    static const auto find = parse("8B 54 24 28 31 C9 45 31 F6 E8 ? ? ? ? 8B 4C 24 2C 48 85 C0 0F 84 ? ? ? ? 89 C9 48 89 C2 48 6B C9 58 49 8D 7C 0D 68 "
                                   "48 89 F9 E8 ? ? ? ? 48 89 F9 E8 ? ? ? ? 41 B6 01");
    static const auto expect = parse("0F B6 C1 48 8D 0C 40 C1 E1 04 48 03 0D ? ? ? ? E9");
    const uint8_t *a = nullptr, *b = nullptr;
    int as = 0, bs = 0;
    const auto sections = [&](auto&& f) { const auto* s = IMAGE_FIRST_SECTION(nt); for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) f(base + s->VirtualAddress, base + s->VirtualAddress + s->Misc.VirtualSize); };
    sections([&](const uint8_t* begin, const uint8_t* end) {
        if (const uint8_t* at = find_once(begin, end, store.data(), store.size(), as)) a = at;
        if (as == 1 && a >= begin && a + 0x1AD + find.size() < end && matches(a + 0x1AD, find.data(), find.size())) { b = a + 0x1AD; ++bs; }
    });
    if (as != 1 || bs != 1) { memory_text_ = "stored pieces can't be checked: the game's code looks different"; return; }
    const auto target = [](const uint8_t* at) { int32_t jump = 0; std::memcpy(&jump, at, sizeof jump); return at + 4 + jump; };
    const uint8_t *count = target(a + 0x0D), *table = target(a + 0x1F), *lookup = target(b + 0x0A);
    bool in_code[3]{};
    sections([&](const uint8_t* begin, const uint8_t* end) {
        const uint8_t* all[3]{count, table, lookup};
        for (int i = 0; i < 3; ++i) in_code[i] = in_code[i] || (all[i] >= begin && all[i] + expect.size() < end);
    });
    const auto data = [&](const uint8_t* p, unsigned align) { return p > base && p + 8 <= base + size && reinterpret_cast<uintptr_t>(p) % align == 0; };
    if (in_code[0] || in_code[1] || !in_code[2] || !data(count, 2) || !data(table, 8) || !matches(lookup, expect.data(), expect.size())) {
        memory_text_ = "stored pieces can't be checked: the game's code leads somewhere odd";
        return;
    }
    places_ = {static_cast<uint64_t>(reinterpret_cast<uintptr_t>(table)), static_cast<uint64_t>(reinterpret_cast<uintptr_t>(count))};
    lookup_ = reinterpret_cast<Lookup>(reinterpret_cast<uintptr_t>(lookup));
    char t[128];
    std::snprintf(t, sizeof t, "stored pieces found: table +0x%llX, count +0x%llX, lookup +0x%llX", static_cast<unsigned long long>(table - base), static_cast<unsigned long long>(count - base), static_cast<unsigned long long>(lookup - base));
    memory_text_ = t;
}

Memory ViseNatives::memory(PlacesAt& out) { out = places_; return lookup_ && places_.table && places_.count ? Memory::Ready : Memory::Refused; }
uint64_t ViseNatives::definition(uint32_t kit) { return lookup_ ? look_up_guarded(lookup_, kit) : 0; }
bool ViseNatives::read_memory(uint64_t at, void* to, uint32_t bytes)
{
    return lookup_ && user_address(at, bytes) && copy_guarded(to, reinterpret_cast<const void*>(static_cast<uintptr_t>(at)), bytes);
}
bool ViseNatives::write_memory(uint64_t at, const void* from, uint32_t bytes)
{
    if (!lookup_ || !user_address(at, bytes) || (bytes != 1 && bytes != 4 && bytes != 8) || at % bytes || (at >= image_ && at < image_end_)) return false;
    uint64_t value = 0;
    std::memcpy(&value, from, bytes);
    return store_guarded(at, value, bytes);
}

void ViseNatives::bind(vise::Host host)
{
    host_ = host;
    outfits_ = nullptr;
    places_ = {}; lookup_ = nullptr; image_ = image_end_ = 0;
    memory_text_ = "stored pieces can't be checked: the game image is not known";
    vise_target_image_info_v1 image{};
    image.size = sizeof image;
    if (host.target_image(&image) != VISE_OK || !image.base_address) { text_ = "the game image is not known: outfits cannot be listed"; return; }
    char b[96];
    std::snprintf(b, sizeof b, "%08x-%llx", image.coff_timestamp, static_cast<unsigned long long>(image.image_size));
    build_ = b;
    const auto* base = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(image.base_address));
    image_ = image.base_address;
    image_end_ = image_ + image.image_size;
    find_memory(base, image.image_size, image.coff_timestamp);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    // VISE's own pattern (hooks.model_outfits, build 1.0.2.1); its first call is the list. Proven in the real game.
    static const auto from = parse("41 57 41 56 56 57 53 48 83 EC 40 44 89 CE 4C 89 C7 89 D3 49 89 CE E8 ? ? ? ? 48 85 C0 74 ? "
                                   "8B 48 04 48 85 C9 74 ? 48 8B 40 08 48 C1 E1 05 31 D2 39 1C 10 74 ? 48 83 C2 20 48 39 D1 75 ?");
    static const auto expect = parse("56 57 53 48 83 EC 20 48 8B 3D ? ? ? ? 48 85 FF 0F 94 C0 48 85 C9 0F 94 C2 08 C2");
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        const uint8_t* begin = base + section->VirtualAddress;
        const uint8_t* end = begin + section->Misc.VirtualSize;
        int count = 0;
        const uint8_t* at = find_once(begin, end, from.data(), from.size(), count);
        if (count != 1) continue;
        int32_t jump = 0;
        std::memcpy(&jump, at + 0x17, sizeof jump);
        const uint8_t* target = at + 0x17 + 4 + jump;
        if (target >= begin && target + expect.size() < end && matches(target, expect.data(), expect.size())) {
            outfits_ = reinterpret_cast<OutfitList>(reinterpret_cast<uintptr_t>(target));
            std::snprintf(b, sizeof b, "outfit list found at +0x%llX", static_cast<unsigned long long>(target - base));
            text_ = b;
            return;
        }
    }
    text_ = "the outfit list was not found: this is not the game build Ace was made for"; // never guess an address
}

bool ViseNatives::call(Call& c)
{
    if (!static_cast<bool>(host_) || !host_.has_natives()) return false;
    vise::NativeCall nc{};
    for (uint32_t i = 0; i < c.count; ++i) if (!nc.push_u64(c.args[i])) return false;
    if (host_.invoke_native(c.hash, nc) != VISE_OK) return false;
    for (uint32_t i = 0; i < 4; ++i) c.returns[i] = i < nc.ctx.return_count ? nc.ctx.returns[i] : 0;
    return true;
}

int ViseNatives::outfits(uint64_t model, uint32_t* out, int limit) { return outfits_ ? read_list(outfits_, model, out, limit) : -1; }

} // namespace ace::live
