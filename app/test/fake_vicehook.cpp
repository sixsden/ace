// The part of ViceHook.dll that keeps polled keys from the game, as vicehook_dll.cpp does it: every tick begins by clearing the block, and only
// the one on top of the list of owners gets it back at once. Everybody else has to ask again in its own tick.
#include <windows.h>
#include <cstdint>
#include <iterator>
#include <vector>
namespace { std::uint32_t block; int last; struct Owner { int id; std::uint32_t block; }; std::vector<Owner> owners; }
extern "C" {
__declspec(dllexport) void blockGameInput(std::uint32_t what) { block |= what; }
__declspec(dllexport) int inputOwnerPush(HMODULE module, const char* name, std::uint32_t what) { if (!module || !name || !*name) return 0; owners.push_back({++last, what}); return last; }
__declspec(dllexport) BOOL inputOwnerPop(int id) { return std::erase_if(owners, [&](const Owner& o) { return o.id == id; }) != 0; }
__declspec(dllexport) void fake_vh_tick() { block = owners.empty() ? 0 : owners.back().block; }
__declspec(dllexport) std::uint32_t fake_vh_block(int* count) { *count = static_cast<int>(std::size(owners)); return block; }
}
