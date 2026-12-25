#include "notif_window.h"

#include "notifications_db.h"

namespace ui
{

    NotifWindow *g_notif = nullptr;

    // Every few seconds, only in the bell's "When notified" mode (the one that needs the count): compares the database's file signature (cheap) and reads again on a change.
    void NotifPoll()
    {
        static ULONGLONG last = 0;
        const ULONGLONG now = MonoMs();
        if (!g_notif || !g_notif->hwnd || td::g_set.showBell.load() != 2 || now - last < 3000)
            return;
        last = now;
        if (!g_notif->IsOpen())
            g_notif->Reload(false);
    }

    // Both windows get one common start time and one timer, so they slide in and out as a single unit.
    static void NotifSyncWithPanel()
    {
        if (!g_notif || !g_panel || g_panel->panelAnimation == FlyoutWindow::PanelAnimationState::Idle ||
            g_notif->panelAnimation == FlyoutWindow::PanelAnimationState::Idle)
            return;
        const ULONGLONG now = MonoMs();
        g_panel->panelAnimationStarted = now;
        g_notif->panelAnimationStarted = now;
        g_notif->syncFollower = true;
        StopFrames(g_notif->hwnd, TIMER_PANEL_ANIM);
    }
    // One timer tick. With a stacked card both windows are moved by a single batched call (one compositor frame) and
    // only then do the heavy end-of-slide steps run, so neither window ever waits for the other's re-render.
    void StepStackedFlyouts(FlyoutWindow &panel)
    {
        const bool follower = g_notif && g_notif->syncFollower && g_notif->panelAnimation != FlyoutWindow::PanelAnimationState::Idle;
        if (follower)
            g_moveBatch = BeginDeferWindowPos(2); // NULL on failure: plain moves
        panel.AdvancePanelAnimation(false, follower);
        if (follower)
            g_notif->AdvancePanelAnimation(false, true);
        if (g_moveBatch)
        {
            EndDeferWindowPos(g_moveBatch);
            g_moveBatch = nullptr;
        }
        panel.FlushSlideClip(); // widen the visible part only after both windows have moved
        if (follower)
        {
            g_notif->FlushSlideClip();
            if (g_notif->SlideClamped() && g_notif->hwnd)
                UpdateWindow(g_notif->hwnd); // its width changed: repaint it in this same frame (the panel is painted by its own tick)
        }
        if (panel.finishPending)
            panel.FinishAnimation();
        if (follower && g_notif->finishPending)
            g_notif->FinishAnimation();
    }
    void NotifOpenStacked(HMONITOR mon, const MONITORINFO &mi, int panelX, int panelY, int panelW, int bandTop, bool noAct)
    {
        if (!g_notif)
            return;
        g_notif->ShowAbove(mon, mi, panelX, panelY, panelW, bandTop, noAct, true);
        NotifSyncWithPanel(); // one start time for both ...
        if (g_panel)
            g_panel->ReleaseCloak(); // ... and both appear in the same instant, already on their way
        g_notif->ReleaseCloak();
    }
    void NotifFollowStack(int panelX, int panelY, int panelW)
    {
        if (g_notif)
            g_notif->FollowStack(panelX, panelY, panelW);
    }
    void NotifCloseStacked()
    {
        if (g_notif && g_notif->stacked && g_notif->IsOpen())
        {
            g_notif->Hide();
            NotifSyncWithPanel();
        }
    }
    void NotifCloseStandalone()
    {
        if (g_notif && !g_notif->stacked && g_notif->IsOpen())
            g_notif->Hide();
    }

    // The taskbar bell. Separate-panel mode: the notification panel replaces the TrayNest panel. Stacked mode: the TrayNest
    // panel opens (if it is not open yet) with the notification panel above it, as in the native flyout.
    void ToggleNotifications()
    {
        if (!g_notif || !g_panel)
            return;
        if (g_notif->IsOpen())
        {
            g_notif->Dismiss();
            return;
        }
        if (td::g_set.notifMode.load() == 0)
        {
            if (g_panel->IsOpen())
                g_panel->HidePanel();
            g_notif->ShowStandalone();
            return;
        }
        if (!g_panel->IsOpen())
        {
            g_panel->ShowPanel(false, true);
            return;
        }
        HMONITOR mon = MonitorFromWindow(g_panel->hwnd, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoW(mon, &mi))
        { // the panel was opened on its own (before the mode was switched): join it into a stack
            g_panel->stackMode = true;
            g_panel->collapsed = false;
            g_panel->stackK = 0.f;
            g_panel->InitTabAnim();
            g_panel->Invalidate();
            g_notif->ShowAbove(mon, mi, g_panel->panelAnimationX, g_panel->panelAnimationEndY, g_panel->panelAnimationWidth,
                               g_panel->panelWorkBottom, true);
        }
    }

} // namespace ui