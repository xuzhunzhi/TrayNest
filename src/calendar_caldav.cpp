#include "calendar_internal.h"

#include "engine.h"

#include <cctype>

// Generic multi-account CalDAV provider (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, Synology, ...).
// Each account has its own server URL, username, password, discovered calendar home and sync state.
namespace cal
{
namespace
{
    struct CaldavAccount
    {
        std::wstring server; // normalized base URL
        std::wstring email;
        std::string password;
        bool connected = false;
        std::wstring home; // discovered calendar-home-set URL
        std::wstring Id() const { return server + L"|" + email; }
    };
    struct CaldavDraft
    {
        std::wstring server, email;
        std::string password;
    };
    static std::vector<CaldavAccount> g_caldavAccts;
    static CaldavDraft g_caldavDraft;
    static std::vector<Op> g_caldavOps;
    static long long g_caldavWinLo = 0, g_caldavWinHi = 0;

    static std::wstring CaldavAuthPath() { return DataDir() + L"\\caldav_auth.dat"; }
    static std::wstring CaldavOpsPath() { return DataDir() + L"\\caldav_ops.dat"; }

    static std::string CaldavBase64(const std::string &s)
    {
        static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string o;
        for (size_t i = 0; i < s.size(); i += 3)
        {
            unsigned v = (unsigned)(unsigned char)s[i] << 16;
            if (i + 1 < s.size())
                v |= (unsigned)(unsigned char)s[i + 1] << 8;
            if (i + 2 < s.size())
                v |= (unsigned)(unsigned char)s[i + 2];
            o += t[(v >> 18) & 63];
            o += t[(v >> 12) & 63];
            o += i + 1 < s.size() ? t[(v >> 6) & 63] : '=';
            o += i + 2 < s.size() ? t[v & 63] : '=';
        }
        return o;
    }

    static std::string CaldavXmlDecode(const std::string &s)
    {
        std::string o;
        o.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] != '&')
            {
                o += s[i];
                continue;
            }
            const size_t e = s.find(';', i + 1);
            if (e == std::string::npos || e - i > 12)
            {
                o += s[i];
                continue;
            }
            const std::string ent = s.substr(i + 1, e - i - 1);
            if (ent == "amp")
                o += '&';
            else if (ent == "lt")
                o += '<';
            else if (ent == "gt")
                o += '>';
            else if (ent == "quot")
                o += '"';
            else if (ent == "apos")
                o += '\'';
            else if (!ent.empty() && ent[0] == '#')
            {
                const bool hex = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X');
                char *endp = nullptr;
                const unsigned long cp = strtoul(ent.c_str() + (hex ? 2 : 1), &endp, hex ? 16 : 10);
                if (endp && *endp == 0 && cp && cp < 0x110000)
                {
                    if (cp < 0x80)
                        o += (char)cp;
                    else if (cp < 0x800)
                    {
                        o += (char)(0xC0 | (cp >> 6));
                        o += (char)(0x80 | (cp & 0x3F));
                    }
                    else if (cp < 0x10000)
                    {
                        o += (char)(0xE0 | (cp >> 12));
                        o += (char)(0x80 | ((cp >> 6) & 0x3F));
                        o += (char)(0x80 | (cp & 0x3F));
                    }
                    else
                    {
                        o += (char)(0xF0 | (cp >> 18));
                        o += (char)(0x80 | ((cp >> 12) & 0x3F));
                        o += (char)(0x80 | ((cp >> 6) & 0x3F));
                        o += (char)(0x80 | (cp & 0x3F));
                    }
                }
                else
                {
                    o += s.substr(i, e - i + 1);
                }
            }
            else
            {
                o += s.substr(i, e - i + 1);
            }
            i = e;
        }
        return o;
    }

    static bool CaldavEqNoCase(const std::string &a, const char *b)
    {
        return _stricmp(a.c_str(), b) == 0;
    }

    static bool CaldavContainsNoCase(const std::string &hay, const char *needle)
    {
        const size_t n = strlen(needle);
        if (!n || hay.size() < n)
            return false;
        for (size_t i = 0; i + n <= hay.size(); ++i)
        {
            bool eq = true;
            for (size_t k = 0; k < n; ++k)
                if (tolower((unsigned char)hay[i + k]) != tolower((unsigned char)needle[k]))
                {
                    eq = false;
                    break;
                }
            if (eq)
                return true;
        }
        return false;
    }

    static std::string CaldavLocalPart(const std::string &qname)
    {
        const size_t c = qname.rfind(':');
        return c == std::string::npos ? qname : qname.substr(c + 1);
    }

    static bool CaldavIsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    // Finds the first element whose local name matches `local`, returning its inner XML and the
    // position after its closing tag. Returns false at end of input.
    static bool CaldavFindTag(const std::string &xml, const char *local, size_t from, std::string &inner, size_t &endPos)
    {
        size_t pos = from;
        while ((pos = xml.find('<', pos)) != std::string::npos)
        {
            if (pos + 1 >= xml.size())
                return false;
            const char c1 = xml[pos + 1];
            if (c1 == '/')
            {
                const size_t gt = xml.find('>', pos + 1);
                if (gt == std::string::npos)
                    return false;
                pos = gt + 1;
                continue;
            }
            if (c1 == '?' || c1 == '!')
            {
                const size_t gt = xml.find('>', pos + 1);
                if (gt == std::string::npos)
                    return false;
                pos = gt + 1;
                continue;
            }
            size_t p = pos + 1;
            while (p < xml.size() && xml[p] != '>' && xml[p] != '/' && !CaldavIsSpace(xml[p]))
                ++p;
            const std::string qname = xml.substr(pos + 1, p - pos - 1);
            if (!CaldavEqNoCase(CaldavLocalPart(qname), local))
            {
                pos = p;
                continue;
            }
            const size_t gt = xml.find('>', p);
            if (gt == std::string::npos)
                return false;
            size_t slash = gt;
            while (slash > p && CaldavIsSpace(xml[slash - 1]))
                --slash;
            if (slash > p && xml[slash - 1] == '/')
            {
                inner.clear();
                endPos = gt + 1;
                return true;
            }
            // walk nested elements until the matching closing tag
            int depth = 1;
            size_t search = gt + 1;
            while (search < xml.size())
            {
                const size_t lt = xml.find('<', search);
                if (lt == std::string::npos)
                    return false;
                if (lt + 1 < xml.size() && xml[lt + 1] == '/')
                {
                    size_t a = lt + 2, b = a;
                    while (b < xml.size() && xml[b] != '>' && !CaldavIsSpace(xml[b]))
                        ++b;
                    const std::string cn = CaldavLocalPart(xml.substr(a, b - a));
                    const size_t cgt = xml.find('>', b);
                    if (cgt == std::string::npos)
                        return false;
                    if (CaldavEqNoCase(cn, local) && --depth == 0)
                    {
                        inner = xml.substr(gt + 1, lt - (gt + 1));
                        endPos = cgt + 1;
                        return true;
                    }
                    search = cgt + 1;
                }
                else if (lt + 1 < xml.size() && (xml[lt + 1] == '?' || xml[lt + 1] == '!'))
                {
                    const size_t gt2 = xml.find('>', lt + 1);
                    if (gt2 == std::string::npos)
                        return false;
                    search = gt2 + 1;
                }
                else
                {
                    size_t a = lt + 1, b = a;
                    while (b < xml.size() && xml[b] != '>' && xml[b] != '/' && !CaldavIsSpace(xml[b]))
                        ++b;
                    const std::string cn = CaldavLocalPart(xml.substr(a, b - a));
                    const size_t tagEnd = xml.find('>', b);
                    if (tagEnd == std::string::npos)
                        return false;
                    size_t sl = tagEnd;
                    while (sl > b && CaldavIsSpace(xml[sl - 1]))
                        --sl;
                    const bool selfClose = sl > b && xml[sl - 1] == '/';
                    if (!selfClose && CaldavEqNoCase(cn, local))
                        ++depth;
                    search = tagEnd + 1;
                }
            }
            return false;
        }
        return false;
    }

    static bool CaldavHasTag(const std::string &xml, const char *local)
    {
        std::string inner;
        size_t end = 0;
        return CaldavFindTag(xml, local, 0, inner, end);
    }

    static std::string CaldavTagText(const std::string &xml, const char *local)
    {
        std::string inner;
        size_t end = 0;
        if (!CaldavFindTag(xml, local, 0, inner, end))
            return std::string();
        return CaldavXmlDecode(inner);
    }

    static std::wstring CaldavHostBase(const std::wstring &url)
    {
        const size_t p = url.find(L"://");
        if (p == std::wstring::npos)
            return std::wstring();
        const size_t slash = url.find(L'/', p + 3);
        return slash == std::wstring::npos ? url : url.substr(0, slash);
    }

    static std::wstring CaldavResolve(const std::wstring &base, const std::wstring &href)
    {
        if (href.empty())
            return base;
        if (href.find(L"://") != std::wstring::npos)
            return href;
        const std::wstring host = CaldavHostBase(base);
        if (!href.empty() && href[0] == L'/')
            return host + href;
        std::wstring dir = base;
        const size_t q = dir.find(L'?');
        if (q != std::wstring::npos)
            dir.resize(q);
        const size_t slash = dir.rfind(L'/');
        if (slash != std::wstring::npos && slash >= host.size())
            dir.resize(slash + 1);
        else
            dir += L'/';
        return dir + href;
    }

    static std::wstring CaldavUrlOfEventId(const std::wstring &id)
    {
        const size_t h = id.rfind(L'#');
        return h == std::wstring::npos ? id : id.substr(0, h);
    }

    static std::wstring CaldavHostOf(const std::wstring &url)
    {
        const std::wstring h = CaldavHostBase(url);
        const size_t p = h.find(L"://");
        return p == std::wstring::npos ? h : h.substr(p + 3);
    }

    static std::wstring CaldavAccountLabel(const CaldavAccount &a)
    {
        const std::wstring host = CaldavHostOf(a.server);
        return host.empty() ? a.email : a.email + L" · " + host;
    }

    static std::wstring CaldavBasicHeader(const std::wstring &email, const std::string &password)
    {
        std::string raw = ToUtf8(email) + ":" + password;
        return L"Authorization: Basic " + FromUtf8(CaldavBase64(raw)) + L"\r\n";
    }

    static HttpResp CaldavSendCreds(const std::wstring &email, const std::string &password, const std::wstring &method,
                                    const std::wstring &url, const std::string &body, const std::wstring &extraHeaders)
    {
        std::wstring u = url;
        const std::wstring auth = CaldavBasicHeader(email, password);
        for (int hop = 0; hop < 4; ++hop)
        {
            HttpResp r = Http(method, u, body, auth + extraHeaders, 64u << 20);
            const bool redirect = r.status == 301 || r.status == 302 || r.status == 303 || r.status == 307 || r.status == 308;
            if (redirect && !r.location.empty())
            {
                u = CaldavResolve(u, r.location);
                continue;
            }
            return r;
        }
        HttpResp r;
        r.status = 0;
        r.err = "too many redirects";
        return r;
    }

    static HttpResp CaldavSend(const CaldavAccount &a, const std::wstring &method, const std::wstring &url,
                               const std::string &body, const std::wstring &extraHeaders)
    {
        return CaldavSendCreds(a.email, a.password, method, url, body, extraHeaders);
    }

    static std::wstring CaldavNormalizeServer(const std::wstring &in)
    {
        std::wstring u = TrimW(in);
        if (u.empty())
            return L"https://caldav.icloud.com/";
        if (u.find(L"://") == std::wstring::npos)
            u = L"https://" + u;
        return u;
    }

    static std::wstring CaldavCalKey(const CaldavAccount &a, const std::wstring &href)
    {
        return a.Id() + L"|" + href;
    }

    static bool CaldavKeyOwnedBy(const std::wstring &calId, const CaldavAccount &a)
    {
        const std::wstring prefix = a.Id() + L"|";
        return calId.size() > prefix.size() && calId.compare(0, prefix.size(), prefix) == 0;
    }

    static CaldavAccount *CaldavFindAccount(const std::wstring &id)
    {
        for (CaldavAccount &a : g_caldavAccts)
            if (a.Id() == id)
                return &a;
        return nullptr;
    }

    static CaldavAccount *CaldavFindAccountBy(const std::wstring &server, const std::wstring &email)
    {
        for (CaldavAccount &a : g_caldavAccts)
            if (a.server == server && a.email == email)
                return &a;
        return nullptr;
    }

    static void CaldavSaveAuth()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKCALDAV 2\n";
        if (!g_caldavDraft.server.empty())
            o += "DRAFT_URL\t" + Esc8(g_caldavDraft.server) + "\n";
        if (!g_caldavDraft.email.empty())
            o += "DRAFT_USER\t" + Esc8(g_caldavDraft.email) + "\n";
        if (!g_caldavDraft.password.empty())
            o += "DRAFT_PASS\t" + SealHex(g_caldavDraft.password) + "\n";
        for (const CaldavAccount &a : g_caldavAccts)
            o += "ACC\t" + Esc8(a.server) + "\t" + Esc8(a.email) + "\t" + SealHex(a.password) + "\t" + (a.connected ? "1" : "0") + "\n";
        WriteFileAtomic(CaldavAuthPath(), o);
    }

    static void CaldavSaveOps()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (DataDir().empty())
            return;
        std::string o = "WKCALDAVOPS 1\n";
        for (const Op &p : g_caldavOps)
            o += std::string("OP\t") + p.type + "\t" + Esc8(p.calId) + "\t" + Esc8(p.evId) + "\t" + std::to_string(p.seq) + "\n";
        WriteFileAtomic(CaldavOpsPath(), o);
    }

    static void CaldavQueueOp(char type, const std::wstring &calId, const std::wstring &evId)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (Op &p : g_caldavOps)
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
        g_caldavOps.push_back(p);
    }

    static void CaldavDropOp(const Op &p)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (auto it = g_caldavOps.begin(); it != g_caldavOps.end(); ++it)
            if (it->calId == p.calId && it->evId == p.evId)
            {
                if (it->seq == p.seq)
                    g_caldavOps.erase(it);
                return;
            }
    }

    static std::string CaldavPrincipalBody()
    {
        return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
               "<d:propfind xmlns:d=\"DAV:\"><d:prop><d:current-user-principal/></d:prop></d:propfind>";
    }
    static std::string CaldavHomeBody()
    {
        return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
               "<d:propfind xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop><c:calendar-home-set/></d:prop></d:propfind>";
    }
    static std::string CaldavCalendarsBody()
    {
        return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
               "<d:propfind xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\" xmlns:cs=\"http://calendarserver.org/ns/\">"
               "<d:prop><d:resourcetype/><d:displayname/><cs:calendar-color/><d:current-user-privilege-set/>"
               "<c:supported-calendar-component-set/></d:prop></d:propfind>";
    }
    static std::string CaldavQueryBody(long long lo, long long hi)
    {
        return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
               "<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\">"
               "<d:prop><d:getetag/><c:calendar-data/></d:prop>"
               "<c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\">"
               "<c:time-range start=\"" + IcsDate(lo) + "T000000Z\" end=\"" + IcsDate(hi + 1) + "T000000Z\"/>"
               "</c:comp-filter></c:comp-filter></c:filter></c:calendar-query>";
    }

    static bool CaldavDiscover(CaldavAccount &acct, std::wstring &home, std::wstring &err, bool &authFailed)
    {
        authFailed = false;
        const std::wstring server = CaldavNormalizeServer(acct.server);
        if (acct.email.empty())
        {
            err = i18n::Tr(L"Enter and save your CalDAV username first.");
            return false;
        }
        if (server.compare(0, 8, L"https://") != 0)
        {
            err = i18n::Tr(L"The CalDAV server URL must start with https://.");
            return false;
        }
        const std::wstring host = CaldavHostBase(server);
        if (host.empty())
        {
            err = i18n::Tr(L"The CalDAV server URL is not valid.");
            return false;
        }
        std::vector<std::wstring> candidates;
        std::wstring path = server.substr(host.size());
        if (path.empty() || path == L"/")
        {
            candidates.push_back(host + L"/.well-known/caldav");
            candidates.push_back(server);
        }
        else
        {
            candidates.push_back(server);
            candidates.push_back(host + L"/.well-known/caldav");
        }
        const std::wstring xmlHdr = L"Depth: 0\r\nContent-Type: application/xml; charset=utf-8\r\n";
        std::wstring principal;
        int lastStatus = -1;
        for (const std::wstring &cand : candidates)
        {
            HttpResp r = CaldavSend(acct, L"PROPFIND", cand, CaldavPrincipalBody(), xmlHdr);
            if (r.status == 401 || r.status == 403)
            {
                authFailed = true;
                err = i18n::Tr(L"CalDAV username or password was not accepted.");
                return false;
            }
            if (r.status == 0)
            {
                err = i18n::Tr(L"Offline: could not reach the CalDAV server.");
                return false;
            }
            lastStatus = r.status;
            if (r.status != 207 && r.status != 200)
                continue;
            size_t end = 0;
            std::string princBlock;
            if (!CaldavFindTag(r.body, "current-user-principal", 0, princBlock, end))
                continue;
            const std::wstring href = TrimW(FromUtf8(CaldavTagText(princBlock, "href")));
            if (href.empty())
                continue;
            principal = CaldavResolve(cand, href);
            break;
        }
        if (principal.empty())
        {
            err = std::wstring(i18n::Tr(L"Could not find a CalDAV principal at")) + L" " + server +
                  (lastStatus > 0 ? L" (HTTP " + std::to_wstring(lastStatus) + L")." : L".");
            return false;
        }
        HttpResp pr = CaldavSend(acct, L"PROPFIND", principal, CaldavHomeBody(), xmlHdr);
        if (pr.status == 401 || pr.status == 403)
        {
            authFailed = true;
            err = L"CalDAV username or password was not accepted.";
            return false;
        }
        if (pr.status == 0)
        {
            err = i18n::Tr(L"Offline: could not reach the CalDAV server.");
            return false;
        }
        if (pr.status != 207 && pr.status != 200)
        {
            err = td::Fmt(L"The CalDAV server did not return the calendar home (HTTP %d).", (int)pr.status);
            return false;
        }
        size_t hend = 0;
        std::string homeBlock;
        if (!CaldavFindTag(pr.body, "calendar-home-set", 0, homeBlock, hend))
        {
            err = i18n::Tr(L"The CalDAV server did not return a calendar home.");
            return false;
        }
        home = CaldavResolve(principal, TrimW(FromUtf8(CaldavTagText(homeBlock, "href"))));
        if (home.empty())
        {
            err = i18n::Tr(L"The CalDAV server did not return a calendar home.");
            return false;
        }
        acct.server = server;
        return true;
    }

    static void CaldavMarkExpired(const std::wstring &id)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (CaldavAccount *a = CaldavFindAccount(id))
        {
            a->connected = false;
            a->home.clear();
            CaldavSaveAuth();
            ++g_version;
        }
    }

    static bool CaldavPullCalendars(CaldavAccount &acct, std::wstring &err)
    {
        const std::wstring home = acct.home;
        if (home.empty())
        {
            err = i18n::Tr(L"The CalDAV calendar home is not known yet.");
            return false;
        }
        HttpResp r = CaldavSend(acct, L"PROPFIND", home, CaldavCalendarsBody(),
                                L"Depth: 1\r\nContent-Type: application/xml; charset=utf-8\r\n");
        if (r.status == 401 || r.status == 403)
        {
            CaldavMarkExpired(acct.Id());
            err = i18n::Tr(L"CalDAV sign-in expired. Enter your password and connect again.");
            return false;
        }
        if (r.status == 0)
        {
            err = i18n::Tr(L"Offline: could not reach the CalDAV server.");
            return false;
        }
        if (r.status != 207 && r.status != 200)
        {
            err = td::Fmt(L"Could not read CalDAV calendars (HTTP %d).", (int)r.status);
            return false;
        }
        const std::string &body = r.body;
        struct RemoteCal
        {
            std::wstring href, name;
            int color = -1;
            bool writable = true;
        };
        std::vector<RemoteCal> remotes;
        size_t pos = 0;
        std::string resp;
        while (CaldavFindTag(body, "response", pos, resp, pos))
        {
            const std::string hrefS = CaldavTagText(resp, "href");
            if (hrefS.empty())
                continue;
            const std::wstring href = CaldavResolve(home, TrimW(FromUtf8(hrefS)));
            if (href == home || href == home + L"/")
                continue;
            std::string rt;
            size_t e = 0;
            if (!CaldavFindTag(resp, "resourcetype", 0, rt, e) || !CaldavHasTag(rt, "calendar"))
                continue;
            std::string comp;
            if (CaldavFindTag(resp, "supported-calendar-component-set", 0, comp, e) && !CaldavContainsNoCase(comp, "vevent"))
                continue;
            RemoteCal rc;
            rc.href = href;
            const std::string dn = CaldavTagText(resp, "displayname");
            rc.name = FromUtf8(dn);
            if (rc.name.empty())
            {
                std::wstring t = href;
                while (!t.empty() && t.back() == L'/')
                    t.pop_back();
                const size_t sl = t.rfind(L'/');
                rc.name = sl == std::wstring::npos ? t : t.substr(sl + 1);
                if (rc.name.empty())
                    rc.name = L"Calendar";
            }
            const std::string col = CaldavTagText(resp, "calendar-color");
            if (col.size() >= 7 && col[0] == '#')
            {
                unsigned v = 0;
                bool ok = true;
                for (int i = 1; i <= 6; ++i)
                {
                    const char c = col[i];
                    if (!isxdigit((unsigned char)c))
                    {
                        ok = false;
                        break;
                    }
                    v = (v << 4) | (unsigned)(c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
                }
                if (ok)
                    rc.color = (int)(v & 0xFFFFFF);
            }
            std::string priv;
            if (CaldavFindTag(resp, "current-user-privilege-set", 0, priv, e))
                rc.writable = CaldavHasTag(priv, "write") || CaldavHasTag(priv, "write-content") || CaldavHasTag(priv, "all");
            else
                rc.writable = true;
            remotes.push_back(std::move(rc));
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> present;
        for (const RemoteCal &rc : remotes)
        {
            const std::wstring key = CaldavCalKey(acct, rc.href);
            present.push_back(key);
            Calendar *c = g_caldav.FindCal(key);
            if (!c)
            {
                Calendar nc;
                nc.id = key;
                nc.acct = CaldavAccountLabel(acct);
                nc.gid = rc.href;
                nc.visible = true;
                g_caldav.cals.push_back(nc);
                c = &g_caldav.cals.back();
            }
            c->acct = CaldavAccountLabel(acct);
            c->gid = rc.href;
            c->name = rc.name;
            c->role = rc.writable ? L"owner" : L"reader";
            c->imported = false;
            c->primary = false;
            if (rc.color >= 0)
                c->color = rc.color;
        }
        std::vector<std::wstring> gone;
        for (const Calendar &c : g_caldav.cals)
            if (CaldavKeyOwnedBy(c.id, acct) && std::find(present.begin(), present.end(), c.id) == present.end())
                gone.push_back(c.id);
        for (const std::wstring &id : gone)
        {
            g_caldav.cals.erase(std::remove_if(g_caldav.cals.begin(), g_caldav.cals.end(),
                                               [&](const Calendar &c) { return c.id == id; }),
                                g_caldav.cals.end());
            g_caldav.evs.erase(std::remove_if(g_caldav.evs.begin(), g_caldav.evs.end(),
                                              [&](const Event &e) { return e.cal == id; }),
                               g_caldav.evs.end());
        }
        SaveStoreForMode(kModeCaldav);
        ++g_version;
        return true;
    }

    static bool CaldavPullEvents(CaldavAccount &acct, const Calendar &cal, std::wstring &err)
    {
        long long lo, hi;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            lo = g_caldavWinLo;
            hi = g_caldavWinHi;
        }
        const std::string q = CaldavQueryBody(lo, hi);
        HttpResp r = CaldavSend(acct, L"REPORT", cal.gid, q,
                                L"Depth: 1\r\nContent-Type: application/xml; charset=utf-8\r\n");
        if (r.status == 403 || r.status == 404)
            return true;
        if (r.status == 401)
        {
            CaldavMarkExpired(acct.Id());
            err = i18n::Tr(L"CalDAV sign-in expired. Enter your password and connect again.");
            return false;
        }
        if (r.status == 0)
        {
            err = i18n::Tr(L"Offline: could not reach the CalDAV server.");
            return false;
        }
        if (r.status != 207 && r.status != 200)
        {
            err = std::wstring(i18n::Tr(L"Could not read events of")) + L" \u201C" + cal.name + L"\u201D (HTTP " + std::to_wstring(r.status) + L").";
            return false;
        }
        const std::string &body = r.body;
        std::vector<Event> fetched;
        size_t pos = 0;
        std::string resp;
        while (CaldavFindTag(body, "response", pos, resp, pos))
        {
            const std::string hrefS = CaldavTagText(resp, "href");
            const std::string dataS = CaldavTagText(resp, "calendar-data");
            if (hrefS.empty() || dataS.empty())
                continue;
            const std::wstring href = CaldavResolve(cal.gid, TrimW(FromUtf8(hrefS)));
            IcsResult ir;
            ParseIcs(dataS, ir);
            for (size_t k = 0; k < ir.evs.size(); ++k)
            {
                Event e = ir.evs[k];
                e.cal = cal.id;
                e.id = href + (k ? L"#" + std::to_wstring(k) : std::wstring());
                if (e.uid.empty())
                    e.uid = href;
                e.etag = FromUtf8(CaldavTagText(resp, "getetag"));
                fetched.push_back(std::move(e));
            }
        }
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<std::wstring> pending;
        for (const Op &o : g_caldavOps)
            if (o.calId == cal.id && (o.type == 'i' || o.type == 'u' || o.type == 'd'))
                pending.push_back(o.evId);
        auto isPending = [&](const std::wstring &id)
        { return std::find(pending.begin(), pending.end(), id) != pending.end(); };
        std::vector<Event> keep;
        for (Event &e : g_caldav.evs)
            if (e.cal != cal.id || isPending(e.id))
                keep.push_back(std::move(e));
        for (Event &e : fetched)
            if (!isPending(e.id))
                keep.push_back(std::move(e));
        g_caldav.evs.swap(keep);
        SaveStoreForMode(kModeCaldav);
        ++g_version;
        return true;
    }

    static bool CaldavTransient(int status) { return status == 0 || status == 429 || status >= 500; }

    static bool CaldavPushOps(CaldavAccount &acct, std::wstring &err)
    {
        std::vector<Op> ops;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            ops = g_caldavOps;
        }
        for (const Op &p : ops)
        {
            if (g_stop.load())
                return false;
            if (!CaldavKeyOwnedBy(p.calId, acct))
                continue;
            if (p.type == 'c')
            {
                CaldavDropOp(p);
                continue;
            }
            if (p.type == 'd')
            {
                std::wstring url = CaldavUrlOfEventId(p.evId);
                if (url.find(L"://") == std::wstring::npos)
                {
                    Calendar cal;
                    bool haveCal = false;
                    {
                        std::lock_guard<std::recursive_mutex> l(g_mu);
                        if (const Calendar *c = g_caldav.FindCal(p.calId))
                        {
                            cal = *c;
                            haveCal = true;
                        }
                    }
                    if (haveCal)
                        url = CaldavResolve(cal.gid, url);
                }
                HttpResp r = CaldavSend(acct, L"DELETE", url, std::string(), L"Content-Type: text/calendar; charset=utf-8\r\n");
                if (CaldavTransient(r.status))
                {
                    err = r.status == 0 ? i18n::Tr(L"Offline: changes are saved here and will sync when the CalDAV server is reachable.")
                                        : td::Fmt(L"The CalDAV server is busy (HTTP %d). Will retry.", (int)r.status);
                    return false;
                }
                if (r.status == 401 || r.status == 403)
                {
                    CaldavMarkExpired(acct.Id());
                    err = i18n::Tr(L"The CalDAV server did not accept the username or password. Check them and connect again.");
                    return false;
                }
                if (!(r.status == 200 || r.status == 204 || r.status == 404 || r.status == 410))
                    err = td::Fmt(L"The CalDAV server refused a delete (HTTP %d).", (int)r.status);
                CaldavDropOp(p);
                CaldavSaveOps();
                continue;
            }
            Event ev;
            Calendar cal;
            bool have = false;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                if (const Event *e = g_caldav.FindEv(p.calId, p.evId))
                {
                    ev = *e;
                    have = true;
                    if (const Calendar *c = g_caldav.FindCal(p.calId))
                        cal = *c;
                }
            }
            if (!have)
            {
                CaldavDropOp(p);
                continue;
            }
            const std::wstring raw = CaldavUrlOfEventId(ev.id);
            const std::wstring fullUrl = raw.find(L"://") != std::wstring::npos ? raw : CaldavResolve(cal.gid, raw);
            std::vector<const Event *> one{&ev};
            const std::string ics = WriteIcs(cal.name, cal.color, one, td::WallMs());
            HttpResp r = CaldavSend(acct, L"PUT", fullUrl, ics, L"Content-Type: text/calendar; charset=utf-8\r\n");
            if (CaldavTransient(r.status))
            {
                err = r.status == 0 ? L"Offline: changes are saved here and will sync when the CalDAV server is reachable."
                                    : td::Fmt(L"The CalDAV server is busy (HTTP %d). Will retry.", (int)r.status);
                return false;
            }
            const bool ok = r.status == 200 || r.status == 201 || r.status == 204;
            if (r.status == 401 || r.status == 403)
            {
                CaldavMarkExpired(acct.Id());
                err = L"The CalDAV server did not accept the username or password. Check them and connect again.";
                return false;
            }
            if (!ok)
            {
                err = td::Fmt(L"The CalDAV server refused a change (HTTP %d).", (int)r.status);
                if (p.type == 'i')
                {
                    std::lock_guard<std::recursive_mutex> l(g_mu);
                    g_caldav.evs.erase(std::remove_if(g_caldav.evs.begin(), g_caldav.evs.end(),
                                                      [&](const Event &e) { return e.cal == p.calId && e.id == p.evId; }),
                                       g_caldav.evs.end());
                    SaveStoreForMode(kModeCaldav);
                    ++g_version;
                }
            }
            CaldavDropOp(p);
            CaldavSaveOps();
        }
        return true;
    }

    static std::wstring CaldavConnectAccount()
    {
        CaldavDraft draft;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            draft = g_caldavDraft;
        }
        if (draft.email.empty() || draft.password.empty())
            return i18n::Tr(L"Enter and save your CalDAV username and password first.");
        CaldavAccount tmp;
        tmp.server = CaldavNormalizeServer(draft.server);
        tmp.email = TrimW(draft.email);
        tmp.password = draft.password;
        std::wstring home, err;
        bool authFailed = false;
        if (!CaldavDiscover(tmp, home, err, authFailed))
            return err;
        tmp.home = home;
        tmp.connected = true;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            if (CaldavAccount *ex = CaldavFindAccountBy(tmp.server, tmp.email))
            {
                ex->password = tmp.password;
                ex->connected = true;
                ex->home = home;
            }
            else
                g_caldavAccts.push_back(tmp);
            g_caldavDraft = CaldavDraft();
            CaldavSaveAuth();
            ++g_version;
        }
        ProviderWake(kModeCaldav);
        return i18n::FmtS(L"Connected %s.", tmp.email);
    }
} // namespace

void CaldavLoadAuth()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    g_caldavAccts.clear();
    g_caldavDraft = CaldavDraft();
    if (DataDir().empty())
        return;
    std::string data;
    if (!ReadFileAll(CaldavAuthPath(), data))
        return;
    std::wstring legacyUrl, legacyEmail, legacyConnected;
    std::string legacyPass;
    for (const std::string &ln : SplitS(data, '\n'))
    {
        if (ln.empty())
            continue;
        const std::vector<std::string> f = SplitS(ln, '\t');
        if (f.empty())
            continue;
        if (f[0] == "DRAFT_URL" && f.size() >= 2)
            g_caldavDraft.server = Unesc8(f[1]);
        else if (f[0] == "DRAFT_USER" && f.size() >= 2)
            g_caldavDraft.email = Unesc8(f[1]);
        else if (f[0] == "DRAFT_PASS" && f.size() >= 2)
            g_caldavDraft.password = UnsealHex(f[1]);
        else if (f[0] == "ACC" && f.size() >= 5)
        {
            CaldavAccount a;
            a.server = CaldavNormalizeServer(Unesc8(f[1]));
            a.email = Unesc8(f[2]);
            a.password = UnsealHex(f[3]);
            a.connected = f[4] == "1";
            if (!a.email.empty())
                g_caldavAccts.push_back(std::move(a));
        }
        else if (f[0] == "URL" && f.size() >= 2)
            legacyUrl = Unesc8(f[1]);
        else if (f[0] == "EMAIL" && f.size() >= 2)
            legacyEmail = Unesc8(f[1]);
        else if (f[0] == "PASS" && f.size() >= 2)
            legacyPass = UnsealHex(f[1]);
        else if (f[0] == "CONNECTED" && f.size() >= 2)
            legacyConnected = Unesc8(f[1]);
    }
    if (g_caldavAccts.empty() && !legacyEmail.empty())
    {
        CaldavAccount a;
        a.server = CaldavNormalizeServer(legacyUrl);
        a.email = legacyEmail;
        a.password = legacyPass;
        a.connected = legacyConnected == L"1";
        g_caldavAccts.push_back(std::move(a));
    }
}

void CaldavLoadOps()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    g_caldavOps.clear();
    if (DataDir().empty())
        return;
    std::string data;
    if (!ReadFileAll(CaldavOpsPath(), data))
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
        g_caldavOps.push_back(std::move(p));
    }
}

bool CaldavHasClientId()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    return !g_caldavDraft.email.empty();
}
bool CaldavHasSecret()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    return !g_caldavDraft.password.empty();
}

void CaldavSaveCredentials(const std::wstring &id, const std::wstring &secret, const std::wstring &server)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    const std::wstring nid = TrimW(id);
    const std::string nsec = ToUtf8(TrimW(secret));
    const std::wstring nserver = TrimW(server);
    if (!nserver.empty())
        g_caldavDraft.server = nserver;
    if (!nid.empty())
        g_caldavDraft.email = nid;
    if (!nsec.empty())
        g_caldavDraft.password = nsec;
    CaldavSaveAuth();
}

void CaldavConnectAsync()
{
    if (!StartJob(i18n::Tr(L"Connecting\u2026"), []()
                  { SetGMsg(CaldavConnectAccount()); }))
        SetGMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
}

std::vector<AccountInfo> CaldavListAccounts()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    std::vector<AccountInfo> v;
    for (const CaldavAccount &a : g_caldavAccts)
        v.push_back(AccountInfo{a.Id(), a.email, a.server});
    return v;
}

bool CaldavHasAccounts()
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    for (const CaldavAccount &a : g_caldavAccts)
        if (a.connected && !a.email.empty())
            return true;
    return false;
}

bool CaldavDisconnect(const std::wstring &accountId)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (g_syncing.load())
        return false;
    auto it = std::find_if(g_caldavAccts.begin(), g_caldavAccts.end(), [&](const CaldavAccount &a)
                           { return a.Id() == accountId; });
    if (it == g_caldavAccts.end())
        return false;
    const CaldavAccount acct = *it;
    g_caldavAccts.erase(it);
    std::vector<std::wstring> calIds;
    for (const Calendar &c : g_caldav.cals)
        if (CaldavKeyOwnedBy(c.id, acct))
            calIds.push_back(c.id);
    for (const std::wstring &cid : calIds)
    {
        g_caldav.cals.erase(std::remove_if(g_caldav.cals.begin(), g_caldav.cals.end(),
                                           [&](const Calendar &c) { return c.id == cid; }),
                            g_caldav.cals.end());
        g_caldav.evs.erase(std::remove_if(g_caldav.evs.begin(), g_caldav.evs.end(),
                                          [&](const Event &e) { return e.cal == cid; }),
                           g_caldav.evs.end());
        g_caldavOps.erase(std::remove_if(g_caldavOps.begin(), g_caldavOps.end(),
                                         [&](const Op &o) { return o.calId == cid; }),
                          g_caldavOps.end());
    }
    CaldavSaveAuth();
    CaldavSaveOps();
    SaveStoreForMode(kModeCaldav);
    ++g_version;
    Changed();
    return true;
}

void CaldavWake() { ProviderWake(kModeCaldav); }

void CaldavRequestRange(long long lo, long long hi)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (g_caldavWinLo == 0 && g_caldavWinHi == 0)
    {
        g_caldavWinLo = lo;
        g_caldavWinHi = hi;
        return;
    }
    if (lo >= g_caldavWinLo && hi <= g_caldavWinHi)
        return;
    long long nlo = std::min(g_caldavWinLo, lo - 60), nhi = std::max(g_caldavWinHi, hi + 60);
    if (nhi - nlo > 3650)
    {
        nlo = lo - 90;
        nhi = hi + 90;
    }
    g_caldavWinLo = nlo;
    g_caldavWinHi = nhi;
    if (CaldavHasAccounts())
        ProviderWake(kModeCaldav);
}

std::wstring NewCaldavEventId(const std::wstring &calId)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    unsigned char rnd[16];
    RandomBytes(rnd, sizeof rnd);
    wchar_t name[80];
    wchar_t *p = name;
    for (unsigned char c : rnd)
    {
        swprintf(p, 3, L"%02x", c);
        p += 2;
    }
    *p = 0;
    std::wstring base;
    if (const Calendar *c = g_caldav.FindCal(calId))
        base = c->gid;
    std::wstring fn = std::wstring(L"winklok-") + name + L".ics";
    if (base.empty())
        return fn;
    if (base.back() != L'/')
        base += L'/';
    return base + fn;
}

std::wstring CaldavSaveEvent(Event &ev, bool isNew)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    if (isNew)
        g_caldav.evs.push_back(ev);
    else if (Event *e = g_caldav.FindEv(ev.cal, ev.id))
        *e = ev;
    else
        return L"The event no longer exists.";
    bool pendingInsert = false;
    for (const Op &o : g_caldavOps)
        if (o.type == 'i' && o.calId == ev.cal && o.evId == ev.id)
            pendingInsert = true;
    CaldavQueueOp(isNew || pendingInsert ? 'i' : 'u', ev.cal, ev.id);
    SaveStoreForMode(kModeCaldav);
    CaldavSaveOps();
    CaldavWake();
    return L"";
}

std::wstring CaldavDeleteEvent(const std::wstring &calId, const std::wstring &evId)
{
    std::lock_guard<std::recursive_mutex> l(g_mu);
    bool wasPendingInsert = false;
    for (const Op &o : g_caldavOps)
        if (o.calId == calId && o.evId == evId && o.type == 'i')
            wasPendingInsert = true;
    g_caldavOps.erase(std::remove_if(g_caldavOps.begin(), g_caldavOps.end(), [&](const Op &o)
                                     { return o.calId == calId && o.evId == evId && (o.type == 'i' || o.type == 'u'); }),
                      g_caldavOps.end());
    g_caldav.evs.erase(std::remove_if(g_caldav.evs.begin(), g_caldav.evs.end(), [&](const Event &e)
                                      { return e.cal == calId && e.id == evId; }),
                       g_caldav.evs.end());
    if (!wasPendingInsert)
        CaldavQueueOp('d', calId, evId);
    SaveStoreForMode(kModeCaldav);
    CaldavSaveOps();
    CaldavWake();
    return L"";
}

std::wstring CaldavRemoveCalendar(const std::wstring &, bool)
{
    return i18n::Tr(L"CalDAV calendars are managed on the CalDAV server.");
}

void CaldavSetCalColor(const std::wstring &, int) {}

bool CaldavSyncOnce(bool pull)
{
    std::vector<CaldavAccount> accts;
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (const CaldavAccount &a : g_caldavAccts)
            if (a.connected && !a.email.empty() && !a.password.empty())
                accts.push_back(a);
    }
    if (accts.empty())
        return true;
    bool allOk = true;
    std::wstring lastErr;
    for (CaldavAccount &a : accts)
    {
        if (g_stop.load())
            return false;
        std::wstring err;
        if (a.home.empty())
        {
            std::wstring home;
            bool authFailed = false;
            if (!CaldavDiscover(a, home, err, authFailed))
            {
                lastErr = err;
                allOk = false;
                if (authFailed)
                    CaldavMarkExpired(a.Id());
                continue;
            }
            a.home = home;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                if (CaldavAccount *ex = CaldavFindAccount(a.Id()))
                    ex->home = home;
            }
        }
        if (!CaldavPushOps(a, err))
        {
            lastErr = err;
            allOk = false;
            continue;
        }
        if (pull)
        {
            if (!CaldavPullCalendars(a, err))
            {
                lastErr = err;
                allOk = false;
                continue;
            }
            std::vector<Calendar> cals;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                for (const Calendar &c : g_caldav.cals)
                    if (CaldavKeyOwnedBy(c.id, a) && c.visible)
                        cals.push_back(c);
            }
            bool pullOk = true;
            for (const Calendar &c : cals)
            {
                if (g_stop.load())
                    return false;
                if (!CaldavPullEvents(a, c, err))
                {
                    lastErr = err;
                    allOk = false;
                    pullOk = false;
                    break;
                }
            }
            if (!pullOk)
                continue;
            {
                std::lock_guard<std::recursive_mutex> l(g_mu);
                SaveStoreForMode(kModeCaldav);
                ++g_version;
            }
        }
    }
    if (allOk && lastErr.empty())
    {
        SYSTEMTIME t = td::WallToLocal(td::WallMs());
        wchar_t b[80];
        _snwprintf(b, 80, L"Last synced at %ls.", td::FmtTimeOfDay(t.wHour, t.wMinute).c_str());
        SetGMsg(b);
    }
    else if (!lastErr.empty())
        SetGMsg(lastErr);
    Changed();
    return allOk;
}

} // namespace cal
