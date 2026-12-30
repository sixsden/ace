#include "ace/maker/vise_engine.hpp"
#include "text.hpp"
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace ace::maker {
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
struct Wanted { const int16_t* pattern; std::size_t size; const uint8_t* at; int count; };
// No objects to unwind here: a bad read ends the search, not the game. One walk over the code for all patterns
bool find_all(const uint8_t* begin, const uint8_t* end, Wanted* wanted, int many)
{
    uint32_t first[256]{};
    for (int i = 0; i < many; ++i) first[static_cast<uint8_t>(wanted[i].pattern[0])] |= 1u << i;
    __try {
        for (const uint8_t* p = begin; p < end; ++p) if (const uint32_t some = first[*p])
            for (int i = 0; i < many; ++i) if ((some >> i & 1) && p + wanted[i].size <= end && matches(p, wanted[i].pattern, wanted[i].size)) { ++wanted[i].count; wanted[i].at = p; }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool same_guarded(const void* a, const void* b, std::size_t bytes)
{
    __try { return std::memcmp(a, b, bytes) == 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// 0 no, 1 yes, 2 an error inside the call
int add_guarded(AddStep fn, const void* piece)
{
    __try { return fn(piece) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 2; }
}

// Each was searched in the program file and is there exactly once (test/locate_test.cpp does it again)
struct Named { const char* name; const char* pattern; };
constexpr Named kWanted[]{
    {"storing a piece", "8B 54 24 28 31 C9 45 31 F6 E8 ? ? ? ? 8B 4C 24 2C 48 85 C0 0F 84 ? ? ? ? 89 C9 48 89 C2 48 6B C9 58 49 8D 7C 0D 68 48 89 F9 E8 ? ? ? ? 48 89 F9 E8 ? ? ? ? 41 B6 01"},                     // 027CB5B3, in 027CB3E0
    {"adding a piece", "56 57 48 83 EC 28 8B 39 85 FF 0F 84 1B 01 00 00 0F B7 41 38 48 89 CE 48 85 C0 74 53 48 8B 56 30 49 89 C0 48 89 D1 4D 89 C1 49 D1 E9 4F 8D 14 49 4D 89 CB 49 F7 D3 4E 8D 54 D1 18 4D 01 C3 "
        "41 81 7A E8 42 F3 52 A7 4D 0F 43 D9 49 0F 42 CA 4D 89 D8 4D 85 DB 7F D0 48 8D 04 40 48 8D 04 C2 48 39 C1 74 0C 81 39 42 F3 52 A7 0F 84 BC 00 00 00 BA 01 00 00 00 31 C9 E8 ? ? ? ? 31 C9 48 89 F2 E8 ? ? ? ? "
        "8B 56 04 85 D2 0F 84 9B 00 00 00 31 C9 E8 ? ? ? ? 48 85 C0"},                                                                                                                                                 // 03E4AE00
    {"the patterns", "56 57 48 8B 15 ? ? ? ? 48 85 D2 0F 84 04 01 00 00 8B 42 30 48 85 C0 74 74 41 89 C8 48 8B 52 38 41 89 C9 44 8D 50 FF 41 80 E0 7F 41 C1 E9 07 C4 C1 79 6E C0 C4 E2 79 78 C0 45 21 D1 4D 69 D9 10 0B 00 00 "
        "C4 A1 79 6F 0C 1A C5 F1 74 D0 C5 79 D7 C2 45 85 C0 74 24 49 01 D3 41 0F B7 F0 49 83 C3 10 F3 44 0F BC C6 49 69 F8 B0 00 00 00 41 39 0C 3B"},                                                                  // 035E0000
    {"emptying a place", "41 57 41 56 56 57 53 48 81 EC 30 01 00 00 85 C9 0F 84 ? ? ? ? 83 FA 16 0F 87 ? ? ? ? 0F B7 05 ? ? ? ? 48 85 C0 0F 84 ? ? ? ? 4C 8B 05 ? ? ? ? 41 B9 48 09 00 00"},                         // 027CBFE0
    {"extra files, one value", "4C 8D 2D ? ? ? ? 31 ED 48 89 44 24 28 48 83 C6 20 48 89 4C 24 30"},                                                                                                                 // 00A02400
    {"extra files, a list", "48 8D 05 ? ? ? ? 48 89 03 41 8A 46 08 88 43 08 48 C7 43 10 00 00 00 00 C7 43 18 00 00 00 00 45 0F B7 7E 18 4D 85 FF 0F 85"},                                                           // 00A0293F
};
// In the copy code of extra files (00A02380), where it makes a new object of each kind
constexpr std::size_t kOneValue = 4, kAList = 5;
// These are reached from the ones above
constexpr const char* kReserve = "56 53 48 83 EC 28 89 CB 48 8D 0D ? ? ? ? 48 89 D6 E8 ? ? ? ? 48 8B 05 ? ? ? ? 0F B6 CB 48 8D 0C 49 C1 E1 04 44 8B 44 08 08 45 89 C1 44 2B 4C 08 0C 49 39 F1";                                     // 0026A9E0
constexpr const char* kInsert = "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 68 C5 F8 29 7C 24 50 C5 F8 29 74 24 40 89 CB 48 8D 0D ? ? ? ? 48 89 D6 E8 ? ? ? ? 48 8B 05 ? ? ? ? 0F B6 CB 44 8B 3E C4 E2 79 78 3D ? ? ? ? 31 ED 48 8D 0C 49 C1 E1 04 4C 8D 34 08"; // 03E4A090
constexpr const char* kLetGo = "41 56 56 57 53 48 83 EC 28 44 8B 01 48 89 CE 45 85 C0 0F 84 0A 01 00 00 0F B7 46 38 48 85 C0 74 53 48 8B 56 30";                                                                                       // 03E4AF40
constexpr const char* kLetGoOne = "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 58 C5 F9 7F 74 24 40 48 89 CF 48 8D 0D ? ? ? ? 44 89 C6 89 D3 E8 ? ? ? ? 48 8B 57 10";                                                                // 03E4A410
constexpr const char* kLookup = "0F B6 C1 48 8D 0C 40 C1 E1 04 48 03 0D ? ? ? ? E9";                                                                                                                                                 // 00065FB0
} // namespace

Located locate(const uint8_t* base, uint64_t size, uint32_t stamp)
{
    Located out;
    if (stamp != kStamp) { out.why = "this is not the game version Ace knows"; return out; }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto each_code = [&](auto&& f) { const auto* s = IMAGE_FIRST_SECTION(nt); for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) f(base + s->VirtualAddress, base + s->VirtualAddress + s->Misc.VirtualSize); };
    std::vector<std::vector<int16_t>> patterns;
    std::vector<Wanted> wanted;
    for (auto& w : kWanted) patterns.push_back(parse(w.pattern));
    for (auto& p : patterns) wanted.push_back({p.data(), p.size(), nullptr, 0});
    bool read = true;
    each_code([&](const uint8_t* begin, const uint8_t* end) { read = find_all(begin, end, wanted.data(), static_cast<int>(wanted.size())) && read; });
    if (!read) { out.why = "the game's code can't be read"; return out; }
    for (std::size_t i = 0; i < wanted.size(); ++i) if (wanted[i].count != 1) { out.why = std::string("the game's code for ") + kWanted[i].name + " looks different"; return out; }
    const uint8_t *store = wanted[0].at, *add = wanted[1].at, *patterns_of = wanted[2].at, *clear = wanted[3].at;

    const auto target = [](const uint8_t* at) { int32_t jump = 0; std::memcpy(&jump, at, sizeof jump); return at + 4 + jump; };
    const auto is = [&](const uint8_t* at, const char* pattern) {
        const auto p = parse(pattern);
        bool inside = false;
        each_code([&](const uint8_t* begin, const uint8_t* end) { inside = inside || (at >= begin && at + 0xA0 < end); });
        return inside && matches(at, p.data(), p.size());
    };
    const uint8_t *lookup = target(store + 0x0A), *reserve = target(add + 0x77), *insert = target(add + 0x81), *let_go = target(clear + 0xF5);
    // the functions have to call each other, and use the same list and the same lock
    bool fine = target(store + 0x35) == add && target(add + 0x93) == lookup && is(lookup, kLookup) && is(reserve, kReserve) && is(insert, kInsert) && clear[0xF4] == 0xE8 && is(let_go, kLetGo) && let_go[0x7D] == 0xE8;
    const uint8_t* one = fine ? target(let_go + 0x7E) : nullptr;
    fine = fine && is(one, kLetGoOne);
    if (!fine) { out.why = "the game's code leads somewhere odd"; return out; }
    const uint8_t *lock = target(insert + 0x21), *pieces = target(insert + 0x30), *object = target(patterns_of + 0x05);
    const uint8_t *one_value = target(wanted[kOneValue].at + 3), *a_list = target(wanted[kAList].at + 3);
    fine = target(reserve + 0x0B) == lock && target(one + 0x1C) == lock && target(reserve + 0x1A) == pieces && target(lookup + 0x0D) == pieces;
    fine = fine && wanted[kAList].at == wanted[kOneValue].at + 0x53F && a_list == one_value + 0xA0; // both in the same function, both in the same table
    for (const uint8_t* p : {lock, pieces, object, one_value, a_list}) {
        bool code = false;
        each_code([&](const uint8_t* begin, const uint8_t* end) { code = code || (p >= begin && p < end); });
        fine = fine && !code && p > base && p + 0x20 <= base + size && reinterpret_cast<uintptr_t>(p) % 8 == 0;
    }
    if (!fine) { out.why = "the game's tables are at odd places"; return out; }
    const auto number = [](const uint8_t* p) { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p)); };
    out.tables = {number(pieces), number(lock), number(object), number(one_value), number(a_list)};
    out.add = reinterpret_cast<AddStep>(reinterpret_cast<uintptr_t>(add));
    std::size_t n = 0;
    for (const uint8_t* p : {add, reserve, insert, let_go, one}) { Code& c = out.code[n++]; c.at = p; c.size = static_cast<uint32_t>(c.bytes.size()); std::memcpy(c.bytes.data(), p, c.bytes.size()); }
    return out;
}

void ViseEngine::bind(vise::Host host)
{
    found_ = {};
    vise_target_image_info_v1 image{};
    image.size = sizeof image;
    if (host.target_image(&image) != VISE_OK || !image.base_address) found_.why = "the game image is not known";
    else found_ = locate(reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(image.base_address)), image.image_size, image.coff_timestamp);
    why_ = found_.why;
    if (!found_.add) { text_ = "the add step was not found: " + why_; return; }
    const auto at = [&](uint64_t a) { return "+0x" + hex(a - image.base_address, 1); };
    text_ = "found: add step " + at(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(found_.add))) + ", loaded pieces " + at(found_.tables.pieces) + ", lock " + at(found_.tables.lock) + ", patterns " + at(found_.tables.patterns);
}

void ViseEngine::on_script_tick() { thread_ = GetCurrentThreadId(); }

bool ViseEngine::ready()
{
    if (off_) return no("an error happened inside the add step: it is never called again in this session");
    if (!found_.add || !found_.tables.all()) return no(found_.why.empty() ? "the add step was not found" : found_.why);
    if (!thread_ || thread_ != GetCurrentThreadId()) return no("this is not the game's script thread");
    for (auto& c : found_.code) if (c.size && !same_guarded(c.at, c.bytes.data(), c.size)) return no("the game's code has changed since the start: another mod may have changed it");
    return true;
}

Added ViseEngine::add(uint64_t piece)
{
    if (!ready()) return Added::Refused;
    if (piece < 0x10000 || piece >= 0x7FFF'0000'0000 || piece % 8) { no("that is no address of a piece"); return Added::Refused; }
    const int r = add_guarded(found_.add, reinterpret_cast<const void*>(static_cast<uintptr_t>(piece)));
    if (r == 2) { off_ = true; no("an error happened inside the add step"); return Added::Fault; }
    return r ? Added::Yes : Added::No;
}
} // namespace ace::maker
