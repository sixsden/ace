// Stands in for vise_core.dll in user_test: remembers whether a plugin holds the keyboard and mouse.
static int g_menu = 0, g_capture = 0;
extern "C" __declspec(dllexport) void vise_core_set_menu_open(int on) { g_menu = on; }
extern "C" __declspec(dllexport) void vise_core_set_input_capture(int on) { g_capture = on; }
extern "C" __declspec(dllexport) int fake_core_held() { return g_menu || g_capture; }
