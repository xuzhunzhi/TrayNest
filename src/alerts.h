#pragma once

#include "winklok.h"

#include "engine.h"
#include "ui_core.h"
#include "ui_window.h"
#include "ui_panel_common.h"

namespace ui
{

    class AlertWindow : public UiWindow
    {
    public:
        td::RingEvent ev;
        bool missedList = false; // "you missed ..." popup: no sound, no snooze
        std::vector<td::MissedItem> items;
        float height = 124.f;
        static constexpr float W = 360.f, H = 124.f;
        int compMode = 0; // same material as the panel: 0 opaque, 1 simple transparency, 2 acrylic
        BYTE restingAlpha = 255;
        bool animateOnNextLayout = true;
        ULONGLONG appearStarted = 0;
        int appearX = 0, appearStartY = 0, appearEndY = 0, appearWidth = 0, appearHeight = 0;

        // Picks palette and material exactly like the panel (Windows transparency setting + Settings > Panel material).
        void ApplyMaterial()
        {
            const bool trans = TransparencyEffectsEnabled();
            const bool acrylic = trans && td::g_set.acrylic.load() != 0;
            compMode = acrylic ? 2 : trans ? 1
                                           : 0;
            grayText = compMode != 0;
            pal = LoadPalette(acrylic);
            if (alphaTarget != acrylic)
            {
                alphaTarget = acrylic;
                ReleaseTarget();
            }
            else if (rt)
                rt->SetTextAntialiasMode(grayText ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT);
            DwmStyle(hwnd, pal);
            restingAlpha = ConfigureComposition(hwnd, pal, compMode);
        }

        // The same sequence as PanelWindow::WarmUpMaterial (Simple, then Acrylic, on a window DWM is composing).
        void WarmUpMaterial()
        {
            alphaTarget = false;
            ReleaseTarget();
            restingAlpha = ConfigureComposition(hwnd, pal, 1);
            Render();
            DwmFlush();
            alphaTarget = true;
            ReleaseTarget();
            restingAlpha = ConfigureComposition(hwnd, pal, 2);
            Render();
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
            DwmFlush();
            DwmFlush();
        }

        // Shows the popup. In acrylic mode the live backdrop only comes up correctly when the material is switched on
        // a window DWM is already composing, so the window is cloaked while that happens (as for the panel).
        void ShowWithMaterial(int x, int y, int w, int h)
        {
            bool cloaked = false;
            if (compMode == 2)
            {
                const BOOL on = TRUE; // DWMWA_CLOAK
                cloaked = SUCCEEDED(DwmSetWindowAttribute(hwnd, 13, &on, sizeof(on)));
            }
            SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            if (compMode == 2)
            {
                WarmUpMaterial();
                restingAlpha = ConfigureComposition(hwnd, pal, compMode);
                Render();
                RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE | RDW_ALLCHILDREN);
            }
            if (cloaked)
            {
                const BOOL off = FALSE;
                DwmSetWindowAttribute(hwnd, 13, &off, sizeof(off));
            }
        }

        static std::wstring When(long long whenWall)
        {
            SYSTEMTIME st = td::WallToLocal(whenWall), now{};
            GetLocalTime(&now);
            auto dayIndex = [](SYSTEMTIME t)
            {
                t.wHour = t.wMinute = t.wSecond = t.wMilliseconds = 0;
                FILETIME ft{};
                SystemTimeToFileTime(&t, &ft);
                ULARGE_INTEGER u;
                u.LowPart = ft.dwLowDateTime;
                u.HighPart = ft.dwHighDateTime;
                return (long long)(u.QuadPart / 864000000000ULL);
            };
            const long long diff = dayIndex(now) - dayIndex(st);
            std::wstring day = diff == 0   ? i18n::Tr(L"Today")
                               : diff == 1 ? i18n::Tr(L"Yesterday")
                                           : DateStr(st, st.wYear == now.wYear ? L"ddd, MMM d" : L"ddd, MMM d, yyyy");
            return day + L", " + td::FmtTimeOfDay(st.wHour, st.wMinute);
        }

        void PaintMissed()
        {
            const int n = (int)items.size();
            Text(L"While you were away", RF(20, 14, W - 40, 26), 16.5f, 600, pal.text, 0, 1);
            Text(td::Fmt(n == 1 ? L"You missed 1 alarm or timer" : L"You missed %d alarms and timers", n),
                 RF(20, 38, W - 40, 20), 12.5f, 400, pal.sub, 0, 1);
            float y = 66.f;
            const int shown = std::min(n, 5);
            for (int i = 0; i < shown; ++i)
            {
                const td::MissedItem &m = items[i];
                const D2D1_RECT_F row = RF(14, y, W - 28, 46);
                RoundFill(row, 8.f, pal.card);
                RoundStroke(row, 8.f, pal.border, 1.f);
                Circle(40, y + 23, 15, pal.accent);
                Text(m.isAlarm ? L"\uEA8F" : L"\uE916", RF(25, y + 8, 30, 30), 14.f, 400, pal.onAccent, 1, 1, true);
                TextRaw(m.title, RF(64, y + 5, W - 96, 20), 13.5f, 600, pal.text, 0, 1);
                std::wstring sub = i18n::Tr(m.isAlarm ? L"Alarm  \u2022  " : L"Timer ended  \u2022  ");
                sub += When(m.whenWall);
                if (!m.isAlarm && m.totalMs > 0)
                    sub += L"  \u2022  " + td::FmtDuration(m.totalMs);
                if (m.count > 1)
                    sub += L"  \u2022  " + td::Fmt(L"%d times", m.count);
                Text(sub, RF(64, y + 24, W - 96, 18), 11.5f, 400, pal.sub, 0, 1);
                y += 52.f;
            }
            if (n > shown)
            {
                Text(td::Fmt(L"+ %d more", n - shown), RF(20, y - 2, W - 40, 20), 12.f, 400, pal.sub, 0, 1);
                y += 22.f;
            }
            Btn(RF(16, y + 6, W - 32, 34), ID_ALERT_DISMISS, 0, L"Dismiss", 1, 13.f);
        }

        void Paint() override
        {
            if (missedList)
            {
                PaintMissed();
                return;
            }
            Circle(42, 44, 22, pal.accent);
            Text(ev.isAlarm ? L"\uEA8F" : L"\uE916", RF(20, 22, 44, 44), 20.f, 400, pal.onAccent, 1, 1, true);
            TextRaw(ev.title, RF(78, 16, W - 94, 28), 17.f, 600, pal.text, 0, 1);
            Text(ev.sub, RF(78, 44, W - 94, 22), 12.5f, 400, pal.sub, 0, 1);
            const float by = height - 46;
            if (ev.isAlarm)
            {
                const float bw = (W - 40) / 2;
                Btn(RF(16, by, bw, 34), ID_ALERT_SNOOZE, 0, td::Fmt(L"Snooze %d min", ev.snoozeMin), 0, 13.f);
                Btn(RF(24 + bw, by, bw, 34), ID_ALERT_DISMISS, 0, L"Dismiss", 1, 13.f);
            }
            else
            { // a finished timer: two quiet buttons to keep going, then Dismiss (same width and rhythm as the alarm popup)
                const float bw = (W - 40) / 2;
                Btn(RF(16, by - 42, bw, 34), ID_ALERT_ADD, 1, L"+1 min", 0, 13.f);
                Btn(RF(24 + bw, by - 42, bw, 34), ID_ALERT_ADD, 5, L"+5 min", 0, 13.f);
                Btn(RF(16, by, W - 32, 34), ID_ALERT_DISMISS, 0, L"Dismiss", 1, 13.f);
            }
        }

        void OnClick(int id, int, bool right) override;

        LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) override
        {
            if (msg == WM_UI_CLOSEALERT)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            if (msg == WM_TIMER && wp == TIMER_ALERT_ANIM)
            {
                const float t = Clamp01((float)(MonoMs() - appearStarted) / 220.f);
                const float eased = EaseOutCubic(t);
                const int y = appearStartY + (int)std::lround((appearEndY - appearStartY) * eased);
                // Over the live acrylic backdrop the popup only slides (no fade), like the panel.
                if (compMode != 2)
                    SetLayeredWindowAttributes(hwnd, 0, (BYTE)std::lround((float)restingAlpha * eased), LWA_ALPHA);
                SetWindowPos(hwnd, HWND_TOPMOST, appearX, t >= 1.f ? appearEndY : y, appearWidth, appearHeight,
                             SWP_NOACTIVATE | SWP_NOSENDCHANGING);
                if (t >= 1.f)
                {
                    StopFrames(hwnd, TIMER_ALERT_ANIM);
                    if (compMode != 2)
                        SetLayeredWindowAttributes(hwnd, 0, restingAlpha, LWA_ALPHA);
                }
                return 0;
            }
            if (msg == WM_MOUSEACTIVATE)
                return MA_NOACTIVATE;
            return UiWindow::HandleMessage(msg, wp, lp);
        }
    };

    extern std::vector<AlertWindow *> g_alerts;
    void SoundUpdate();
    void LayoutAlerts(bool moveOnly = false);
} // namespace ui
