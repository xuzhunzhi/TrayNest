#include "time_sync.h"

#include "ui_api.h"

namespace ui
{

    // ---------------------------------------------------------------------------------------------
    //  TIME SYNC
    //  Only administrators may change the system clock, so a plain user process cannot do it directly.
    //  Order of attempts, each silent until the last:
    //    1. run `w32tm /resync` directly (works when Windows already allows it);
    //    2. otherwise run it elevated. This shows one UAC prompt per sync; nothing is installed or left behind.
    //  Runs on a worker thread and posts the result back. The worker is interruptible: shutting down sets
    //  g_syncStop, which ends every wait and terminates a non-elevated child, and the unload then joins the thread.
    // ---------------------------------------------------------------------------------------------
    std::atomic<bool> g_syncBusy{false};
    HANDLE g_syncThread = nullptr;
    HANDLE g_syncStop = nullptr; // manual-reset event: created by Start(), set by Stop()

    bool SyncStopRequested() { return g_syncStop && WaitForSingleObject(g_syncStop, 0) == WAIT_OBJECT_0; }

    // WAIT_OBJECT_0 = the process ended; anything else = timeout or shutdown.
    static DWORD WaitProcessOrStop(HANDLE proc, DWORD timeoutMs)
    {
        HANDLE hs[2] = {proc, g_syncStop};
        return WaitForMultipleObjects(g_syncStop ? 2 : 1, hs, FALSE, timeoutMs);
    }

    static bool RunHidden(const std::wstring &exe, const std::wstring &args, DWORD timeoutMs, DWORD &exitCode)
    {
        wchar_t sys[MAX_PATH] = {};
        GetSystemDirectoryW(sys, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(sys) + L"\\" + exe + L"\" " + args;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
            return false;
        const DWORD w = WaitProcessOrStop(pi.hProcess, timeoutMs);
        if (w != WAIT_OBJECT_0)
            TerminateProcess(pi.hProcess, 1);
        exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return w == WAIT_OBJECT_0;
    }

    // Runs a Microsoft-signed system tool elevated (one UAC prompt). ShellExecuteExW returns only after the prompt
    // has been answered, so a shutdown during the prompt is handled right after it returns.
    static bool RunElevated(const wchar_t *exe, const std::wstring &args, DWORD timeoutMs, DWORD &exitCode, bool &cancelled)
    {
        wchar_t sys[MAX_PATH] = {};
        GetSystemDirectoryW(sys, MAX_PATH);
        const std::wstring file = std::wstring(sys) + L"\\" + exe;
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NO_CONSOLE;
        sei.lpVerb = L"runas";
        sei.lpFile = file.c_str();
        sei.lpParameters = args.c_str();
        sei.nShow = SW_HIDE;
        sei.hwnd = g_panelWnd.load(); // owner of the UAC prompt, so that it opens in front instead of behind other windows
        cancelled = false;
        if (!ShellExecuteExW(&sei))
        {
            cancelled = GetLastError() == ERROR_CANCELLED;
            return false;
        }
        exitCode = 1;
        if (sei.hProcess)
        {
            if (!SyncStopRequested())
                WaitProcessOrStop(sei.hProcess, timeoutMs); // an elevated child cannot be terminated from here
            GetExitCodeProcess(sei.hProcess, &exitCode);
            CloseHandle(sei.hProcess);
        }
        return true;
    }

    // The Windows Time service is trigger-started, so it may not be running yet.
    static bool W32TimeRunning()
    {
        bool running = false;
        SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (scm)
        {
            SC_HANDLE svc = OpenServiceW(scm, L"w32time", SERVICE_QUERY_STATUS);
            if (svc)
            {
                SERVICE_STATUS st{};
                if (QueryServiceStatus(svc, &st))
                    running = st.dwCurrentState == SERVICE_RUNNING;
                CloseServiceHandle(svc);
            }
            CloseServiceHandle(scm);
        }
        return running;
    }

    static DWORD WINAPI SyncThreadProc(LPVOID)
    {
        SyncResult result = SYNC_FAILED;
        DWORD ec = 1;
        if (RunHidden(L"w32tm.exe", L"/resync /force", 10000, ec) && ec == 0)
            result = SYNC_OK;
        else if (!g_shuttingDown.load() && !SyncStopRequested())
        {
            // One UAC prompt for this sync only. When the service is stopped, start it in the same elevated step.
            bool cancelled = false;
            const bool launched = W32TimeRunning()
                                      ? RunElevated(L"w32tm.exe", L"/resync /force", 20000, ec, cancelled)
                                      : RunElevated(L"cmd.exe", L"/c %SystemRoot%\\System32\\net.exe start w32time & %SystemRoot%\\System32\\w32tm.exe /resync /force", 30000, ec, cancelled);
            if (!launched)
                result = cancelled ? SYNC_CANCELLED : SYNC_FAILED;
            else
                result = ec == 0 ? SYNC_OK : SYNC_FAILED;
        }
        HWND h = g_panelWnd.load();
        if (h && !g_shuttingDown.load())
            PostMessageW(h, WM_UI_SYNCDONE, (WPARAM)result, 0);
        g_syncBusy = false;
        return 0;
    }

    bool StartTimeSync()
    {
        if (g_syncBusy.exchange(true))
            return false;
        if (g_syncThread)
        {
            CloseHandle(g_syncThread);
            g_syncThread = nullptr;
        }
        g_syncThread = CreateThread(nullptr, 0, SyncThreadProc, nullptr, 0, nullptr);
        if (!g_syncThread)
        {
            g_syncBusy = false;
            return false;
        }
        return true;
    }

} // namespace ui