#pragma once

#include "calendar.h"

namespace cal
{

    // ---- internal types shared by the calendar core and provider modules ----

    struct IcsResult
    {
        std::wstring calName;
        int calColor = -1;
        std::vector<Event> evs;
        int skipped = 0;   // events that could not be read
        int cancelled = 0; // cancelled events (dropped)
        int unknownTz = 0; // events whose time zone was unknown (treated as local time)
        bool sawCalendar = false;
        bool complete = false; // END:VCALENDAR was reached: the source was not cut off
    };

    struct Json
    {
        enum T
        {
            Null,
            Bool,
            Num,
            Str,
            Arr,
            Obj
        } t = Null;
        bool b = false;
        double n = 0;
        std::string s;
        std::vector<Json> a;
        std::vector<std::pair<std::string, Json>> o;

        const Json *Get(const char *k) const
        {
            if (t != Obj)
                return nullptr;
            for (auto &p : o)
                if (p.first == k)
                    return &p.second;
            return nullptr;
        }
        std::string Str_(const char *k, const std::string &def = std::string()) const
        {
            const Json *j = Get(k);
            return j && j->t == Str ? j->s : def;
        }
        bool Bool_(const char *k, bool def = false) const
        {
            const Json *j = Get(k);
            return j && j->t == Bool ? j->b : def;
        }
        void Set(const char *k, Json v)
        {
            t = Obj;
            for (auto &p : o)
                if (p.first == k)
                {
                    p.second = std::move(v);
                    return;
                }
            o.push_back({k, std::move(v)});
        }
        static Json S(const std::string &x)
        {
            Json j;
            j.t = Str;
            j.s = x;
            return j;
        }
        static Json B(bool x)
        {
            Json j;
            j.t = Bool;
            j.b = x;
            return j;
        }
        static Json N()
        {
            Json j;
            j.t = Null;
            return j;
        }
        static Json O()
        {
            Json j;
            j.t = Obj;
            return j;
        }
        static Json A()
        {
            Json j;
            j.t = Arr;
            return j;
        }
    };

    struct HttpResp
    {
        int status = 0; // 0 = no response (offline, DNS, TLS, timeout, cancelled)
        std::string body, err;
        std::wstring location; // Location response header (redirects)
    };

    struct Account
    {
        std::wstring email;
        std::string refresh, access;
        long long accessExp = 0; // wall ms
        bool needsReauth = false;
    };
    struct Op
    {
        char type = 'u'; // i insert, u update, d delete, c calendar colour
        std::wstring calId, evId;
        unsigned seq = 0; // bumped when the same change is queued again, so a push that is in flight does not swallow it
    };

    // ---- shared runtime state (defined in calendar_core.cpp) ----
    extern Store g_local, g_google, g_caldav, g_outlook;
    extern std::atomic<int> g_providerMask;
    extern std::atomic<unsigned> g_version;
    extern std::atomic<bool> g_stop;
    extern std::atomic<int> g_modal;
    extern std::atomic<bool> g_forcePull;
    extern std::atomic<bool> g_syncing;
    extern HANDLE g_wake;

    void SetMsg(const std::wstring &m);
    std::wstring GetMsg();
    void SetBusy(const std::wstring &m);
    std::wstring GetBusy();
    void SetGMsg(const std::wstring &m);
    std::wstring GetGMsg();
    void Changed();
    void ProviderWake(int mode);

    // job thread
    bool JobRunning();
    bool StartJob(const std::wstring &label, std::function<void()> fn);
    void JoinJob();

    // storage / files
    std::wstring DataDir();
    std::wstring GooglePath();
    HMODULE LoadSys32(const wchar_t *name);
    extern const int kGoogleColorId[11];
    bool SaveStoreForMode(int mode);

    // string / time helpers
    std::string ToUtf8(const std::wstring &w);
    std::wstring FromUtf8(const std::string &s);
    std::wstring TrimW(const std::wstring &s);
    std::vector<std::string> SplitS(const std::string &s, char c);
    std::string Esc8(const std::wstring &w);
    std::wstring Unesc8(const std::string &s);
    std::string JoinLL(const std::vector<long long> &v);
    std::vector<long long> SplitLL(const std::string &s);
    long long FloorDiv(long long a, long long b);
    long long WallToUtc(const std::wstring &tz, long long wallMs);
    long long UtcToWall(const std::wstring &tz, long long utcMs);
    long long LocalDayOf(long long utcMs);
    std::string IcsDate(long long days);
    std::string IcsDateTime(long long wallMs, bool z);
    std::string WriteIcs(const std::wstring &calName, int calColor, const std::vector<const Event *> &evs, long long nowMs);
    void ParseIcs(const std::string &raw, IcsResult &out);
    int ParseColor(const std::string &v0);
    bool ParseDateTime(const std::string &v0, bool &dateOnly, bool &utc, long long &days, long long &msOfDay);
    bool Digits(const std::string &s, size_t pos, size_t n, int &v);

    // JSON
    bool ParseJson(const std::string &s, Json &j);
    void JsonOut(const Json &j, std::string &o);
    std::string JsonStr(const Json &j);

    // crypto / encoding / HTTP
    void Sha256(const unsigned char *data, size_t len, unsigned char out[32]);
    std::string Base64Url(const unsigned char *p, size_t n);
    std::string UrlEnc(const std::string &s);
    std::string Protect(const std::string &plain, bool protect);
    std::string SealHex(const std::string &s);
    std::string UnsealHex(const std::string &hex);
    void RandomBytes(unsigned char *p, size_t n);
    HttpResp Http(const std::wstring &method, const std::wstring &url, const std::string &body = std::string(),
                  const std::wstring &headers = std::wstring(), size_t maxBody = 64u << 20);
    void AbortAllHttp();

    // ---- provider modules ----
    // Google Calendar
    void GoogleLoadAuth();
    void GoogleLoadOps();
    bool GoogleHasClientId();
    bool GoogleHasSecret();
    void GoogleSaveCredentials(const std::wstring &id, const std::wstring &secret);
    void GoogleConnectAsync();
    std::vector<AccountInfo> GoogleListAccounts();
    bool GoogleDisconnect(const std::wstring &email);
    bool GoogleHasAccounts();
    void GoogleWake();
    void GoogleRequestRange(long long lo, long long hi);
    std::wstring GoogleSaveEvent(Event &ev, bool isNew);
    std::wstring GoogleDeleteEvent(const std::wstring &calId, const std::wstring &evId);
    std::wstring GoogleRemoveCalendar(const std::wstring &id, bool del);
    void GoogleSetCalColor(const std::wstring &calId, int color);
    bool GoogleSyncOnce(bool pull);
    std::wstring NewGoogleEventId();

    // CalDAV (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, ...)
    void CaldavLoadAuth();
    void CaldavLoadOps();
    bool CaldavHasClientId();
    bool CaldavHasSecret();
    void CaldavSaveCredentials(const std::wstring &id, const std::wstring &secret, const std::wstring &server);
    void CaldavConnectAsync();
    std::vector<AccountInfo> CaldavListAccounts();
    bool CaldavDisconnect(const std::wstring &email);
    bool CaldavHasAccounts();
    void CaldavWake();
    void CaldavRequestRange(long long lo, long long hi);
    std::wstring CaldavSaveEvent(Event &ev, bool isNew);
    std::wstring CaldavDeleteEvent(const std::wstring &calId, const std::wstring &evId);
    std::wstring CaldavRemoveCalendar(const std::wstring &id, bool del);
    void CaldavSetCalColor(const std::wstring &calId, int color);
    bool CaldavSyncOnce(bool pull);
    std::wstring NewCaldavEventId(const std::wstring &calId);

    // Outlook (Microsoft Graph)
    void OutlookLoadAuth();
    void OutlookLoadOps();
    bool OutlookHasClientId();
    bool OutlookHasSecret();
    void OutlookSaveCredentials(const std::wstring &id, const std::wstring &secret);
    void OutlookConnectAsync();
    std::vector<AccountInfo> OutlookListAccounts();
    bool OutlookDisconnect(const std::wstring &email);
    bool OutlookHasAccounts();
    void OutlookWake();
    void OutlookRequestRange(long long lo, long long hi);
    std::wstring OutlookSaveEvent(Event &ev, bool isNew);
    std::wstring OutlookDeleteEvent(const std::wstring &calId, const std::wstring &evId);
    std::wstring OutlookRemoveCalendar(const std::wstring &id, bool del);
    void OutlookSetCalColor(const std::wstring &calId, int color);
    bool OutlookSyncOnce(bool pull);
    std::wstring NewOutlookEventId();

} // namespace cal
