// A harmless stand-in for a port's game program: shows nothing, does nothing, ends by itself after some seconds.
#include <windows.h>
extern "C" __declspec(dllexport) const char texts[] = "xgameruntime xinput1_4.dll";
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR line, int)
{
    if (*line)
        Sleep(static_cast<DWORD>(_wtoi(line)) * 1000);
    return texts[0] == 0;
}
