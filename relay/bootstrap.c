/* Windows launcher for the adjacent private CPython runtime. */
#include <windows.h>
#include <wchar.h>
#ifndef ENTRY
#define ENTRY L"launcher.py"
#endif
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int show)
{
    WCHAR root[MAX_PATH], exe[MAX_PATH], cmd[2*MAX_PATH+100], *tail;
    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    DWORD length=GetModuleFileNameW(NULL,root,MAX_PATH);
    if (!length || length>=MAX_PATH-42 || !(tail=wcsrchr(root,L'\\'))) {
        MessageBoxW(NULL,L"Extraire RetroPrompt dans un dossier plus court.",L"RetroPrompt",MB_ICONERROR);
        return 1;
    }
    *tail=0;
    wcscpy(exe,root); wcscat(exe,L"\\runtime\\bin\\pythonw.exe");
    wcscpy(cmd,L"\""); wcscat(cmd,exe); wcscat(cmd,L"\" -E -s -B \"");
    wcscat(cmd,root); wcscat(cmd,L"\\app\\" ENTRY L"\"");
    ZeroMemory(&startup,sizeof(startup)); startup.cb=sizeof(startup);
    if (!CreateProcessW(exe,cmd,NULL,NULL,FALSE,0,NULL,root,&startup,&process)) {
        MessageBoxW(NULL,L"Extraire le ZIP complet avant de lancer RetroPrompt.",L"RetroPrompt",MB_ICONERROR); return 1;
    }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    return 0;
}
