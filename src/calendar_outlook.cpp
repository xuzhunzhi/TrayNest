#include "calendar_internal.h"

#include "engine.h"

namespace cal
{
namespace
{
    static std::wstring g_oaClientId;
    static std::vector<Account> g_oaAccts;
    static std::vector<Op> g_oaOps;
    static long long g_oaWinLo = 0, g_oaWinHi = 0;

    static std::wstring OutlookAuthPath() { return DataDir() + L"\\outlook_auth.dat"; }
    static std::wstring OutlookOpsPath() { return DataDir() + L"\\outlook_ops.dat"; }
    static const wchar_t *kOutlookGraph = L"https://graph.microsoft.com/v1.0";
    static const char *kOutlookScopes = "offline_access Calendars.ReadWrite User.Read";

    static std::wstring OutlookCalKey(const std::wstring &acct, const std::wstring &gid) { return acct + L"|" + gid; }
    static bool OutlookSplitKey(const std::wstring &k, std::wstring &acct, std::wstring &gid)
    {
        const size_t p = k.find(L'|');
        if (p == std::wstring::npos)
            return false;
        acct = k.substr(0, p);
        gid = k.substr(p + 1);
        return true;
    }

    static void OutlookSaveAuth()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKOUTLOOK 1\n";
        if (!g_oaClientId.empty())
            o += "CID\t" + Esc8(g_oaClientId) + "\n";
        for (const Account &a : g_oaAccts)
            o += "ACC\t" + Esc8(a.email) + "\t" + SealHex(a.refresh) + "\t" + (a.needsReauth ? "1" : "0") + "\n";
        WriteFileAtomic(OutlookAuthPath(), o);
    }

    static void OutlookSaveOps()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKOUTLOOKOPS 1\n";
        for (const Op &p : g_oaOps)
            o += std::string("OP\t") + p.type + "\t" + Esc8(p.calId) + "\t" + Esc8(p.evId) + "\t" + std::to_string(p.seq) + "\n";
        WriteFileAtomic(OutlookOpsPath(), o);
    }

    static void OutlookQueueOp(char type, const std::wstring &calId, const std::wstring &evId)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (Op &p : g_oaOps)
            if (p.calId == calId && p.evId == evId)
            {
                p.type = type;
                ++p.seq;
                return;
            }
        Op p;
        p.type = type;
        p.calId = calId;
        p.evId = evId;
        p.seq = 1;
        g_oaOps.push_back(p);
    }

    static void OutlookDropOp(const Op &p)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (auto it = g_oaOps.begin(); it != g_oaOps.end(); ++it)
            if (it->calId == p.calId && it->evId == p.evId)
            {
                if (it->seq == p.seq)
                    g_oaOps.erase(it);
                return;
            }
    }

    static std::wstring OutlookErrorText(const std::string &body)
    {
        Json j;
        if (!ParseJson(body, j))
            return std::wstring();
        if (const Json *e = j.Get("error"))
        {
            if (e->t == Json::Obj)
            {
                const std::string m = e->Str_("message");
                if (!m.empty())
                    return FromUtf8(m);
            }
            else if (e->t == Json::Str)
                return FromUtf8(e->s);
        }
        return FromUtf8(j.Str_("error_description"));
    }

    static bool OutlookRefresh(Account &a, std::wstring &err, bool &fatal)
    {
        std::wstring cid;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            cid = g_oaClientId;
        }
        fatal = false;
        if (cid.empty())
        {
            fatal = true;
            err = i18n::Tr(L"Enter and save your Application (client) ID first.");
            return false;
        }
        if (a.refresh.empty())
        {
            fatal = true;
            err = i18n::Tr(L"The Outlook sign-in expired. Connect the account again.");
            return false;
        }
        const std::string body = "client_id=" + UrlEnc(ToUtf8(cid)) + "&refresh_token=" + UrlEnc(a.refresh) +
                                 "&grant_type=refresh_token&scope=" + UrlEnc(std::string(kOutlookScopes));
        HttpResp r = Http(L"POST", L"https://login.microsoftonline.com/common/oauth2/v2.0/token", body,
                          L"Content-Type: application/x-www-form-urlencoded\r\n", 1 << 20);
        if (r.status == 0)
        {
            err = i18n::Tr(L"Offline: could not reach Microsoft to refresh the sign-in.");
            return false;
        }
        Json j;
        if (r.status != 200 || !ParseJson(r.body, j) || j.Str_("access_token").empty())
        {
            const std::string e = j.Str_("error_description", j.Str_("error"));
            fatal = r.status == 400 || r.status == 401 || j.Str_("error") == "invalid_grant";
            err = std::wstring(i18n::Tr(L"Microsoft sign-in did not refresh:")) + L" " + (e.empty() ? (L"HTTP " + std::to_wstring(r.status)) : FromUtf8(e));
            return false;
        }
        a.access = j.Str_("access_token");
        const std::string nr = j.Str_("refresh_token");
        if (!nr.empty())
            a.refresh = nr;
        const Json *ex = j.Get("expires_in");
        a.accessExp = td::WallMs() + (long long)(ex ? ex->n : 3600) * 1000;
        a.needsReauth = false;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            for (Account &x : g_oaAccts)
                if (x.email == a.email)
                    x = a;
            OutlookSaveAuth();
        }
        return true;
    }

    static bool OutlookEnsureToken(Account &a, std::wstring &err, bool &fatal)
    {
        fatal = false;
        if (!a.access.empty() && a.accessExp > td::WallMs() + 60000)
            return true;
        return OutlookRefresh(a, err, fatal);
    }

    static std::wstring OutlookJsonHeaders()
    {
        return L"Content-Type: application/json; charset=utf-8\r\n"
               L"Prefer: outlook.timezone=\"UTC\", outlook.body-content-type=\"text\"\r\n";
    }

    static HttpResp OutlookApi(Account &a, const std::wstring &method, const std::wstring &url, const std::string &body,
                               const std::wstring &extra, std::wstring &err, bool &fatal)
    {
        HttpResp r;
        fatal = false;
        if (!OutlookEnsureToken(a, err, fatal))
            return r;
        r = Http(method, url, body, L"Authorization: Bearer " + FromUtf8(a.access) + L"\r\n" + extra, 64u << 20);
        if (r.status == 401)
        {
            a.access.clear();
            a.accessExp = 0;
            if (!OutlookRefresh(a, err, fatal))
                return r;
            r = Http(method, url, body, L"Authorization: Bearer " + FromUtf8(a.access) + L"\r\n" + extra, 64u << 20);
        }
        if (r.status == 0 && err.empty())
            err = i18n::Tr(L"Offline: could not reach Microsoft Graph.");
        return r;
    }

    static bool OutlookTransient(int status) { return status == 0 || status == 429 || status >= 500; }

    // ---- date helpers ----
    static std::string OutlookIsoDay(long long days)
    {
        int y = 0, m = 0, d = 0;
        td::CivilFromDays(days, y, m, d);
        char b[32];
        snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
        return b;
    }

    static std::string OutlookIsoUtc(long long ms)
    {
        long long days = FloorDiv(ms, kDayMs);
        long long rem = ms - days * kDayMs;
        if (rem < 0)
        {
            rem += kDayMs;
            --days;
        }
        int y = 0, m = 0, d = 0;
        td::CivilFromDays(days, y, m, d);
        const long long msOfDay = rem;
        const int hh = (int)(msOfDay / 3600000);
        const int mm = (int)((msOfDay / 60000) % 60);
        const int ss = (int)((msOfDay / 1000) % 60);
        char b[40];
        snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02d.0000000", y, m, d, hh, mm, ss);
        return b;
    }

    static bool OutlookParseDateTime(const std::string &s, long long &utcMs)
    {
        int y = 0, m = 0, d = 0, hh = 0, mm = 0, ss = 0;
        if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss) < 3)
            return false;
        const long long days = (long long)td::DaysFromCivil(y, m, d);
        utcMs = days * kDayMs + ((long long)(hh * 60 + mm) * 60 + ss) * 1000;
        return true;
    }

    static bool OutlookParseDay(const std::string &s, long long &day)
    {
        int y = 0, m = 0, d = 0;
        if (sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) < 3)
            return false;
        day = (long long)td::DaysFromCivil(y, m, d);
        return true;
    }

    static int OutlookColorFromJson(const Json &it)
    {
        const std::string hex = it.Str_("hexColor");
        if (hex.size() >= 7 && hex[0] == '#')
        {
            unsigned v = 0;
            bool ok = true;
            for (int i = 1; i <= 6; ++i)
            {
                const char c = hex[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
                {
                    ok = false;
                    break;
                }
                v = (v << 4) | (unsigned)(c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            }
            if (ok)
                return (int)(v & 0xFFFFFF);
        }
        const std::string c = it.Str_("color");
        if (c == "lightBlue") return 0x4A90E2;
        if (c == "lightGreen") return 0x7ED321;
        if (c == "lightOrange") return 0xF5A623;
        if (c == "lightGray") return 0x9B9B9B;
        if (c == "lightYellow") return 0xF8E71C;
        if (c == "lightTeal") return 0x50E3C2;
        if (c == "lightPink") return 0xE94E77;
        if (c == "lightBrown") return 0x8B572A;
        if (c == "maxColor") return 0xBD10E0;
        if (c == "darkBlue") return 0x0078D4;
        if (c == "darkGreen") return 0x107C10;
        if (c == "darkOrange") return 0xD83C01;
        if (c == "darkGray") return 0x616161;
        if (c == "darkYellow") return 0xB58B00;
        if (c == "darkTeal") return 0x008272;
        if (c == "darkPink") return 0xB4005A;
        if (c == "darkBrown") return 0x5D3415;
        if (c == "darkRed") return 0xA4262C;
        return -1;
    }

    static bool OutlookPullCalendars(Account &a, std::wstring &err, bool &fatal)
    {
        std::vector<Json> items;
        std::wstring url = L"https://graph.microsoft.com/v1.0/me/calendars?$select=id,name,color,hexColor,canEdit,canShare,isDefaultCalendar&$top=100";
        for (int page = 0; page < 50 && !url.empty(); ++page)
        {
            HttpResp r = OutlookApi(a, L"GET", url, std::string(), OutlookJsonHeaders(), err, fatal);
            if (r.status == 0)
                return false;
            if (r.status == 401 || r.status == 403)
            {
                fatal = r.status == 401;
                err = r.status == 401 ? i18n::Tr(L"Microsoft sign-in expired. Connect the account again.")
                                      : i18n::Tr(L"Microsoft Graph refused access to calendars.");
                return false;
            }
            Json j;
            if (r.status != 200 || !ParseJson(r.body, j))
            {
                err = td::Fmt(L"Could not read Outlook calendars (HTTP %d). ", (int)r.status) + OutlookErrorText(r.body);
                return false;
            }
            if (const Json *its = j.Get("value"))
                for (const Json &it : its->a)
                    items.push_back(it);
            const std::string next = j.Str_("@odata.nextLink");
            url = next.empty() ? std::wstring() : FromUtf8(next);
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> present;
        for (const Json &it : items)
        {
            const std::wstring gid = FromUtf8(it.Str_("id"));
            if (gid.empty())
                continue;
            const std::wstring key = OutlookCalKey(a.email, gid);
            present.push_back(key);
            Calendar *c = g_outlook.FindCal(key);
            if (!c)
            {
                Calendar nc;
                nc.id = key;
                nc.acct = a.email;
                nc.gid = gid;
                nc.visible = true;
                g_outlook.cals.push_back(nc);
                c = &g_outlook.cals.back();
            }
            c->acct = a.email;
            c->gid = gid;
            c->name = FromUtf8(it.Str_("name", "(untitled)"));
            c->role = it.Bool_("canEdit") ? L"owner" : L"reader";
            c->primary = it.Bool_("isDefaultCalendar");
            c->imported = false;
            const int col = OutlookColorFromJson(it);
            if (col >= 0)
                c->color = col;
        }
        std::vector<std::wstring> gone;
        for (const Calendar &c : g_outlook.cals)
            if (c.acct == a.email && std::find(present.begin(), present.end(), c.id) == present.end())
                gone.push_back(c.id);
        for (const std::wstring &id : gone)
        {
            g_outlook.cals.erase(std::remove_if(g_outlook.cals.begin(), g_outlook.cals.end(),
                                                [&](const Calendar &c) { return c.id == id; }),
                                 g_outlook.cals.end());
            g_outlook.evs.erase(std::remove_if(g_outlook.evs.begin(), g_outlook.evs.end(),
                                               [&](const Event &e) { return e.cal == id; }),
                                g_outlook.evs.end());
        }
        SaveStoreForMode(kModeOutlook);
        ++g_version;
        return true;
    }

    static bool OutlookPullEvents(Account &ca, const Calendar &cal, std::wstring &err, bool &fatal)
    {
        long long lo, hi;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            lo = g_oaWinLo;
            hi = g_oaWinHi;
        }
        std::wstring url = L"https://graph.microsoft.com/v1.0/me/calendars/" + FromUtf8(UrlEnc(ToUtf8(cal.gid))) +
                           L"/calendarView?startDateTime=" + FromUtf8(UrlEnc(OutlookIsoDay(lo) + "T00:00:00Z")) +
                           L"&endDateTime=" + FromUtf8(UrlEnc(OutlookIsoDay(hi + 1) + "T00:00:00Z")) +
                           L"&$select=id,iCalUId,subject,body,bodyPreview,start,end,isAllDay,location,showAs,isCancelled,type,seriesMasterId,lastModifiedDateTime&$top=200";
        std::vector<Event> fetched;
        for (int page = 0; page < 100 && !url.empty(); ++page)
        {
            if (g_stop.load())
                return false;
            HttpResp r = OutlookApi(ca, L"GET", url, std::string(), OutlookJsonHeaders(), err, fatal);
            if (r.status == 403 || r.status == 404)
                return true; // no access to this calendar: leave its events as they are
            if (r.status == 0)
                return false;
            if (r.status == 401)
            {
                fatal = true;
                err = L"Microsoft sign-in expired. Connect the account again.";
                return false;
            }
            Json j;
            if (r.status != 200 || !ParseJson(r.body, j))
            {
                err = std::wstring(i18n::Tr(L"Could not read events of")) + L" \u201C" + cal.name + L"\u201D (HTTP " + std::to_wstring(r.status) + L"). " + OutlookErrorText(r.body);
                return false;
            }
            if (const Json *its = j.Get("value"))
                for (const Json &it : its->a)
                {
                    if (it.Bool_("isCancelled"))
                        continue;
                    if (it.Str_("type") == "seriesMaster")
                        continue; // calendarView already expands the occurrences in the range
                    Event e;
                    e.id = FromUtf8(it.Str_("id"));
                    if (e.id.empty())
                        continue;
                    e.cal = cal.id;
                    e.uid = FromUtf8(it.Str_("iCalUId", it.Str_("id")));
                    e.title = FromUtf8(it.Str_("subject"));
                    if (const Json *b = it.Get("body"))
                        e.desc = FromUtf8(b->Str_("content"));
                    if (e.desc.empty())
                        e.desc = FromUtf8(it.Str_("bodyPreview"));
                    if (const Json *l = it.Get("location"))
                        e.loc = FromUtf8(l->Str_("displayName"));
                    e.tz = L"*";
                    e.allDay = it.Bool_("isAllDay");
                    const Json *st = it.Get("start"), *en = it.Get("end");
                    if (!st || !en)
                        continue;
                    if (e.allDay)
                    {
                        long long d0 = 0, d1 = 0;
                        if (!OutlookParseDay(st->Str_("dateTime"), d0))
                            continue;
                        if (!OutlookParseDay(en->Str_("dateTime"), d1) || d1 <= d0)
                            d1 = d0 + 1;
                        e.s = d0;
                        e.e = d1;
                    }
                    else
                    {
                        long long s = 0, enMs = 0;
                        if (!OutlookParseDateTime(st->Str_("dateTime"), s))
                            continue;
                        if (!OutlookParseDateTime(en->Str_("dateTime"), enMs) || enMs < s)
                            enMs = s;
                        e.s = s;
                        e.e = enMs;
                    }
                    e.color = -1;
                    e.etag = FromUtf8(it.Str_("lastModifiedDateTime"));
                    e.readOnly = false;
                    fetched.push_back(std::move(e));
                }
            const std::string next = j.Str_("@odata.nextLink");
            url = next.empty() ? std::wstring() : FromUtf8(next);
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> pending;
        for (const Op &o : g_oaOps)
            if (o.calId == cal.id)
                pending.push_back(o.evId);
        auto isPending = [&](const std::wstring &id)
        { return std::find(pending.begin(), pending.end(), id) != pending.end(); };
        std::vector<Event> keep;
        for (Event &e : g_outlook.evs)
            if (e.cal != cal.id || isPending(e.id))
                keep.push_back(std::move(e));
        for (Event &e : fetched)
            if (!isPending(e.id))
                keep.push_back(std::move(e));
        g_outlook.evs.swap(keep);
        return true;
    }

    static Json OutlookEventJson(const Event &e)
    {
        Json j = Json::O();
        j.Set("subject", Json::S(ToUtf8(e.title)));
        Json body = Json::O();
        body.Set("contentType", Json::S("text"));
        body.Set("content", Json::S(ToUtf8(e.desc)));
        j.Set("body", body);
        Json loc = Json::O();
        loc.Set("displayName", Json::S(ToUtf8(e.loc)));
        j.Set("location", loc);
        Json st = Json::O(), en = Json::O();
        st.Set("timeZone", Json::S("UTC"));
        en.Set("timeZone", Json::S("UTC"));
        if (e.allDay)
        {
            st.Set("dateTime", Json::S(OutlookIsoDay(e.s) + "T00:00:00.0000000"));
            en.Set("dateTime", Json::S(OutlookIsoDay(std::max(e.e, e.s + 1)) + "T00:00:00.0000000"));
        }
        else
        {
            st.Set("dateTime", Json::S(OutlookIsoUtc(e.s)));
            en.Set("dateTime", Json::S(OutlookIsoUtc(std::max(e.e, e.s))));
        }
        j.Set("start", st);
        j.Set("end", en);
        j.Set("isAllDay", Json::B(e.allDay));
        return j;
    }

    static bool OutlookPushOps(Account &a, std::wstring &err, bool &fatal)
    {
        std::vector<Op> ops;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            ops = g_oaOps;
        }
        for (const Op &p : ops)
        {
            if (g_stop.load())
                return false;
            std::wstring acct, gid;
            if (!OutlookSplitKey(p.calId, acct, gid) || acct != a.email)
                continue;
            if (p.type == 'c')
            {
                OutlookDropOp(p);
                continue;
            }
            const std::wstring gidEnc = FromUtf8(UrlEnc(ToUtf8(gid)));
            if (p.type == 'd')
            {
                const std::wstring evEnc = FromUtf8(UrlEnc(ToUtf8(p.evId)));
                const std::wstring url = L"https://graph.microsoft.com/v1.0/me/events/" + evEnc;
                std::wstring e2;
                bool f2 = false;
                HttpResp r = OutlookApi(a, L"DELETE", url, std::string(), OutlookJsonHeaders(), e2, f2);
                if (f2)
                {
                    fatal = true;
                    err = e2.empty() ? std::wstring(i18n::Tr(L"Microsoft sign-in expired. Connect the account again.")) : e2;
                    return false;
                }
                if (OutlookTransient(r.status))
                {
                    err = r.status == 0 ? i18n::Tr(L"Offline: changes are saved here and will sync when Microsoft Graph is reachable.")
                                        : td::Fmt(L"Microsoft Graph is busy (HTTP %d). Will retry.", (int)r.status);
                    return false;
                }
                const bool ok = r.status == 200 || r.status == 204 || r.status == 404 || r.status == 410;
                if (!ok && r.status == 401)
                {
                    fatal = true;
                    err = e2.empty() ? std::wstring(i18n::Tr(L"Microsoft sign-in expired. Connect the account again.")) : e2;
                    return false;
                }
                if (!ok)
                    err = td::Fmt(L"Microsoft Graph refused a delete (HTTP %d). ", (int)r.status) + OutlookErrorText(r.body);
                OutlookDropOp(p);
                OutlookSaveOps();
                continue;
            }
            Event ev;
            bool have = false;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                if (Event *e = g_outlook.FindEv(p.calId, p.evId))
                {
                    ev = *e;
                    have = true;
                }
            }
            if (!have)
            {
                OutlookDropOp(p);
                continue;
            }
            const std::string body = JsonStr(OutlookEventJson(ev));
            const std::wstring url = p.type == 'i'
                                         ? L"https://graph.microsoft.com/v1.0/me/calendars/" + gidEnc + L"/events"
                                         : L"https://graph.microsoft.com/v1.0/me/events/" + FromUtf8(UrlEnc(ToUtf8(ev.id)));
            std::wstring e2;
            bool f2 = false;
            HttpResp r = OutlookApi(a, p.type == 'i' ? L"POST" : L"PATCH", url, body, OutlookJsonHeaders(), e2, f2);
            if (f2)
            {
                fatal = true;
                err = e2.empty() ? std::wstring(i18n::Tr(L"Microsoft sign-in expired. Connect the account again.")) : e2;
                return false;
            }
            if (OutlookTransient(r.status))
            {
                err = r.status == 0 ? i18n::Tr(L"Offline: changes are saved here and will sync when Microsoft Graph is reachable.")
                                    : td::Fmt(L"Microsoft Graph is busy (HTTP %d). Will retry.", (int)r.status);
                return false;
            }
            const bool ok = p.type == 'i' ? (r.status == 200 || r.status == 201) : (r.status == 200 || r.status == 204);
            if (r.status == 401)
            {
                fatal = true;
                err = e2.empty() ? std::wstring(i18n::Tr(L"Microsoft sign-in expired. Connect the account again.")) : e2;
                return false;
            }
            if (!ok)
            {
                err = td::Fmt(L"Microsoft Graph refused a change (HTTP %d). ", (int)r.status) + OutlookErrorText(r.body);
                if (p.type == 'i')
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    g_outlook.evs.erase(std::remove_if(g_outlook.evs.begin(), g_outlook.evs.end(),
                                                       [&](const Event &e) { return e.cal == p.calId && e.id == p.evId; }),
                                        g_outlook.evs.end());
                    SaveStoreForMode(kModeOutlook);
                    ++g_version;
                }
            }
            else if (p.type == 'i')
            {
                Json j;
                const std::wstring newId = ParseJson(r.body, j) ? FromUtf8(j.Str_("id")) : std::wstring();
                if (!newId.empty())
                {
                    OutlookDropOp(p);
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    if (Event *e = g_outlook.FindEv(p.calId, p.evId))
                        e->id = newId;
                    for (Op &o : g_oaOps)
                        if (o.calId == p.calId && o.evId == p.evId)
                        {
                            o.evId = newId;
                            if (o.type == 'i')
                                o.type = 'u'; // the creation already happened; a newer edit is an update now
                        }
                    SaveStoreForMode(kModeOutlook);
                    OutlookSaveOps();
                    ++g_version;
                }
            }
            OutlookDropOp(p);
            OutlookSaveOps();
        }
        return true;
    }

    static std::wstring OutlookMarkReauth(const std::wstring &email)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (Account &x : g_oaAccts)
            if (x.email == email)
                x.needsReauth = true;
        OutlookSaveAuth();
        return std::wstring();
    }

    // ---- OAuth (installed app flow: system browser + PKCE + loopback listener) ----
    using OutlookSock = UINT_PTR;
    struct OutlookSockAddr
    {
        unsigned short family, port;
        unsigned addr;
        char zero[8];
    };
    struct OutlookPollFd
    {
        OutlookSock fd;
        short events, revents;
    };
    struct OutlookWs
    {
        HMODULE mod = nullptr;
        int(WINAPI *startup)(WORD, void *) = nullptr;
        int(WINAPI *cleanup)() = nullptr;
        OutlookSock(WINAPI *socket_)(int, int, int) = nullptr;
        int(WINAPI *bind_)(OutlookSock, const void *, int) = nullptr;
        int(WINAPI *listen_)(OutlookSock, int) = nullptr;
        OutlookSock(WINAPI *accept_)(OutlookSock, void *, int *) = nullptr;
        int(WINAPI *recv_)(OutlookSock, char *, int, int) = nullptr;
        int(WINAPI *send_)(OutlookSock, const char *, int, int) = nullptr;
        int(WINAPI *close_)(OutlookSock) = nullptr;
        int(WINAPI *getsockname_)(OutlookSock, void *, int *) = nullptr;
        int(WINAPI *poll)(OutlookPollFd *, ULONG, int) = nullptr;
    };
    static bool OutlookLoadWs(OutlookWs &w)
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
    static std::string OutlookQueryParam(const std::string &q, const char *key)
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

    static std::wstring OutlookConnectAccount()
    {
        std::string cid;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            cid = ToUtf8(g_oaClientId);
        }
        if (cid.empty())
            return i18n::Tr(L"Enter and save your Application (client) ID first (see Help).");
        OutlookWs w;
        struct ModFree
        {
            OutlookWs &w;
            ~ModFree()
            {
                if (w.mod)
                    FreeLibrary(w.mod);
            }
        } modFree{w};
        if (!OutlookLoadWs(w))
            return i18n::Tr(L"Network support is not available.");
        char wsa[512] = {};
        if (w.startup(0x0202, wsa) != 0)
            return i18n::Tr(L"Network support could not be started.");
        struct Cleanup
        {
            OutlookWs &w;
            ~Cleanup() { w.cleanup(); }
        } cleanup{w};
        OutlookSock ls = w.socket_(2, 1, 6);
        if (ls == (OutlookSock)~0)
            return L"Could not open a local port for the sign-in.";
        struct Closer
        {
            OutlookWs &w;
            OutlookSock s;
            ~Closer()
            {
                if (s != (OutlookSock)~0)
                    w.close_(s);
            }
        } lcl{w, ls};
        OutlookSockAddr sa{};
        sa.family = 2;
        sa.port = 0;
        sa.addr = 0x0100007F;
        if (w.bind_(ls, &sa, sizeof(sa)) != 0 || w.listen_(ls, 4) != 0)
            return L"Could not listen on a local port for the sign-in.";
        int sl = sizeof(sa);
        if (w.getsockname_(ls, &sa, &sl) != 0)
            return L"Could not read the local port.";
        const unsigned port = (unsigned)(((sa.port & 0xFF) << 8) | (sa.port >> 8));
        const std::string redirect = "http://localhost:" + std::to_string(port);

        unsigned char rnd[48], dig[32];
        RandomBytes(rnd, 48);
        const std::string verifier = Base64Url(rnd, 48);
        Sha256((const unsigned char *)verifier.data(), verifier.size(), dig);
        const std::string challenge = Base64Url(dig, 32);
        RandomBytes(rnd, 16);
        const std::string state = Base64Url(rnd, 16);
        const std::string url = "https://login.microsoftonline.com/common/oauth2/v2.0/authorize?client_id=" + UrlEnc(cid) +
                                "&response_type=code&redirect_uri=" + UrlEnc(redirect) + "&response_mode=query&scope=" +
                                UrlEnc(std::string(kOutlookScopes)) + "&state=" + state + "&code_challenge=" + challenge +
                                "&code_challenge_method=S256&prompt=select_account";
        SetGMsg(L"Waiting for you to approve access in your browser\u2026");
        Changed();
        ShellExecuteW(nullptr, L"open", FromUtf8(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);

        std::string code, error;
        const ULONGLONG deadline = GetTickCount64() + 5 * 60 * 1000;
        for (int conns = 0; conns < 12 && code.empty() && error.empty();)
        {
            if (g_stop.load())
                return L"Cancelled.";
            if (GetTickCount64() > deadline)
                return L"The sign-in timed out. Try connecting again.";
            OutlookPollFd p{ls, 0x0100 /*POLLRDNORM*/, 0};
            if (w.poll(&p, 1, 250) <= 0 || !(p.revents & 0x0100))
                continue;
            OutlookSock cs = w.accept_(ls, nullptr, nullptr);
            if (cs == (OutlookSock)~0)
                continue;
            ++conns;
            std::string req;
            char buf[2048];
            for (int k = 0; k < 20 && req.find("\r\n\r\n") == std::string::npos && req.size() < 8192; ++k)
            {
                OutlookPollFd cp{cs, 0x0100, 0};
                if (w.poll(&cp, 1, 500) <= 0)
                    break;
                const int n = w.recv_(cs, buf, sizeof buf, 0);
                if (n <= 0)
                    break;
                req.append(buf, (size_t)n);
            }
            const std::string html = "<html><body style=\"font-family:Segoe UI,sans-serif;text-align:center;margin-top:15vh\"><h2>TrayNest</h2><p>You can close this tab and return to TrayNest.</p></body></html>";
            const size_t sp1 = req.find(' '), sp2 = req.find(' ', sp1 + 1);
            if (req.compare(0, 4, "GET ") == 0 && sp2 != std::string::npos)
            {
                const std::string target = req.substr(sp1 + 1, sp2 - sp1 - 1);
                const size_t qm = target.find('?');
                if (qm != std::string::npos)
                {
                    const std::string q = target.substr(qm + 1);
                    if (OutlookQueryParam(q, "state") == state)
                    {
                        code = OutlookQueryParam(q, "code");
                        error = OutlookQueryParam(q, "error");
                    }
                }
            }
            const std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " + std::to_string(html.size()) + "\r\n\r\n" + html;
            w.send_(cs, resp.data(), (int)resp.size(), 0);
            w.close_(cs);
        }
        if (!error.empty())
            return error == "access_denied" ? i18n::Tr(L"Access was not granted.")
                                             : std::wstring(i18n::Tr(L"Microsoft returned an error:")) + L" " + FromUtf8(error);
        if (code.empty())
            return i18n::Tr(L"No answer was received from the browser.");
        const std::string body = "client_id=" + UrlEnc(cid) + "&code=" + UrlEnc(code) + "&redirect_uri=" + UrlEnc(redirect) +
                                 "&grant_type=authorization_code&code_verifier=" + verifier + "&scope=" + UrlEnc(std::string(kOutlookScopes));
        HttpResp r = Http(L"POST", L"https://login.microsoftonline.com/common/oauth2/v2.0/token", body,
                          L"Content-Type: application/x-www-form-urlencoded\r\n", 1 << 20);
        Json j;
        if (r.status == 0)
            return i18n::Tr(L"Could not reach Microsoft to finish the sign-in.");
        if (r.status != 200 || !ParseJson(r.body, j) || j.Str_("access_token").empty())
        {
            const std::string e = j.Str_("error_description", j.Str_("error"));
            return std::wstring(i18n::Tr(L"Microsoft did not accept the sign-in:")) + L" " + FromUtf8(e) + L" " +
                   i18n::Tr(L"Check the Application (client) ID, that the app allows public client flows, and that http://localhost is a registered Mobile & desktop redirect URI.");
        }
        Account a;
        a.access = j.Str_("access_token");
        a.refresh = j.Str_("refresh_token");
        const Json *ex = j.Get("expires_in");
        a.accessExp = td::WallMs() + (long long)(ex ? ex->n : 3600) * 1000;
        // identify the account's e-mail
        HttpResp mr = Http(L"GET", L"https://graph.microsoft.com/v1.0/me?$select=mail,userPrincipalName", std::string(),
                           L"Authorization: Bearer " + FromUtf8(a.access) + L"\r\n" + OutlookJsonHeaders(), 1 << 20);
        Json mj;
        std::wstring email;
        if (mr.status == 200 && ParseJson(mr.body, mj))
        {
            email = FromUtf8(mj.Str_("mail"));
            if (email.empty())
                email = FromUtf8(mj.Str_("userPrincipalName"));
        }
        if (email.empty())
            return std::wstring(i18n::Tr(L"Connected, but the account could not be identified (HTTP")) + L" " + std::to_wstring(mr.status) + L").";
        a.email = email;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            bool found = false;
            for (Account &x : g_oaAccts)
                if (x.email == email)
                {
                    x = a;
                    found = true;
                }
            if (!found)
                g_oaAccts.push_back(a);
            OutlookSaveAuth();
        }
        g_forcePull = true;
        OutlookWake();
        return i18n::FmtS(L"Connected %s. Switch to Outlook mode to see its events.", email);
    }
} // namespace

void OutlookLoadAuth()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    g_oaClientId.clear();
    g_oaAccts.clear();
    if (DataDir().empty())
        return;
    std::string data;
    if (!ReadFileAll(OutlookAuthPath(), data))
        return;
    for (const std::string &ln : SplitS(data, '\n'))
    {
        if (ln.empty())
            continue;
        const std::vector<std::string> f = SplitS(ln, '\t');
        if (f.size() >= 2 && f[0] == "CID")
            g_oaClientId = Unesc8(f[1]);
        else if (f.size() >= 4 && f[0] == "ACC")
        {
            Account a;
            a.email = Unesc8(f[1]);
            a.refresh = UnsealHex(f[2]);
            a.needsReauth = f[3] == "1";
            g_oaAccts.push_back(std::move(a));
        }
    }
}

void OutlookLoadOps()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    g_oaOps.clear();
    if (DataDir().empty())
        return;
    std::string data;
    if (!ReadFileAll(OutlookOpsPath(), data))
        return;
    for (const std::string &ln : SplitS(data, '\n'))
    {
        if (ln.empty() || ln.compare(0, 3, "OP\t") != 0)
            continue;
        const std::vector<std::string> f = SplitS(ln, '\t');
        if (f.size() < 5 || f[1].empty())
            continue;
        Op p;
        p.type = f[1][0];
        p.calId = Unesc8(f[2]);
        p.evId = Unesc8(f[3]);
        p.seq = (unsigned)strtoul(f[4].c_str(), nullptr, 10);
        g_oaOps.push_back(std::move(p));
    }
}

bool OutlookHasClientId()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    return !g_oaClientId.empty();
}
bool OutlookHasSecret() { return false; }

void OutlookSaveCredentials(const std::wstring &id, const std::wstring &)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    const std::wstring nid = TrimW(id);
    if (!nid.empty() && nid != g_oaClientId)
    {
        g_oaClientId = nid;
        for (Account &a : g_oaAccts)
            a.needsReauth = true; // tokens belong to the old client
    }
    OutlookSaveAuth();
}

void OutlookConnectAsync()
{
    if (!StartJob(L"Connecting\u2026", []()
                  { SetGMsg(OutlookConnectAccount()); }))
        SetGMsg(L"Another task is still running. Try again in a moment.");
}

std::vector<AccountInfo> OutlookListAccounts()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    std::vector<AccountInfo> v;
    for (const Account &a : g_oaAccts)
        v.push_back(AccountInfo{a.email, a.email, std::wstring()});
    return v;
}

bool OutlookHasAccounts()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    return !g_oaAccts.empty();
}

bool OutlookDisconnect(const std::wstring &email)
{
    if (JobRunning())
        return false;
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (g_syncing.load())
        return false;
    g_oaAccts.erase(std::remove_if(g_oaAccts.begin(), g_oaAccts.end(), [&](const Account &a)
                                   { return a.email == email; }),
                    g_oaAccts.end());
    std::vector<std::wstring> calIds;
    for (const Calendar &c : g_outlook.cals)
        if (c.acct == email)
            calIds.push_back(c.id);
    g_outlook.cals.erase(std::remove_if(g_outlook.cals.begin(), g_outlook.cals.end(), [&](const Calendar &c)
                                        { return c.acct == email; }),
                         g_outlook.cals.end());
    for (const std::wstring &id : calIds)
    {
        g_outlook.evs.erase(std::remove_if(g_outlook.evs.begin(), g_outlook.evs.end(), [&](const Event &e)
                                           { return e.cal == id; }),
                            g_outlook.evs.end());
        g_oaOps.erase(std::remove_if(g_oaOps.begin(), g_oaOps.end(), [&](const Op &o)
                                     { return o.calId == id; }),
                      g_oaOps.end());
    }
    OutlookSaveAuth();
    OutlookSaveOps();
    SaveStoreForMode(kModeOutlook);
    ++g_version;
    Changed();
    return true;
}

void OutlookWake() { ProviderWake(kModeOutlook); }

void OutlookRequestRange(long long lo, long long hi)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (g_oaWinLo == 0 && g_oaWinHi == 0)
    {
        g_oaWinLo = lo;
        g_oaWinHi = hi;
        return;
    }
    if (lo >= g_oaWinLo && hi <= g_oaWinHi)
        return;
    long long nlo = std::min(g_oaWinLo, lo - 60), nhi = std::max(g_oaWinHi, hi + 60);
    if (nhi - nlo > 3650)
    {
        nlo = lo - 90;
        nhi = hi + 90;
    }
    g_oaWinLo = nlo;
    g_oaWinHi = nhi;
    if (!g_oaAccts.empty())
        ProviderWake(kModeOutlook);
}

std::wstring NewOutlookEventId()
{
    unsigned char rnd[12];
    RandomBytes(rnd, sizeof rnd);
    std::wstring id = L"local-";
    wchar_t b[4];
    for (unsigned char c : rnd)
    {
        swprintf(b, 4, L"%02x", c);
        id += b;
    }
    return id;
}

std::wstring OutlookSaveEvent(Event &ev, bool isNew)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (isNew)
        g_outlook.evs.push_back(ev);
    else if (Event *e = g_outlook.FindEv(ev.cal, ev.id))
        *e = ev;
    else
        return L"The event no longer exists.";
    bool pendingInsert = false;
    for (const Op &o : g_oaOps)
        if (o.type == 'i' && o.calId == ev.cal && o.evId == ev.id)
            pendingInsert = true;
    OutlookQueueOp(isNew || pendingInsert ? 'i' : 'u', ev.cal, ev.id);
    SaveStoreForMode(kModeOutlook);
    OutlookSaveOps();
    OutlookWake();
    return L"";
}

std::wstring OutlookDeleteEvent(const std::wstring &calId, const std::wstring &evId)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    bool wasPendingInsert = false;
    for (const Op &o : g_oaOps)
        if (o.calId == calId && o.evId == evId && o.type == 'i')
            wasPendingInsert = true;
    g_oaOps.erase(std::remove_if(g_oaOps.begin(), g_oaOps.end(), [&](const Op &o)
                                 { return o.calId == calId && o.evId == evId && (o.type == 'i' || o.type == 'u'); }),
                  g_oaOps.end());
    g_outlook.evs.erase(std::remove_if(g_outlook.evs.begin(), g_outlook.evs.end(), [&](const Event &e)
                                       { return e.cal == calId && e.id == evId; }),
                        g_outlook.evs.end());
    if (!wasPendingInsert)
        OutlookQueueOp('d', calId, evId);
    SaveStoreForMode(kModeOutlook);
    OutlookSaveOps();
    OutlookWake();
    return L"";
}

std::wstring OutlookRemoveCalendar(const std::wstring &, bool)
{
    return i18n::Tr(L"Outlook calendars are managed in the Outlook account.");
}

void OutlookSetCalColor(const std::wstring &, int) {}

bool OutlookSyncOnce(bool pull)
{
    std::vector<std::wstring> emails;
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (const Account &a : g_oaAccts)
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
            for (const Account &x : g_oaAccts)
                if (x.email == em)
                    a = x;
        }
        std::wstring err;
        bool fatal = false;
        if (!OutlookEnsureToken(a, err, fatal))
        {
            lastErr = err;
            if (fatal)
            {
                OutlookMarkReauth(em);
                allOk = false;
            }
            else
                allOk = false;
            continue;
        }
        if (!OutlookPushOps(a, err, fatal))
        {
            lastErr = err;
            allOk = false;
            if (fatal)
                OutlookMarkReauth(em);
            continue;
        }
        if (!err.empty())
            lastErr = err;
        if (!pull)
            continue;
        err.clear();
        if (!OutlookPullCalendars(a, err, fatal))
        {
            lastErr = err;
            allOk = false;
            if (fatal)
                OutlookMarkReauth(em);
            continue;
        }
        std::vector<Calendar> cals;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            for (const Calendar &c : g_outlook.cals)
                if (c.acct == em && c.visible)
                    cals.push_back(c);
        }
        for (const Calendar &c : cals)
        {
            if (g_stop.load())
                return true;
            err.clear();
            if (!OutlookPullEvents(a, c, err, fatal))
            {
                lastErr = err;
                allOk = false;
                if (fatal)
                    OutlookMarkReauth(em);
                break;
            }
        }
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            SaveStoreForMode(kModeOutlook);
            ++g_version;
        }
    }
    if (allOk && lastErr.empty())
    {
        SYSTEMTIME t = td::WallToLocal(td::WallMs());
        wchar_t b[80];
        _snwprintf(b, 80, L"Last synced at %ls.", td::FmtTimeOfDay(t.wHour, t.wMinute).c_str());
        SetGMsg(emails.empty() ? L"No account connected." : b);
    }
    else if (!lastErr.empty())
        SetGMsg(lastErr);
    Changed();
    return allOk;
}

} // namespace cal
