#pragma once

#include "winklok.h"

namespace ui
{
    // Cross-thread messages posted to the panel window.
    enum : UINT
    {
        WM_UI_TOGGLE = WM_APP + 20,
        WM_UI_QUIT = WM_APP + 21,
        WM_UI_CLOSEALERT = WM_APP + 22,
        WM_UI_WHEEL = WM_APP + 23,
        WM_UI_HWHEEL = WM_APP + 24,
        WM_UI_SYNCDONE = WM_APP + 25,
        WM_UI_TOGGLE_NOTIF = WM_APP + 26,
        WM_UI_FRAME = WM_APP + 27,      // one compositor frame has passed (posted by the frame clock)
        WM_UI_CALCHANGED = WM_APP + 28  // calendar data changed on another thread: repaint
    };

    extern std::atomic<HWND> g_panelWnd;

    bool Start(); // start the UI thread (panel + alerts)
    void Stop();  // stop it and wait
    void RequestTogglePanel(bool noActivate);
    void NotifyTaskbarClockPress();
    void RequestToggleNotifications(); // the taskbar bell: toggle the notification panel
} // namespace ui
