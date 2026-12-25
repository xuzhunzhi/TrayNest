#include "engine.h"
#include "taskbar.h"
#include "ui_api.h"
#include "calendar.h"

static HANDLE g_initThread = nullptr, g_initStop = nullptr;

// Only the explorer.exe that owns the desktop (the one with the taskbar) runs alarms and the panel. The shell window
// may not exist yet while Explorer starts, so wait for it here instead of in Wh_ModInit.
static DWORD WINAPI InitThreadProc(LPVOID)
{
    HWND shell = nullptr;
    while (!(shell = GetShellWindow()))
        if (WaitForSingleObject(g_initStop, 200) == WAIT_OBJECT_0)
            return 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(shell, &pid);
    if (pid != GetCurrentProcessId() || g_shuttingDown.load())
        return 0;     // another explorer.exe (folder windows, "Show in folder"): stay idle
    td::g_eng.Load(); // before the UI starts: Load may queue the missed-alarm popup
    try
    {
        cal::Init(); // calendar data and the Google sync worker
    }
    catch (...)
    { // for example out of memory while reading a very large calendar file: the rest of the mod still starts
        Wh_Log(L"calendar start-up failed");
    }
    if (!ui::Start())
        Wh_Log(L"could not start the UI thread");
    return 0;
}

BOOL Wh_ModInit()
{
    i18n::Init();     // load built-in and per-user Windhawk storage translations\*.wklang packs
    td::g_set.Load(); // read-only, safe in every process
    if (!tb::InstallHooks())
    {
        Wh_Log(L"could not install hooks");
        return FALSE;
    }
    g_initStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_initThread = g_initStop ? CreateThread(nullptr, 0, InitThreadProc, nullptr, 0, nullptr) : nullptr;
    if (!g_initThread)
    {
        Wh_Log(L"could not start the init thread");
        if (g_initStop)
            CloseHandle(g_initStop);
        g_initStop = nullptr;
        g_shuttingDown = true;
        tb::CleanupAll();
        return FALSE;
    }
    Wh_Log(L"Initialised");
    return TRUE;
}

void Wh_ModBeforeUninit()
{
    g_shuttingDown = true;
    tb::CleanupAll();
}

void Wh_ModUninit()
{
    if (g_initStop)
        SetEvent(g_initStop);
    if (g_initThread)
    { // join first: it may still be inside ui::Start
        WaitForSingleObject(g_initThread, INFINITE);
        CloseHandle(g_initThread);
        g_initThread = nullptr;
    }
    ui::Stop();      // returns at once when the UI never started
    cal::Shutdown(); // aborts and joins every calendar thread (idempotent)
    if (g_initStop)
    {
        CloseHandle(g_initStop);
        g_initStop = nullptr;
    }
}
