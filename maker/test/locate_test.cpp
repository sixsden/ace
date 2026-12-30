// The real program file, laid out the way Windows loads it: does every pattern match once and lead to what the research found by
// hand? The file is only read. And the guarded call: another thread, changed code, an error inside.
#include "check.hpp"
#include "text.hpp"
#include "ace/maker/vise_engine.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>

using namespace ace::maker;
using check::expect;
namespace {
volatile int calls = 0;
bool __fastcall good_step(const void* p) { calls = calls + 1; return *static_cast<const uint32_t*>(p) != 0; }
bool __fastcall bad_step(const void*) { calls = calls + 1; return *reinterpret_cast<volatile int*>(uintptr_t{8}) != 0; }
Located fake(AddStep f, const uint8_t* code)
{
    Located l;
    l.tables = {0x10000, 0x10008, 0x10010, 0x10018, 0x10020};
    l.add = f;
    l.code[0].at = code; l.code[0].size = 0x20; std::memcpy(l.code[0].bytes.data(), code, 0x20);
    return l;
}
void guarded()
{
    alignas(8) static uint8_t code[0x20]{1, 2, 3};
    alignas(8) static uint64_t piece = 5, none = 0;
    const uint64_t at = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&piece));
    ViseEngine e;
    expect(!e.ready() && e.add(at) == Added::Refused, "nothing found yet: refused");
    e.use(fake(good_step, code));
    expect(e.add(at) == Added::Refused && !calls, "before the first script tick: refused");
    e.on_script_tick();
    expect(e.ready() && e.add(at) == Added::Yes && calls == 1, "on the script tick: called");
    expect(e.add(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&none))) == Added::No && calls == 2, "the game says no");
    expect(e.add(0) == Added::Refused && e.add(at + 1) == Added::Refused && e.add(0xFFFF'8000'0000'0000) == Added::Refused && calls == 2, "odd addresses: refused");
    std::thread([&] { expect(!e.ready() && e.add(at) == Added::Refused, "another thread: refused"); }).join();
    expect(calls == 2, "without a call");
    code[7] ^= 1;
    expect(!e.ready() && e.add(at) == Added::Refused && calls == 2, "the game's code has changed since the start: refused");
    code[7] ^= 1;
    expect(e.add(at) == Added::Yes, "as before: called");
    e.use(fake(bad_step, code));
    calls = 0;
    expect(e.add(at) == Added::Fault && calls == 1, "an error inside: noticed");
    expect(!e.ready() && e.add(at) == Added::Refused && calls == 1, "and never called again");
    e.use(fake(good_step, code));
    expect(!e.ready() && e.add(at) == Added::Refused, "also not another one");
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 2;
    guarded();
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) { std::cout << "FAILED: the program file is not here\n"; return 3; } // no plugin without this check
    std::vector<char> head(0x1000);
    in.read(head.data(), 0x1000);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(head.data() + reinterpret_cast<const IMAGE_DOS_HEADER*>(head.data())->e_lfanew);
    const uint32_t size = nt->OptionalHeader.SizeOfImage, stamp = nt->FileHeader.TimeDateStamp;
    auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!image) return 1;
    std::memcpy(image, head.data(), 0x1000);
    const auto* s = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
        in.clear();
        in.seekg(s->PointerToRawData);
        in.read(reinterpret_cast<char*>(image + s->VirtualAddress), std::min(s->SizeOfRawData, s->Misc.VirtualSize));
    }
    const auto at = [&](uint64_t a) { return a - reinterpret_cast<uintptr_t>(image); };
    const Located l = locate(image, size, stamp);
    std::cout << l.why << std::hex << " add " << at(reinterpret_cast<uintptr_t>(l.add)) << " pieces " << at(l.tables.pieces) << " lock " << at(l.tables.lock) << " patterns " << at(l.tables.patterns) << std::dec << "\n";
    expect(l.why.empty(), "every pattern is there once");
    expect(at(reinterpret_cast<uintptr_t>(l.add)) == 0x03E4AE00 && at(l.tables.pieces) == 0x0AB566C0 && at(l.tables.lock) == 0x098D4618 && at(l.tables.patterns) == 0x08D47538, "the places the research found");
    expect(at(l.tables.one_value) == 0x0655B780 && at(l.tables.a_list) == 0x0655B820, "the two kinds of extra files the copy code 00A02380 makes");
    constexpr uint32_t code[]{0x03E4AE00, 0x0026A9E0, 0x03E4A090, 0x03E4AF40, 0x03E4A410};
    for (std::size_t i = 0; i < 5; ++i) expect(at(reinterpret_cast<uintptr_t>(l.code[i].at)) == code[i] && l.code[i].size == 0xA0, "remembered for the check before each call: " + hex(code[i]));
    expect(!locate(image, size, 0x12345678).why.empty(), "another version: refused");
    for (const uint32_t rva : {0x03E4AE00u, 0x035E0000u, 0x027CBFE0u, 0x027CB5B3u, 0x0026A9E0u, 0x03E4A090u, 0x03E4AF40u, 0x03E4A410u, 0x00065FB0u, 0x00A02406u, 0x00A02946u}) {
        image[rva + 2] ^= 0xFF;
        const auto c = locate(image, size, stamp);
        expect(!c.why.empty() && !c.add && !c.tables.all(), "changed code at " + hex(rva) + " has to be refused: " + c.why);
        image[rva + 2] ^= 0xFF;
    }
    // jumps and addresses that lead somewhere else
    for (const uint32_t rva : {0x03E4AE77u, 0x03E4AE81u, 0x03E4AE93u, 0x027CB5BDu, 0x027CB5E8u, 0x027CC0D5u, 0x03E4AFBEu, 0x0026A9EBu, 0x0026A9FAu, 0x03E4A0B1u, 0x03E4A0C0u, 0x03E4A42Cu, 0x00065FBDu, 0x00A02403u, 0x00A02942u}) {
        int32_t jump = 0;
        std::memcpy(&jump, image + rva, 4);
        const int32_t other = jump + 16;
        std::memcpy(image + rva, &other, 4);
        const auto c = locate(image, size, stamp);
        expect(!c.why.empty() && !c.add, "an address at " + hex(rva) + " that leads elsewhere has to be refused");
        std::memcpy(image + rva, &jump, 4);
    }
    // the same code a second time somewhere else: then Ace can't know which one is right
    for (const uint32_t rva : {0x03E4AE00u, 0x035E0000u, 0x027CBFE0u, 0x027CB5B3u, 0x00A02400u, 0x00A0293Fu}) {
        uint8_t was[0x100];
        std::memcpy(was, image + 0x2000, sizeof was);
        std::memcpy(image + 0x2000, image + rva, sizeof was);
        const auto c = locate(image, size, stamp);
        expect(!c.why.empty() && !c.add, "the code of " + hex(rva) + " is there twice: refused");
        std::memcpy(image + 0x2000, was, sizeof was);
    }
    expect(locate(image, size, stamp).why.empty(), "and as it was: found again");
    std::cout << check::checks << " checks, " << check::failures << " failures\n";
    return check::failures != 0;
}
