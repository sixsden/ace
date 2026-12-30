// The real program file, laid out the way Windows loads it: does every pattern match once and lead to the tables the research
// found by hand? The file is only read.
#include "real_game.hpp"
#include "tables.hpp"
#include <windows.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) { std::cout << "SKIPPED: the program file is not here\n"; return 3; }
    std::vector<char> head(0x1000);
    in.read(head.data(), 0x1000);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(head.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(head.data())->e_lfanew);
    const uint32_t size = nt->OptionalHeader.SizeOfImage;
    auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!image) return 1;
    std::memcpy(image, head.data(), 0x1000);
    const auto* s = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
        in.clear();
        in.seekg(s->PointerToRawData);
        in.read(reinterpret_cast<char*>(image + s->VirtualAddress), std::min(s->SizeOfRawData, s->Misc.VirtualSize));
    }
    using ace::index::locate;
    int failures = 0;
    const auto expect = [&](bool good, const char* what) { std::cout << (good ? "ok     " : "FAILED ") << what << "\n"; failures += !good; };
    const auto l = locate(image, size, nt->FileHeader.TimeDateStamp);
    const auto t = l.tables;
    const auto at = [&](uint64_t a) { return a - reinterpret_cast<uintptr_t>(image); };
    std::cout << l.why << std::hex << " " << at(t.residents) << " " << at(t.pieces) << " " << at(t.outfits) << " " << at(t.lists) << " " << at(t.buckets) << " " << at(t.pool) << " " << at(t.stride) << " " << at(t.valid) << " " << at(t.piece_lock) << " " << at(t.home_lock) << std::dec << "\n";
    expect(l.why.empty(), "every pattern is there once");
    expect(at(t.residents) == 0x0AB56D50 && at(t.pieces) == 0x0AB566C0 && at(t.outfits) == 0x0AB56730 && at(t.lists) == 0x078A9640, "the lists of wardrobes, pieces and outfits");
    expect(at(t.buckets) == 0x076D5CD0 && at(t.pool) == 0x076D5C98 && at(t.stride) == 0x076D5CA0 && at(t.valid) == 0x076D5CC0, "the models");
    expect(at(t.piece_lock) == 0x098D4618 && at(t.home_lock) == 0x098D45F8, "the two locks (only looked at)");
    expect(at(reinterpret_cast<uintptr_t>(l.outfits)) == 0x00FB4C70, "the function for a model's outfits");
    expect(!locate(image, size, 0x12345678).why.empty(), "another version: refused");
    for (const uint32_t rva : {0x00FB4C70u, 0x000BF810u, 0x04E929D0u, 0x03E4C500u, 0x0076AE80u, 0x03E4A090u}) {
        image[rva + 5] ^= 0xFF;
        const auto changed = locate(image, size, nt->FileHeader.TimeDateStamp);
        expect(!changed.why.empty() && !changed.outfits && !changed.tables.all(), ("changed code at " + ace::index::hex(rva) + ": " + changed.why).c_str());
        image[rva + 5] ^= 0xFF;
    }
    { // a call that leads somewhere else
        int32_t jump = 0;
        std::memcpy(&jump, image + 0x00FB4C70 + 0x2A, 4);
        const int32_t other = jump + 16;
        std::memcpy(image + 0x00FB4C70 + 0x2A, &other, 4);
        expect(!locate(image, size, nt->FileHeader.TimeDateStamp).why.empty(), "a call that leads elsewhere: refused");
        std::memcpy(image + 0x00FB4C70 + 0x2A, &jump, 4);
    }
    std::cout << failures << " failures\n";
    return failures != 0;
}
