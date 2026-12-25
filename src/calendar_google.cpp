#include "calendar_internal.h"

#include "engine.h"

namespace cal
{

    // ============================ Google Calendar ============================
    // One scope covers events, the calendar list and removing calendars (calendars.delete / clear need the full scope).
    static const char *kScopes = "https://www.googleapis.com/auth/calendar";
    static std::string g_clientId, g_clientSecret;
    static std::vector<Account> g_accts;
    static std::vector<Op> g_ops;
    static long long g_winLo = 0, g_winHi = 0; // synced window (local days)

    static std::wstring CalKey(const std::wstring &acct, const std::wstring &gid) { return acct + L"|" + gid; }
    static bool SplitKey(const std::wstring &k, std::wstring &acct, std::wstring &gid)
    {
        const size_t p = k.find(L'|');
        if (p == std::wstring::npos)
            return false;
        acct = k.substr(0, p);
        gid = k.substr(p + 1);
        return true;
    }

    // ---- persistence of credentials / queue ---------------------------------------------------------------------------------
    static bool SaveGoogle() { return SaveStoreForMode(kModeGoogle); }
    static std::wstring AuthPath() { return DataDir() + L"\\google_auth.dat"; }
    static std::wstring OpsPath() { return DataDir() + L"\\google_ops.dat"; }
    static void SaveAuth()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKAUTH 1\n";
        o += "CID\t" + Esc8(FromUtf8(g_clientId)) + "\n";
        if (!g_clientSecret.empty())
            o += "SEC\t" + SealHex(g_clientSecret) + "\n";
        for (auto &a : g_accts)
            o += "ACC\t" + Esc8(a.email) + "\t" + SealHex(a.refresh) + "\t" + (a.needsReauth ? "1" : "0") + "\n";
        WriteFileAtomic(AuthPath(), o);
    }
    void GoogleLoadAuth()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string d;
        if (!ReadFileAll(AuthPath(), d) && !ReadFileAll(AuthPath() + L".bak", d))
            return;
        for (const std::string &line : SplitS(d, '\n'))
        {
            const auto f = SplitS(line, '\t');
            if (f[0] == "CID" && f.size() >= 2)
                g_clientId = ToUtf8(Unesc8(f[1]));
            else if (f[0] == "SEC" && f.size() >= 2)
                g_clientSecret = UnsealHex(f[1]);
            else if (f[0] == "ACC" && f.size() >= 3)
            {
                Account a;
                a.email = Unesc8(f[1]);
                a.refresh = UnsealHex(f[2]);
                a.needsReauth = f.size() > 3 && f[3] == "1";
                if (a.refresh.empty())
                    a.needsReauth = true; // not decryptable here (another Windows user / PC): sign in again
                if (!a.email.empty())
                    g_accts.push_back(std::move(a));
            }
        }
    }
    static void SaveOps()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKOPS 1\n";
        for (auto &p : g_ops)
            o += std::string("P\t") + p.type + "\t" + Esc8(p.calId) + "\t" + Esc8(p.evId) + "\n";
        WriteFileAtomic(OpsPath(), o);
    }
    void GoogleLoadOps()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string d;
        if (!ReadFileAll(OpsPath(), d) && !ReadFileAll(OpsPath() + L".bak", d))
            return;
        for (const std::string &line : SplitS(d, '\n'))
        {
            const auto f = SplitS(line, '\t');
            if (f[0] == "P" && f.size() >= 4 && !f[1].empty())
            {
                Op p;
                p.type = f[1][0];
                p.calId = Unesc8(f[2]);
                p.evId = Unesc8(f[3]);
                g_ops.push_back(p);
            }
        }
    }
    static void QueueOp(char type, const std::wstring &calId, const std::wstring &evId)
    {
        for (auto &o : g_ops)
            if (o.type == type && o.calId == calId && o.evId == evId)
            {
                ++o.seq;
                return;
            }
        Op p;
        p.type = type;
        p.calId = calId;
        p.evId = evId;
        g_ops.push_back(p);
    }

    // ---- conversions -------------------------------------------------------------------------------------------------------------
    static std::string IsoDate(long long days)
    {
        int y, m, d;
        td::CivilFromDays(days, y, m, d);
        char b[16];
        snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
        return b;
    }
    static std::string IsoUtc(long long ms)
    {
        const long long days = FloorDiv(ms, kDayMs), r = ms - days * kDayMs;
        char b[40];
        snprintf(b, sizeof b, "%sT%02d:%02d:%02dZ", IsoDate(days).c_str(), (int)(r / 3600000), (int)(r / 60000 % 60), (int)(r / 1000 % 60));
        return b;
    }
    static bool ParseRfc3339(const std::string &s, long long &utcMs)
    {
        int y, mo, d, h, mi, se;
        if (s.size() < 19 || !Digits(s, 0, 4, y) || !Digits(s, 5, 2, mo) || !Digits(s, 8, 2, d) || !Digits(s, 11, 2, h) || !Digits(s, 14, 2, mi) || !Digits(s, 17, 2, se))
            return false;
        if (mo < 1 || mo > 12 || d < 1 || d > 31)
            return false;
        size_t i = 19;
        if (i < s.size() && s[i] == '.')
        {
            ++i;
            while (i < s.size() && isdigit((unsigned char)s[i]))
                ++i;
        }
        long long off = 0;
        if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        {
            int oh = 0, om = 0;
            if (!Digits(s, i + 1, 2, oh) || !Digits(s, i + 4, 2, om))
                return false;
            off = ((long long)oh * 60 + om) * 60000 * (s[i] == '-' ? -1 : 1);
        }
        utcMs = td::DaysFromCivil(y, mo, d) * kDayMs + ((long long)h * 3600 + mi * 60 + se) * 1000 - off;
        return true;
    }
    static std::string HexColor(int c)
    {
        char b[16];
        snprintf(b, sizeof b, "#%06x", c & 0xFFFFFF);
        return b;
    }
    static int EventColorFromId(const std::string &id)
    {
        const int n = atoi(id.c_str());
        for (int i = 0; i < 11; ++i)
            if (kGoogleColorId[i] == n)
                return kPalette[i];
        return -1;
    }
    static std::string ColorIdFromColor(int c)
    {
        if (c < 0)
            return std::string();
        int best = 0;
        long long bd = LLONG_MAX;
        for (int i = 0; i < 11; ++i)
        {
            const int dr = ((c >> 16) & 255) - ((kPalette[i] >> 16) & 255), dg = ((c >> 8) & 255) - ((kPalette[i] >> 8) & 255), db = (c & 255) - (kPalette[i] & 255);
            const long long d = (long long)dr * dr + dg * dg + db * db;
            if (d < bd)
            {
                bd = d;
                best = i;
            }
        }
        return std::to_string(kGoogleColorId[best]);
    }
    std::wstring NewGoogleEventId()
    {
        unsigned char b[16];
        RandomBytes(b, 16);
        static const char *a = "0123456789abcdefghijklmnopqrstuv";
        std::string s = "vk";
        for (int i = 0; i < 16; ++i)
        {
            s += a[b[i] & 31];
            s += a[(b[i] >> 3) & 31];
        }
        return FromUtf8(s);
    }

    static Json EventToJson(const Event &e, bool withId, const std::wstring &zoneForRepeat = std::wstring())
    {
        Json j = Json::O();
        if (withId)
            j.Set("id", Json::S(ToUtf8(e.id)));
        j.Set("summary", Json::S(ToUtf8(e.title)));
        j.Set("description", Json::S(ToUtf8(e.desc)));
        j.Set("location", Json::S(ToUtf8(e.loc)));
        Json st = Json::O(), en = Json::O();
        if (e.allDay)
        {
            st.Set("date", Json::S(IsoDate(e.s)));
            en.Set("date", Json::S(IsoDate(std::max(e.e, e.s + 1))));
        }
        else
        {
            st.Set("dateTime", Json::S(IsoUtc(e.s)));
            en.Set("dateTime", Json::S(IsoUtc(std::max(e.e, e.s))));
            if (!zoneForRepeat.empty())
            {
                st.Set("timeZone", Json::S(ToUtf8(zoneForRepeat)));
                en.Set("timeZone", Json::S(ToUtf8(zoneForRepeat)));
            }
        }
        j.Set("start", st);
        j.Set("end", en);
        const std::string cid = ColorIdFromColor(e.color);
        if (!cid.empty())
            j.Set("colorId", Json::S(cid));
        else if (!withId)
            j.Set("colorId", Json::N()); // an update that goes back to the calendar's colour
        if (!zoneForRepeat.empty() || (e.allDay && !e.rrule.empty()))
        {
            Json rec = Json::A();
            rec.a.push_back(Json::S("RRULE:" + ToUtf8(e.rrule)));
            for (long long x : e.ex)
            {
                if (e.allDay)
                    rec.a.push_back(Json::S("EXDATE;VALUE=DATE:" + IcsDate(x)));
                else
                    rec.a.push_back(Json::S("EXDATE;TZID=" + ToUtf8(zoneForRepeat) + ":" + IcsDateTime(UtcToWall(zoneForRepeat, x), false)));
            }
            j.Set("recurrence", rec);
        }
        return j;
    }
    // "YYYY-MM-DD" -> "YYYYMMDD"; false for anything shorter or differently shaped (never throws)
    static bool CompactDate(const std::string &s, std::string &o)
    {
        if (s.size() != 10 || s[4] != '-' || s[7] != '-')
            return false;
        o = s.substr(0, 4) + s.substr(5, 2) + s.substr(8, 2);
        return true;
    }
    static bool EventFromJson(const Json &it, const std::wstring &calId, Event &e)
    {
        if (it.Str_("status") == "cancelled")
            return false;
        const Json *st = it.Get("start"), *en = it.Get("end");
        if (!st || !en)
            return false;
        e = Event();
        e.id = FromUtf8(it.Str_("id"));
        e.cal = calId;
        e.uid = FromUtf8(it.Str_("iCalUID", it.Str_("id")));
        e.title = FromUtf8(it.Str_("summary"));
        e.desc = FromUtf8(it.Str_("description"));
        e.loc = FromUtf8(it.Str_("location"));
        e.etag = FromUtf8(it.Str_("etag"));
        e.tz = L"*";
        const std::string sd = st->Str_("date"), ed = en->Str_("date");
        if (!sd.empty())
        {
            bool dateOnly, utc;
            long long d1, ms, d2;
            std::string c1, c2;
            if (!CompactDate(sd, c1) || !ParseDateTime(c1, dateOnly, utc, d1, ms))
                return false;
            e.allDay = true;
            e.s = d1;
            e.e = CompactDate(ed, c2) && ParseDateTime(c2, dateOnly, utc, d2, ms) ? d2 : d1 + 1;
            if (e.e <= e.s)
                e.e = e.s + 1;
        }
        else
        {
            if (!ParseRfc3339(st->Str_("dateTime"), e.s))
                return false;
            if (!ParseRfc3339(en->Str_("dateTime"), e.e))
                e.e = e.s;
            if (e.e < e.s)
                e.e = e.s;
        }
        e.color = EventColorFromId(it.Str_("colorId"));
        bool ro = it.Bool_("locked");
        const std::string type = it.Str_("eventType", "default");
        if (type != "default")
            ro = true; // birthdays, focus time, out of office, working location: edited in Google Calendar
        if (const Json *org = it.Get("organizer"))
            if (!org->Bool_("self") && !it.Bool_("guestsCanModify"))
                ro = true; // an invitation from someone else
        e.readOnly = ro;
        return !e.id.empty();
    }

    // ---- tokens + API --------------------------------------------------------------------------------------------------------------
    static std::wstring Hdr(const Account &a) { return L"Authorization: Bearer " + FromUtf8(a.access) + L"\r\nContent-Type: application/json; charset=utf-8\r\n"; }
    static bool RefreshToken(Account &a, std::wstring &err, bool &fatal)
    {
        fatal = false;
        std::string cid, sec, rt;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            cid = g_clientId;
            sec = g_clientSecret;
            rt = a.refresh;
        }
        if (cid.empty() || sec.empty() || rt.empty())
        {
            err = i18n::Tr(L"Enter your Client ID and Client Secret, then connect again.");
            fatal = true;
            return false;
        }
        const std::string body = "client_id=" + UrlEnc(cid) + "&client_secret=" + UrlEnc(sec) + "&refresh_token=" + UrlEnc(rt) + "&grant_type=refresh_token";
        const HttpResp r = Http(L"POST", L"https://oauth2.googleapis.com/token", body, L"Content-Type: application/x-www-form-urlencoded\r\n", 1 << 20);
        if (r.status == 0)
        {
            err = i18n::Tr(L"Offline: could not reach Google. TrayNest will retry.");
            return false;
        }
        Json j;
        if (r.status != 200 || !ParseJson(r.body, j) || j.Str_("access_token").empty())
        {
            const std::string e = j.t == Json::Obj ? j.Str_("error") : std::string();
            if (r.status == 400 || r.status == 401)
            {
                fatal = true;
                err = e == "invalid_grant"
                  ? i18n::Tr(L"Google sign-in expired or was revoked. Connect the account again.")
                  : std::wstring(i18n::Tr(L"Google rejected the credentials")) + L" (" + FromUtf8(e) + L"). " +
                        i18n::Tr(L"Check the Client ID and Secret.");
            }
            else
                err = td::Fmt(L"Google is temporarily unavailable (HTTP %d).", (int)r.status);
            return false;
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        a.access = j.Str_("access_token");
        const Json *ex = j.Get("expires_in");
        a.accessExp = td::WallMs() + (long long)(ex ? ex->n : 3600) * 1000;
        return true;
    }
    static bool EnsureToken(Account &a, std::wstring &err, bool &fatal)
    {
        fatal = false;
        if (!a.access.empty() && a.accessExp > td::WallMs() + 60000)
            return true;
        return RefreshToken(a, err, fatal);
    }
    static HttpResp GApi(Account &a, const std::wstring &method, const std::wstring &url, const std::string &body = std::string())
    {
        HttpResp r = Http(method, url, body, Hdr(a), 32u << 20);
        if (r.status == 401)
        {
            std::wstring err;
            bool fatal;
            a.access.clear();
            if (RefreshToken(a, err, fatal))
            {
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    for (auto &x : g_accts)
                        if (x.email == a.email)
                        {
                            x.access = a.access; // the refreshed token also reaches the stored account
                            x.accessExp = a.accessExp;
                        }
                }
                r = Http(method, url, body, Hdr(a), 32u << 20);
            }
        }
        return r;
    }
    static const std::wstring kApi = L"https://www.googleapis.com/calendar/v3";

    // ---- push the queue -------------------------------------------------------------------------------------------------------------
    static bool Transient(int status) { return status == 0 || status == 429 || status >= 500; }
    static void DropOp(const Op &p)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (auto it = g_ops.begin(); it != g_ops.end();)
        {
            if (it->type != p.type || it->calId != p.calId || it->evId != p.evId)
                ++it;
            else if (it->seq != p.seq)
            { // edited again while this push was running: keep it (an insert that went through is now an update)
                if (it->type == 'i')
                    it->type = 'u';
                ++it;
            }
            else
                it = g_ops.erase(it);
        }
        SaveOps();
    }
    // false = stop (offline / server trouble): the queue is kept for the next attempt.
    static bool PushOps(Account &a, std::wstring &err)
    {
        std::vector<Op> ops;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            ops = g_ops;
        }
        for (const Op &p : ops)
        {
            if (g_stop.load())
                return false;
            std::wstring acct, gid;
            if (!SplitKey(p.calId, acct, gid) || acct != a.email)
                continue;
            const std::wstring gidEnc = FromUtf8(UrlEnc(ToUtf8(gid)));
            HttpResp r;
            if (p.type == 'x')
                r = GApi(a, L"DELETE", kApi + L"/calendars/" + gidEnc);
            else if (p.type == 'k')
                r = GApi(a, L"POST", kApi + L"/calendars/" + gidEnc + L"/clear");
            else if (p.type == 'c')
            {
                int color = 0x3B82F6;
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    if (const Calendar *c = g_google.FindCal(p.calId))
                        color = c->color;
                }
                const int lum = (((color >> 16) & 255) * 299 + ((color >> 8) & 255) * 587 + (color & 255) * 114) / 1000;
                Json j = Json::O();
                j.Set("backgroundColor", Json::S(HexColor(color)));
                j.Set("foregroundColor", Json::S(lum > 150 ? "#000000" : "#ffffff"));
                r = GApi(a, L"PATCH", kApi + L"/users/me/calendarList/" + gidEnc + L"?colorRgbFormat=true", JsonStr(j));
            }
            else
            {
                const std::wstring evEnc = FromUtf8(UrlEnc(ToUtf8(p.evId)));
                if (p.type == 'd')
                    r = GApi(a, L"DELETE", kApi + L"/calendars/" + gidEnc + L"/events/" + evEnc);
                else
                {
                    Event ev;
                    bool have = false;
                    {
                        std::lock_guard<std::recursive_mutex> l(g_mu);
                        if (Event *e = g_google.FindEv(p.calId, p.evId))
                        {
                            ev = *e;
                            have = true;
                        }
                    }
                    if (!have)
                    {
                        DropOp(p);
                        continue;
                    }
                    const std::string body = JsonStr(EventToJson(ev, p.type == 'i'));
                    r = p.type == 'i' ? GApi(a, L"POST", kApi + L"/calendars/" + gidEnc + L"/events", body)
                                      : GApi(a, L"PATCH", kApi + L"/calendars/" + gidEnc + L"/events/" + evEnc, body);
                }
            }
            if (Transient(r.status))
            {
                err = r.status == 0 ? i18n::Tr(L"Offline: changes are saved here and will sync when Google is reachable.")
                            : td::Fmt(L"Google is busy (HTTP %d). Will retry.", (int)r.status);
                return false;
            }
            const bool ok = r.status == 200 || r.status == 204 || (p.type == 'i' && r.status == 409) || ((p.type == 'd' || p.type == 'x' || p.type == 'k') && (r.status == 404 || r.status == 410));
            if (!ok)
            {
                Json j;
                ParseJson(r.body, j);
                std::string msg;
                if (const Json *e = j.Get("error"))
                    msg = e->Str_("message");
                err = std::wstring(i18n::Tr(L"Google refused a change")) + L" (HTTP " + std::to_wstring(r.status) + L"): " + FromUtf8(msg);
                if ((p.type == 'x' || p.type == 'k') && r.status == 403)
                    err = i18n::Tr(L"Google refused. Press Connect account again to grant the Calendar permission.");
                if (p.type == 'i') // a new event Google will never accept: do not keep a ghost
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    g_google.evs.erase(std::remove_if(g_google.evs.begin(), g_google.evs.end(), [&](const Event &e)
                                                      { return e.cal == p.calId && e.id == p.evId; }),
                                       g_google.evs.end());
                    SaveGoogle();
                    ++g_version;
                }
            }
            DropOp(p);
        }
        return true;
    }

    // ---- pull ----------------------------------------------------------------------------------------------------------------------
    static bool PullCalendars(Account &a, std::wstring &err)
    {
        std::vector<Json> items;
        std::string token;
        for (int page = 0; page < 20; ++page)
        {
            std::wstring url = kApi + L"/users/me/calendarList?maxResults=250&showHidden=true&minAccessRole=reader";
            if (!token.empty())
                url += L"&pageToken=" + FromUtf8(UrlEnc(token));
            HttpResp r = GApi(a, L"GET", url);
            Json j;
            if (r.status != 200 || !ParseJson(r.body, j))
            {
                err = r.status == 0 ? i18n::Tr(L"Offline: could not reach Google.")
                            : td::Fmt(L"Could not read the calendar list (HTTP %d).", (int)r.status);
                return false;
            }
            if (const Json *its = j.Get("items"))
                for (auto &i : its->a)
                    items.push_back(i);
            token = j.Str_("nextPageToken");
            if (token.empty())
                break;
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> present;
        for (const Json &it : items)
        {
            if (it.Bool_("deleted"))
                continue;
            const std::wstring gid = FromUtf8(it.Str_("id")), key = CalKey(a.email, gid);
            bool delPending = false; // a delete still waiting in the queue: do not bring the calendar back meanwhile
            for (auto &o : g_ops)
                if (o.type == 'x' && o.calId == key)
                    delPending = true;
            if (delPending)
                continue;
            present.push_back(key);
            Calendar *c = g_google.FindCal(key);
            bool created = false;
            if (!c)
            {
                Calendar nc;
                nc.id = key;
                nc.acct = a.email;
                nc.gid = gid;
                nc.visible = it.Bool_("primary") || it.Bool_("selected");
                g_google.cals.push_back(nc);
                c = &g_google.cals.back();
                created = true;
            }
            (void)created;
            c->name = FromUtf8(it.Str_("summaryOverride", it.Str_("summary", "(untitled)")));
            c->role = FromUtf8(it.Str_("accessRole"));
            c->primary = it.Bool_("primary");
            c->imported = false;
            bool pendingColor = false;
            for (auto &o : g_ops)
                if (o.type == 'c' && o.calId == key)
                    pendingColor = true;
            const std::string bg = it.Str_("backgroundColor");
            if (!pendingColor && !bg.empty())
            {
                const int col = ParseColor(bg);
                if (col >= 0)
                    c->color = col;
            }
        }
        // calendars this account no longer lists
        std::vector<std::wstring> gone;
        for (auto &c : g_google.cals)
            if (c.acct == a.email && std::find(present.begin(), present.end(), c.id) == present.end())
                gone.push_back(c.id);
        for (auto &id : gone)
        {
            g_google.cals.erase(std::remove_if(g_google.cals.begin(), g_google.cals.end(), [&](const Calendar &c)
                                               { return c.id == id; }),
                                g_google.cals.end());
            g_google.evs.erase(std::remove_if(g_google.evs.begin(), g_google.evs.end(), [&](const Event &e)
                                              { return e.cal == id; }),
                               g_google.evs.end());
        }
        SaveGoogle();
        ++g_version;
        return true;
    }
    static bool PullEvents(Account &a, const Calendar &cal, std::wstring &err)
    {
        long long lo, hi;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            lo = g_winLo;
            hi = g_winHi;
        }
        const std::wstring gidEnc = FromUtf8(UrlEnc(ToUtf8(cal.gid)));
        std::vector<Event> fetched;
        std::string token;
        for (int page = 0; page < 200; ++page)
        {
            std::wstring url = kApi + L"/calendars/" + gidEnc + L"/events?singleEvents=true&showDeleted=false&maxResults=2500&timeMin=" + FromUtf8(UrlEnc(IsoDate(lo) + "T00:00:00Z")) + L"&timeMax=" + FromUtf8(UrlEnc(IsoDate(hi) + "T00:00:00Z"));
            if (!token.empty())
                url += L"&pageToken=" + FromUtf8(UrlEnc(token));
            HttpResp r = GApi(a, L"GET", url);
            if (r.status == 403 || r.status == 404)
                return true; // no access to this calendar's events: leave it as it is
            Json j;
            if (r.status != 200 || !ParseJson(r.body, j))
            {
                err = r.status == 0 ? i18n::Tr(L"Offline: could not reach Google.")
                            : std::wstring(i18n::Tr(L"Could not read events of")) + L" \u201C" + cal.name + L"\u201D (HTTP " +
                                  std::to_wstring(r.status) + L").";
                return false;
            }
            if (const Json *its = j.Get("items"))
                for (auto &i : its->a)
                {
                    Event e;
                    if (EventFromJson(i, cal.id, e))
                        fetched.push_back(std::move(e));
                }
            token = j.Str_("nextPageToken");
            if (token.empty())
                break;
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> pending;
        for (auto &o : g_ops)
            if (o.calId == cal.id)
                pending.push_back(o.evId);
        auto isPending = [&](const std::wstring &id)
        { return std::find(pending.begin(), pending.end(), id) != pending.end(); };
        std::vector<Event> keep;
        for (auto &e : g_google.evs)
            if (e.cal != cal.id || isPending(e.id))
                keep.push_back(std::move(e));
        for (auto &e : fetched)
            if (!isPending(e.id))
                keep.push_back(std::move(e));
        g_google.evs.swap(keep);
        return true;
    }

    // One full cycle. Returns false on a transient problem (the caller backs off).
    bool GoogleSyncOnce(bool pull)
    {
        std::vector<std::wstring> emails;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            for (auto &a : g_accts)
                if (!a.needsReauth)
                    emails.push_back(a.email);
        }
        bool allOk = true;
        std::wstring lastErr;
        for (const std::wstring &em : emails)
        {
            if (g_stop.load())
                return true;
            Account a;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                for (auto &x : g_accts)
                    if (x.email == em)
                        a = x;
            }
            std::wstring err;
            bool fatal = false;
            if (!EnsureToken(a, err, fatal))
            {
                lastErr = err;
                if (fatal)
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    for (auto &x : g_accts)
                        if (x.email == em)
                            x.needsReauth = true;
                    SaveAuth();
                }
                else
                    allOk = false;
                continue;
            }
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                for (auto &x : g_accts)
                    if (x.email == em)
                    {
                        x.access = a.access;
                        x.accessExp = a.accessExp;
                    }
            }
            if (!PushOps(a, err))
            {
                lastErr = err;
                allOk = false;
                continue;
            }
            if (!err.empty())
                lastErr = err;
            if (!pull)
                continue;
            if (!PullCalendars(a, err))
            {
                lastErr = err;
                allOk = false;
                continue;
            }
            std::vector<Calendar> cals;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                for (auto &c : g_google.cals)
                    if (c.acct == em && c.visible)
                        cals.push_back(c);
            }
            for (const Calendar &c : cals)
            {
                if (g_stop.load())
                    return true;
                if (!PullEvents(a, c, err))
                {
                    lastErr = err;
                    allOk = false;
                    break;
                }
            }
            std::lock_guard<std::recursive_mutex> l(g_mu);
            SaveGoogle();
            ++g_version;
        }
        if (allOk && lastErr.empty())
        {
            SYSTEMTIME t = td::WallToLocal(td::WallMs());
            const std::wstring last = i18n::FmtS(L"Last synced at %s.", td::FmtTimeOfDay(t.wHour, t.wMinute));
            SetGMsg(emails.empty() ? i18n::Tr(L"No account connected.") : last);
        }
        else if (!lastErr.empty())
            SetGMsg(lastErr);
        Changed();
        return allOk;
    }
    void GoogleWake()
    {
        ProviderWake(kModeGoogle);
    }
    void GoogleRequestRange(long long lo, long long hi)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (g_accts.empty() || (lo >= g_winLo && hi <= g_winHi))
            return;
        long long nlo = std::min(g_winLo, lo - 60), nhi = std::max(g_winHi, hi + 60);
        if (nhi - nlo > 3650) // keep the cache bounded: follow the requested range instead of growing without end
        {
            nlo = lo - 90;
            nhi = hi + 90;
        }
        g_winLo = nlo;
        g_winHi = nhi;
        GoogleWake();
    }

    // ---- edits made in TrayNest while Google mode is active -----------------------------------------------------------------------
    std::wstring GoogleSaveEvent(Event &ev, bool isNew)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (isNew)
            g_google.evs.push_back(ev);
        else if (Event *e = g_google.FindEv(ev.cal, ev.id))
            *e = ev;
        else
            return L"The event no longer exists.";
        bool pendingInsert = false;
        for (auto &o : g_ops)
            if (o.type == 'i' && o.calId == ev.cal && o.evId == ev.id)
                pendingInsert = true;
        QueueOp(isNew || pendingInsert ? 'i' : 'u', ev.cal, ev.id);
        SaveGoogle();
        SaveOps();
        GoogleWake();
        return L"";
    }
    std::wstring GoogleDeleteEvent(const std::wstring &calId, const std::wstring &evId)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        bool wasPendingInsert = false;
        for (auto &o : g_ops)
            if (o.calId == calId && o.evId == evId && o.type == 'i')
                wasPendingInsert = true;
        g_ops.erase(std::remove_if(g_ops.begin(), g_ops.end(), [&](const Op &o)
                                   { return o.calId == calId && o.evId == evId && (o.type == 'i' || o.type == 'u'); }),
                    g_ops.end());
        g_google.evs.erase(std::remove_if(g_google.evs.begin(), g_google.evs.end(), [&](const Event &e)
                                          { return e.cal == calId && e.id == evId; }),
                           g_google.evs.end());
        if (!wasPendingInsert)
            QueueOp('d', calId, evId);
        SaveGoogle();
        SaveOps();
        GoogleWake();
        return L"";
    }
    // Deletes a Google calendar (del) or removes all of its events. Locally at once, at Google through the queue.
    std::wstring GoogleRemoveCalendar(const std::wstring &id, bool del)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const Calendar *c = g_google.FindCal(id);
        if (!c || c->role != L"owner")
            return L"Only calendars you own can be changed here.";
        if (del && c->primary)
            return L"The primary calendar cannot be deleted.";
        g_ops.erase(std::remove_if(g_ops.begin(), g_ops.end(), [&](const Op &o)
                                   { return o.calId == id; }),
                    g_ops.end());
        g_google.evs.erase(std::remove_if(g_google.evs.begin(), g_google.evs.end(), [&](const Event &e)
                                          { return e.cal == id; }),
                           g_google.evs.end());
        if (del)
            g_google.cals.erase(std::remove_if(g_google.cals.begin(), g_google.cals.end(), [&](const Calendar &x)
                                               { return x.id == id; }),
                                g_google.cals.end());
        QueueOp(del ? 'x' : 'k', id, L"");
        SaveGoogle();
        SaveOps();
        ++g_version;
        GoogleWake();
        return L"";
    }
    void GoogleSetCalColor(const std::wstring &calId, int)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        QueueOp('c', calId, L"");
        SaveOps();
        GoogleWake();
    }

    // ---- OAuth (installed app flow: system browser + PKCE + loopback listener) ---------------------------------------------------
    using SOCK = UINT_PTR;
    struct WkSockAddr
    {
        unsigned short family, port;
        unsigned addr;
        char zero[8];
    };
    struct WkPoll
    {
        SOCK fd;
        short events, revents;
    };
    struct Ws
    {
        HMODULE mod = nullptr; // the ws2_32 reference taken by LoadWs
        int(WINAPI *startup)(WORD, void *) = nullptr;
        int(WINAPI *cleanup)() = nullptr;
        SOCK(WINAPI *socket_)(int, int, int) = nullptr;
        int(WINAPI *bind_)(SOCK, const void *, int) = nullptr;
        int(WINAPI *listen_)(SOCK, int) = nullptr;
        SOCK(WINAPI *accept_)(SOCK, void *, int *) = nullptr;
        int(WINAPI *recv_)(SOCK, char *, int, int) = nullptr;
        int(WINAPI *send_)(SOCK, const char *, int, int) = nullptr;
        int(WINAPI *close_)(SOCK) = nullptr;
        int(WINAPI *getsockname_)(SOCK, void *, int *) = nullptr;
        int(WINAPI *poll)(WkPoll *, ULONG, int) = nullptr;
    };
    static bool LoadWs(Ws &w)
    {
        HMODULE m = LoadSys32(L"ws2_32.dll");
        if (!m)
            return false;
        w.mod = m;
#define WKW(f, n) w.f = (decltype(w.f))GetProcAddress(m, n)
        WKW(startup, "WSAStartup");
        WKW(cleanup, "WSACleanup");
        WKW(socket_, "socket");
        WKW(bind_, "bind");
        WKW(listen_, "listen");
        WKW(accept_, "accept");
        WKW(recv_, "recv");
        WKW(send_, "send");
        WKW(close_, "closesocket");
        WKW(getsockname_, "getsockname");
        WKW(poll, "WSAPoll");
#undef WKW
        return w.startup && w.cleanup && w.socket_ && w.bind_ && w.listen_ && w.accept_ && w.recv_ && w.send_ && w.close_ && w.getsockname_ && w.poll;
    }
    static std::string QueryParam(const std::string &q, const char *key)
    {
        for (const std::string &p : SplitS(q, '&'))
        {
            const size_t eq = p.find('=');
            if (eq != std::string::npos && p.substr(0, eq) == key)
            {
                std::string v, s = p.substr(eq + 1);
                for (size_t i = 0; i < s.size(); ++i)
                {
                    if (s[i] == '%' && i + 2 < s.size())
                    {
                        v += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
                        i += 2;
                    }
                    else
                        v += s[i] == '+' ? ' ' : s[i];
                }
                return v;
            }
        }
        return std::string();
    }

    static std::wstring ConnectAccount()
    {
        std::string cid, sec;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            cid = g_clientId;
            sec = g_clientSecret;
        }
        if (cid.empty() || sec.empty())
            return i18n::Tr(L"Enter and save your Client ID and Client Secret first.");
        Ws w;
        struct ModFree // gives ws2_32 back on every way out (declared first: it runs after WSACleanup)
        {
            Ws &w;
            ~ModFree()
            {
                if (w.mod)
                    FreeLibrary(w.mod);
            }
        } modFree{w};
        if (!LoadWs(w))
            return i18n::Tr(L"Network support is not available.");
        char wsa[512] = {};
        if (w.startup(0x0202, wsa) != 0)
            return i18n::Tr(L"Network support could not be started.");
        struct Cleanup
        {
            Ws &w;
            ~Cleanup() { w.cleanup(); }
        } cleanup{w};
        SOCK ls = w.socket_(2, 1, 6);
        if (ls == (SOCK)~0)
            return i18n::Tr(L"Could not open a local port for the sign-in.");
        struct Closer
        {
            Ws &w;
            SOCK s;
            ~Closer()
            {
                if (s != (SOCK)~0)
                    w.close_(s);
            }
        } lcl{w, ls};
        WkSockAddr sa{};
        sa.family = 2;
        sa.port = 0;
        sa.addr = 0x0100007F; // 127.0.0.1, network order on a little-endian CPU
        if (w.bind_(ls, &sa, sizeof(sa)) != 0 || w.listen_(ls, 4) != 0)
            return i18n::Tr(L"Could not listen on a local port for the sign-in.");
        int sl = sizeof(sa);
        if (w.getsockname_(ls, &sa, &sl) != 0)
            return i18n::Tr(L"Could not read the local port.");
        const unsigned port = (unsigned)(((sa.port & 0xFF) << 8) | (sa.port >> 8));
        const std::string redirect = "http://127.0.0.1:" + std::to_string(port);

        unsigned char rnd[48], dig[32];
        RandomBytes(rnd, 48);
        const std::string verifier = Base64Url(rnd, 48); // 64 characters
        Sha256((const unsigned char *)verifier.data(), verifier.size(), dig);
        const std::string challenge = Base64Url(dig, 32);
        RandomBytes(rnd, 16);
        const std::string state = Base64Url(rnd, 16);
        const std::string url = "https://accounts.google.com/o/oauth2/v2/auth?client_id=" + UrlEnc(cid) + "&redirect_uri=" + UrlEnc(redirect) + "&response_type=code&scope=" + UrlEnc(kScopes) + "&code_challenge=" + challenge + "&code_challenge_method=S256&state=" + state + "&access_type=offline&prompt=consent";
        SetGMsg(i18n::Tr(L"Waiting for you to approve access in your browser\u2026"));
        Changed();
        ShellExecuteW(nullptr, L"open", FromUtf8(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);

        std::string code, error;
        const ULONGLONG deadline = GetTickCount64() + 5 * 60 * 1000;
        for (int conns = 0; conns < 12 && code.empty() && error.empty();)
        {
            if (g_stop.load())
                return i18n::Tr(L"Cancelled.");
            if (GetTickCount64() > deadline)
                return i18n::Tr(L"The sign-in timed out. Try connecting again.");
            WkPoll p{ls, 0x0100 /*POLLRDNORM*/, 0};
            if (w.poll(&p, 1, 250) <= 0 || !(p.revents & 0x0100))
                continue;
            SOCK cs = w.accept_(ls, nullptr, nullptr);
            if (cs == (SOCK)~0)
                continue;
            ++conns;
            std::string req;
            char buf[2048];
            for (int k = 0; k < 20 && req.find("\r\n\r\n") == std::string::npos && req.size() < 8192; ++k)
            {
                WkPoll cp{cs, 0x0100, 0};
                if (w.poll(&cp, 1, 500) <= 0)
                    break;
                const int n = w.recv_(cs, buf, sizeof buf, 0);
                if (n <= 0)
                    break;
                req.append(buf, (size_t)n);
            }
            const std::string html = "<html><body style=\"font-family:Segoe UI,sans-serif;text-align:center;margin-top:15vh\"><h2>TrayNest</h2><p>" +
                                     ToUtf8(i18n::Tr(L"You can close this tab and return to TrayNest.")) + "</p></body></html>";
            const size_t sp1 = req.find(' '), sp2 = req.find(' ', sp1 + 1);
            if (req.compare(0, 4, "GET ") == 0 && sp2 != std::string::npos)
            {
                const std::string target = req.substr(sp1 + 1, sp2 - sp1 - 1);
                const size_t qm = target.find('?');
                if (qm != std::string::npos)
                {
                    const std::string q = target.substr(qm + 1);
                    if (QueryParam(q, "state") == state)
                    {
                        code = QueryParam(q, "code");
                        error = QueryParam(q, "error");
                    }
                }
            }
            const std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " + std::to_string(html.size()) + "\r\n\r\n" + html;
            w.send_(cs, resp.data(), (int)resp.size(), 0);
            w.close_(cs);
        }
        if (!error.empty())
            return error == "access_denied" ? i18n::Tr(L"Access was not granted.")
                                             : i18n::Tr(L"Google returned an error: ") + FromUtf8(error);
        if (code.empty())
            return i18n::Tr(L"No answer was received from the browser.");
        const std::string body = "code=" + UrlEnc(code) + "&client_id=" + UrlEnc(cid) + "&client_secret=" + UrlEnc(sec) + "&redirect_uri=" + UrlEnc(redirect) + "&grant_type=authorization_code&code_verifier=" + verifier;
        HttpResp r = Http(L"POST", L"https://oauth2.googleapis.com/token", body, L"Content-Type: application/x-www-form-urlencoded\r\n", 1 << 20);
        Json j;
        if (r.status == 0)
            return i18n::Tr(L"Could not reach Google to finish the sign-in.");
        if (r.status != 200 || !ParseJson(r.body, j) || j.Str_("access_token").empty() || j.Str_("refresh_token").empty())
        {
            const std::string e = j.t == Json::Obj ? j.Str_("error_description", j.Str_("error")) : std::string();
            return std::wstring(i18n::Tr(L"Google did not accept the credentials")) + L": " + FromUtf8(e) + L" " +
                   i18n::Tr(L"Check the Client ID, the Client Secret and that the OAuth client type is \u201CDesktop app\u201D.");
        }
        Account a;
        a.refresh = j.Str_("refresh_token");
        a.access = j.Str_("access_token");
        const Json *ex = j.Get("expires_in");
        a.accessExp = td::WallMs() + (long long)(ex ? ex->n : 3600) * 1000;
        // the primary calendar's id is the account's e-mail address
        HttpResp cl = GApi(a, L"GET", kApi + L"/users/me/calendarList?maxResults=250&minAccessRole=reader");
        Json cj;
        std::wstring email;
        if (cl.status == 200 && ParseJson(cl.body, cj))
            if (const Json *its = cj.Get("items"))
                for (auto &i : its->a)
                    if (i.Bool_("primary"))
                        email = FromUtf8(i.Str_("id"));
        if (email.empty())
        {
            if (cl.status == 403)
                return i18n::Tr(L"Google Calendar API is not enabled for your Cloud project. Enable it, then connect again (see Help).");
            return std::wstring(i18n::Tr(L"Connected, but the account could not be identified (HTTP")) + L" " +
                   std::to_wstring(cl.status) + L").";
        }
        a.email = email;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            bool found = false;
            for (auto &x : g_accts)
                if (x.email == email)
                {
                    x = a;
                    found = true;
                }
            if (!found)
                g_accts.push_back(a);
            SaveAuth();
        }
        g_forcePull = true;
        GoogleWake();
        return i18n::FmtS(L"Connected %s. Switch to Google Calendar mode to see its events.", email);
    }
    void GoogleConnectAsync()
    {
        if (!StartJob(i18n::Tr(L"Connecting\u2026"), []()
                      { const std::wstring m = ConnectAccount(); SetGMsg(m); }))
            SetGMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
    }
    void GoogleSaveCredentials(const std::wstring &id, const std::wstring &secret)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const std::string nid = ToUtf8(TrimW(id));
        const std::string nsec = ToUtf8(TrimW(secret));
        if (!nid.empty() && nid != g_clientId)
        {
            for (auto &a : g_accts) // tokens belong to the old client: they cannot be refreshed with another one
                a.needsReauth = true;
            g_clientId = nid; // an empty box keeps what is saved
        }
        if (!nsec.empty())
            g_clientSecret = nsec;
        SaveAuth();
        GoogleWake();
    }
    // False (nothing done) while an import or another job runs: the token is revoked by a job of its own.
    bool GoogleDisconnect(const std::wstring &email)
    {
        if (JobRunning())
            return false;
        std::string rt;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            // The sync thread may be outside the UI job slot. Do not race its account snapshot or file writes.
            if (g_syncing.load())
                return false;
            for (auto &a : g_accts)
                if (a.email == email)
                    rt = a.refresh;
            g_accts.erase(std::remove_if(g_accts.begin(), g_accts.end(), [&](const Account &a)
                                         { return a.email == email; }),
                          g_accts.end());
            // Google data of that account leaves the cache; pending changes for it are dropped with it
            g_google.cals.erase(std::remove_if(g_google.cals.begin(), g_google.cals.end(), [&](const Calendar &c)
                                               { return c.acct == email; }),
                                g_google.cals.end());
            g_google.evs.erase(std::remove_if(g_google.evs.begin(), g_google.evs.end(), [&](const Event &e)
                                              { std::wstring a, g; return SplitKey(e.cal, a, g) && a == email; }),
                               g_google.evs.end());
            g_ops.erase(std::remove_if(g_ops.begin(), g_ops.end(), [&](const Op &o)
                                       { std::wstring a, g; return SplitKey(o.calId, a, g) && a == email; }),
                        g_ops.end());
            SaveAuth();
            SaveGoogle();
            SaveOps();
            // the previous copies still hold the removed account's token, calendars and events
            if (!DataDir().empty())
            {
                DeleteFileW((AuthPath() + L".bak").c_str());
                DeleteFileW((GooglePath() + L".bak").c_str());
                DeleteFileW((OpsPath() + L".bak").c_str());
            }
            ++g_version;
        }
        if (!rt.empty()) // revoke the token with Google (best effort, in the background)
            StartJob(L"Disconnecting\u2026", [rt]()
                     { Http(L"POST", L"https://oauth2.googleapis.com/revoke", "token=" + UrlEnc(rt), L"Content-Type: application/x-www-form-urlencoded\r\n", 1 << 16); });
        return true;
    }


    std::vector<AccountInfo> GoogleListAccounts()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<AccountInfo> v;
        for (auto &a : g_accts)
            v.push_back(AccountInfo{a.email, a.email, std::wstring()});
        return v;
    }
    bool GoogleHasAccounts()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        return !g_accts.empty();
    }
    bool GoogleHasClientId()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        return !g_clientId.empty();
    }
    bool GoogleHasSecret()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        return !g_clientSecret.empty();
    }

} // namespace cal
