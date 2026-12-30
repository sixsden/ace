// The two shared switches of vise_core.dll, with a memory, so that the test can see that Ace always lets go of them.
#include <cstdint>
namespace { int menu, capture, changes; }
extern "C" {
__declspec(dllexport) void vise_core_set_menu_open(std::int32_t on) { menu = on; ++changes; }
__declspec(dllexport) void vise_core_set_input_capture(std::int32_t on) { capture = on; ++changes; }
__declspec(dllexport) int fake_flags(int* count) { *count = changes; return menu + 2 * capture; }
}
