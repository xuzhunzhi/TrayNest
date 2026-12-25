#include "engine.h"

namespace td
{

    const wchar_t *const kSoundNames[kSoundCount] = {
        L"Windows Alarm", L"Crystal Bells", L"Soft Chimes", L"Marimba Morning", L"Golden Harp",
        L"Sunrise", L"Digital Pulse", L"Music Box", L"Zen Gong"};

    bool SystemUses24h()
    {
        DWORD v = 0;
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_ITIME | LOCALE_RETURN_NUMBER, (LPWSTR)&v,
                            sizeof(v) / sizeof(WCHAR)) == 0)
            return false;
        return v == 1;
    }

    Settings g_set;
    std::atomic<int> g_nfCount{0};

    void Settings::Load()
    {
        showPreviews = Wh_GetIntValue(L"showPreviews", 1);
        stacked = Wh_GetIntValue(L"stacked", 0);
        {
            const int bell = Wh_GetIntValue(L"showBell", -1);             // -1: first run
            bellUnset = bell < 0 || Wh_GetIntValue(L"notifMode", -1) < 0; // -1: new install, or an update from v1.0
            showBell = bell < 0 ? 0 : std::min(2, bell);
        }
        bellSide = Wh_GetIntValue(L"bellSide", 0) != 0 ? 1 : 0;
        panelX = std::min(20000, std::max(0, Wh_GetIntValue(L"panelX", 0)));
        showWeeks = Wh_GetIntValue(L"showWeeks", 1) != 0 ? 1 : 0;
        showSeconds = Wh_GetIntValue(L"showSeconds", 0) != 0 ? 1 : 0;
        hour24 = Wh_GetIntValue(L"hour24", -1);
        acrylic = Wh_GetIntValue(L"acrylic", 1);
        timerSound = std::min(kSoundCount - 1, std::max(0, Wh_GetIntValue(L"timerSound", kTimerSound)));
        alarmSound = std::min(kSoundCount - 1, std::max(0, Wh_GetIntValue(L"alarmSound", kDefaultAlarmSound)));
        alarmSnooze = std::min(60, std::max(1, Wh_GetIntValue(L"alarmSnooze", 10)));
        notifMode = std::min(1, std::max(0, Wh_GetIntValue(L"notifMode", 0)));
        tabMask = (Wh_GetIntValue(L"tabMask", kAllTabsMask) & kAllTabsMask) | (1 << kSettingsTab);
        {
            wchar_t lang[64] = {};
            Wh_GetStringValue(L"language", lang, ARRAYSIZE(lang));
            i18n::SetLanguageCode(lang);
        }
        sys24 = SystemUses24h();
    }

    void Settings::Save()
    {
        Wh_SetIntValue(L"showPreviews", showPreviews);
        Wh_SetIntValue(L"stacked", stacked);
        if (!bellUnset)
            Wh_SetIntValue(L"showBell", showBell);
        Wh_SetIntValue(L"bellSide", bellSide);
        Wh_SetIntValue(L"panelX", panelX);
        Wh_SetIntValue(L"showWeeks", showWeeks);
        Wh_SetIntValue(L"showSeconds", showSeconds);
        Wh_SetIntValue(L"hour24", hour24);
        Wh_SetIntValue(L"acrylic", acrylic);
        Wh_SetIntValue(L"timerSound", timerSound);
        Wh_SetIntValue(L"alarmSound", alarmSound);
        Wh_SetIntValue(L"alarmSnooze", alarmSnooze);
        Wh_SetIntValue(L"notifMode", notifMode);
        Wh_SetIntValue(L"tabMask", tabMask);
        const std::wstring lang = i18n::CurrentCode();
        Wh_SetStringValue(L"language", lang.c_str());
    }

    ULONGLONG MonoMs() { return GetTickCount64(); }

    long long WallMs()
    {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        return (long long)(u.QuadPart / 10000ULL) - 11644473600000LL;
    }

    SYSTEMTIME WallToLocal(long long wallMs)
    {
        ULARGE_INTEGER u;
        u.QuadPart = (ULONGLONG)((wallMs + 11644473600000LL) * 10000LL);
        FILETIME ft;
        ft.dwLowDateTime = u.LowPart;
        ft.dwHighDateTime = u.HighPart;
        SYSTEMTIME utc{}, loc{};
        FileTimeToSystemTime(&ft, &utc);
        SystemTimeToTzSpecificLocalTime(nullptr, &utc, &loc);
        return loc;
    }

    long long LocalToWall(const SYSTEMTIME &loc)
    {
        SYSTEMTIME utc{};
        if (!TzSpecificLocalTimeToSystemTime(nullptr, &loc, &utc))
            return 0;
        FILETIME ft;
        if (!SystemTimeToFileTime(&utc, &ft))
            return 0;
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        return (long long)(u.QuadPart / 10000ULL) - 11644473600000LL;
    }

    // Local calendar date + dayOffset, returned as SYSTEMTIME.
    SYSTEMTIME LocalDatePlusDays(const SYSTEMTIME &base, int dayOffset)
    {
        SYSTEMTIME s = base;
        s.wHour = 12;
        s.wMinute = 0;
        s.wSecond = 0;
        s.wMilliseconds = 0; // noon avoids DST edge cases
        FILETIME ft;
        SystemTimeToFileTime(&s, &ft);
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        u.QuadPart += (ULONGLONG)dayOffset * 864000000000ULL;
        ft.dwLowDateTime = u.LowPart;
        ft.dwHighDateTime = u.HighPart;
        SYSTEMTIME out{};
        FileTimeToSystemTime(&ft, &out);
        return out;
    }

    // Next local hh:mm strictly after afterWall. days: bit i = weekday i (Sun=0); 0 = any day.
    long long NextFire(int hh, int mm, unsigned days, long long afterWall)
    {
        SYSTEMTIME nowLoc = WallToLocal(afterWall);
        for (int d = 0; d <= 8; ++d)
        {
            SYSTEMTIME day = LocalDatePlusDays(nowLoc, d);
            if (days != 0 && !(days & (1u << day.wDayOfWeek)))
                continue;
            SYSTEMTIME c = day;
            c.wHour = (WORD)hh;
            c.wMinute = (WORD)mm;
            c.wSecond = 0;
            c.wMilliseconds = 0;
            long long w = LocalToWall(c);
            if (w > afterWall)
                return w;
        }
        return 0;
    }

    // ---- calendar arithmetic (pure integers: no locale, no SYSTEMTIME limits) -----------------------
    // Days since 1970-01-01 of a proleptic Gregorian date, and back.
    long long DaysFromCivil(int y, int m, int d)
    {
        y -= m <= 2;
        const long long era = (y >= 0 ? y : y - 399) / 400;
        const unsigned yoe = (unsigned)(y - era * 400);
        const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
        const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + (long long)doe - 719468;
    }
    void CivilFromDays(long long z, int &y, int &m, int &d)
    {
        z += 719468;
        const long long era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = (unsigned)(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const unsigned mp = (5 * doy + 2) / 153;
        d = (int)(doy - (153 * mp + 2) / 5 + 1);
        m = (int)(mp < 10 ? mp + 3 : mp - 9);
        y = (int)((long long)yoe + era * 400 + (m <= 2));
    }
    int WeekdayFromDays(long long days)
    { // 0 = Sunday
        long long w = (days + 4) % 7;
        return (int)(w < 0 ? w + 7 : w);
    }
    // Week numbers follow the Windows regional settings. firstDow: 0 = Sunday ... 6 = Saturday.
    // rule (LOCALE_IFIRSTWEEKOFYEAR): 0 = the week containing 1 January is week 1, 1 = the first full week,
    // 2 = the first week with at least four days (ISO 8601 when weeks start on Monday).
    long long FirstWeekStart(int year, int firstDow, int rule)
    {
        const long long jan1 = DaysFromCivil(year, 1, 1);
        const int into = (WeekdayFromDays(jan1) - firstDow + 7) % 7; // days of that week before 1 January
        const int minDays = rule == 1 ? 7 : rule == 2 ? 4
                                                      : 1;
        long long start = jan1 - into;
        if (7 - into < minDays)
            start += 7;
        return start;
    }
    // Week number of the calendar row that starts on rowStartDays (a day whose weekday is firstDow). The whole row
    // gets one number: the one of the year that owns the row, so year boundaries and 52/53-week years come out right.
    int WeekNumberOfRow(long long rowStartDays, int firstDow, int rule)
    {
        int y, m, d;
        CivilFromDays(rowStartDays + 6, y, m, d);
        long long s = FirstWeekStart(y, firstDow, rule);
        if (rowStartDays < s)
            s = FirstWeekStart(y - 1, firstDow, rule);
        return (int)((rowStartDays - s) / 7) + 1;
    }

    std::wstring Esc(const std::wstring &s)
    {
        std::wstring o;
        for (wchar_t c : s)
        {
            if (c == L'\\')
                o += L"\\\\";
            else if (c == L'|')
                o += L"\\p";
            else if (c == L';')
                o += L"\\s";
            else if (c == L'\n')
                o += L"\\n";
            else if (c != L'\r')
                o += c;
        }
        return o;
    }

    std::wstring Unesc(const std::wstring &s)
    {
        std::wstring o;
        for (size_t i = 0; i < s.size(); ++i)
        {
            wchar_t c = s[i];
            if (c == L'\\' && i + 1 < s.size())
            {
                wchar_t n = s[++i];
                o += n == L'p' ? L'|' : n == L's' ? L';'
                                    : n == L'n'   ? L'\n'
                                                  : n;
            }
            else
                o += c;
        }
        return o;
    }

    std::vector<std::wstring> Split(const std::wstring &s, wchar_t sep)
    {
        std::vector<std::wstring> r;
        size_t st = 0;
        for (;;)
        {
            size_t p = s.find(sep, st);
            if (p == std::wstring::npos)
            {
                r.push_back(s.substr(st));
                break;
            }
            r.push_back(s.substr(st, p - st));
            st = p + 1;
        }
        return r;
    }

    std::wstring ClampName(std::wstring s, size_t n)
    {
        if (s.size() > n)
            s.resize(n);
        return s;
    }

    long long ToLL(const std::wstring &s, long long def)
    {
        if (s.empty())
            return def;
        wchar_t *e = nullptr;
        long long v = wcstoll(s.c_str(), &e, 10);
        return (e && *e == 0) ? v : def;
    }

    std::vector<std::wstring> SplitRecords(const std::wstring &s)
    {
        return Split(s, s.find(L'\n') != std::wstring::npos ? L'\n' : L';');
    } // old data used line breaks

    void PutBig(const wchar_t *key, const std::wstring &v)
    {
        const std::wstring k = key;
        const int old = Wh_GetIntValue((k + L"_n").c_str(), 0);
        int n = 0;
        for (size_t s = 0; s < v.size(); ++n)
        {
            size_t e = std::min(v.size(), s + kChunk);
            while (e < v.size() && e > s + kChunk / 2 && (iswspace(v[e - 1]) || iswspace(v[e])))
                --e; // INI may trim edge spaces (a whitespace run longer than half a chunk is cut where it is)
            Wh_SetStringValue((k + L"_" + std::to_wstring(n)).c_str(), v.substr(s, e - s).c_str());
            s = e;
        }
        for (int i = n; i < old; ++i)
            Wh_DeleteValue((k + L"_" + std::to_wstring(i)).c_str());
        Wh_SetIntValue((k + L"_n").c_str(), n);
        Wh_DeleteValue(key); // the old single-value copy
    }
    std::wstring GetBig(const wchar_t *key)
    {
        const std::wstring k = key;
        std::wstring v;
        std::vector<wchar_t> b(kChunk + 2);
        const int n = Wh_GetIntValue((k + L"_n").c_str(), 0);
        for (int i = 0; i < n; ++i)
        {
            const size_t m = Wh_GetStringValue((k + L"_" + std::to_wstring(i)).c_str(), b.data(), b.size());
            if (m >= b.size())
                return L"";
            v.append(b.data(), m);
        }
        if (n == 0) // data saved by older versions
        {
            b.assign(200000, 0);
            const size_t m = Wh_GetStringValue(key, b.data(), b.size());
            if (m < b.size())
                v.assign(b.data(), m);
        }
        return v;
    }

    // ---- formatting -------------------------------------------------------------
    std::wstring Fmt(const wchar_t *f, int a, int b, int c, int d)
    {
        // Format templates can be translated as a whole ("%d events" -> "%d 个事件"), so word
        // order stays in the language table instead of the code.
        const wchar_t *t = i18n::Tr(f);
        wchar_t buf[512];
        _snwprintf(buf, 512, t && *t ? t : f, a, b, c, d);
        buf[511] = 0;
        return buf;
    }

    std::wstring FmtClock(long long ms)
    { // timer style: MM:SS / H:MM:SS
        if (ms < 0)
            ms = 0;
        long long tot = ms / 1000;
        int h = (int)(tot / 3600), m = (int)((tot / 60) % 60), s = (int)(tot % 60);
        return h > 0 ? Fmt(L"%d:%02d:%02d", h, m, s) : Fmt(L"%02d:%02d", m, s);
    }

    std::wstring FmtStopwatch(long long ms, bool hundredths)
    {
        if (ms < 0)
            ms = 0;
        long long tot = ms / 1000;
        int h = (int)(tot / 3600), m = (int)((tot / 60) % 60), s = (int)(tot % 60);
        if (hundredths)
        {
            int cs = (int)((ms % 1000) / 10);
            return h > 0 ? Fmt(L"%d:%02d:%02d.%02d", h, m, s, cs) : Fmt(L"%02d:%02d.%02d", m, s, cs);
        }
        return h > 0 ? Fmt(L"%d:%02d:%02d", h, m, s) : Fmt(L"%02d:%02d.%d", m, s, (int)((ms % 1000) / 100));
    }

    std::wstring FmtDuration(long long ms)
    { // "1 h 5 min 30 s"
        long long tot = ms / 1000;
        int h = (int)(tot / 3600), m = (int)((tot / 60) % 60), s = (int)(tot % 60);
        std::wstring o;
        if (h)
            o += Fmt(L"%d h ", h);
        if (m)
            o += Fmt(L"%d min ", m);
        if (s || o.empty())
            o += Fmt(L"%d s", s);
        while (!o.empty() && o.back() == L' ')
            o.pop_back();
        return o;
    }

    // True for the generated duration labels ("1 h 5 min", "1 小时 5 分钟", "30 s", ...).
    // Used to migrate presets that older builds saved with their display name.
    static bool LooksLikeDuration(const std::wstring &name)
    {
        static const wchar_t *const units[] = {L"小时", L"小時", L"分钟", L"分鐘", L"min", L"h", L"s", L"秒"};
        size_t i = 0;
        bool any = false;
        while (i < name.size())
        {
            if (name[i] == L' ')
            {
                ++i;
                continue;
            }
            if (!iswdigit(name[i]))
                return false;
            while (i < name.size() && iswdigit(name[i]))
                ++i;
            any = true;
            size_t j = i;
            while (j < name.size() && name[j] == L' ')
                ++j;
            bool matched = false;
            for (const wchar_t *u : units)
            {
                const size_t n = wcslen(u);
                if (name.compare(j, n, u) == 0)
                {
                    i = j + n;
                    matched = true;
                    break;
                }
            }
            if (!matched)
                return false;
        }
        return any;
    }

    // Time of day honouring the mod-wide 12 h / 24 h setting.
    std::wstring FmtTimeOfDay(int hh, int mm)
    {
        SYSTEMTIME st{};
        st.wYear = 2020;
        st.wMonth = 1;
        st.wDay = 1;
        st.wHour = (WORD)hh;
        st.wMinute = (WORD)mm;
        wchar_t b[48] = {};
        if (!GetTimeFormatEx(i18n::LocaleName(), 0, &st, g_set.Use24() ? L"HH:mm" : L"h:mm tt", b, 48))
            return Fmt(L"%02d:%02d", hh, mm);
        return b;
    }

    // Same with seconds (the optional clock at the top of the Calendar page).
    std::wstring FmtTimeSec(const SYSTEMTIME &t)
    {
        wchar_t b[48] = {};
        if (!GetTimeFormatEx(i18n::LocaleName(), 0, &t, g_set.Use24() ? L"HH:mm:ss" : L"h:mm:ss tt", b, 48))
            return Fmt(L"%02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond);
        return b;
    }

    void Engine::SaveL()
    {
        ULONGLONG now = MonoMs();
        std::wstring o = L"v1\n";
        o += L"T|" + std::to_wstring(WallMs()) + L"\n";
        o += L"SW|" + std::to_wstring(SwElapsedL(now)) + L"|" + (swRunning ? L"1" : L"0") + L"\n";
        for (long long l : laps)
            o += L"LAP|" + std::to_wstring(l) + L"\n";
        for (auto &t : timers)
            o += L"TM|" + std::to_wstring(t.id) + L"|" + Esc(t.name) + L"|" + std::to_wstring(t.totalMs) + L"|" +
                 (t.running ? L"1" : L"0") + L"|" + std::to_wstring(RemainL(t, now)) + L"|" + std::to_wstring(t.seq) + L"\n";
        for (auto &p : presets)
            o += L"TP|" + Esc(p.name) + L"|" + std::to_wstring(p.secs) + L"\n";
        for (auto &a : alarms)
            o += L"AL|" + std::to_wstring(a.id) + L"|" + std::to_wstring(a.hh) + L"|" + std::to_wstring(a.mm) + L"|" +
                 std::to_wstring(a.days) + L"|" + (a.enabled ? L"1" : L"0") + L"|" + Esc(a.label) + L"|" +
                 std::to_wstring(a.snoozeMin) + L"|" + std::to_wstring(a.sound) + L"\n";
        std::replace(o.begin(), o.end(), L'\n', L';'); // fields are escaped, so every '\n' left is a separator
        Wh_SetStringValue(L"state", o.c_str());
    }

    void Engine::Load()
    {
        std::lock_guard<std::mutex> g(m);
        std::vector<wchar_t> buf(32768);
        size_t n = Wh_GetStringValue(L"state", buf.data(), buf.size());
        if (n == 0 || n >= buf.size())
        {
            SeedPresetsL();
            return;
        }
        auto lines = SplitRecords(std::wstring(buf.data(), n));
        if (lines.empty() || lines[0] != L"v1")
        {
            SeedPresetsL();
            return;
        }

        ULONGLONG now = MonoMs();
        long long wall = WallMs(), delta = 0, savedWall = wall, elapsedRaw = 0, refWall = 0;
        int maxId = 0;
        { // "alive" is a heartbeat written once a minute while something is armed
            wchar_t b[32] = {};
            const size_t bn = Wh_GetStringValue(L"alive", b, 32);
            refWall = bn > 0 && bn < 32 ? ToLL(std::wstring(b, bn), 0) : 0;
        }
        for (size_t i = 1; i < lines.size(); ++i)
        {
            auto f = Split(lines[i], L'|');
            if (f.empty())
                continue;
            if (f[0] == L"T" && f.size() >= 2)
            {
                savedWall = ToLL(f[1], wall);
                elapsedRaw = std::max(0LL, wall - savedWall);
                refWall = std::min(wall, std::max(refWall, savedWall)); // last moment TrayNest is known to have been running
                delta = wall - savedWall;
                if (delta < 0 || delta > 7LL * 24 * 3600 * 1000)
                    delta = 0;
            }
            else if (f[0] == L"SW" && f.size() >= 3)
            {
                swAccum = std::max(0LL, ToLL(f[1]));
                swRunning = f[2] == L"1";
                if (swRunning)
                {
                    swAccum += delta;
                    swStart = now;
                }
            }
            else if (f[0] == L"LAP" && f.size() >= 2)
            {
                if (laps.size() < 200)
                    laps.push_back(ToLL(f[1]));
            }
            else if (f[0] == L"TM" && f.size() >= 7 && timers.size() < 50)
            {
                TimerItem t;
                t.id = (int)ToLL(f[1]);
                t.name = ClampName(Unesc(f[2]));
                t.totalMs = std::max(1000LL, ToLL(f[3]));
                t.running = f[4] == L"1";
                t.remainMs = std::max(0LL, ToLL(f[5]));
                t.seq = ToLL(f[6]);
                maxId = std::max(maxId, t.id);
                if (t.running && t.remainMs <= elapsedRaw)
                { // it ended while the device was off: report it, never ring it
                    MissedItem mi;
                    mi.title = t.name.empty() ? i18n::Tr(L"Timer") : t.name;
                    mi.whenWall = savedWall + t.remainMs;
                    mi.totalMs = t.totalMs;
                    missed.push_back(mi);
                    continue;
                }
                t.endMono = t.running ? now + (ULONGLONG)std::max(0LL, t.remainMs - elapsedRaw) : 0;
                seqCounter = std::max(seqCounter, t.seq);
                timers.push_back(t);
            }
            else if (f[0] == L"TP" && f.size() >= 3 && presets.size() < 40)
            {
                {
                    const long long secs = std::max(1LL, ToLL(f[2]));
                    std::wstring nm = ClampName(Unesc(f[1]));
                    if (LooksLikeDuration(nm))
                        nm.clear(); // old builds saved the localized duration as the name
                    presets.push_back({std::move(nm), secs});
                }
            }
            else if (f[0] == L"AL" && f.size() >= 8 && alarms.size() < 40)
            {
                AlarmItem a;
                a.id = (int)ToLL(f[1]);
                a.hh = (int)std::min(23LL, std::max(0LL, ToLL(f[2])));
                a.mm = (int)std::min(59LL, std::max(0LL, ToLL(f[3])));
                a.days = (unsigned)(ToLL(f[4]) & 0x7F);
                a.enabled = f[5] == L"1";
                a.label = ClampName(Unesc(f[6]));
                a.snoozeMin = (int)std::min(60LL, std::max(1LL, ToLL(f[7], 10)));
                a.sound = f.size() >= 9 ? (int)std::min((long long)kSoundCount - 1, std::max(0LL, ToLL(f[8], kDefaultAlarmSound)))
                                        : kDefaultAlarmSound;
                if (a.enabled && refWall > 0)
                { // any occurrence between the last known running moment and now was missed
                    const long long first = NextFire(a.hh, a.mm, a.days, refWall);
                    if (first > 0 && first <= wall)
                    {
                        long long last = first;
                        int cnt = 1;
                        if (a.days != 0)
                            for (int k = 0; k < 400; ++k)
                            {
                                const long long nx = NextFire(a.hh, a.mm, a.days, last);
                                if (nx <= 0 || nx > wall)
                                    break;
                                last = nx;
                                ++cnt;
                            }
                        MissedItem mi;
                        mi.isAlarm = true;
                        mi.title = a.label.empty() ? i18n::Tr(L"Alarm") : a.label;
                        mi.whenWall = last;
                        mi.count = cnt;
                        missed.push_back(mi);
                        if (a.days == 0)
                            a.enabled = false; // a one-time alarm has had its day
                    }
                }
                a.nextFire = a.enabled ? NextFire(a.hh, a.mm, a.days, wall) : 0;
                maxId = std::max(maxId, a.id);
                alarms.push_back(a);
            }
        }
        nextId = maxId + 1;
        if (presets.empty())
            SeedPresetsL();
        if (!missed.empty())
            SaveL(); // the missed items are consumed: do not report them again after another reload
    }

    void Engine::SeedPresetsL()
    {
        presets.push_back({L"", 60});
        presets.push_back({L"", 300});
        presets.push_back({L"", 600});
        presets.push_back({L"", 1500});
    }

    void Engine::SwToggle()
    {
        std::lock_guard<std::mutex> g(m);
        ULONGLONG now = MonoMs();
        if (swRunning)
        {
            swAccum = SwElapsedL(now);
            swRunning = false;
        }
        else
        {
            swStart = now;
            swRunning = true;
        }
        SaveL();
    }

    void Engine::SwReset()
    {
        std::lock_guard<std::mutex> g(m);
        swRunning = false;
        swAccum = 0;
        swStart = 0;
        laps.clear();
        SaveL();
    }

    void Engine::SwLap()
    {
        std::lock_guard<std::mutex> g(m);
        if (!swRunning)
            return;
        if (laps.size() < 200)
            laps.push_back(SwElapsedL(MonoMs()));
        SaveL();
    }

    int Engine::TimerStart(const std::wstring &name, long long totalMs)
    {
        std::lock_guard<std::mutex> g(m);
        if (totalMs < 1000 || timers.size() >= 50)
            return 0;
        totalMs = std::min(totalMs, 99LL * 3600 * 1000 + 59 * 60000 + 59000);
        TimerItem t;
        t.id = nextId++;
        t.name = ClampName(name);
        t.totalMs = totalMs;
        t.running = true;
        t.endMono = MonoMs() + (ULONGLONG)totalMs;
        t.remainMs = totalMs;
        t.seq = ++seqCounter;
        timers.push_back(t);
        SaveL();
        return t.id;
    }

    void Engine::TimerToggle(int id)
    {
        std::lock_guard<std::mutex> g(m);
        ULONGLONG now = MonoMs();
        for (auto &t : timers)
            if (t.id == id)
            {
                if (t.running)
                {
                    t.remainMs = RemainL(t, now);
                    t.running = false;
                }
                else
                {
                    t.endMono = now + (ULONGLONG)t.remainMs;
                    t.running = true;
                }
                t.seq = ++seqCounter;
                break;
            }
        SaveL();
    }

    void Engine::TimerCancel(int id)
    {
        std::lock_guard<std::mutex> g(m);
        for (size_t i = 0; i < timers.size(); ++i)
            if (timers[i].id == id)
            {
                timers.erase(timers.begin() + i);
                break;
            }
        SaveL();
    }

    std::wstring Engine::BackupLines()
    {
        std::lock_guard<std::mutex> g(m);
        std::wstring o;
        for (auto &p : presets)
            o += L"TP|" + Esc(p.name) + L"|" + std::to_wstring(p.secs) + L"\n";
        for (auto &a : alarms)
            o += L"AL|" + std::to_wstring(a.id) + L"|" + std::to_wstring(a.hh) + L"|" + std::to_wstring(a.mm) + L"|" +
                 std::to_wstring(a.days) + L"|" + (a.enabled ? L"1" : L"0") + L"|" + Esc(a.label) + L"|" +
                 std::to_wstring(a.snoozeMin) + L"|" + std::to_wstring(a.sound) + L"\n";
        return o;
    }

    void Engine::RestoreLines(const std::vector<std::wstring> &lines)
    {
        std::lock_guard<std::mutex> g(m);
        presets.clear();
        alarms.clear();
        const long long wall = WallMs();
        int maxId = 0;
        for (const std::wstring &ln : lines)
        {
            auto f = Split(ln, L'|');
            if (f.size() >= 3 && f[0] == L"TP" && presets.size() < 40)
                {
                    const long long secs = std::max(1LL, ToLL(f[2]));
                    std::wstring nm = ClampName(Unesc(f[1]));
                    if (LooksLikeDuration(nm))
                        nm.clear(); // old builds saved the localized duration as the name
                    presets.push_back({std::move(nm), secs});
                }
            else if (f.size() >= 9 && f[0] == L"AL" && alarms.size() < 40)
            {
                AlarmItem a;
                a.id = (int)ToLL(f[1]);
                a.hh = (int)std::min(23LL, std::max(0LL, ToLL(f[2])));
                a.mm = (int)std::min(59LL, std::max(0LL, ToLL(f[3])));
                a.days = (unsigned)(ToLL(f[4]) & 0x7F);
                a.enabled = f[5] == L"1";
                a.label = ClampName(Unesc(f[6]));
                a.snoozeMin = (int)std::min(60LL, std::max(1LL, ToLL(f[7], 10)));
                a.sound = (int)std::min((long long)kSoundCount - 1, std::max(0LL, ToLL(f[8], kDefaultAlarmSound)));
                a.nextFire = a.enabled ? NextFire(a.hh, a.mm, a.days, wall) : 0;
                maxId = std::max(maxId, a.id);
                alarms.push_back(a);
            }
        }
        nextId = std::max(nextId, maxId + 1);
        if (presets.empty())
            SeedPresetsL();
        SaveL();
    }

    int Engine::AlarmSave(AlarmItem a)
    {
        std::lock_guard<std::mutex> g(m);
        a.label = ClampName(a.label);
        a.hh = std::min(23, std::max(0, a.hh));
        a.mm = std::min(59, std::max(0, a.mm));
        a.days &= 0x7F;
        a.snoozeMin = std::min(60, std::max(1, a.snoozeMin));
        a.sound = std::min(kSoundCount - 1, std::max(0, a.sound));
        a.ringing = false;
        a.nextFire = a.enabled ? NextFire(a.hh, a.mm, a.days, WallMs()) : 0;
        if (a.id == 0)
        {
            if (alarms.size() >= 40)
                return 0;
            a.id = nextId++;
            alarms.push_back(a);
        }
        else
        {
            bool found = false;
            for (auto &x : alarms)
                if (x.id == a.id)
                {
                    bool r = x.ringing;
                    x = a;
                    x.ringing = r;
                    found = true;
                    break;
                }
            if (!found)
            {
                a.id = nextId++;
                alarms.push_back(a);
            }
        }
        std::sort(alarms.begin(), alarms.end(), [](const AlarmItem &l, const AlarmItem &r)
                  { return l.hh != r.hh ? l.hh < r.hh : l.mm < r.mm; });
        SaveL();
        return a.id;
    }

    void Engine::AlarmDelete(int id)
    {
        std::lock_guard<std::mutex> g(m);
        for (size_t i = 0; i < alarms.size(); ++i)
            if (alarms[i].id == id)
            {
                alarms.erase(alarms.begin() + i);
                break;
            }
        SaveL();
    }

    void Engine::AlarmSetEnabled(int id, bool on)
    {
        std::lock_guard<std::mutex> g(m);
        for (auto &a : alarms)
            if (a.id == id)
            {
                a.enabled = on;
                a.ringing = false;
                a.nextFire = on ? NextFire(a.hh, a.mm, a.days, WallMs()) : 0;
            }
        SaveL();
    }

    void Engine::AlarmDismiss(int id)
    {
        std::lock_guard<std::mutex> g(m);
        for (auto &a : alarms)
            if (a.id == id)
            {
                a.ringing = false;
                if (a.days == 0)
                {
                    a.enabled = false;
                    a.nextFire = 0;
                }
                else
                    a.nextFire = NextFire(a.hh, a.mm, a.days, WallMs());
            }
        SaveL();
    }

    void Engine::AlarmSnooze(int id)
    {
        std::lock_guard<std::mutex> g(m);
        for (auto &a : alarms)
            if (a.id == id)
            {
                a.ringing = false;
                a.enabled = true;
                a.nextFire = WallMs() + (long long)a.snoozeMin * 60000LL;
            }
        SaveL();
    }

    void Engine::RescheduleAfterTimeChange()
    {
        std::lock_guard<std::mutex> g(m);
        long long wall = WallMs();
        for (auto &a : alarms)
            if (a.enabled && !a.ringing)
                a.nextFire = NextFire(a.hh, a.mm, a.days, wall);
        SaveL();
    }

    void Engine::PresetAdd(const std::wstring &name, long long secs)
    {
        std::lock_guard<std::mutex> g(m);
        if (secs < 1 || presets.size() >= 40)
            return;
        presets.push_back({name.empty() ? std::wstring() : ClampName(name), secs});
        SaveL();
    }

    void Engine::PresetDelete(size_t idx)
    {
        std::lock_guard<std::mutex> g(m);
        if (idx < presets.size())
            presets.erase(presets.begin() + idx);
        SaveL();
    }

    std::vector<RingEvent> Engine::Tick()
    {
        std::vector<RingEvent> ev;
        std::lock_guard<std::mutex> g(m);
        ULONGLONG now = MonoMs();
        long long wall = WallMs();
        bool dirty = false;
        for (size_t i = 0; i < timers.size();)
        {
            TimerItem &t = timers[i];
            if (t.running && now >= t.endMono && now - t.endMono > 90000)
            { // woke from sleep long after it ended: report, do not ring
                MissedItem mi;
                mi.title = t.name.empty() ? i18n::Tr(L"Timer") : t.name;
                mi.whenWall = wall - (long long)(now - t.endMono);
                mi.totalMs = t.totalMs;
                missed.push_back(mi);
                timers.erase(timers.begin() + i);
                dirty = true;
            }
            else if (t.running && now >= t.endMono)
            {
                RingEvent e;
                e.id = t.id;
                e.title = t.name.empty() ? i18n::Tr(L"Timer") : t.name;
                e.name = t.name;
                e.sub = i18n::FmtS(L"Time's up  (%s)", FmtDuration(t.totalMs));
                e.sound = g_set.timerSound.load();
                ev.push_back(e);
                timers.erase(timers.begin() + i);
                dirty = true;
            }
            else
                ++i;
        }
        for (auto &a : alarms)
        {
            if (!a.enabled || a.ringing || a.nextFire <= 0 || wall < a.nextFire)
                continue;
            if (wall - a.nextFire > 90LL * 1000)
            { // due while the device slept (or the clock jumped): report it, do not ring it late
                MissedItem mi;
                mi.isAlarm = true;
                mi.title = a.label.empty() ? i18n::Tr(L"Alarm") : a.label;
                mi.whenWall = a.nextFire;
                missed.push_back(mi);
                if (a.days == 0)
                {
                    a.enabled = false;
                    a.nextFire = 0;
                }
                else
                    a.nextFire = NextFire(a.hh, a.mm, a.days, wall);
                dirty = true;
                continue;
            }
            a.ringing = true;
            RingEvent e;
            e.isAlarm = true;
            e.id = a.id;
            e.title = a.label.empty() ? i18n::Tr(L"Alarm") : a.label;
            e.sub = FmtTimeOfDay(a.hh, a.mm);
            e.snoozeMin = a.snoozeMin;
            e.sound = a.sound;
            ev.push_back(e);
            dirty = true;
        }
        if (dirty)
            SaveL();
        if (lastBeat == 0 || now - lastBeat >= 60000)
        { // heartbeat: lets the next start tell how long TrayNest was not running
            lastBeat = now;
            bool armed = false;
            for (auto &t : timers)
                armed |= t.running;
            for (auto &a : alarms)
                armed |= a.enabled;
            if (armed)
            {
                const std::wstring w = std::to_wstring(wall);
                Wh_SetStringValue(L"alive", w.c_str());
            }
        }
        return ev;
    }

    long long Engine::MsUntilNextDue()
    {
        std::lock_guard<std::mutex> g(m);
        const ULONGLONG now = MonoMs();
        const long long wall = WallMs();
        long long best = -1;
        auto consider = [&](long long d)
        {
            if (d < 0)
                d = 0;
            if (best < 0 || d < best)
                best = d;
        };
        for (auto &t : timers)
            if (t.running)
                consider(t.endMono > now ? (long long)(t.endMono - now) : 0);
        for (auto &a : alarms)
            if (a.enabled && !a.ringing && a.nextFire > 0)
                consider(a.nextFire - wall);
        return best;
    }

    std::vector<MissedItem> Engine::TakeMissed()
    {
        std::lock_guard<std::mutex> g(m);
        std::vector<MissedItem> v;
        v.swap(missed);
        std::sort(v.begin(), v.end(), [](const MissedItem &a, const MissedItem &b)
                  { return a.whenWall < b.whenWall; });
        return v;
    }

    PanelSnap Engine::Snapshot()
    {
        PanelSnap s;
        std::lock_guard<std::mutex> g(m);
        ULONGLONG now = MonoMs();
        long long wall = WallMs();
        s.swMs = SwElapsedL(now);
        s.swRunning = swRunning;
        s.laps = laps;
        for (auto &t : timers)
        {
            long long r = RemainL(t, now);
            s.timers.push_back({t.id, t.name, t.totalMs, r, t.running ? wall + r : 0, t.running});
        }
        s.alarms = alarms;
        s.presets = presets;
        return s;
    }

    PreviewSnap Engine::Preview()
    {
        PreviewSnap p;
        std::lock_guard<std::mutex> g(m);
        ULONGLONG now = MonoMs();
        long long sw = SwElapsedL(now);
        p.swOn = swRunning || sw > 0;
        p.swRun = swRunning;
        if (p.swOn)
            p.swText = FmtStopwatch(sw, false);
        if (const TimerItem *best = PreviewTimerL())
        {
            p.tmOn = true;
            p.tmRun = best->running;
            p.tmName = best->name; // empty means "use the translated default" in ApplyPreview
            p.tmText = FmtClock((RemainL(*best, now) + 999) / 1000 * 1000); // reads 00:00 only at the very end
        }
        return p;
    }

    int Engine::PreviewTimerId()
    {
        std::lock_guard<std::mutex> g(m);
        const TimerItem *best = PreviewTimerL();
        return best ? best->id : 0;
    }

    Engine g_eng;

} // namespace td
