/* RetroPrompt GPL-3.0-only. The client does not use arguments or C constructors. */
#include <windows.h>
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int);

void rp_entry(void)
{
    STARTUPINFOA startup = {0};
    startup.cb = sizeof(startup);
    GetStartupInfoA(&startup);
    ExitProcess(WinMain(GetModuleHandleA(NULL), NULL, GetCommandLineA(),
        (startup.dwFlags & STARTF_USESHOWWINDOW) ? startup.wShowWindow : SW_SHOWDEFAULT));
}
