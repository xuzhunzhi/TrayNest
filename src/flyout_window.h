#pragma once

#include "ui_window.h"
#include "engine.h"
#include "ui_panel_common.h"

namespace ui
{

    // ---------------------------------------------------------------------------------------------
    //  FlyoutWindow: what the main panel and the notification panel share. The material (acrylic / simple / opaque),
    //  the slide up from behind the taskbar and the slide back down. The panel slides out from *behind* the taskbar
    //  (z-order below it) instead of being cut by a window region over it: regions on a DWM-backdrop window flashed a
    //  grey/white strip over the taskbar and dropped the acrylic.
    // ---------------------------------------------------------------------------------------------
    class FlyoutWindow : public UiWindow
    {
    public:
        int panelWorkBottom = 0; // physical px: the line the slide is clipped at (top of the taskbar, or of the band it reserves)
        bool slideClipped = false;
        HWND slideTaskbar = nullptr;
        int slideClipY = 0; // physical px: the flyout is cut at this line (top edge of the taskbar)
        bool slideUnder = false;
        // Stacked mode slides in from the right screen edge instead of up from the taskbar.
        bool slideHorizontal = false;
        bool dockTop = false; // taskbar at the top of the screen: flyouts hang below it and slide down from it
        int slideClipX = 0;   // physical px: right edge of the monitor, the line a horizontal slide is cut at
        int panelAnimationStartX = 0, panelAnimationEndX = 0;
        bool activateAfterOpen = false;
        bool syncFollower = false; // animation is stepped by another flyout's timer (stacked mode)
        bool slideUseClip = true;  // a horizontal slide only needs the region clip when another monitor lies to the right
        int pendingClip = 0;       // opening inside a batched move: the region is widened right after the batch, never before it
        bool clipPending = false;
        // Stacked open: the first window stays cloaked (composed by DWM but invisible, shadow included) until the second is
        // ready, and both are revealed in the same instant. Otherwise the first sat at the screen edge, shadow and all,
        // while the other was still being prepared.
        bool holdCloak = false, cloakHeld = false;
        bool finishPending = false, finishOpening = false;
        bool noActMode = false;
        int compMode = 0; // 0 opaque, 1 simple transparency, 2 acrylic
        BYTE restingAlpha = 255;

        enum class PanelAnimationState
        {
            Idle,
            Opening,
            Closing
        };
        PanelAnimationState panelAnimation = PanelAnimationState::Idle;
        ULONGLONG panelAnimationStarted = 0;
        int panelAnimationX = 0, panelAnimationWidth = 0, panelAnimationHeight = 0, panelAnimationStartY = 0, panelAnimationEndY = 0;
        float startFade = 0.f, endFade = 1.f, currentFade = 1.f;

        // Hooks for the derived flyouts.
        virtual void OnCloseBegin() {}
        virtual void OnHidden() {}                          // the close animation has finished and the window is hidden
        virtual void OnMaterialApplied(bool /*acrylic*/) {} // palette / composition changed
        virtual HWND ZAnchor() { return nullptr; }          // a window to stay directly below while sliding (default: taskbar / topmost)
        bool DeferDpiChange() const override { return slideHorizontal && panelAnimation != PanelAnimationState::Idle; }

        bool IsOpen() const { return hwnd && IsWindowVisible(hwnd) && panelAnimation != PanelAnimationState::Closing; }

        // Picks palette + panel material from the Windows transparency setting and the Settings > Panel material choice.
        void ApplyComposition()
        {
            const bool trans = TransparencyEffectsEnabled();
            const bool acrylic = trans && td::g_set.acrylic.load() != 0;
            compMode = acrylic ? 2 : trans ? 1
                                           : 0;
            grayText = compMode != 0;
            if (rt)
                rt->SetTextAntialiasMode(grayText ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT);
            pal = LoadPalette(acrylic);
            if (alphaTarget != acrylic)
            {
                alphaTarget = acrylic;
                ReleaseTarget();
            }
            DwmStyle(hwnd, pal);
            restingAlpha = ConfigureComposition(hwnd, pal, compMode);
            OnMaterialApplied(acrylic);
            SetPanelFade(currentFade);
        }

        // ---------------------------------------------------------------- open / close animation
        // Opacity of the panel. Normally always 1: the open/close animation is a slide, not a fade.
        void SetPanelFade(float a)
        {
            currentFade = a;
            if (alphaTarget)
            {
                masterOpacity = Clamp01(a);
                Invalidate();
            }
            else
            {
                masterOpacity = 1.f;
                if (hwnd)
                    SetLayeredWindowAttributes(hwnd, 0, (BYTE)std::lround((float)restingAlpha * Clamp01(a)), LWA_ALPHA);
            }
        }

        // The panel slides up from behind the taskbar and back down again, exactly like the native flyouts.
        // There is deliberately no opacity fade: fading the painted surface over a system-owned acrylic
        // backdrop is what made the panel look whitish for the first and last instants.
        // While sliding, the window is clipped at the top edge of the taskbar with a window region
        // (rounded at the top, flat at the taskbar line); the region is removed once fully visible.
        void ApplySlideClip(int top) // top edge of a vertical slide, left edge of a horizontal one
        {
            if (!hwnd)
                return;
            const int w = panelAnimationWidth, h = panelAnimationHeight;
            const int clipY = slideHorizontal ? slideClipX : (slideClipY > 0 ? slideClipY : panelWorkBottom);
            const bool fromTop = dockTop && !slideHorizontal;        // the visible part is below the line
            const int vis = fromTop ? top + h - clipY : clipY - top; // horizontal slide: `top` is the left edge and `vis` the visible width
            if (clipY <= 0 || vis >= (slideHorizontal ? w : h) || (slideHorizontal && !slideUseClip))
            {
                if (slideClipped && SetWindowRgn(hwnd, nullptr, TRUE))
                    slideClipped = false;
                return;
            }
            const int r = (int)std::lround(8.f * Scale()) * 2;
            HRGN full = CreateRoundRectRgn(0, 0, w + 1, h + 1, r, r);
            if (!full)
                return;
            // Never an empty region: DWM stops tracking a window with nothing visible, and a system backdrop (acrylic)
            // set up in that state comes back flat. A thin sliver always stays visible instead.
            HRGN cut = slideHorizontal ? CreateRectRgn(0, 0, std::max(1, vis), h + 1)
                       : fromTop       ? CreateRectRgn(0, h + 1 - std::max(1, vis), w + 1, h + 1)
                                       : CreateRectRgn(0, 0, w + 1, std::max(1, vis));
            if (!cut)
            {
                DeleteObject(full);
                return;
            }
            if (CombineRgn(full, full, cut, RGN_AND) == ERROR)
            {
                DeleteObject(cut);
                DeleteObject(full);
                return;
            }
            DeleteObject(cut);
            if (!SetWindowRgn(hwnd, full, TRUE))
            { // on failure, ownership stays with us; retain the previous region and state
                DeleteObject(full);
                return;
            }
            slideClipped = true; // the system owns `full`; redraw each newly exposed strip
        }

        // Finds the bottom-docked taskbar of the monitor. The panel is kept just below it in z-order while sliding, so
        // a frame of region lag can never paint over the bar. Returns false for a non-bottom or auto-hidden bar.
        bool FindSlideTaskbar(HMONITOR mon, const MONITORINFO &mi)
        {
            slideTaskbar = nullptr;
            slideUnder = false;
            slideClipY = 0;
            if (dockTop)
            { // top bar: the panel is cut at the line below it (panelWorkBottom) and kept under the bar in z-order
                auto onMon = [&](HWND t)
                {
                    if (t && !slideTaskbar && IsWindowVisible(t) && MonitorFromWindow(t, MONITOR_DEFAULTTONULL) == mon)
                        slideTaskbar = t;
                };
                onMon(FindWindowW(L"Shell_TrayWnd", nullptr));
                for (HWND t = nullptr; !slideTaskbar && (t = FindWindowExW(nullptr, t, L"Shell_SecondaryTrayWnd", nullptr));) // from the top of the z-order
                    onMon(t);
                slideUnder = slideTaskbar != nullptr;
                slideClipY = panelWorkBottom;
                return slideUnder;
            }
            const int monW = mi.rcMonitor.right - mi.rcMonitor.left, monH = mi.rcMonitor.bottom - mi.rcMonitor.top;
            auto consider = [&](HWND t)
            {
                RECT r{};
                if (!t || slideTaskbar || !IsWindowVisible(t) || !GetWindowRect(t, &r))
                    return;
                if (MonitorFromWindow(t, MONITOR_DEFAULTTONULL) != mon)
                    return;
                const int th = r.bottom - r.top;
                if (th < 24 || r.top < mi.rcMonitor.top + monH / 2 || r.top > mi.rcMonitor.bottom - 16 ||
                    r.bottom < mi.rcMonitor.bottom - 2 || (r.right - r.left) < monW / 2)
                    return;
                slideTaskbar = t;
                slideClipY = r.top; // the panel is cut exactly at the top edge of the bar
            };
            consider(FindWindowW(L"Shell_TrayWnd", nullptr));
            for (HWND t = nullptr; !slideTaskbar && (t = FindWindowExW(nullptr, t, L"Shell_SecondaryTrayWnd", nullptr));)
                consider(t);
            slideUnder = slideTaskbar != nullptr;
            if (!slideUnder)
                slideClipY = panelWorkBottom;
            return slideUnder;
        }

        // Where a flyout rests in the z-order: topmost, or directly below its anchor (the stacked card sits below the panel,
        // so neither window's shadow ever falls over the other).
        HWND RestingZ()
        {
            HWND anchor = ZAnchor();
            return (anchor && IsWindow(anchor) && IsWindowVisible(anchor)) ? anchor : HWND_TOPMOST;
        }
        HWND SlideZ()
        {
            HWND anchor = ZAnchor();
            if (anchor && IsWindow(anchor) && IsWindowVisible(anchor))
                return anchor;
            if (slideUnder && !IsWindow(slideTaskbar))
                slideUnder = false;
            return slideUnder ? slideTaskbar : HWND_TOPMOST;
        }

        int SlideHiddenX() const { return slideClipX - std::max(2, (int)std::lround(3.f * Scale())); }
        // A horizontal slide that passes another monitor never lets the window itself reach it: the window is only as wide as the part
        // that is on this monitor (its left edge leads, so the content simply fills that part). A region alone leaves the window frame
        // and its shadow, which Windows draws around the whole rectangle, on the neighbouring screen as a trail.
        bool SlideClamped() const { return slideHorizontal && slideUseClip && slideClipX > 0; }
        int SlideW(int left, int w) const { return SlideClamped() ? std::max(2, std::min(w, slideClipX - left)) : w; }

        // A visible-but-nearly-fully-clipped window is the resting line of the slide: a few pixels stay visible so DWM
        // keeps the window (and its acrylic) alive.
        int SlideHiddenY(int h = 0) const
        {
            const int clipY = slideClipY > 0 ? slideClipY : panelWorkBottom;
            const int sliver = std::max(2, (int)std::lround(3.f * Scale()));
            return dockTop ? clipY + sliver - h : clipY - sliver; // top bar: the window's bottom edge just shows below the line
        }

        // The same sequence as switching the panel material to Simple and back to Acrylic in Settings, which is the
        // one thing that reliably produced a live acrylic panel.
        void WarmUpMaterial()
        {
            if (!hwnd)
                return;
            alphaTarget = false;
            ReleaseTarget();
            restingAlpha = ConfigureComposition(hwnd, pal, 1);
            SetPanelFade(1.f);
            Render();
            DwmFlush();
            alphaTarget = true;
            ReleaseTarget();
            restingAlpha = ConfigureComposition(hwnd, pal, 2);
            SetPanelFade(1.f);
            Render();
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
            DwmFlush();
            DwmFlush();
        }

        void BeginOpenAnimation(int x, int y, int w, int h, bool noAct)
        {
            if (!hwnd)
                return;
            StopFrames(hwnd, TIMER_PANEL_ANIM);
            const bool wasVisible = IsWindowVisible(hwnd) != FALSE;
            int startY = SlideHiddenY(h), startX = SlideHiddenX();
            if (wasVisible && panelAnimation == PanelAnimationState::Closing)
            { // re-opened while sliding away: continue from where it is
                RECT cur{};
                GetWindowRect(hwnd, &cur);
                startY = cur.top;
                startX = cur.left;
            }

            // Resize and render while hidden, before applying the slide clip. This primes the
            // Direct2D surface at its final size so the first visible frame never exposes a blank backdrop.
            if (!wasVisible)
            {
                SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
                restingAlpha = ConfigureComposition(hwnd, pal, compMode);
                Render();
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
            }

            panelAnimation = PanelAnimationState::Opening;
            panelAnimationX = x;
            panelAnimationWidth = w;
            panelAnimationHeight = h;
            panelAnimationStartY = slideHorizontal ? y : startY;
            panelAnimationEndY = y;
            panelAnimationStartX = slideHorizontal ? startX : x;
            panelAnimationEndX = x;
            startFade = endFade = 1.f;
            SetPanelFade(1.f);
            ApplySlideClip(slideHorizontal ? startX : startY); // only a thin sliver is visible
            // Beneath the taskbar in z-order and not activated yet: activating a topmost window would lift it over
            // the taskbar. It is activated once the slide has finished.
            activateAfterOpen = slideUnder && !noAct;
            // The acrylic backdrop only ever came up correctly when the material was switched on a window DWM was
            // already composing (Settings > Simple > Acrylic). Hiding the panel drops that state, so every open
            // replays exactly that switch. The window is cloaked meanwhile: composed by DWM, never seen.
            const bool warm = !wasVisible && compMode == 2;
            const bool hold = holdCloak && !wasVisible;
            bool cloaked = false;
            if (warm || hold)
            {
                const BOOL on = TRUE; // DWMWA_CLOAK
                cloaked = SUCCEEDED(DwmSetWindowAttribute(hwnd, 13, &on, sizeof(on)));
            }
            SetWindowPos(hwnd, SlideZ(), slideHorizontal ? startX : x, slideHorizontal ? y : startY, slideHorizontal ? SlideW(startX, w) : w, h,
                         SWP_SHOWWINDOW | SWP_NOACTIVATE);
            if (warm)
                WarmUpMaterial();
            if (cloaked && hold)
                cloakHeld = true; // revealed by ReleaseCloak() once the whole stack is ready
            else if (cloaked)
            {
                const BOOL off = FALSE;
                DwmSetWindowAttribute(hwnd, 13, &off, sizeof(off));
            }
            restingAlpha = ConfigureComposition(hwnd, pal, compMode);
            SetPanelFade(1.f);
            Render();
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
            DwmFlush();
            panelAnimationStarted = MonoMs();
            StartFrames(hwnd, TIMER_PANEL_ANIM);
            if (!noAct && !slideUnder)
                SetForegroundWindow(hwnd);
        }

        void FlushSlideClip()
        {
            if (!clipPending)
                return;
            clipPending = false;
            ApplySlideClip(pendingClip);
        }

        void ReleaseCloak()
        {
            if (!cloakHeld || !hwnd)
                return;
            cloakHeld = false;
            const BOOL off = FALSE;
            DwmSetWindowAttribute(hwnd, 13, &off, sizeof(off));
        }

        void BeginCloseAnimation()
        {
            OnCloseBegin();
            if (!hwnd || !IsWindowVisible(hwnd))
            {
                noActMode = false;
                return;
            }
            if (panelAnimation == PanelAnimationState::Closing)
                return;
            StopFrames(hwnd, TIMER_PANEL_ANIM);
            RECT r{};
            GetWindowRect(hwnd, &r);
            panelAnimation = PanelAnimationState::Closing;
            panelAnimationStarted = MonoMs();
            panelAnimationX = r.left;
            if (!(SlideClamped() && r.right >= slideClipX && panelAnimationWidth > r.right - r.left)) // (a window cut short by the slide keeps its full width)
                panelAnimationWidth = r.right - r.left;
            panelAnimationHeight = r.bottom - r.top;
            panelAnimationStartY = r.top;
            panelAnimationEndY = dockTop ? std::min(SlideHiddenY(panelAnimationHeight), (int)r.top) : std::max(SlideHiddenY(), (int)r.top);
            panelAnimationStartX = r.left;
            panelAnimationEndX = std::max(SlideHiddenX(), (int)r.left);
            if (slideHorizontal)
                panelAnimationEndY = r.top; // slides to the right, level
            if (slideUnder)                 // sink beneath the taskbar first (no visible change: the panel rests above the bar)
                SetWindowPos(hwnd, slideTaskbar, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            activateAfterOpen = false;
            startFade = endFade = 1.f;
            noActMode = false;
            StartFrames(hwnd, TIMER_PANEL_ANIM);
        }

        // One animation step of the window. Inside a batch (stacked mode) the move is queued so the panel and the card
        // above it reach the compositor in the same frame.
        void MoveFlyout(HWND z, int x, int y, int w, int h)
        {
            const UINT flags = SWP_NOACTIVATE | SWP_NOSENDCHANGING;
            if (g_moveBatch)
            {
                if (HDWP next = DeferWindowPos(g_moveBatch, hwnd, z, x, y, w, h, flags))
                {
                    g_moveBatch = next;
                    return;
                }
                g_moveBatch = nullptr; // the batch is gone: carry on with plain moves
            }
            SetWindowPos(hwnd, z, x, y, w, h, flags);
        }

        // flush: wait for the compositor first. A stacked card driven by the panel's timer passes false, so one
        // tick (one DwmFlush) moves both windows by exactly the same amount.
        void AdvancePanelAnimation(bool flush = false, bool deferFinish = false)
        {
            if (!hwnd || panelAnimation == PanelAnimationState::Idle)
            {
                if (hwnd)
                    StopFrames(hwnd, TIMER_PANEL_ANIM);
                return;
            }
            const bool opening = panelAnimation == PanelAnimationState::Opening;
            if (flush)
                DwmFlush(); // step in time with the compositor so the motion is even
            const float t = Clamp01((float)(MonoMsD() - (double)panelAnimationStarted) / (opening ? kSlideOpenMs : kSlideCloseMs));
            const float eased = opening ? EaseOutQuart(t) : EaseInCubic(t);
            const int y = panelAnimationStartY + (int)std::lround((panelAnimationEndY - panelAnimationStartY) * eased);
            const int x = slideHorizontal ? panelAnimationStartX + (int)std::lround((panelAnimationEndX - panelAnimationStartX) * eased) : panelAnimationX;
            const int along = slideHorizontal ? x : y; // the coordinate the slide moves along
            HWND z = SlideZ();
            if (opening)
            { // moving in: widen the visible part after the move, never before it
                MoveFlyout(z, x, y, SlideW(x, panelAnimationWidth), panelAnimationHeight);
                if (g_moveBatch)
                {
                    pendingClip = along;
                    clipPending = true;
                }
                else
                    ApplySlideClip(along);
            }
            else
            { // moving away: shrink the visible part before the move
                ApplySlideClip(along);
                MoveFlyout(z, x, y, SlideW(x, panelAnimationWidth), panelAnimationHeight);
            }
            if (t >= 1.f)
            {
                StopFrames(hwnd, TIMER_PANEL_ANIM);
                panelAnimation = PanelAnimationState::Idle;
                finishOpening = opening;
                if (deferFinish)
                    finishPending = true; // stacked: both windows get to their final place first, then both finish
                else
                    FinishAnimation();
            }
        }

        // The heavy end of a slide (hide, or re-render at rest). Never runs between the two moves of a stacked pair.
        void FinishAnimation()
        {
            finishPending = false;
            const bool opening = finishOpening;
            {
                if (!opening)
                {
                    ShowWindow(hwnd, SW_HIDE);
                    if (slideClipped)
                    {
                        SetWindowRgn(hwnd, nullptr, TRUE);
                        slideClipped = false;
                    }
                    SetPanelFade(1.f);
                    OnHidden();
                }
                else
                {
                    SetPanelFade(1.f);
                    ApplySlideClip(slideHorizontal ? panelAnimationEndX : panelAnimationEndY); // fully visible: removes the region
                    SetWindowPos(hwnd, RestingZ(), slideHorizontal ? panelAnimationEndX : panelAnimationX, panelAnimationEndY, panelAnimationWidth,
                                 panelAnimationHeight, SWP_NOACTIVATE | SWP_NOSENDCHANGING);
                    if (activateAfterOpen)
                    { // now clear of the taskbar: safe to take the foreground (and the top of the topmost band)
                        activateAfterOpen = false;
                        SetForegroundWindow(hwnd);
                    }
                    restingAlpha = ConfigureComposition(hwnd, pal, compMode);
                    Render();
                    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
                    DwmFlush();
                }
            }
        }
    };

} // namespace ui
