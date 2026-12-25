#pragma once

#include "winklok.h"

#include "engine.h"
#include "ui_api.h"

namespace ui
{

    // ---- time ------------------------------------------------------------------------------------------------------
    // GetTickCount64 only advances in steps of the system timer tick (10-16 ms), which makes every eased animation
    // stutter however fast frames are produced. All UI timing uses the performance counter instead.
    inline double MonoMsD()
    {
        static const double msPerCount = []
        {
            LARGE_INTEGER f{};
            QueryPerformanceFrequency(&f);
            return 1000.0 / (double)f.QuadPart;
        }();
        LARGE_INTEGER c{};
        QueryPerformanceCounter(&c);
        return (double)c.QuadPart * msPerCount;
    }
    inline ULONGLONG MonoMs() { return (ULONGLONG)MonoMsD(); }

    // ---- UI timers / messages ----
    enum
    {
        TIMER_TICK = 1,
        TIMER_DEACTIVATE_CHECK,
        TIMER_PANEL_ANIM,
        TIMER_CONTENT_ANIM,
        TIMER_INTERACTION_ANIM,
        TIMER_SCROLL_ANIM,
        TIMER_ALERT_ANIM,
        TIMER_STATUS_ANIM,
        TIMER_TAB_ANIM,
        TIMER_NOTE_SAVE,
        TIMER_ABOUT_ANIM,
        TIMER_NOTIF_REFRESH,
        TIMER_STACK_ANIM,
        TIMER_TODO_ANIM,
        TIMER_CAL_HOVER,
        TIMER_CAL_REARM,
        TIMER_SYNC_SPIN
    };

    // ---- shared globals (defined in ui_core.cpp) ----
    extern ID2D1Factory *g_d2d;
    extern std::map<int, std::vector<ID2D1PathGeometry *>> g_ringGeo;
    extern IDWriteFactory *g_dw;
    extern std::wstring g_uiFont, g_iconFont;
    extern std::map<std::wstring, IDWriteTextFormat *> g_fmt;
    extern const wchar_t kUiClass[];
    extern bool g_uiClassRegistered;
    extern std::atomic<HWND> g_notifWnd;
    extern HDWP g_moveBatch;
    extern std::atomic<ULONGLONG> g_clockTogglePendingUntil;
    extern HANDLE g_thread;
    extern DWORD g_threadId;
    extern HWND g_touchpadCapableWindow;
    extern HWND g_touchpadPanelWindow;
    using WkRegisterTouchpadCapableWindow_t = BOOL(WINAPI *)(HWND, BOOL);
    WkRegisterTouchpadCapableWindow_t ResolveRegisterTouchpadCapableWindow();

    inline bool IsFlyoutHwnd(HWND h)
    {
        return h && (h == g_panelWnd.load() || h == g_notifWnd.load());
    }

    // ---- colors ---------------------------------------------------------------------
    using Col = D2D1_COLOR_F;
    inline Col C(float r, float g, float b, float a = 1.f) { return Col{r, g, b, a}; }
    inline Col Hex(unsigned rgb, float a = 1.f)
    {
        return C(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a);
    }
    inline Col Mix(Col a, Col b, float t)
    {
        t = std::min(1.f, std::max(0.f, t));
        return C(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }
    inline Col Fade(Col c, float t)
    {
        c.a *= std::min(1.f, std::max(0.f, t));
        return c;
    } // same colour, scaled alpha

    // Easing helpers shared by panel, content, hover, tab and scroll transitions.
    inline float Clamp01(float t) { return std::min(1.f, std::max(0.f, t)); }
    inline float EaseOutCubic(float t)
    {
        t = Clamp01(t);
        return 1.f - std::pow(1.f - t, 3.f);
    }
    inline float EaseInOutCubic(float t)
    {
        t = Clamp01(t);
        return t < 0.5f ? 4.f * t * t * t : 1.f - std::pow(-2.f * t + 2.f, 3.f) / 2.f;
    }

    inline float EaseOutQuart(float t)
    {
        t = Clamp01(t);
        return 1.f - std::pow(1.f - t, 4.f);
    }
    inline float EaseInCubic(float t)
    {
        t = Clamp01(t);
        return t * t * t;
    }

    // Frame-rate independent glide towards a target. Every scrollable surface (wheel, precision touchpad,
    // touch momentum, calendar months, laps, notes) uses this, so they all share one gliding feel.

    struct Smooth
    {
        float pos = 0.f, target = 0.f;
        bool Active() const { return std::fabs(target - pos) > 0.02f; }
        void Jump(float v) { pos = target = v; }
        // Advances by dtMs; tauMs is the time constant (smaller = snappier). Returns true while moving.
        bool Step(float dtMs, float tauMs)
        {
            if (!Active())
            {
                pos = target;
                return false;
            }
            pos += (target - pos) * (1.f - std::exp(-dtMs / tauMs));
            if (std::fabs(target - pos) < 0.04f)
                pos = target;
            return Active();
        }
    };

    // A tiny from -> to tween (t0 == 0 means settled).
    struct Anim
    {
        float from = 0.f, to = 0.f;
        ULONGLONG t0 = 0;
        float Value(float durMs, bool out) const
        {
            if (!t0)
                return to;
            float t = (float)(MonoMsD() - (double)t0) / durMs;
            return from + (to - from) * (out ? EaseOutCubic(t) : EaseInOutCubic(t));
        }
        bool Running(float durMs) const { return t0 && (float)(MonoMs() - t0) < durMs; }
        void Go(float target, float current)
        {
            from = current;
            to = target;
            t0 = MonoMs();
        }
        void Set(float v)
        {
            from = to = v;
            t0 = 0;
        }
    };


    struct Palette
    {
        Col bg, card, cardHover, text, sub, accent, accentHover, onAccent, border, danger, dangerHover, track, field;
        bool dark = true, trans = false;
    };


    inline D2D1_RECT_F RF(float x, float y, float w, float h) { return D2D1_RECT_F{x, y, x + w, y + h}; }
    inline D2D1_RECT_F Inset(D2D1_RECT_F r, float dx, float dy) { return D2D1_RECT_F{r.left + dx, r.top + dy, r.right - dx, r.bottom - dy}; }
    inline float RW(const D2D1_RECT_F &r) { return r.right - r.left; }
    inline float RH(const D2D1_RECT_F &r) { return r.bottom - r.top; }

    // Windows' taskbar calendar reads these two per-user entries for its secondary clocks.
    // Keep this read-only: TrayNest follows the clocks configured by Windows and never changes them.
    struct AdditionalClock
    {
        std::wstring label;
        DYNAMIC_TIME_ZONE_INFORMATION timeZone{};
    };

    inline constexpr float kTouchpadGain = 2.f;
    inline constexpr float kTouchpadDirectMs = 90.f;

    // ---- functions (defined in ui_core.cpp) ----
    void ReleaseRingGeo();
    bool TransparencyEffectsEnabled();
    Palette LoadPalette(bool trans = false);
    std::wstring DateStr(const SYSTEMTIME &st, const wchar_t *fmt);
    int FirstDayOfWeekSun();
    int FirstWeekRule();
    int DaysInMonth(int y, int m);
    int WeekdayOf(int y, int m, int d);
    std::wstring WeekdayName(int dow, const wchar_t *fmt);
    bool ReadAdditionalClock(int slot, AdditionalClock &out);
    std::vector<AdditionalClock> ReadAdditionalClocks();
    std::wstring FormatAdditionalClock(const AdditionalClock &clock, const SYSTEMTIME &utc, const SYSTEMTIME &localNow);
    namespace fclk
    {
        float PeriodMs();
        void Tick();
        void Shutdown();
    }
    void StartFrames(HWND h, UINT_PTR id);
    void StopFrames(HWND h, UINT_PTR id);
    bool MonitorOnRight(const MONITORINFO &mi);
    int TaskbarBandTop(HMONITOR mon, const MONITORINFO &mi, float scale);
    bool TaskbarOnTop(HMONITOR mon, const MONITORINFO &mi, int &lineBelow);
    int FlyoutLeft(const MONITORINFO &mi, int w, int margin);
    bool FontExists(const wchar_t *name);
    IDWriteTextFormat *GetFormat(float size, int weight, int halign, int valign, bool icon, bool wrap = false);
    float MeasureText(const std::wstring &s, float size, int weight);
    std::wstring FitText(const std::wstring &s, float size, int weight, float maxW);
    void ReleaseFormats();
    void RouteTouchpadTo(HWND target);
    void ReleaseTouchpadCapability();
    void DwmStyle(HWND hwnd, const Palette &pal);
    BYTE ConfigureComposition(HWND hwnd, const Palette &pal, int mode);
    void InstallWheelHook();
    void RemoveWheelHook();
    bool RegisterUiClass();
} // namespace ui
