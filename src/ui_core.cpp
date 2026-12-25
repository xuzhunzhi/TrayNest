#include "ui_window.h"

namespace ui
{

// ============================================================================
//  NATIVE UI PRIMITIVES
//  Plain Win32 + Direct2D/DirectWrite rendering, theme, acrylic, hit-testing, input.
// ============================================================================


    ID2D1Factory *g_d2d = nullptr;
    // Segment arcs of the date rings: one set per segment count, built once around the origin and drawn translated.
    std::map<int, std::vector<ID2D1PathGeometry *>> g_ringGeo;
    void ReleaseRingGeo()
    {
        for (auto &kv : g_ringGeo)
            for (ID2D1PathGeometry *g : kv.second)
                if (g)
                    g->Release();
        g_ringGeo.clear();
    }
    IDWriteFactory *g_dw = nullptr;
    std::wstring g_uiFont = L"Segoe UI";
    std::wstring g_iconFont = L"Segoe MDL2 Assets";
    std::map<std::wstring, IDWriteTextFormat *> g_fmt;
    const wchar_t kUiClass[] = L"WinklokUiWindow";
    bool g_uiClassRegistered = false;
    std::atomic<HWND> g_panelWnd{nullptr};
    std::atomic<HWND> g_notifWnd{nullptr}; // the notification panel (second flyout)
    HDWP g_moveBatch = nullptr;            // while set, flyout moves are queued and applied together (stacked slide)
    std::atomic<ULONGLONG> g_clockTogglePendingUntil{0};
    HANDLE g_thread = nullptr;
    DWORD g_threadId = 0;

    static bool RegDword(HKEY root, const wchar_t *sub, const wchar_t *name, DWORD &out)
    {
        DWORD sz = sizeof(DWORD), type = 0;
        return RegGetValueW(root, sub, name, RRF_RT_REG_DWORD, &type, &out, &sz) == ERROR_SUCCESS;
    }

    // Windows personalization: Settings > Personalization > Colors > Transparency effects.
    bool TransparencyEffectsEnabled()
    {
        DWORD enabled = 0;
        return RegDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"EnableTransparency", enabled) &&
               enabled != 0;
    }

    // Windows derives a seven-step accent palette from the colour chosen in Settings > Personalization
    // (Light3, Light2, Light1, Base, Dark1, Dark2, Dark3) and stores it in the registry. Shell surfaces and
    // Microsoft apps do not paint with the base colour: dark theme uses Light2, light theme uses Dark1.
    static bool ReadAccentPalette(Col out[7])
    {
        BYTE b[32] = {};
        DWORD sz = sizeof(b), type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent", L"AccentPalette",
                         RRF_RT_REG_BINARY, &type, b, &sz) != ERROR_SUCCESS ||
            sz < 28)
            return false;
        for (int i = 0; i < 7; ++i) // stored as R, G, B, A bytes
            out[i] = Hex(((unsigned)b[i * 4] << 16) | ((unsigned)b[i * 4 + 1] << 8) | (unsigned)b[i * 4 + 2]);
        return true;
    }


    // trans: surfaces become translucent so the acrylic backdrop shows through.
    Palette LoadPalette(bool trans)
    {
        Palette p;
        DWORD light = 0;
        bool haveLight = RegDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                                  L"SystemUsesLightTheme", light);
        p.dark = !(haveLight && light);
        p.trans = trans;
        unsigned rgb = 0x0078D4;
        DWORD acc = 0;
        if (RegDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", acc))
        {
            unsigned r = acc & 255, g = (acc >> 8) & 255, b = (acc >> 16) & 255; // stored as ABGR
            rgb = (r << 16) | (g << 8) | b;
        }
        const Col base = Hex(rgb);
        Col steps[7];
        if (!ReadAccentPalette(steps))
        {                                               // palette missing: approximate the Windows derivation from the base colour
            steps[1] = Mix(base, Hex(0xFFFFFF), 0.38f); // Light2
            steps[4] = Mix(base, Hex(0x000000), 0.22f); // Dark1
        }
        p.accent = p.dark ? steps[1] : steps[4];
        p.onAccent = p.dark ? Hex(0x000000) : Hex(0xFFFFFF); // text on accent, as in WinUI
        if (p.dark)
        {
            p.bg = Hex(0x202020);
            p.card = Hex(0x2B2B2B);
            p.cardHover = Hex(0x373737);
            p.text = Hex(0xFFFFFF);
            p.sub = Hex(0xC8C8C8);
            p.border = Hex(0x3C3C3C);
            p.track = Hex(0x505050);
            p.field = Hex(0x2B2B2B);
            if (trans)
            {
                p.bg = Hex(0x1F1F1F, 0.70f);
                p.card = Hex(0xFFFFFF, 0.055f);
                p.cardHover = Hex(0xFFFFFF, 0.10f);
                p.border = Hex(0xFFFFFF, 0.09f);
                p.track = Hex(0xFFFFFF, 0.22f);
            }
        }
        else
        {
            p.bg = Hex(0xF3F3F3);
            p.card = Hex(0xFFFFFF);
            p.cardHover = Hex(0xE9E9E9);
            p.text = Hex(0x1A1A1A);
            p.sub = Hex(0x5E5E5E);
            p.border = Hex(0xE0E0E0);
            p.track = Hex(0xCFCFCF);
            p.field = Hex(0xFFFFFF);
            if (trans)
            {
                p.bg = Hex(0xF3F3F3, 0.54f);
                p.card = Hex(0xFFFFFF, 0.50f);
                p.cardHover = Hex(0xFFFFFF, 0.80f);
                p.border = Hex(0x000000, 0.08f);
                p.track = Hex(0x000000, 0.18f);
            }
        }
        p.danger = Hex(0xC42B1C);
        p.accentHover = p.dark ? Mix(p.accent, Hex(0x202020), 0.10f) : Mix(p.accent, Hex(0xFFFFFF), 0.10f); // 90% accent, like WinUI
        p.dangerHover = Mix(p.danger, Hex(0xFFFFFF), 0.14f);
        return p;
    }

    // ---- locale/date helpers ----------------------------------------------------------------
    std::wstring DateStr(const SYSTEMTIME &st, const wchar_t *fmt)
    {
        wchar_t b[96] = {};
        // Date patterns live in the language tables too (for example "MMMM yyyy" -> "yyyy年M月"),
        // and the locale follows the UI language so month and weekday names match it.
        const wchar_t *f = i18n::Tr(fmt);
        if (!GetDateFormatEx(i18n::LocaleName(), 0, &st, f && *f ? f : fmt, b, 96, nullptr))
            b[0] = 0;
        return b;
    }
    int FirstDayOfWeekSun()
    { // 0 = Sunday ... 6 = Saturday
        int v = 0;
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (LPWSTR)&v,
                            sizeof(v) / sizeof(WCHAR)) == 0)
            return 0;
        return (v + 1) % 7; // Windows: 0 = Monday
    }
    int FirstWeekRule()
    { // LOCALE_IFIRSTWEEKOFYEAR: 0 = week containing 1 Jan, 1 = first full week, 2 = first week with >= 4 days
        int v = 0;
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTWEEKOFYEAR | LOCALE_RETURN_NUMBER, (LPWSTR)&v,
                            sizeof(v) / sizeof(WCHAR)) == 0)
            return 0;
        return v >= 0 && v <= 2 ? v : 0;
    }
    int DaysInMonth(int y, int m)
    {
        static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
            return 29;
        return d[(m - 1) % 12];
    }
    int WeekdayOf(int y, int m, int d)
    { // 0 = Sunday
        SYSTEMTIME s{};
        s.wYear = (WORD)y;
        s.wMonth = (WORD)m;
        s.wDay = (WORD)d;
        s.wHour = 12;
        FILETIME ft;
        SystemTimeToFileTime(&s, &ft);
        SYSTEMTIME o{};
        FileTimeToSystemTime(&ft, &o);
        return o.wDayOfWeek;
    }
    std::wstring WeekdayName(int dow, const wchar_t *fmt)
    { // dow 0 = Sunday
        SYSTEMTIME s{};
        s.wYear = 2024;
        s.wMonth = 1;
        s.wDay = (WORD)(7 + dow); // 2024-01-07 is a Sunday
        return DateStr(s, fmt);
    }


    bool ReadAdditionalClock(int slot, AdditionalClock &out)
    {
        const std::wstring key = L"Control Panel\\TimeDate\\AdditionalClocks\\" + std::to_wstring(slot);
        DWORD enabled = 0, bytes = sizeof(enabled), type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"Enable", RRF_RT_REG_DWORD,
                         &type, &enabled, &bytes) != ERROR_SUCCESS ||
            type != REG_DWORD || enabled == 0)
            return false;

        wchar_t displayName[128] = {};
        bytes = sizeof(displayName);
        type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"DisplayName", RRF_RT_REG_SZ,
                         &type, displayName, &bytes) != ERROR_SUCCESS ||
            type != REG_SZ)
            displayName[0] = L'\0';
        displayName[ARRAYSIZE(displayName) - 1] = L'\0';

        wchar_t zoneKey[128] = {};
        bytes = sizeof(zoneKey);
        type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), L"TzRegKeyName", RRF_RT_REG_SZ,
                         &type, zoneKey, &bytes) != ERROR_SUCCESS ||
            type != REG_SZ || !zoneKey[0])
            return false;
        zoneKey[ARRAYSIZE(zoneKey) - 1] = L'\0';

        bool found = false;
        for (DWORD index = 0; index < 512; ++index)
        {
            DYNAMIC_TIME_ZONE_INFORMATION candidate{};
            const DWORD result = EnumDynamicTimeZoneInformation(index, &candidate);
            if (result == ERROR_NO_MORE_ITEMS)
                break;
            if (result != ERROR_SUCCESS)
                return false;
            if (_wcsicmp(candidate.TimeZoneKeyName, zoneKey) == 0)
            {
                out.timeZone = candidate;
                found = true;
                break;
            }
        }
        if (!found)
            return false;

        out.label = displayName[0] ? displayName : (std::wstring(i18n::Tr(L"Clock")) + L" " + std::to_wstring(slot));
        if (out.label.size() > 40)
            out.label.resize(40);
        return true;
    }

    std::vector<AdditionalClock> ReadAdditionalClocks()
    {
        std::vector<AdditionalClock> clocks;
        clocks.reserve(2);
        for (int slot = 1; slot <= 2; ++slot)
        {
            AdditionalClock clock;
            if (ReadAdditionalClock(slot, clock))
                clocks.push_back(std::move(clock));
        }
        return clocks;
    }

    std::wstring FormatAdditionalClock(const AdditionalClock &clock, const SYSTEMTIME &utc,
                                              const SYSTEMTIME &localNow)
    {
        SYSTEMTIME target{};
        if (!SystemTimeToTzSpecificLocalTimeEx(&clock.timeZone, &utc, &target))
            return L"";

        wchar_t timeText[64] = {};
        const wchar_t *timeFormat = td::g_set.Use24() ? L"HH:mm" : L"h:mm tt";
        if (!GetTimeFormatEx(i18n::LocaleName(), 0, &target, timeFormat,
                             timeText, ARRAYSIZE(timeText)))
            wcscpy_s(timeText, ARRAYSIZE(timeText), td::FmtTimeOfDay(target.wHour, target.wMinute).c_str());

        const long long dayDelta = td::DaysFromCivil(target.wYear, target.wMonth, target.wDay) -
                                   td::DaysFromCivil(localNow.wYear, localNow.wMonth, localNow.wDay);
        std::wstring dayLabel;
        if (dayDelta == 0)
            dayLabel = i18n::Tr(L"Today");
        else if (dayDelta == 1)
            dayLabel = i18n::Tr(L"Tomorrow");
        else if (dayDelta == -1)
            dayLabel = i18n::Tr(L"Yesterday");
        else
            dayLabel = DateStr(target, L"ddd, MMM d");

        return std::wstring(timeText) + (dayLabel.empty() ? L"" : L"  " + dayLabel);
    }

    // ---------------------------------------------------------------------------------------------
    //  FRAME CLOCK
    //  Animations used to be driven by 8-15 ms WM_TIMER ticks. WM_TIMER is the lowest-priority message, is rounded to the
    //  system timer tick (10-16 ms: an "8 ms" timer cannot beat 100 Hz and drifts against the display), and every step also
    //  blocked in DwmFlush or in a v-synced present, so a frame took two display refreshes (about 30 fps on a 60 Hz screen,
    //  uneven on 120 Hz and above). Now one small thread waits for the compositor (DwmFlush returns right after each
    //  refresh) and posts one WM_UI_FRAME per refresh, only while some animation is running (no CPU when idle) and never
    //  more than one outstanding (no backlog when the UI thread is busy). On that frame every running animation is stepped
    //  once and the windows are painted immediately, so a frame = one refresh at any rate (60, 120, 144, 240 Hz...).
    //  Weak hardware: the cost of the last frames is measured; if they do not fit in one refresh the clock steps on every
    //  2nd, 3rd... refresh instead (an even 60 fps on a 120 Hz panel rather than an uneven 90), and goes back up when there
    //  is headroom again. Animations are driven by elapsed time, so skipped refreshes never slow them down.
    // ---------------------------------------------------------------------------------------------
    namespace fclk
    {
        static std::vector<std::pair<HWND, UINT_PTR>> g_subs; // UI thread only: who wants a frame (window, timer id)
        static HANDLE g_thread = nullptr, g_wake = nullptr;   // g_wake is set while there is at least one subscriber
        static HANDLE g_stopEvt = nullptr;                    // set when the thread must end: every wait below also watches it
        static std::atomic<bool> g_stop{false}, g_pending{false};
        static std::atomic<float> g_periodMs{16.667f}; // measured compositor refresh interval
        static int g_divisor = 1, g_skip = 0, g_slow = 0, g_fast = 0;
        static double g_costMs = 0.0;

        float PeriodMs() { return g_periodMs.load(); }

        // One frame of pacing that can always be interrupted. DwmFlush() has no timeout and no way to cancel it, so it can
        // sit forever when the compositor is not presenting (display off, locked or switched session, GPU reset, DWM
        // restart) and the thread could outlive the module. Instead: the compositor clock with a timeout and the stop event
        // (dcomp.dll, loaded dynamically), or, where that is missing, a wait until the next v-blank computed from the DWM
        // timing info. Returns false when the thread must end.
        using WaitCompClock_t = DWORD(WINAPI *)(UINT, const HANDLE *, DWORD);
        static WaitCompClock_t g_waitClock = nullptr;
        static HMODULE g_dcomp = nullptr;
        static bool g_waitClockTried = false;
        static bool WaitOneFrame(bool &paced)
        {
            paced = false;
            if (!g_waitClockTried)
            {
                g_waitClockTried = true;
                g_dcomp = LoadLibraryExW(L"dcomp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (g_dcomp)
                    g_waitClock = reinterpret_cast<WaitCompClock_t>(GetProcAddress(g_dcomp, "DCompositionWaitForCompositorClock"));
            }
            if (g_waitClock)
            {
                const DWORD r = g_waitClock(1, &g_stopEvt, 100);
                if (r == WAIT_OBJECT_0 && WaitForSingleObject(g_stopEvt, 0) == WAIT_OBJECT_0)
                    return false;                              // stop requested (checked again, so a compositor tick can never be mistaken for it)
                paced = r != WAIT_TIMEOUT && r != WAIT_FAILED; // the compositor ticked; on a timeout or failure a frame is still posted
                return true;
            }
            DWM_TIMING_INFO ti{};
            ti.cbSize = sizeof(ti);
            LARGE_INTEGER qf{}, qn{};
            QueryPerformanceFrequency(&qf);
            QueryPerformanceCounter(&qn);
            DWORD ms = 8;
            if (qf.QuadPart > 0 && SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &ti)) && ti.qpcRefreshPeriod > 0)
            {
                const double period = (double)ti.qpcRefreshPeriod * 1000.0 / (double)qf.QuadPart;
                g_periodMs.store((float)std::min(50.0, std::max(2.0, period)));
                double toNext = period - std::fmod(((double)qn.QuadPart - (double)ti.qpcVBlank) * 1000.0 / (double)qf.QuadPart, period);
                if (toNext < 0.0 || toNext > period)
                    toNext = period;
                ms = (DWORD)std::min(100.0, std::max(1.0, std::floor(toNext)));
                paced = true;
            }
            return WaitForSingleObject(g_stopEvt, ms) != WAIT_OBJECT_0;
        }

        static DWORD WINAPI ThreadProc(LPVOID)
        {
            double last = 0.0;
            int stable = 0;
            while (!g_stop.load())
            {
                const HANDLE both[2] = {g_stopEvt, g_wake};
                if (WaitForMultipleObjects(2, both, FALSE, INFINITE) == WAIT_OBJECT_0 || g_stop.load())
                    break;
                const double t0 = MonoMsD();
                bool paced = false;
                if (!WaitOneFrame(paced))
                    break;
                const double t1 = MonoMsD();
                if (!paced || t1 - t0 < 1.0)
                {
                    if (WaitForSingleObject(g_stopEvt, 4) == WAIT_OBJECT_0)
                        break; // no compositor pacing available (DWM off, remote session): a modest steady rate
                }
                // The refresh interval is the spacing of consecutive returns (idle gaps and hiccups are ignored).
                const double dt = t1 - last;
                last = t1;
                if (paced && g_waitClock && dt > 2.0 && dt < 60.0)
                {
                    const float cur = g_periodMs.load();
                    if (stable < 8 || (dt > cur * 0.6 && dt < cur * 1.5))
                    {
                        const float next = stable < 8 ? (float)dt : cur * 0.9f + (float)dt * 0.1f;
                        g_periodMs.store(next);
                        if (++stable == 8)
                            Wh_Log(L"frame clock: compositor refresh about %.0f Hz", 1000.0 / next);
                    }
                }
                else if (g_waitClock)
                    stable = stable < 8 ? 0 : stable;
                HWND h = g_panelWnd.load();
                if (h && !g_pending.exchange(true) && !PostMessageW(h, WM_UI_FRAME, 0, 0))
                    g_pending.store(false); // a failed post must not leave the clock waiting for a frame that never comes
            }
            return 0;
        }

        static void Add(HWND h, UINT_PTR id)
        {
            if (!h)
                return;
            for (auto &s : g_subs)
                if (s.first == h && s.second == id)
                    return; // already running
            g_subs.emplace_back(h, id);
            if (!g_wake)
                g_wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!g_stopEvt)
                g_stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (g_wake && g_stopEvt && !g_thread)
            {
                g_stop = false;
                ResetEvent(g_stopEvt);
                g_thread = CreateThread(nullptr, 0, ThreadProc, nullptr, 0, nullptr);
            }
            if (g_wake)
                SetEvent(g_wake);
        }
        static void Remove(HWND h, UINT_PTR id)
        {
            for (size_t i = 0; i < g_subs.size(); ++i)
                if (g_subs[i].first == h && g_subs[i].second == id)
                {
                    g_subs.erase(g_subs.begin() + (std::ptrdiff_t)i);
                    break;
                }
            if (g_subs.empty() && g_wake)
            {
                ResetEvent(g_wake);
                g_skip = 0;
                g_divisor = 1; // a new animation starts at full rate and re-adapts
                g_costMs = 0.0;
            }
        }

        // WM_UI_FRAME: step every running animation once, then paint right away.
        void Tick()
        {
            g_pending.store(false);
            if (g_subs.empty())
                return;
            if (++g_skip < g_divisor)
                return; // paced down: only every Nth refresh
            g_skip = 0;
            const double t0 = MonoMsD();
            const std::vector<std::pair<HWND, UINT_PTR>> run = g_subs; // handlers may add or remove subscriptions
            std::vector<HWND> painted;
            for (const auto &s : run)
            {
                if (!IsWindow(s.first))
                {
                    Remove(s.first, s.second);
                    continue;
                }
                SendMessageW(s.first, WM_TIMER, s.second, 0); // the same handler a timer used to call
                if (std::find(painted.begin(), painted.end(), s.first) == painted.end())
                    painted.push_back(s.first);
            }
            for (HWND h : painted)
                if (IsWindow(h))
                    UpdateWindow(h); // render in this frame instead of waiting for a low-priority WM_PAINT

            const double cost = MonoMsD() - t0;
            g_costMs = g_costMs <= 0.0 ? cost : g_costMs * 0.8 + cost * 0.2;
            const double period = PeriodMs(), slot = period * g_divisor;
            if (g_costMs > slot * 0.85)
            { // frames do not fit: halve / third the rate, evenly
                if (++g_slow >= 4 && g_divisor < 4)
                {
                    ++g_divisor;
                    g_slow = g_fast = 0;
                    Wh_Log(L"frame clock: frames take %.1f ms, now stepping every %d refreshes", g_costMs, g_divisor);
                }
            }
            else
                g_slow = 0;
            if (g_divisor > 1 && g_costMs < period * (g_divisor - 1) * 0.55)
            { // plenty of headroom again
                if (++g_fast >= 90)
                {
                    --g_divisor;
                    g_fast = 0;
                    Wh_Log(L"frame clock: back to every %d refresh(es)", g_divisor);
                }
            }
            else
                g_fast = 0;
        }

        void Shutdown()
        {
            g_stop = true;
            if (g_stopEvt)
                SetEvent(g_stopEvt); // every wait in the thread watches this event, so the join below is short
            if (g_wake)
                SetEvent(g_wake);
            if (g_thread)
            {
                WaitForSingleObject(g_thread, INFINITE); // no timeout: no thread of this module may outlive Wh_ModUninit
                CloseHandle(g_thread);
                g_thread = nullptr;
            }
            if (g_wake)
            {
                CloseHandle(g_wake);
                g_wake = nullptr;
            }
            if (g_stopEvt)
            {
                CloseHandle(g_stopEvt);
                g_stopEvt = nullptr;
            }
            g_waitClock = nullptr; // the thread is gone: release dcomp.dll again
            g_waitClockTried = false;
            if (g_dcomp)
            {
                FreeLibrary(g_dcomp);
                g_dcomp = nullptr;
            }
            g_subs.clear();
        }
    } // namespace fclk
    // Animation "timers": same ids and handlers as before, but paced by the frame clock.
    void StartFrames(HWND h, UINT_PTR id) { fclk::Add(h, id); }
    void StopFrames(HWND h, UINT_PTR id) { fclk::Remove(h, id); }


    // ---- taskbar band ---------------------------------------------------------------------------------------
    // Top edge (screen px) of the area a bottom-docked taskbar occupies when it is fully shown. With a visible taskbar this
    // is the top of the work area. With an auto-hidden taskbar Windows reports the work area as the whole monitor, but the
    // taskbar window keeps its full height (only a sliver is on screen), so the band is measured from that window. Flyouts
    // rest above this line, so the taskbar can slide up without ever covering them, and a taskbar resized by another mod
    // is followed automatically.
    // True when another monitor sits directly to the right (a slide in from the right edge must then be clipped).
    bool MonitorOnRight(const MONITORINFO &mi)
    {
        // A thin strip along the whole right edge: a neighbour that does not cover the vertical middle is found too.
        const RECT edge{mi.rcMonitor.right, mi.rcMonitor.top, mi.rcMonitor.right + 1, mi.rcMonitor.bottom};
        return MonitorFromRect(&edge, MONITOR_DEFAULTTONULL) != nullptr;
    }
    // A bar belongs to the monitor when it overlaps it vertically and Windows places it there: a bar of a monitor that sits
    // above or below (stacked layouts) must not count. A fully hidden auto-hide bar has no monitor and passes on its rectangle.
    static bool BarOnMonitor(HWND t, const RECT &r, HMONITOR mon, const MONITORINFO &mi)
    {
        if (r.bottom <= mi.rcMonitor.top || r.top >= mi.rcMonitor.bottom)
            return false;
        const HMONITOR bm = MonitorFromWindow(t, MONITOR_DEFAULTTONULL);
        return !bm || !mon || bm == mon;
    }
    int TaskbarBandTop(HMONITOR mon, const MONITORINFO &mi, float scale)
    {
        const int monW = mi.rcMonitor.right - mi.rcMonitor.left, monH = mi.rcMonitor.bottom - mi.rcMonitor.top;
        int bandH = 0;
        auto consider = [&](HWND t)
        {
            RECT r{};
            if (bandH > 0 || !t || !IsWindowVisible(t) || !GetWindowRect(t, &r))
                return;
            const int th = r.bottom - r.top;
            const int overlap = std::min<int>(r.right, mi.rcMonitor.right) - std::max<int>(r.left, mi.rcMonitor.left);
            if (th < 24 || th > monH / 3 || overlap < monW / 2 || !BarOnMonitor(t, r, mon, mi)) // not a bar of this monitor
                return;
            if (r.bottom < mi.rcMonitor.bottom - 2 || r.top < mi.rcMonitor.top + monH / 2) // not bottom-docked
                return;
            bandH = th;
        };
        consider(FindWindowW(L"Shell_TrayWnd", nullptr));
        for (HWND t = nullptr; bandH == 0 && (t = FindWindowExW(nullptr, t, L"Shell_SecondaryTrayWnd", nullptr));)
            consider(t);
        if (bandH == 0)
        { // no bar window found: an auto-hidden bar still reserves its usual height
            APPBARDATA abd{};
            abd.cbSize = sizeof(abd);
            if ((SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0 && mi.rcWork.bottom >= mi.rcMonitor.bottom - 2)
                bandH = (int)std::lround(48.f * scale);
        }
        const int top = bandH > 0 ? mi.rcMonitor.bottom - bandH : mi.rcWork.bottom;
        return std::min<int>(top, mi.rcWork.bottom);
    }

    // True when the taskbar of this monitor is docked at the top; lineBelow is then the screen y flyouts rest below.
    bool TaskbarOnTop(HMONITOR mon, const MONITORINFO &mi, int &lineBelow)
    {
        const int monW = mi.rcMonitor.right - mi.rcMonitor.left, monH = mi.rcMonitor.bottom - mi.rcMonitor.top;
        bool top = false;
        auto consider = [&](HWND t)
        {
            RECT r{};
            if (top || !t || !IsWindowVisible(t) || !GetWindowRect(t, &r))
                return;
            const int th = r.bottom - r.top;
            const int overlap = std::min<int>(r.right, mi.rcMonitor.right) - std::max<int>(r.left, mi.rcMonitor.left);
            if (th < 24 || th > monH / 3 || overlap < monW / 2 || r.top > mi.rcMonitor.top + 2 || r.bottom > mi.rcMonitor.top + monH / 2 ||
                !BarOnMonitor(t, r, mon, mi))
                return;
            top = true; // an auto-hidden bar keeps its full height, only a sliver is on screen
            lineBelow = std::max<int>(mi.rcWork.top, mi.rcMonitor.top + th);
        };
        consider(FindWindowW(L"Shell_TrayWnd", nullptr));
        for (HWND t = nullptr; !top && (t = FindWindowExW(nullptr, t, L"Shell_SecondaryTrayWnd", nullptr));)
            consider(t);
        return top;
    }
    // Left edge of a flyout. "Panel position" is the distance in screen pixels from the right edge: 0 is the default corner,
    // the largest value puts the panel against the left edge.
    int FlyoutLeft(const MONITORINFO &mi, int w, int margin)
    {
        return std::max<int>(mi.rcWork.right - w - margin - td::g_set.panelX.load(), mi.rcWork.left + margin);
    }

    // ---- fonts / text -------------------------------------------------------------------------
    bool FontExists(const wchar_t *name)
    {
        IDWriteFontCollection *coll = nullptr;
        if (FAILED(g_dw->GetSystemFontCollection(&coll, FALSE)) || !coll)
            return false;
        UINT32 idx = 0;
        BOOL exists = FALSE;
        coll->FindFamilyName(name, &idx, &exists);
        coll->Release();
        return exists != FALSE;
    }

    IDWriteTextFormat *GetFormat(float size, int weight, int halign, int valign, bool icon, bool wrap)
    {
        wchar_t key[64];
        const wchar_t *locale = i18n::DWriteLocale();
        _snwprintf(key, 64, L"%d|%d|%d|%d|%d|%d|%s", (int)(size * 10), weight, halign, valign, icon ? 1 : 0, wrap ? 1 : 0,
                   locale);
        key[63] = 0;
        auto it = g_fmt.find(key);
        if (it != g_fmt.end())
            return it->second;
        IDWriteTextFormat *f = nullptr;
        HRESULT hr = g_dw->CreateTextFormat((icon ? g_iconFont : g_uiFont).c_str(), nullptr, (DWRITE_FONT_WEIGHT)weight,
                                            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                            locale, &f);
        if (FAILED(hr) || !f)
            return nullptr;
        f->SetTextAlignment(halign == 0   ? DWRITE_TEXT_ALIGNMENT_LEADING
                            : halign == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER
                                          : DWRITE_TEXT_ALIGNMENT_TRAILING);
        f->SetParagraphAlignment(valign == 0 ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        g_fmt[key] = f;
        return f;
    }

    float MeasureText(const std::wstring &s, float size, int weight)
    {
        IDWriteTextFormat *f = GetFormat(size, weight, 0, 0, false);
        if (!f)
            return (float)s.size() * size * 0.55f;
        IDWriteTextLayout *tl = nullptr;
        if (FAILED(g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 1000.f, 100.f, &tl)) || !tl)
            return (float)s.size() * size * 0.55f;
        DWRITE_TEXT_METRICS m{};
        tl->GetMetrics(&m);
        tl->Release();
        return m.widthIncludingTrailingWhitespace;
    }

    // Shortens s with an ellipsis so that it fits in maxW.
    std::wstring FitText(const std::wstring &s, float size, int weight, float maxW)
    {
        if (s.empty() || MeasureText(s, size, weight) <= maxW)
            return s;
        size_t lo = 0, hi = s.size();
        while (lo < hi)
        {
            const size_t mid = (lo + hi + 1) / 2;
            if (MeasureText(s.substr(0, mid) + L"\u2026", size, weight) <= maxW)
                lo = mid;
            else
                hi = mid - 1;
        }
        return s.substr(0, lo) + L"\u2026";
    }

    void ReleaseFormats()
    {
        for (auto &kv : g_fmt)
            if (kv.second)
                kv.second->Release();
        g_fmt.clear();
    }

    // ---- base window ---------------------------------------------------------------------------


    HWND g_touchpadCapableWindow = nullptr;

    WkRegisterTouchpadCapableWindow_t ResolveRegisterTouchpadCapableWindow()
    {
        static WkRegisterTouchpadCapableWindow_t fn = []() -> WkRegisterTouchpadCapableWindow_t
        {
            HMODULE user32 = GetModuleHandleW(L"user32.dll");
            if (!user32)
                return nullptr;
            // Resolved by name only: an export that is not found simply disables the direct touchpad tracking
            // (two-finger scrolling then uses the wheel hook).
            return reinterpret_cast<WkRegisterTouchpadCapableWindow_t>(GetProcAddress(user32, "RegisterTouchpadCapableWindow"));
        }();
        return fn;
    }

    static bool SetTouchpadWindowCapability(HWND hwnd, BOOL enable)
    {
        auto fn = ResolveRegisterTouchpadCapableWindow();
        return hwnd && fn && fn(hwnd, enable) != FALSE;
    }

    // Precision-touchpad pointers are only delivered to the window that is registered as touchpad-capable, and the
    // registration is last-caller-wins. Child EDIT controls (the notes editor) therefore never saw the two-finger
    // gesture. The registration is handed to whichever of the two (panel surface / body editor) is under the cursor.
    HWND g_touchpadPanelWindow = nullptr; // the panel HWND that owns the registration lifetime
    // The registration exists only while the panel is on screen: it is taken when the panel opens and given back
    // when it has finished closing, so a hidden panel never holds on to the system's touchpad routing.
    void RouteTouchpadTo(HWND target)
    {
        if (!target || !g_touchpadPanelWindow || target == g_touchpadCapableWindow)
            return;
        if (!IsWindowVisible(target))
            return;
        if (g_touchpadCapableWindow && IsWindow(g_touchpadCapableWindow))
            SetTouchpadWindowCapability(g_touchpadCapableWindow, FALSE);
        if (SetTouchpadWindowCapability(target, TRUE))
            g_touchpadCapableWindow = target;
        else if (IsWindowVisible(g_touchpadPanelWindow) && SetTouchpadWindowCapability(g_touchpadPanelWindow, TRUE))
            g_touchpadCapableWindow = g_touchpadPanelWindow;
        else
        {
            g_touchpadCapableWindow = nullptr;
            static bool logged = false;
            if (!logged)
            {
                logged = true;
                Wh_Log(L"touchpad-capable registration failed (%u); two-finger scrolling uses the wheel hook", GetLastError());
            }
        }
    }

    void ReleaseTouchpadCapability()
    {
        if (g_touchpadCapableWindow && IsWindow(g_touchpadCapableWindow))
            SetTouchpadWindowCapability(g_touchpadCapableWindow, FALSE);
        g_touchpadCapableWindow = nullptr;
    }

    static LRESULT CALLBACK UiWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        UiWindow *self = nullptr;
        if (msg == WM_NCCREATE)
        {
            self = (UiWindow *)((CREATESTRUCTW *)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
            if (self)
                self->hwnd = hwnd;
        }
        else
        {
            self = (UiWindow *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        }
        if (!self)
            return DefWindowProcW(hwnd, msg, wp, lp);
        if (msg == WM_NCDESTROY)
        {
            if (hwnd != g_touchpadPanelWindow && hwnd == g_touchpadCapableWindow)
            { // another flyout (the notification panel) held the touchpad registration
                SetTouchpadWindowCapability(hwnd, FALSE);
                g_touchpadCapableWindow = nullptr;
            }
            // Unregister before the HWND is destroyed. RegisterTouchpadCapableWindow is last-caller-wins,
            // so only undo the registration for the exact panel window we registered.
            if (hwnd == g_touchpadPanelWindow)
            {
                if (g_touchpadCapableWindow)
                {
                    if (g_touchpadCapableWindow != hwnd && IsWindow(g_touchpadCapableWindow))
                        SetTouchpadWindowCapability(g_touchpadCapableWindow, FALSE);
                    if (!SetTouchpadWindowCapability(hwnd, FALSE))
                        Wh_Log(L"touchpad-capable unregistration failed (%u)", GetLastError());
                }
                g_touchpadCapableWindow = nullptr;
                g_touchpadPanelWindow = nullptr;
            }
            LRESULT r = DefWindowProcW(hwnd, msg, wp, lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            self->hwnd = nullptr;
            if (self->ownedByWindow)
                delete self;
            return r;
        }
        return self->HandleMessage(msg, wp, lp);
    }

    void DwmStyle(HWND hwnd, const Palette &pal)
    {
        DWORD round = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(hwnd, 33, &round, sizeof(round));
        BOOL dark = pal.dark ? TRUE : FALSE; // DWMWA_USE_IMMERSIVE_DARK_MODE
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        COLORREF b = pal.dark ? RGB(60, 60, 60) : RGB(224, 224, 224);
        DwmSetWindowAttribute(hwnd, 34, &b, sizeof(b)); // DWMWA_BORDER_COLOR
    }

    // SetWindowCompositionAttribute is undocumented, so it is resolved at runtime and only used
    // when the supported DWM system-backdrop attribute is unavailable (pre-22H2 Windows 11).
    struct TdAccentPolicy
    {
        int state;
        int flags;
        DWORD gradientColor;
        int animationId;
    };
    struct TdWindowCompositionAttribData
    {
        int attribute;
        void *data;
        SIZE_T size;
    };
    using TdSetWindowCompositionAttribute = BOOL(WINAPI *)(HWND, TdWindowCompositionAttribData *);

    static bool SetLegacyAcrylic(HWND hwnd, bool enabled, const Palette &pal)
    {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        auto setComposition = user32 ? reinterpret_cast<TdSetWindowCompositionAttribute>(
                                           GetProcAddress(user32, "SetWindowCompositionAttribute"))
                                     : nullptr;
        if (!setComposition)
            return false;
        TdAccentPolicy policy{};
        if (enabled)
        {
            policy.state = 4; // ACCENT_ENABLE_ACRYLICBLURBEHIND
            policy.flags = 2;
            auto ch = [](float v)
            { return (DWORD)std::min(255, std::max(0, (int)(v * 255.f))); };
            // AABBGGRR; the panel paints its own translucent tint, so the accent tint stays light.
            policy.gradientColor = (0x40u << 24) | (ch(pal.bg.b) << 16) | (ch(pal.bg.g) << 8) | ch(pal.bg.r);
        }
        TdWindowCompositionAttribData data{19, &policy, sizeof(policy)}; // WCA_ACCENT_POLICY
        return setComposition(hwnd, &data) != FALSE;
    }

    // Live blur of whatever is behind the window, set through the window's own composition attributes. Unlike the DWM
    // system backdrop (DWMWA_SYSTEMBACKDROP_TYPE) it is stored with the window, so it survives hiding and showing,
    // does not depend on the window being active, and is clipped by the window region. The panel paints the acrylic
    // tint itself on top of it.
    static bool SetLiveBlur(HWND hwnd, bool enabled)
    {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        auto setComposition = user32 ? reinterpret_cast<TdSetWindowCompositionAttribute>(
                                           GetProcAddress(user32, "SetWindowCompositionAttribute"))
                                     : nullptr;
        if (!setComposition)
            return false;
        TdAccentPolicy policy{};
        policy.state = enabled ? 3 : 0;                                  // ACCENT_ENABLE_BLURBEHIND / ACCENT_DISABLED
        TdWindowCompositionAttribData data{19, &policy, sizeof(policy)}; // WCA_ACCENT_POLICY
        return setComposition(hwnd, &data) != FALSE;
    }

    // Panel materials (mode): 0 = opaque layered window, 1 = simple transparency (layered, alpha 236, no blur),
    // 2 = acrylic: a non-layered per-pixel-alpha surface (frame extended over the whole client area)
    // on top of a live blur-behind of the desktop (SetLiveBlur) with the panel's own acrylic tint. Returns the resting layered alpha for modes 0 and 1.
    BYTE ConfigureComposition(HWND hwnd, const Palette &pal, int mode)
    {
        if (!hwnd)
            return 255;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (mode == 2)
        {
            // Acrylic needs a normal per-pixel-alpha HWND, not WS_EX_LAYERED. Apply the style change
            // after choosing the backdrop so the frame is redrawn with the new composition in one pass.
            const bool styleChanged = (ex & WS_EX_LAYERED) != 0;
            if (styleChanged)
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_LAYERED);
            MARGINS full{-1, -1, -1, -1};
            DwmExtendFrameIntoClientArea(hwnd, &full);
            const DWORD none = 1; // DWMSBT_NONE: the DWM system backdrop is not used (it went flat and ignored clipping)
            DwmSetWindowAttribute(hwnd, 38, &none, sizeof(none));
            SetLegacyAcrylic(hwnd, false, pal);
            if (!SetLiveBlur(hwnd, true))
            {                             // composition API unavailable: fall back to the system acrylic backdrop
                const DWORD backdrop = 3; // DWMSBT_TRANSIENTWINDOW (Desktop Acrylic)
                if (FAILED(DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof(backdrop))))
                    SetLegacyAcrylic(hwnd, true, pal);
            }
            if (styleChanged)
                SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            return 255;
        }

        // Modes 0 and 1 intentionally have no DWM blur. Mode 1 is simple alpha transparency only.
        MARGINS none{0, 0, 0, 0};
        DwmExtendFrameIntoClientArea(hwnd, &none);
        const DWORD backdrop = 1; // DWMSBT_NONE
        DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof(backdrop));
        SetLegacyAcrylic(hwnd, false, pal);
        SetLiveBlur(hwnd, false);
        const BYTE alpha = mode == 1 ? 236 : 255;
        const bool styleChanged = (ex & WS_EX_LAYERED) == 0;
        if (styleChanged)
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd, 0, alpha, LWA_ALPHA);
        if (styleChanged)
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        return alpha;
    }

    // ---- wheel capture ---------------------------------------------------------------------------
    // Many laptop touchpads (precision and vendor drivers alike) never deliver their two-finger scroll to
    // this popup as window messages, although mouse wheels do. A low-level mouse hook sees every wheel
    // event wherever it is routed, so while the panel is open, wheel events over it are taken here and
    // handed to the panel directly. The hook exists only while the panel is visible.
    static HHOOK g_wheelHook = nullptr;

    static LRESULT CALLBACK LowLevelWheelProc(int code, WPARAM wp, LPARAM lp)
    {
        if (code == HC_ACTION && (wp == WM_MOUSEWHEEL || wp == WM_MOUSEHWHEEL))
        {
            const MSLLHOOKSTRUCT *m = (const MSLLHOOKSTRUCT *)lp;
            const HWND flyouts[2] = {g_panelWnd.load(), g_notifWnd.load()};
            for (HWND h : flyouts)
            {
                RECT r;
                if (h && IsWindowVisible(h) && GetWindowRect(h, &r) && PtInRect(&r, m->pt))
                {
                    HWND at = WindowFromPoint(m->pt);
                    if (at && (at == h || IsChild(h, at)))
                    {
                        PostMessageW(h, wp == WM_MOUSEWHEEL ? WM_UI_WHEEL : WM_UI_HWHEEL, (WPARAM)(INT_PTR)(short)HIWORD(m->mouseData),
                                     MAKELPARAM((WORD)(short)m->pt.x, (WORD)(short)m->pt.y));
                        return 1; // consumed: the flyout scrolls itself
                    }
                }
            }
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }
    void InstallWheelHook()
    {
        if (g_wheelHook)
            return;
        g_wheelHook = SetWindowsHookExW(WH_MOUSE_LL, LowLevelWheelProc, ModInst(), 0);
        if (!g_wheelHook)
            Wh_Log(L"could not install the wheel hook (%u); wheel messages are used instead", GetLastError());
    }
    void RemoveWheelHook()
    {
        if (g_wheelHook)
        {
            UnhookWindowsHookEx(g_wheelHook);
            g_wheelHook = nullptr;
        }
    }

    bool RegisterUiClass()
    {
        if (g_uiClassRegistered)
            return true;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = UiWndProc;
        wc.hInstance = ModInst();
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kUiClass;
        if (!RegisterClassExW(&wc))
            return false;
        g_uiClassRegistered = true;
        return true;
    }

} // namespace ui
