#include "alerts.h"

#include "panel_window.h"

#include "sound.h"
#include "taskbar.h"

namespace ui
{

    std::vector<AlertWindow *> g_alerts;

    void SoundUpdate()
    {
        bool anyRinging = false;
        for (auto *a : g_alerts)
            anyRinging |= !a->missedList;
        if (!anyRinging)
        {
            if (snd::g_ringing)
            {
                snd::Stop();
                snd::g_ringing = false;
            }
        }
        else if (!snd::g_ringing)
        {
            AlertWindow *ringing = nullptr;
            for (auto *a : g_alerts)
                if (!a->missedList)
                    ringing = a;
            if (ringing)
            {
                snd::Play(ringing->ev.sound, true);
                snd::g_ringing = true;
            }
        }
    }

    // True only when a same-monitor taskbar currently sits above this alert in the
    // desktop z-order. This catches the late-taskbar case even when the alert's
    // rectangle did not change.
    static bool TaskbarAboveAlert(HMONITOR mon, HWND alert)
    {
        for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT))
        {
            if (w == alert)
                return false;
            if (tb::IsTaskbarWindow(w) && MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST) == mon)
                return true;
        }
        return false;
    }

    // moveOnly: the popups are already on screen; only their position is corrected (no animation, no DPI probing). It runs
    // from the tick while any popup exists: right after sign-in a missed-alarm popup can appear before the taskbar exists
    // (or before it has its final size), so the first layout may put it where the taskbar later arrives.
    void LayoutAlerts(bool moveOnly)
    {
        POINT cur;
        GetCursorPos(&cur);
        HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTOPRIMARY);
        if (moveOnly)
        {
            HWND first = nullptr;
            for (AlertWindow *a : g_alerts)
                if (a->hwnd)
                {
                    first = a->hwnd;
                    break;
                }
            if (!first)
                return;
            mon = MonitorFromWindow(first, MONITOR_DEFAULTTONEAREST); // stay on the monitor the popups are on
        }
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        for (size_t i = 0; i < g_alerts.size(); ++i)
        {
            AlertWindow *a = g_alerts[i];
            if (!a->hwnd)
                continue;
            if (moveOnly && !IsWindowVisible(a->hwnd))
                continue; // not shown yet
            if (!moveOnly)
            {
                SetWindowPos(a->hwnd, nullptr, mi.rcWork.left + 20, mi.rcWork.top + 20, 50, 50,
                             SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOSENDCHANGING);
                UINT nd = GetDpiForWindow(a->hwnd);
                if (nd && nd != a->dpi)
                {
                    a->dpi = nd;
                    a->ReleaseTarget();
                }
            }
            const float s = a->Scale();
            const int w = (int)(AlertWindow::W * s), h = (int)(a->height * s), gap = (int)(8 * s), margin = (int)(12 * s);
            const int x = mi.rcWork.right - w - margin;
            int below = 0; // total height of the alerts stacked beneath this one
            for (size_t j = 0; j < i; ++j)
                below += (int)(g_alerts[j]->height * s) + gap;
            int y = TaskbarBandTop(mon, mi, s) - margin - h - below; // above the taskbar, even an auto-hidden one
            if (y < mi.rcWork.top)
                y = mi.rcWork.top;
            if (moveOnly)
            {
                RECT cr{};
                const bool haveRect = GetWindowRect(a->hwnd, &cr) != FALSE;
                const bool geometryChanged = !haveRect || cr.left != x || cr.top != y ||
                                             cr.right - cr.left != w || cr.bottom - cr.top != h;
                const bool entering = a->animateOnNextLayout || MonoMs() - a->appearStarted < 400;
                if (TaskbarAboveAlert(mon, a->hwnd))
                {
                    // Raise without disturbing an entrance animation.
                    SetWindowPos(a->hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
                }
                else if (!entering && geometryChanged)
                {
                    SetWindowPos(a->hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_NOSENDCHANGING);
                }
                continue;
            }
            if (a->animateOnNextLayout)
            {
                a->animateOnNextLayout = false;
                a->appearStarted = MonoMs();
                a->appearX = x;
                a->appearEndY = y;
                a->appearStartY = y + (int)std::lround(10.f * s);
                a->appearWidth = w;
                a->appearHeight = h;
                if (a->compMode != 2)
                    SetLayeredWindowAttributes(a->hwnd, 0, 0, LWA_ALPHA);
                a->ShowWithMaterial(x, a->appearStartY, w, h);
                StartFrames(a->hwnd, TIMER_ALERT_ANIM);
            }
            else
            {
                StopFrames(a->hwnd, TIMER_ALERT_ANIM);
                if (a->compMode != 2)
                    SetLayeredWindowAttributes(a->hwnd, 0, a->restingAlpha, LWA_ALPHA);
                SetWindowPos(a->hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            }
            a->Invalidate();
        }
    }

    void AlertWindow::OnClick(int id, int param, bool right)
    {
        if (right)
            return;
        if (id == ID_ALERT_DISMISS)
        {
            if (ev.isAlarm && !missedList)
                td::g_eng.AlarmDismiss(ev.id);
        }
        else if (id == ID_ALERT_SNOOZE)
        {
            td::g_eng.AlarmSnooze(ev.id);
        }
        else if (id == ID_ALERT_ADD)
        { // the finished timer runs again for 1 or 5 minutes
            td::g_eng.TimerStart(ev.name, (long long)param * 60000LL);
            tb::PostRefreshAll();
        }
        else
            return;
        g_alerts.erase(std::remove(g_alerts.begin(), g_alerts.end(), this), g_alerts.end());
        SoundUpdate();
        LayoutAlerts();
        PostMessageW(hwnd, WM_UI_CLOSEALERT, 0, 0);
    }

    void PanelWindow::KeepAlertsPlaced()
    {
        if (!g_alerts.empty())
            LayoutAlerts(true);
    }
    void PanelWindow::AddAlertFor(const td::RingEvent &e)
    {
        if (g_alerts.size() >= 8)
            return;
        auto *a = new AlertWindow();
        a->ev = e;
        if (!e.isAlarm)
            a->height = 124.f + 42.f; // room for the +1 / +5 minute row
        HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kUiClass, L"TrayNest alert",
                                 WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, ModInst(), a);
        if (!h)
        {
            delete a;
            return;
        }
        a->ownedByWindow = true;
        a->dpi = GetDpiForWindow(h);
        if (!a->dpi)
            a->dpi = 96;
        a->ApplyMaterial();
        g_alerts.push_back(a);
        StopPreviewSound(); // an alert always wins over an alarm-editor preview
        snd::g_ringing = false;
        LayoutAlerts();
        SoundUpdate();
    }

    void PanelWindow::AddMissedAlert(const std::vector<td::MissedItem> &missed)
    {
        if (missed.empty() || g_alerts.size() >= 8)
            return;
        auto *a = new AlertWindow();
        a->missedList = true;
        a->items = missed;
        const int shown = (int)std::min<size_t>(missed.size(), 5);
        a->height = 66.f + 52.f * shown + (missed.size() > 5 ? 22.f : 0.f) + 52.f;
        HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kUiClass, L"TrayNest missed", WS_POPUP, 0, 0,
                                 100, 100, nullptr, nullptr, ModInst(), a);
        if (!h)
        {
            delete a;
            return;
        }
        a->ownedByWindow = true;
        a->dpi = GetDpiForWindow(h);
        if (!a->dpi)
            a->dpi = 96;
        a->ApplyMaterial();
        g_alerts.push_back(a);
        LayoutAlerts(); // silent: no SoundUpdate for a missed-items popup
    }

} // namespace ui