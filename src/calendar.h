#pragma once

#include "winklok.h"

namespace cal
{

    inline constexpr long long kDayMs = 86400000LL;
    inline constexpr int kModeLocal = 0, kModeGoogle = 1, kModeCaldav = 2, kModeOutlook = 3;

    struct AccountInfo
    {
        std::wstring id;     // stable id passed back to Disconnect
        std::wstring email;  // account name shown to the user
        std::wstring detail; // optional server URL (CalDAV)
    };

    struct Event
    {
        std::wstring id;  // local: "e<n>"; Google: the Google event id
        std::wstring cal; // owning calendar id
        std::wstring uid; // iCalendar UID (import identity)
        std::wstring rid; // original start of a detached override (decimal), empty for ordinary events
        std::wstring title, desc, loc;
        std::wstring tz; // zone of the first start: "" = UTC, "*" = the PC's own zone, else an IANA name (drives repeats)
        bool allDay = false, edited = false, readOnly = false;
        long long s = 0, e = 0;
        int color = -1; // -1 = the calendar's colour, else 0xRRGGBB
        std::wstring rrule;
        std::vector<long long> ex, rd; // excluded / extra start values (same unit as s)
        std::wstring etag;
    };
    struct Calendar
    {
        std::wstring id, name;
        int color = 0x3B82F6;
        bool visible = true;
        bool imported = false;
        int provider = 0; // which source this calendar came from (filled by ListCalendars / WritableCalendars)
        std::wstring srcKind, srcUrl; // "file" | "zip" | "url"
        long long lastImport = 0;
        // Google
        std::wstring acct, gid, role; // account (e-mail), Google calendar id, accessRole
        bool primary = false;
        int repeatDefault = 0; // local calendars: what a NEW event in it repeats by (0 = never, 4 = yearly)
        bool ReadOnly() const { return role == L"reader" || role == L"freeBusyReader"; }
    };

    struct Store
    {
        std::vector<Calendar> cals;
        std::vector<Event> evs;
        long long nextId = 1;
        std::wstring lastCal; // last-used regular local calendar
        Calendar *FindCal(const std::wstring &id)
        {
            for (auto &c : cals)
                if (c.id == id)
                    return &c;
            return nullptr;
        }
        const Calendar *FindCal(const std::wstring &id) const { return const_cast<Store *>(this)->FindCal(id); }
        Event *FindEv(const std::wstring &cal, const std::wstring &id)
        {
            for (auto &e : evs)
                if (e.id == id && e.cal == cal)
                    return &e;
            return nullptr;
        }
        std::wstring NewEventId() { return L"e" + std::to_wstring(nextId++); }
        std::wstring NewCalId() { return L"c" + std::to_wstring(nextId++); }
    };

    struct OccView
    {
        std::wstring title, calId, evId, calName, acct;
        int provider = 0; // source provider of this event
        bool allDay = false, readOnly = false, recurring = false;
        long long s = 0, e = 0, d0 = 0, d1 = 0;
        int color = 0x3B82F6;
    };

    struct EventEdit
    {
        int provider = 0; // provider whose store owns calId
        std::wstring calId, evId; // evId empty = new event
        int repeat = -1;          // local mode: -1 = leave the repetition as it is, 0..4 = RepeatRule()
        bool thisOnly = false;    // local mode, repeating event: the change is for the edited occurrence only
        long long occOrig = 0;    // start of the edited occurrence as the series itself counts it (never changed by the edit)
        std::wstring title, desc, loc;
        bool allDay = false;
        long long s = 0, e = 0; // timed: UTC ms; all-day: first day / last day + 1
        int color = -1;
        long long occS = 0; // start of the occurrence that was edited (for repeating events)
        bool occAllDay = false;
    };

    extern const wchar_t *const kDefaultId;
    extern const int kPalette[12];

    // Shared state (guarded by g_mu, except the atomics).
    extern std::recursive_mutex g_mu;
    extern Store g_local, g_google, g_caldav, g_outlook;
    extern std::atomic<int> g_providerMask; // bit per provider shown in the merged calendar (bit 0 = Local, 1 = Google, 2 = CalDAV, 3 = Outlook)
    bool ProviderShown(int provider);
    void SetProviderShown(int provider, bool on);
    int ProviderMask();
    extern std::atomic<unsigned> g_version;
    extern std::atomic<int> g_modal;
    extern std::atomic<bool> g_forcePull;
    extern std::atomic<bool> g_syncing;

    struct ModalGuard
    {
        ModalGuard() { ++g_modal; }
        ~ModalGuard() { --g_modal; }
    };

    // ---- helpers / local store ----
    long long FloorDiv(long long a, long long b);
    std::string ToUtf8(const std::wstring &w);
    std::wstring FromUtf8(const std::string &s);
    long long WallToUtc(const std::wstring &tz, long long wallMs);
    long long UtcToWall(const std::wstring &tz, long long utcMs);
    long long LocalDayOf(long long utcMs);
    std::wstring DefaultDestination(const Store &st);
    std::wstring DataDir();
    bool ReadFileAll(const std::wstring &path, std::string &out, size_t limit = 96u << 20);
    bool WriteFileAtomic(const std::wstring &path, const std::string &data, bool keepBak = true);
    bool PickOpenFile(HWND owner, std::wstring &path, const wchar_t *filter = L"Calendar files (*.zip;*.ics)\0*.zip;*.ics\0All files\0*.*\0", const wchar_t *title = L"Import calendar");
    bool PickSaveFile(HWND owner, const std::wstring &suggested, std::wstring &path, const wchar_t *filter = L"iCalendar (*.ics)\0*.ics\0", const wchar_t *ext = L"ics", const wchar_t *title = L"Export calendar");
    void QueryOccurrences(long long lo, long long hi, std::vector<OccView> &out);
    bool GetEvent(const std::wstring &calId, const std::wstring &evId, Event &out, Calendar *calOut = nullptr, int provider = -1);
    std::vector<Calendar> ListCalendars();
    std::vector<Calendar> WritableCalendars();
    int RepeatKindOf(const std::wstring &rrule);
    std::wstring SaveEventEdit(const EventEdit &ed);
    std::wstring DeleteEventById(const std::wstring &calId, const std::wstring &evId, bool thisOnly = false, long long occOrig = 0, int provider = 0);
    std::wstring CalAdd(const std::wstring &name, int color);
    std::wstring CalRename(const std::wstring &id, const std::wstring &name);
    std::wstring CalDelete(int provider, const std::wstring &id);
    int CalClear(int provider, const std::wstring &id);
    void CalSetRepeat(int provider, const std::wstring &id, int kind);
    void CalSetColor(int provider, const std::wstring &id, int color);
    void CalSetVisible(int provider, const std::wstring &id, bool v);
    void CalSetAllVisible(bool v);
    void ImportFileAsync(const std::wstring &path);
    void ImportUrlAsync(const std::wstring &url0);
    void RefreshUrlAsync(const std::wstring &calId);
    std::wstring ExportSuggestedName(const std::wstring &calId);
    std::wstring ExportCalendar(const std::wstring &calId, const std::wstring &path);
    std::string BackupLocal();
    bool RestoreLocal(const std::string &data);
    std::wstring GetBusy();
    std::wstring GetMsg();
    const wchar_t *ProviderName(int mode = 0);
    void SyncNow(int provider = -1);
    void RequestRange(long long lo, long long hi);

    // ---- Google Calendar ----
    void SetGMsg(const std::wstring &m);
    std::wstring GetGMsg();
    void GoogleWake();
    void GoogleRequestRange(long long lo, long long hi);
    std::wstring GoogleRemoveCalendar(const std::wstring &id, bool del);
    void ConnectAsync(int provider);
    void SaveCredentials(int provider, const std::wstring &id, const std::wstring &secret, const std::wstring &server = std::wstring());
    bool Disconnect(int provider, const std::wstring &email);
    bool HasAccounts(int provider = -1);
    std::vector<AccountInfo> ListAccounts(int provider);
    bool HasClientId(int provider);
    bool HasSecret(int provider);
    void Init();
    void Shutdown();
} // namespace cal
