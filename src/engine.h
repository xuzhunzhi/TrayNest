#pragma once

#include "winklok.h"

namespace td
{

    inline constexpr int kSoundCount = 9, kDefaultAlarmSound = 0, kTimerSound = 0; // 0 = Windows Alarm
    extern const wchar_t *const kSoundNames[kSoundCount];

    // Panel tabs. The ids are stable (settings and code refer to them); the order they are shown in lives in the UI.
    inline constexpr int kTabCount = 7, kSettingsTab = 5, kAllTabsMask = (1 << kTabCount) - 1;

    bool SystemUses24h();

    // ---- UI-affecting settings (persisted as ints) ---------------------------------
    struct Settings
    {
        std::atomic<int> showPreviews{1};
        std::atomic<int> stacked{0};                     // 0 = side by side, 1 = stopwatch above timer
        std::atomic<int> showBell{0};                    // notification icon: 0 = off, 1 = on, 2 = only while there are notifications
        std::atomic<int> bellSide{0};                    // 0 = left of the date and time, 1 = right of it
        std::atomic<int> panelX{0};                      // screen pixels from the right edge (0 = default corner)
        std::atomic<int> showWeeks{1};                   // calendar week-number column
        std::atomic<int> showSeconds{0};                 // clock with seconds at the top of the Calendar page
        std::atomic<bool> bellUnset{false};              // never chosen yet: the first run copies the state of the Windows bell
        std::atomic<int> hour24{-1};                     // -1 = follow Windows (default), 0 = 12 h, 1 = 24 h
        std::atomic<int> acrylic{1};                     // 1 = acrylic blur when Windows transparency is on, 0 = simple transparency
        std::atomic<int> timerSound{kTimerSound};        // default sound when a timer ends
        std::atomic<int> alarmSound{kDefaultAlarmSound}; // default sound for new alarms (follows the last saved alarm)
        std::atomic<int> alarmSnooze{10};                // default snooze (minutes) for new alarms (follows the last saved alarm)
        std::atomic<int> notifMode{0};                   // 0 = own notification panel, 1 = opens above the TrayNest panel
        std::atomic<int> tabMask{kAllTabsMask};          // bit per tab id: shown in the tab bar (Settings is always shown)
        bool sys24 = false;

        bool Use24() const
        {
            int v = hour24.load();
            return v >= 0 ? v != 0 : sys24;
        }
        void Load();
        void Save();
    };
    extern Settings g_set;
    // Notifications held by Windows (not dismissed here): the bell's "only when notified" mode follows this count.
    extern std::atomic<int> g_nfCount;

    ULONGLONG MonoMs();
    long long WallMs();
    SYSTEMTIME WallToLocal(long long wallMs);
    long long LocalToWall(const SYSTEMTIME &loc);
    SYSTEMTIME LocalDatePlusDays(const SYSTEMTIME &base, int dayOffset);
    long long NextFire(int hh, int mm, unsigned days, long long afterWall);
    long long DaysFromCivil(int y, int m, int d);
    void CivilFromDays(long long z, int &y, int &m, int &d);
    int WeekdayFromDays(long long days);
    long long FirstWeekStart(int year, int firstDow, int rule);
    int WeekNumberOfRow(long long rowStartDays, int firstDow, int rule);
    std::wstring Esc(const std::wstring &s);
    std::wstring Unesc(const std::wstring &s);
    std::vector<std::wstring> Split(const std::wstring &s, wchar_t sep);
    std::wstring ClampName(std::wstring s, size_t n = 40);
    long long ToLL(const std::wstring &s, long long def = 0);
    inline constexpr size_t kChunk = 30000; // stay under Windhawk's 32,767-char value limit
    std::vector<std::wstring> SplitRecords(const std::wstring &s);
    void PutBig(const wchar_t *key, const std::wstring &v);
    std::wstring GetBig(const wchar_t *key);
    std::wstring Fmt(const wchar_t *f, int a = 0, int b = 0, int c = 0, int d = 0);
    std::wstring FmtClock(long long ms);
    std::wstring FmtStopwatch(long long ms, bool hundredths);
    std::wstring FmtDuration(long long ms);
    std::wstring FmtTimeOfDay(int hh, int mm);
    std::wstring FmtTimeSec(const SYSTEMTIME &t);

    // ---- data -------------------------------------------------------------------
    struct TimerItem
    {
        int id = 0;
        std::wstring name;
        long long totalMs = 0;
        bool running = false;
        ULONGLONG endMono = 0;
        long long remainMs = 0; // valid while paused
        long long seq = 0;      // last start/resume order (preview shows highest)
    };

    struct AlarmItem
    {
        int id = 0;
        int hh = 7, mm = 0;
        unsigned days = 0; // bit i = weekday i (Sun=0); 0 = once
        bool enabled = true;
        std::wstring label;
        int snoozeMin = 10;
        int sound = kDefaultAlarmSound;
        long long nextFire = 0; // wall ms; 0 = none
        bool ringing = false;
    };

    struct PresetItem
    {
        std::wstring name;
        long long secs = 0;
    };

    struct RingEvent
    {
        bool isAlarm = false;
        int id = 0;
        std::wstring title, sub;
        int snoozeMin = 10;
        int sound = kTimerSound;
        std::wstring name; // a timer's own name (empty when it had none), for the +1 / +5 minute buttons of its popup
    };

    // An alarm or timer that came due while the device (or TrayNest) was off or asleep.
    struct MissedItem
    {
        bool isAlarm = false;
        std::wstring title;
        long long whenWall = 0; // when it was due
        long long totalMs = 0;  // timers: the set duration
        int count = 1;          // alarms that repeated while away
    };

    struct TimerView
    {
        int id;
        std::wstring name;
        long long totalMs, remainMs, endWall;
        bool running;
    };
    struct PanelSnap
    {
        long long swMs = 0;
        bool swRunning = false;
        std::vector<long long> laps;
        std::vector<TimerView> timers;
        std::vector<AlarmItem> alarms;
        std::vector<PresetItem> presets;
    };
    struct PreviewSnap
    {
        bool swOn = false, swRun = false;
        std::wstring swText;
        bool tmOn = false, tmRun = false;
        std::wstring tmName, tmText;
    };

    struct Engine
    {
        std::mutex m;
        bool swRunning = false;
        ULONGLONG swStart = 0;
        long long swAccum = 0;
        std::vector<long long> laps;
        std::vector<TimerItem> timers;
        std::vector<AlarmItem> alarms;
        std::vector<PresetItem> presets;
        int nextId = 1;
        long long seqCounter = 0;
        std::vector<MissedItem> missed; // collected at load / tick, shown once by the UI as one popup
        ULONGLONG lastBeat = 0;

        long long SwElapsedL(ULONGLONG now) const
        {
            return swAccum + (swRunning ? (long long)(now - swStart) : 0LL);
        }
        static long long RemainL(const TimerItem &t, ULONGLONG now)
        {
            if (!t.running)
                return t.remainMs;
            return now >= t.endMono ? 0LL : (long long)(t.endMono - now);
        }
        const TimerItem *PreviewTimerL() const
        {
            const TimerItem *best = nullptr;
            for (auto &t : timers)
                if (!best || t.seq > best->seq)
                    best = &t;
            return best;
        }
        // ---------------- persistence ----------------
        void SaveL();
        void Load();
        void SeedPresetsL();

        // ---------------- stopwatch ----------------
        void SwToggle();
        void SwReset();
        void SwLap();

        // ---------------- timers ----------------
        int TimerStart(const std::wstring &name, long long totalMs);
        void TimerToggle(int id);
        void TimerCancel(int id);

        // ---------------- backup / restore (alarms and timer presets, in the same line format as the saved state) ----------------
        std::wstring BackupLines();
        void RestoreLines(const std::vector<std::wstring> &lines);

        // ---------------- alarms ----------------
        int AlarmSave(AlarmItem a);
        void AlarmDelete(int id);
        void AlarmSetEnabled(int id, bool on);
        void AlarmDismiss(int id);
        void AlarmSnooze(int id);
        void RescheduleAfterTimeChange();

        // ---------------- presets ----------------
        void PresetAdd(const std::wstring &name, long long secs);
        void PresetDelete(size_t idx);

        // ---------------- tick / snapshots ----------------
        std::vector<RingEvent> Tick();
        long long MsUntilNextDue();
        std::vector<MissedItem> TakeMissed();
        PanelSnap Snapshot();
        PreviewSnap Preview();
        int PreviewTimerId();
    };

    extern Engine g_eng;

} // namespace td
