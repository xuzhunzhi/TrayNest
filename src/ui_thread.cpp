#include "ui_core.h"
#include "ui_api.h"
#include "ui_panel_common.h"
#include "panel_window.h"
#include "notif_window.h"
#include "alerts.h"
#include "notifications_db.h"
#include "sound.h"
#include "time_sync.h"
#include "rich_text.h"
#include "taskbar.h"
#include "calendar.h"
#include "engine.h"

namespace ui
{

    static bool g_uiOk = false;

    static bool InitFactories()
    {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void **)&g_d2d)))
            return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&g_dw)))
            return false;
        g_uiFont = FontExists(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
        rich::g_monoFont = FontExists(L"Cascadia Mono") ? L"Cascadia Mono" : L"Consolas";
        rich::g_mathFont = FontExists(L"Cambria Math") ? L"Cambria Math" : L"Segoe UI Symbol";
        g_iconFont = FontExists(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
        return true;
    }

    static DWORD WINAPI UiThreadProc(LPVOID evt)
    {
        const HRESULT coInitResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool comInitialized = SUCCEEDED(coInitResult);
        wpn::CleanupLeftovers(); // a database copy left by a crashed session is removed before anything is read
        bool ok = comInitialized && InitFactories() && RegisterUiClass();
        if (ok)
        {
            g_panel = new PanelWindow();
            ok = g_panel->Create();
            if (!ok)
            {
                if (g_panel->hwnd)
                    DestroyWindow(g_panel->hwnd); // a half-built panel (an EDIT failed to create) must not stay alive with dangling user data
                delete g_panel;
                g_panel = nullptr;
            }
        }
        if (ok)
        {
            g_panelWnd = g_panel->hwnd;
            SetTimer(g_panel->hwnd, TIMER_TICK, 100, nullptr);
            g_notif = new NotifWindow(); // optional: without it the bell simply does nothing
            if (g_notif->Create())
                g_notifWnd = g_notif->hwnd;
            else
            {
                delete g_notif;
                g_notif = nullptr;
            }
        }
        g_uiOk = ok;
        SetEvent((HANDLE)evt);
        if (ok)
        {
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            {
                HWND ph = g_panel->hwnd;
                if (ph && (msg.hwnd == ph || IsChild(ph, msg.hwnd)))
                {
                    // Ctrl+A selects all in any panel text field (plain EDIT controls do not do this themselves).
                    if (msg.message == WM_KEYDOWN && msg.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
                    {
                        wchar_t cls[16] = {};
                        GetClassNameW(msg.hwnd, cls, 16);
                        if (!_wcsicmp(cls, L"Edit"))
                        {
                            SendMessageW(msg.hwnd, EM_SETSEL, 0, -1);
                            continue;
                        }
                    }
                    if (IsDialogMessageW(ph, &msg))
                        continue;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        // teardown
        g_panelWnd = nullptr;
        g_notifWnd = nullptr;
        wpn::Shutdown(); // the notification reader is cancelled and joined before anything it uses goes away
        if (g_panel && g_panel->hwnd)
            g_panel->FlushNote();
        RemoveWheelHook();
        std::vector<AlertWindow *> alerts = g_alerts;
        g_alerts.clear();
        for (auto *a : alerts)
            if (a->hwnd)
                DestroyWindow(a->hwnd);
        snd::Stop();
        snd::g_ringing = false;
        snd::g_waves.clear();
        if (g_notif)
        {
            if (g_notif->hwnd)
                DestroyWindow(g_notif->hwnd);
            delete g_notif;
            g_notif = nullptr;
        }
        wpn::Release();
        fclk::Shutdown();
        if (g_panel)
        {
            if (g_panel->hwnd)
                DestroyWindow(g_panel->hwnd);
            delete g_panel;
            g_panel = nullptr;
        }
        rich::Release();
        ReleaseFormats();
        ReleaseRingGeo();
        if (g_dw)
        {
            g_dw->Release();
            g_dw = nullptr;
        }
        if (g_d2d)
        {
            g_d2d->Release();
            g_d2d = nullptr;
        }
        if (g_uiClassRegistered)
        {
            UnregisterClassW(kUiClass, ModInst());
            g_uiClassRegistered = false;
        }
        if (comInitialized)
            CoUninitialize();
        return 0;
    }

    bool Start()
    {
        HANDLE evt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!evt)
            return false;
        g_syncStop = CreateEventW(nullptr, TRUE, FALSE, nullptr); // created before any thread that uses it
        g_thread = CreateThread(nullptr, 0, UiThreadProc, evt, 0, &g_threadId);
        if (!g_thread)
        {
            CloseHandle(evt);
            if (g_syncStop)
                CloseHandle(g_syncStop);
            g_syncStop = nullptr;
            return false;
        }
        // The UI thread always signals once its start-up has finished (successfully or not). Never give up
        // early: returning while it still runs would let the module be unloaded under it.
        WaitForSingleObject(evt, INFINITE);
        CloseHandle(evt);
        if (!g_uiOk)
        {
            WaitForSingleObject(g_thread, INFINITE); // join before reporting failure
            CloseHandle(g_thread);
            g_thread = nullptr;
            if (g_syncStop)
                CloseHandle(g_syncStop);
            g_syncStop = nullptr;
            return false;
        }
        return true;
    }

    void Stop()
    {
        if (!g_thread)
            return;
        if (g_syncStop)
            SetEvent(g_syncStop); // interrupt the sync worker first; it winds down while the UI thread stops
        HWND h = g_panelWnd.load();
        if (h)
            PostMessageW(h, WM_UI_QUIT, 0, 0);
        else
            PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
        // No timeouts: when Wh_ModUninit returns, no thread of this module may still be running.
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
        g_thread = nullptr;
        if (g_syncThread)
        {
            WaitForSingleObject(g_syncThread, INFINITE);
            CloseHandle(g_syncThread);
            g_syncThread = nullptr;
        }
        if (g_syncStop)
        {
            CloseHandle(g_syncStop);
            g_syncStop = nullptr;
        }
    }

    void NotifyTaskbarClockPress() { g_clockTogglePendingUntil = MonoMs() + 700; }

    void RequestToggleNotifications()
    {
        HWND h = g_panelWnd.load();
        if (h)
            PostMessageW(h, WM_UI_TOGGLE_NOTIF, 0, 0);
        else
            g_clockTogglePendingUntil = 0;
    }

    void RequestTogglePanel(bool noActivate)
    {
        HWND h = g_panelWnd.load();
        if (h)
            PostMessageW(h, WM_UI_TOGGLE, noActivate ? 1 : 0, 0);
        else
            g_clockTogglePendingUntil = 0;
    }


} // namespace ui