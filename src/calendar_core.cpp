#include "calendar.h"
#include "calendar_internal.h"

#include "engine.h"
#include "user.h"
#include "ui_api.h"

namespace cal
{

    const wchar_t *const kDefaultId = L"default";
    const int kPalette[12] = {0xD50000, 0xE67C73, 0xF4511E, 0xF6BF26, 0x33B679, 0x0B8043, 0x039BE5, 0x3F51B5, 0x7986CB, 0x8E24AA, 0x616161, 0x0EA5E9};

// ============================================================================
//  CALENDAR ENGINE (events, local + Google data, iCalendar, ZIP, JSON)
//  Pure logic first (no Windows calls: unit-testable), the Windows layer follows below.
// ============================================================================

    long long FloorDiv(long long a, long long b)
    {
        long long q = a / b;
        return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
    }

    // ---- UTF-8 <-> wstring (surrogate aware, independent of sizeof(wchar_t)) -------------------------------------
    std::string ToUtf8(const std::wstring &w)
    {
        std::string o;
        o.reserve(w.size() + 8);
        for (size_t i = 0; i < w.size(); ++i)
        {
            unsigned long c = (unsigned long)w[i];
            if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && i + 1 < w.size() && (unsigned long)w[i + 1] >= 0xDC00 && (unsigned long)w[i + 1] < 0xE000)
            {
                c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned long)w[++i] - 0xDC00);
            }
            if (c < 0x80)
                o += (char)c;
            else if (c < 0x800)
            {
                o += (char)(0xC0 | (c >> 6));
                o += (char)(0x80 | (c & 0x3F));
            }
            else if (c < 0x10000)
            {
                o += (char)(0xE0 | (c >> 12));
                o += (char)(0x80 | ((c >> 6) & 0x3F));
                o += (char)(0x80 | (c & 0x3F));
            }
            else
            {
                o += (char)(0xF0 | (c >> 18));
                o += (char)(0x80 | ((c >> 12) & 0x3F));
                o += (char)(0x80 | ((c >> 6) & 0x3F));
                o += (char)(0x80 | (c & 0x3F));
            }
        }
        return o;
    }
    std::wstring FromUtf8(const std::string &s)
    {
        std::wstring o;
        o.reserve(s.size());
        for (size_t i = 0; i < s.size();)
        {
            unsigned char b = (unsigned char)s[i];
            unsigned long c;
            int n;
            if (b < 0x80)
            {
                c = b;
                n = 1;
            }
            else if ((b >> 5) == 6)
            {
                c = b & 0x1F;
                n = 2;
            }
            else if ((b >> 4) == 14)
            {
                c = b & 0x0F;
                n = 3;
            }
            else if ((b >> 3) == 30)
            {
                c = b & 0x07;
                n = 4;
            }
            else
            {
                o += (wchar_t)0xFFFD;
                ++i;
                continue;
            }
            if (i + (size_t)n > s.size())
            {
                o += (wchar_t)0xFFFD;
                break;
            }
            bool bad = false;
            for (int k = 1; k < n; ++k)
            {
                unsigned char cc = (unsigned char)s[i + k];
                if ((cc >> 6) != 2)
                {
                    bad = true;
                    break;
                }
                c = (c << 6) | (cc & 0x3F);
            }
            if (bad)
            {
                o += (wchar_t)0xFFFD;
                ++i;
                continue;
            }
            i += (size_t)n;
            if (sizeof(wchar_t) == 2 && c >= 0x10000)
            {
                c -= 0x10000;
                o += (wchar_t)(0xD800 + (c >> 10));
                o += (wchar_t)(0xDC00 + (c & 0x3FF));
            }
            else
                o += (wchar_t)c;
        }
        return o;
    }

    static std::wstring W(const char *s) { return FromUtf8(s ? std::string(s) : std::string()); }
    static std::string Up(std::string s)
    {
        for (auto &c : s)
            if (c >= 'a' && c <= 'z')
                c = (char)(c - 32);
        return s;
    }
    static std::wstring LowerW(std::wstring s)
    {
        for (auto &c : s)
            c = (wchar_t)towlower(c);
        return s;
    }
    static std::string Trim8(const std::string &s)
    {
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
            ++a;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
            --b;
        return s.substr(a, b - a);
    }
    std::wstring TrimW(const std::wstring &s)
    {
        size_t a = 0, b = s.size();
        while (a < b && iswspace(s[a]))
            ++a;
        while (b > a && iswspace(s[b - 1]))
            --b;
        return s.substr(a, b - a);
    }
    static bool EqNoCaseW(const std::wstring &a, const std::wstring &b) { return LowerW(a) == LowerW(b); }

    static std::string HexOf(const unsigned char *p, size_t n)
    {
        static const char *d = "0123456789abcdef";
        std::string o;
        o.reserve(n * 2);
        for (size_t i = 0; i < n; ++i)
        {
            o += d[p[i] >> 4];
            o += d[p[i] & 15];
        }
        return o;
    }
    static bool UnhexTo(const std::string &h, std::vector<unsigned char> &out)
    {
        out.clear();
        if (h.size() % 2)
            return false;
        auto v = [](char c) -> int
        { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                              : c >= 'A' && c <= 'F'   ? c - 'A' + 10
                                                                       : -1; };
        for (size_t i = 0; i < h.size(); i += 2)
        {
            int a = v(h[i]), b = v(h[i + 1]);
            if (a < 0 || b < 0)
                return false;
            out.push_back((unsigned char)(a * 16 + b));
        }
        return true;
    }

    // FNV-1a 64-bit (identity hashes, not security)
    static unsigned long long Fnv(const std::string &s, unsigned long long h = 1469598103934665603ULL)
    {
        for (unsigned char c : s)
        {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return h;
    }
    static std::wstring Hex64(unsigned long long v)
    {
        wchar_t b[20];
        for (int i = 15; i >= 0; --i)
        {
            b[i] = L"0123456789abcdef"[v & 15];
            v >>= 4;
        }
        b[16] = 0;
        return b;
    }

    // ---- model -------------------------------------------------------------------------------------------------
    // Event times: timed events hold UTC milliseconds, all-day events whole days since 1970-01-01 (end exclusive).

    // ---- time zones ------------------------------------------------------------------------------------------------
    // Platform hooks (the Windows layer installs them; tests install fakes).
    static bool (*g_zoneOffset)(const std::wstring &tz, long long utcMs, long long &offMs) = nullptr; // named zones
    static long long (*g_localOffset)(long long utcMs) = nullptr;                                     // the PC's own zone
    static std::atomic<int> g_unknownTz{0};                                                           // counted while importing

    static long long ZoneOff(const std::wstring &tz, long long utcMs)
    {
        if (tz.empty() || tz == L"UTC" || tz == L"Z")
            return 0;
        if (tz == L"*")
            return g_localOffset ? g_localOffset(utcMs) : 0;
        long long o = 0;
        if (g_zoneOffset && g_zoneOffset(tz, utcMs, o))
            return o;
        ++g_unknownTz; // unknown zone: behave like a floating time
        return g_localOffset ? g_localOffset(utcMs) : 0;
    }
    long long WallToUtc(const std::wstring &tz, long long wallMs)
    {
        const long long o1 = ZoneOff(tz, wallMs - ZoneOff(tz, wallMs));
        return wallMs - o1;
    }
    long long UtcToWall(const std::wstring &tz, long long utcMs) { return utcMs + ZoneOff(tz, utcMs); }
    long long LocalDayOf(long long utcMs) { return FloorDiv(utcMs + (g_localOffset ? g_localOffset(utcMs) : 0), kDayMs); }

    // Local days (inclusive) that a stored span touches.
    static void SpanDays(bool allDay, long long s, long long e, long long &d0, long long &d1)
    {
        if (allDay)
        {
            d0 = s;
            d1 = e > s ? e - 1 : s;
        }
        else
        {
            d0 = LocalDayOf(s);
            d1 = e > s ? LocalDayOf(e - 1) : d0;
        }
    }

    // ---- iCalendar -------------------------------------------------------------------------------------------------
    struct Prop
    {
        std::string name, value;
        std::vector<std::pair<std::string, std::string>> params;
        std::string Param(const char *k) const
        {
            for (auto &p : params)
                if (p.first == k)
                    return p.second;
            return std::string();
        }
    };

    static bool ParseLine(const std::string &l, Prop &p)
    {
        p = Prop();
        size_t i = 0;
        while (i < l.size() && l[i] != ';' && l[i] != ':')
            ++i;
        if (i >= l.size())
            return false;
        p.name = Up(Trim8(l.substr(0, i)));
        if (p.name.empty())
            return false;
        while (i < l.size() && l[i] == ';')
        {
            size_t k = ++i;
            while (i < l.size() && l[i] != '=' && l[i] != ';' && l[i] != ':')
                ++i;
            std::string key = Up(l.substr(k, i - k)), val;
            if (i < l.size() && l[i] == '=')
            {
                ++i;
                if (i < l.size() && l[i] == '"')
                {
                    size_t q = l.find('"', i + 1);
                    if (q == std::string::npos)
                        q = l.size();
                    val = l.substr(i + 1, q - i - 1);
                    i = std::min(l.size(), q + 1);
                }
                else
                {
                    size_t v0 = i;
                    while (i < l.size() && l[i] != ';' && l[i] != ':')
                        ++i;
                    val = l.substr(v0, i - v0);
                }
            }
            p.params.push_back({key, val});
        }
        if (i >= l.size() || l[i] != ':')
            return false;
        p.value = l.substr(i + 1);
        return true;
    }

    static std::string UnescText(const std::string &s)
    {
        std::string o;
        o.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '\\' && i + 1 < s.size())
            {
                const char n = s[++i];
                o += (n == 'n' || n == 'N') ? '\n' : n;
            }
            else
                o += s[i];
        }
        return o;
    }
    static std::string EscText(const std::string &s)
    {
        std::string o;
        for (char c : s)
        {
            if (c == '\\' || c == ';' || c == ',')
            {
                o += '\\';
                o += c;
            }
            else if (c == '\n')
                o += "\\n";
            else if (c != '\r')
                o += c;
        }
        return o;
    }

    bool Digits(const std::string &s, size_t pos, size_t n, int &v)
    {
        if (pos + n > s.size())
            return false;
        v = 0;
        for (size_t i = 0; i < n; ++i)
        {
            if (s[pos + i] < '0' || s[pos + i] > '9')
                return false;
            v = v * 10 + (s[pos + i] - '0');
        }
        return true;
    }
    // "20260315" or "20260315T093000[Z]". days since 1970 + ms of day.
    bool ParseDateTime(const std::string &v0, bool &dateOnly, bool &utc, long long &days, long long &msOfDay)
    {
        const std::string v = Trim8(v0);
        int y, m, d;
        if (!Digits(v, 0, 4, y) || !Digits(v, 4, 2, m) || !Digits(v, 6, 2, d))
            return false;
        if (m < 1 || m > 12 || d < 1 || d > 31 || y < 1601 || y > 9998)
            return false;
        days = td::DaysFromCivil(y, m, d);
        msOfDay = 0;
        utc = false;
        dateOnly = v.size() == 8;
        if (dateOnly)
            return true;
        if (v.size() < 15 || v[8] != 'T')
            return false;
        int hh, mi, ss;
        if (!Digits(v, 9, 2, hh) || !Digits(v, 11, 2, mi) || !Digits(v, 13, 2, ss))
            return false;
        if (hh > 24 || mi > 59 || ss > 60)
            return false;
        msOfDay = ((long long)hh * 3600 + mi * 60 + std::min(ss, 59)) * 1000;
        utc = v.size() > 15 && (v[15] == 'Z' || v[15] == 'z');
        return true;
    }
    // ISO 8601 duration -> ms (P1W, P1DT2H30M, PT45M). Negative is rejected.
    static bool ParseDuration(const std::string &v, long long &ms)
    {
        size_t i = 0;
        if (i < v.size() && v[i] == '+')
            ++i;
        if (i >= v.size() || v[i] != 'P')
            return false;
        ++i;
        bool timePart = false;
        long long total = 0;
        bool any = false;
        while (i < v.size())
        {
            if (v[i] == 'T')
            {
                timePart = true;
                ++i;
                continue;
            }
            long long n = 0;
            size_t st = i;
            while (i < v.size() && v[i] >= '0' && v[i] <= '9')
                n = n * 10 + (v[i++] - '0');
            if (i == st || i >= v.size())
                return false;
            const char u = v[i++];
            any = true;
            if (u == 'W')
                total += n * 7 * kDayMs;
            else if (u == 'D')
                total += n * kDayMs;
            else if (u == 'H' && timePart)
                total += n * 3600000;
            else if (u == 'M' && timePart)
                total += n * 60000;
            else if (u == 'S' && timePart)
                total += n * 1000;
            else
                return false;
        }
        ms = total;
        return any;
    }

    // One DATE / DATE-TIME property value -> the stored unit. Floating times are "*" (the PC's zone).
    struct TimeVal
    {
        bool ok = false, allDay = false;
        long long v = 0;
        std::wstring tz;
    };
    static TimeVal ReadTime(const Prop &p, const std::string &value)
    {
        TimeVal t;
        bool dateOnly, utc;
        long long days, ms;
        if (!ParseDateTime(value, dateOnly, utc, days, ms))
            return t;
        t.ok = true;
        if (dateOnly || Up(p.Param("VALUE")) == "DATE")
        {
            t.allDay = true;
            t.v = days;
            return t;
        }
        const long long wall = days * kDayMs + ms;
        if (utc)
        {
            t.v = wall;
            t.tz.clear();
        }
        else
        {
            std::wstring tz = FromUtf8(p.Param("TZID"));
            t.tz = tz.empty() ? L"*" : tz;
            t.v = WallToUtc(t.tz, wall);
        }
        return t;
    }

    static std::wstring GenUid(const Event &e)
    {
        std::string k = ToUtf8(e.title) + "|" + std::to_string(e.s) + "|" + std::to_string(e.e) + "|" + ToUtf8(e.loc) + "|" + (e.allDay ? "d" : "t");
        return L"wkgen-" + Hex64(Fnv(k));
    }
    // Identity of an event inside a source (UID + the original start of a detached override).
    static std::wstring EventKey(const Event &e) { return e.uid + L"\x1F" + e.rid; }

    int ParseColor(const std::string &v0)
    {
        std::string v = Trim8(v0);
        if (v.size() == 7 && v[0] == '#')
        {
            unsigned x = 0;
            for (size_t i = 1; i < 7; ++i)
            {
                const char c = v[i];
                int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                     : c >= 'A' && c <= 'F'   ? c - 'A' + 10
                                                                              : -1;
                if (d < 0)
                    return -1;
                x = x * 16 + (unsigned)d;
            }
            return (int)x;
        }
        if (v.size() == 9 && v[0] == '#') // #RRGGBBAA (Apple)
            return ParseColor(v.substr(0, 7));
        static const struct
        {
            const char *n;
            int c;
        } names[] = {{"red", 0xFF0000}, {"orange", 0xFFA500}, {"yellow", 0xFFD400}, {"green", 0x008000}, {"blue", 0x0000FF}, {"purple", 0x800080}, {"pink", 0xFFC0CB}, {"brown", 0xA52A2A}, {"gray", 0x808080}, {"grey", 0x808080}, {"black", 0x000000}, {"teal", 0x008080}, {"cyan", 0x00FFFF}, {"magenta", 0xFF00FF}, {"navy", 0x000080}};
        std::string l;
        for (char c : v)
            l += (char)((c >= 'A' && c <= 'Z') ? c + 32 : c);
        for (auto &n : names)
            if (l == n.n)
                return n.c;
        return -1;
    }


    static std::vector<std::string> Unfold(const std::string &raw)
    {
        std::vector<std::string> lines;
        size_t i = 0;
        if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF)
            i = 3;
        while (i < raw.size())
        {
            size_t e = raw.find('\n', i);
            if (e == std::string::npos)
                e = raw.size();
            size_t le = e;
            if (le > i && raw[le - 1] == '\r')
                --le;
            if (le > i && (raw[i] == ' ' || raw[i] == '\t') && !lines.empty())
                lines.back().append(raw, i + 1, le - i - 1);
            else if (le > i)
                lines.emplace_back(raw, i, le - i);
            i = e + 1;
        }
        return lines;
    }

    void ParseIcs(const std::string &raw, IcsResult &out)
    {
        const std::vector<std::string> lines = Unfold(raw);
        std::vector<std::string> stack;
        struct Raw
        {
            Event ev;
            bool hasRid = false, cancelled = false;
            long long ridV = 0;
            bool ridAllDay = false;
            std::wstring ridTz;
            bool hasEnd = false, hasDur = false;
            long long durMs = 0;
            TimeVal endT;
            bool hasStart = false, tzMiss = false;
            int tzAtStart = 0;
            std::vector<std::pair<Prop, std::string>> exd, rdt;
        };
        Raw cur;
        bool inEvent = false;
        std::vector<Raw> raws;
        for (const std::string &line : lines)
        {
            Prop p;
            if (!ParseLine(line, p))
                continue;
            if (p.name == "BEGIN")
            {
                const std::string c = Up(Trim8(p.value));
                stack.push_back(c);
                if (c == "VCALENDAR")
                    out.sawCalendar = true;
                if (c == "VEVENT" && stack.size() >= 2 && stack[stack.size() - 2] == "VCALENDAR")
                {
                    inEvent = true;
                    cur = Raw();
                    cur.tzAtStart = g_unknownTz;
                }
                continue;
            }
            if (p.name == "END")
            {
                const std::string c = Up(Trim8(p.value));
                if (c == "VCALENDAR" && stack.size() == 1)
                    out.complete = true;
                if (!stack.empty())
                    stack.pop_back();
                if (c == "VEVENT" && inEvent)
                {
                    inEvent = false;
                    cur.tzMiss = g_unknownTz > cur.tzAtStart;
                    raws.push_back(std::move(cur));
                    cur = Raw();
                }
                continue;
            }
            if (stack.empty())
                continue;
            if (inEvent && stack.back() == "VEVENT")
            {
                Event &e = cur.ev;
                if (p.name == "UID")
                    e.uid = FromUtf8(Trim8(p.value));
                else if (p.name == "SUMMARY")
                    e.title = FromUtf8(UnescText(p.value));
                else if (p.name == "DESCRIPTION")
                    e.desc = FromUtf8(UnescText(p.value));
                else if (p.name == "LOCATION")
                    e.loc = FromUtf8(UnescText(p.value));
                else if (p.name == "STATUS")
                    cur.cancelled = Up(Trim8(p.value)) == "CANCELLED";
                else if (p.name == "DTSTART")
                {
                    TimeVal t = ReadTime(p, p.value);
                    if (t.ok)
                    {
                        cur.hasStart = true;
                        e.allDay = t.allDay;
                        e.s = t.v;
                        e.tz = t.tz;
                    }
                }
                else if (p.name == "DTEND")
                {
                    cur.endT = ReadTime(p, p.value);
                    cur.hasEnd = cur.endT.ok;
                }
                else if (p.name == "DURATION")
                    cur.hasDur = ParseDuration(Trim8(p.value), cur.durMs);
                else if (p.name == "RRULE")
                    e.rrule = FromUtf8(Trim8(p.value));
                else if (p.name == "EXDATE")
                    cur.exd.push_back({p, p.value});
                else if (p.name == "RDATE")
                    cur.rdt.push_back({p, p.value});
                else if (p.name == "RECURRENCE-ID")
                {
                    TimeVal t = ReadTime(p, p.value);
                    if (t.ok)
                    {
                        cur.hasRid = true;
                        cur.ridV = t.v;
                        cur.ridAllDay = t.allDay;
                    }
                }
                else if (p.name == "COLOR" || p.name == "X-WK-COLOR")
                    e.color = ParseColor(p.value);
                continue;
            }
            if (stack.size() == 1 && stack[0] == "VCALENDAR")
            {
                if (p.name == "X-WR-CALNAME" || (p.name == "NAME" && out.calName.empty()))
                    out.calName = FromUtf8(UnescText(p.value));
                else if (p.name == "COLOR" || p.name == "X-APPLE-CALENDAR-COLOR" || p.name == "X-WR-CALCOLOR")
                    out.calColor = ParseColor(p.value);
            }
        }
        // Raw -> Event
        std::map<std::wstring, size_t> masterIdx; // uid -> index in out.evs of the series / ordinary event
        std::vector<std::pair<size_t, long long>> pendingEx;
        std::vector<std::pair<std::wstring, long long>> detached; // (uid, original start) of every detached override
        for (Raw &r : raws)
        {
            Event &e = r.ev;
            if (!r.hasStart)
            {
                ++out.skipped;
                continue;
            }
            // end
            if (r.hasEnd && r.endT.allDay == e.allDay)
                e.e = r.endT.v;
            else if (r.hasEnd) // mixed date / date-time: trust the end instant
                e.e = r.endT.allDay ? (e.allDay ? r.endT.v : e.s) : (e.allDay ? FloorDiv(r.endT.v + kDayMs - 1, kDayMs) : r.endT.v); // all-day start: the end is counted in days
            else if (r.hasDur)
                e.e = e.allDay ? e.s + std::max<long long>(1, r.durMs / kDayMs) : e.s + r.durMs;
            else
                e.e = e.allDay ? e.s + 1 : e.s;
            if (e.allDay && e.e <= e.s)
                e.e = e.s + 1;
            if (!e.allDay && e.e < e.s)
                e.e = e.s;
            if (e.uid.empty())
                e.uid = GenUid(e);
            if (r.tzMiss)
                ++out.unknownTz;
            if (r.cancelled)
            {
                ++out.cancelled;
                if (r.hasRid)
                    detached.push_back({e.uid, r.ridV}); // a cancelled instance of a series: the series skips it
                continue;
            }
            // EXDATE / RDATE
            auto conv = [&](const Prop &p, const std::string &val, std::vector<long long> &dst)
            {
                size_t st = 0;
                while (st <= val.size())
                {
                    size_t c = val.find(',', st);
                    if (c == std::string::npos)
                        c = val.size();
                    const std::string one = val.substr(st, c - st);
                    st = c + 1;
                    if (one.empty())
                        continue;
                    TimeVal t = ReadTime(p, one);
                    if (!t.ok)
                        continue;
                    if (t.allDay && !e.allDay) // a date for a timed series: that day at the series' time of day
                    {
                        const long long wall0 = UtcToWall(e.tz, e.s);
                        const long long tod = wall0 - FloorDiv(wall0, kDayMs) * kDayMs;
                        dst.push_back(WallToUtc(e.tz, t.v * kDayMs + tod));
                    }
                    else if (!t.allDay && e.allDay)
                        dst.push_back(FloorDiv(t.v, kDayMs));
                    else
                        dst.push_back(t.v);
                }
            };
            for (auto &x : r.exd)
                conv(x.first, x.second, e.ex);
            for (auto &x : r.rdt)
                conv(x.first, x.second, e.rd);
            if (r.hasRid)
            {
                long long rv = r.ridV;
                if (r.ridAllDay && !e.allDay)
                    rv = e.s;
                else if (!r.ridAllDay && e.allDay)
                    rv = FloorDiv(rv, kDayMs);
                e.rid = std::to_wstring(rv);
                e.rrule.clear();
                detached.push_back({e.uid, rv});
            }
            out.evs.push_back(std::move(e));
            if (!r.hasRid)
                masterIdx[out.evs.back().uid] = out.evs.size() - 1;
        }
        // A detached override replaces one instance of its series: the series must not also produce that instance.
        for (auto &d : detached)
        {
            auto it = masterIdx.find(d.first);
            if (it != masterIdx.end() && !out.evs[it->second].rrule.empty())
            {
                auto &ex = out.evs[it->second].ex;
                if (std::find(ex.begin(), ex.end(), d.second) == ex.end())
                    ex.push_back(d.second);
            }
        }
    }

    // ---- iCalendar writer ----------------------------------------------------------------------------------------
    static void FoldLine(std::string &out, const std::string &line)
    {
        size_t i = 0, first = 75;
        while (i < line.size())
        {
            size_t n = std::min(first, line.size() - i);
            if (i + n < line.size()) // never cut inside a UTF-8 sequence
                while (n > 1 && ((unsigned char)line[i + n] & 0xC0) == 0x80)
                    --n;
            out.append(line, i, n);
            out += "\r\n";
            i += n;
            if (i < line.size())
                out += ' ';
            first = 74;
        }
        if (line.empty())
            out += "\r\n";
    }
    std::string IcsDate(long long days)
    {
        int y, m, d;
        td::CivilFromDays(days, y, m, d);
        char b[16];
        snprintf(b, sizeof b, "%04d%02d%02d", y, m, d);
        return b;
    }
    std::string IcsDateTime(long long wallMs, bool z)
    {
        const long long days = FloorDiv(wallMs, kDayMs);
        const long long ms = wallMs - days * kDayMs;
        int y, m, d;
        td::CivilFromDays(days, y, m, d);
        char b[24];
        snprintf(b, sizeof b, "%04d%02d%02dT%02d%02d%02d%s", y, m, d, (int)(ms / 3600000), (int)(ms / 60000 % 60), (int)(ms / 1000 % 60), z ? "Z" : "");
        return b;
    }
    static bool LooksIana(const std::wstring &tz) { return tz.find(L'/') != std::wstring::npos && tz.find(L' ') == std::wstring::npos; }

    std::string WriteIcs(const std::wstring &calName, int calColor, const std::vector<const Event *> &evs, long long nowMs)
    {
        std::string o;
        auto L = [&](const std::string &s)
        { FoldLine(o, s); };
        L("BEGIN:VCALENDAR");
        L("VERSION:2.0");
        L("PRODID:-//Shifting Whistler//TrayNest//EN");
        L("CALSCALE:GREGORIAN");
        if (!calName.empty())
            L("X-WR-CALNAME:" + EscText(ToUtf8(calName)));
        if (calColor >= 0)
        {
            char b[16];
            snprintf(b, sizeof b, "#%06X", calColor & 0xFFFFFF);
            L(std::string("X-APPLE-CALENDAR-COLOR:") + b);
        }
        for (const Event *pe : evs)
        {
            const Event &e = *pe;
            L("BEGIN:VEVENT");
            L("UID:" + ToUtf8(e.uid.empty() ? GenUid(e) : e.uid));
            L("DTSTAMP:" + IcsDateTime(nowMs, true));
            const bool zoned = !e.allDay && !e.rrule.empty() && LooksIana(e.tz);
            // A repeating (or changed-occurrence) event in the PC's own zone is written as floating local time: an external calendar
            // then keeps it at the same wall-clock time across daylight-saving changes, as TrayNest does, instead of at a fixed UTC hour.
            const bool floating = !e.allDay && e.tz == L"*" && (!e.rrule.empty() || !e.rid.empty());
            const auto Tm = [&](long long x)
            { return floating ? IcsDateTime(UtcToWall(L"*", x), false) : IcsDateTime(x, true); };
            if (!e.rid.empty())
            {
                const long long rv = td::ToLL(e.rid, 0);
                L(e.allDay ? "RECURRENCE-ID;VALUE=DATE:" + IcsDate(rv) : "RECURRENCE-ID:" + Tm(rv));
            }
            if (e.allDay)
            {
                L("DTSTART;VALUE=DATE:" + IcsDate(e.s));
                L("DTEND;VALUE=DATE:" + IcsDate(std::max(e.e, e.s + 1)));
            }
            else if (zoned)
            {
                L("DTSTART;TZID=" + ToUtf8(e.tz) + ":" + IcsDateTime(UtcToWall(e.tz, e.s), false));
                L("DTEND;TZID=" + ToUtf8(e.tz) + ":" + IcsDateTime(UtcToWall(e.tz, e.e), false));
            }
            else
            {
                L("DTSTART:" + Tm(e.s));
                L("DTEND:" + Tm(e.e));
            }
            L("SUMMARY:" + EscText(ToUtf8(e.title)));
            if (!e.desc.empty())
                L("DESCRIPTION:" + EscText(ToUtf8(e.desc)));
            if (!e.loc.empty())
                L("LOCATION:" + EscText(ToUtf8(e.loc)));
            if (!e.rrule.empty())
            {
                L("RRULE:" + ToUtf8(e.rrule));
                for (long long x : e.ex)
                {
                    if (e.allDay)
                        L("EXDATE;VALUE=DATE:" + IcsDate(x));
                    else if (zoned)
                        L("EXDATE;TZID=" + ToUtf8(e.tz) + ":" + IcsDateTime(UtcToWall(e.tz, x), false));
                    else
                        L("EXDATE:" + Tm(x));
                }
            }
            if (e.color >= 0)
            {
                char b[16];
                snprintf(b, sizeof b, "#%06X", e.color & 0xFFFFFF);
                L(std::string("X-WK-COLOR:") + b);
            }
            L("END:VEVENT");
        }
        L("END:VCALENDAR");
        return o;
    }

    // ---- recurrence (RRULE) --------------------------------------------------------------------------------------
    struct Rule
    {
        int freq = 0; // 1 daily, 2 weekly, 3 monthly, 4 yearly; 0 = not supported (only the first occurrence is shown)
        int interval = 1, count = 0, wkst = 1;
        bool untilIsDate = true;
        long long until = 0; // days when untilIsDate, else UTC ms
        bool hasUntil = false;
        std::vector<std::pair<int, int>> byday; // (ordinal, weekday 0 = Sunday)
        std::vector<int> bymonthday, bymonth, bysetpos;
    };

    std::vector<std::string> SplitS(const std::string &s, char c)
    {
        std::vector<std::string> r;
        size_t st = 0;
        for (;;)
        {
            size_t p = s.find(c, st);
            if (p == std::string::npos)
            {
                r.push_back(s.substr(st));
                break;
            }
            r.push_back(s.substr(st, p - st));
            st = p + 1;
        }
        return r;
    }
    static int WeekdayCode(const std::string &s)
    {
        static const char *n[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
        for (int i = 0; i < 7; ++i)
            if (s == n[i])
                return i;
        return -1;
    }

    static Rule ParseRule(const std::wstring &wr)
    {
        Rule r;
        const std::string s = ToUtf8(wr);
        for (const std::string &part : SplitS(s, ';'))
        {
            const size_t eq = part.find('=');
            if (eq == std::string::npos)
                continue;
            const std::string k = Up(part.substr(0, eq)), v = part.substr(eq + 1);
            if (k == "FREQ")
            {
                const std::string f = Up(v);
                r.freq = f == "DAILY" ? 1 : f == "WEEKLY" ? 2
                                        : f == "MONTHLY"  ? 3
                                        : f == "YEARLY"   ? 4
                                                          : 0;
            }
            else if (k == "INTERVAL")
                r.interval = std::max(1, std::min(1000, atoi(v.c_str())));
            else if (k == "COUNT")
                r.count = std::max(0, std::min(100000, atoi(v.c_str())));
            else if (k == "UNTIL")
            {
                bool dateOnly, utc;
                long long days, ms;
                if (ParseDateTime(v, dateOnly, utc, days, ms))
                {
                    r.hasUntil = true;
                    r.untilIsDate = dateOnly;
                    r.until = dateOnly ? days : days * kDayMs + ms; // a floating UNTIL is read as UTC: close enough
                }
            }
            else if (k == "WKST")
            {
                const int w = WeekdayCode(Up(v));
                if (w >= 0)
                    r.wkst = w;
            }
            else if (k == "BYDAY")
            {
                for (const std::string &d : SplitS(v, ','))
                {
                    if (d.size() < 2)
                        continue;
                    const int wd = WeekdayCode(Up(d.substr(d.size() - 2)));
                    if (wd < 0)
                        continue;
                    const std::string o = d.substr(0, d.size() - 2);
                    r.byday.push_back({o.empty() ? 0 : atoi(o.c_str()), wd});
                }
            }
            else if (k == "BYMONTHDAY" || k == "BYMONTH" || k == "BYSETPOS")
            {
                auto &dst = k == "BYMONTHDAY" ? r.bymonthday : k == "BYMONTH" ? r.bymonth
                                                                              : r.bysetpos;
                for (const std::string &d : SplitS(v, ','))
                    if (!d.empty())
                        dst.push_back(atoi(d.c_str()));
            }
        }
        return r;
    }

    static int DaysIn(int y, int m)
    {
        static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : d[m - 1];
    }
    static bool InList(const std::vector<int> &l, int v) { return std::find(l.begin(), l.end(), v) != l.end(); }

    // Days of one month that a MONTHLY / YEARLY rule selects (before BYSETPOS).
    static void MonthDays(const Rule &r, int y, int m, int dtDay, std::vector<long long> &out)
    {
        const int dim = DaysIn(y, m);
        const long long first = td::DaysFromCivil(y, m, 1);
        std::vector<long long> v;
        if (!r.bymonthday.empty())
        {
            for (int md : r.bymonthday)
            {
                const int d = md > 0 ? md : dim + md + 1;
                if (d < 1 || d > dim)
                    continue;
                const long long day = first + d - 1;
                bool ok = true;
                if (!r.byday.empty())
                {
                    ok = false;
                    for (auto &b : r.byday)
                        if (b.second == td::WeekdayFromDays(day))
                            ok = true;
                }
                if (ok)
                    v.push_back(day);
            }
        }
        else if (!r.byday.empty())
        {
            for (auto &b : r.byday)
            {
                std::vector<long long> match;
                for (int d = 1; d <= dim; ++d)
                    if (td::WeekdayFromDays(first + d - 1) == b.second)
                        match.push_back(first + d - 1);
                if (b.first == 0)
                    v.insert(v.end(), match.begin(), match.end());
                else if (b.first > 0 && b.first <= (int)match.size())
                    v.push_back(match[(size_t)b.first - 1]);
                else if (b.first < 0 && -b.first <= (int)match.size())
                    v.push_back(match[match.size() - (size_t)(-b.first)]);
            }
        }
        else if (dtDay <= dim)
            v.push_back(first + dtDay - 1);
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
        out.insert(out.end(), v.begin(), v.end());
    }
    static void ApplySetPos(const Rule &r, std::vector<long long> &v)
    {
        if (r.bysetpos.empty() || v.empty())
            return;
        std::vector<long long> o;
        for (int p : r.bysetpos)
        {
            const int idx = p > 0 ? p - 1 : (int)v.size() + p;
            if (idx >= 0 && idx < (int)v.size())
                o.push_back(v[(size_t)idx]);
        }
        std::sort(o.begin(), o.end());
        o.erase(std::unique(o.begin(), o.end()), o.end());
        v.swap(o);
    }

    struct Occ
    {
        long long s = 0, e = 0;   // stored units
        long long d0 = 0, d1 = 0; // local days touched (inclusive)
    };

    static bool Excluded(const Event &ev, long long s)
    {
        for (long long x : ev.ex)
            if (x == s)
                return true;
        return false;
    }

    // All occurrences of an event that touch the local days [lo, hi). Ordinary events yield at most one.
    static void Occurrences(const Event &ev, long long lo, long long hi, std::vector<Occ> &out, int cap = 4000)
    {
        auto push = [&](long long s, long long e)
        {
            Occ o;
            o.s = s;
            o.e = e;
            SpanDays(ev.allDay, s, e, o.d0, o.d1);
            if (o.d1 >= lo && o.d0 < hi)
                out.push_back(o);
        };
        const long long dur = ev.e - ev.s;
        const Rule r = ev.rrule.empty() ? Rule() : ParseRule(ev.rrule);
        if (r.freq == 0)
        {
            if (!Excluded(ev, ev.s))
                push(ev.s, ev.e);
            for (long long x : ev.rd)
                push(x, x + dur);
            return;
        }
        const bool ad = ev.allDay;
        const long long wall0 = ad ? ev.s * kDayMs : UtcToWall(ev.tz, ev.s);
        const long long day0 = FloorDiv(wall0, kDayMs), tod = wall0 - day0 * kDayMs;
        int y0, m0, d0;
        td::CivilFromDays(day0, y0, m0, d0);
        const long long durDays = ad ? dur : dur / kDayMs + 1;
        const long long wlo = lo - 2 - durDays, whi = hi + 2; // window in the event's own wall days
        int emitted = 0;
        long long lastDay = day0 - 1;
        int guard = 0;
        bool done = false;

        auto emit = [&](long long day) -> bool { // false = the series is over
            if (day <= lastDay)
                return true;
            lastDay = day;
            if (r.hasUntil && r.untilIsDate && day > r.until)
                return false;
            long long s;
            if (ad)
                s = day;
            else
                s = WallToUtc(ev.tz, day * kDayMs + tod);
            if (r.hasUntil && !r.untilIsDate && !ad && s > r.until)
                return false;
            if (r.hasUntil && !r.untilIsDate && ad && day > FloorDiv(r.until, kDayMs)) // all-day series ended by a date-time UNTIL
                return false;
            if (r.count && emitted >= r.count)
                return false;
            ++emitted;
            if (day >= wlo && day < whi && !Excluded(ev, s) && (int)out.size() < cap)
                push(s, ad ? s + dur : s + dur);
            return true;
        };
        // The series' own first start always counts as its first instance.
        if (!emit(day0))
            done = true;

        const long long wk0 = day0 - ((td::WeekdayFromDays(day0) - r.wkst + 7) % 7);
        long long n = 0;
        if (!r.count) // jump close to the window; COUNT needs every period from the start
        {
            if (r.freq == 1)
                n = std::max(0LL, (wlo - day0) / r.interval - 1);
            else if (r.freq == 2)
                n = std::max(0LL, (wlo - wk0) / (7LL * r.interval) - 1);
            else
            {
                int yl, ml, dl;
                td::CivilFromDays(std::max(wlo, day0), yl, ml, dl);
                if (r.freq == 3)
                    n = std::max(0LL, (((long long)yl * 12 + ml) - ((long long)y0 * 12 + m0)) / r.interval - 1);
                else
                    n = std::max(0LL, (long long)(yl - y0) / r.interval - 1);
            }
        }
        for (; !done && guard < 400000; ++n, ++guard)
        {
            std::vector<long long> cand;
            if (r.freq == 1)
            {
                const long long day = day0 + n * r.interval;
                if (day > whi + 1)
                    break;
                bool ok = true;
                int y, m, d;
                td::CivilFromDays(day, y, m, d);
                if (!r.bymonth.empty() && !InList(r.bymonth, m))
                    ok = false;
                if (!r.bymonthday.empty())
                {
                    bool hit = false;
                    for (int md : r.bymonthday)
                        if ((md > 0 ? md : DaysIn(y, m) + md + 1) == d)
                            hit = true;
                    ok = ok && hit;
                }
                if (!r.byday.empty())
                {
                    bool hit = false;
                    for (auto &b : r.byday)
                        if (b.second == td::WeekdayFromDays(day))
                            hit = true;
                    ok = ok && hit;
                }
                if (ok)
                    cand.push_back(day);
            }
            else if (r.freq == 2)
            {
                const long long ws = wk0 + 7LL * r.interval * n;
                if (ws > whi + 1)
                    break;
                std::vector<int> wds;
                if (r.byday.empty())
                    wds.push_back(td::WeekdayFromDays(day0));
                else
                    for (auto &b : r.byday)
                        wds.push_back(b.second);
                for (int wd : wds)
                {
                    const long long day = ws + ((wd - r.wkst + 7) % 7);
                    int y, m, d;
                    td::CivilFromDays(day, y, m, d);
                    if (!r.bymonth.empty() && !InList(r.bymonth, m))
                        continue;
                    cand.push_back(day);
                }
                std::sort(cand.begin(), cand.end());
                cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
                ApplySetPos(r, cand);
            }
            else if (r.freq == 3)
            {
                const long long idx = (long long)y0 * 12 + (m0 - 1) + n * r.interval;
                const int y = (int)(idx / 12), m = (int)(idx % 12) + 1;
                if (y > 9998 || td::DaysFromCivil(y, m, 1) > whi + 1)
                    break;
                if (r.bymonth.empty() || InList(r.bymonth, m))
                {
                    MonthDays(r, y, m, d0, cand);
                    ApplySetPos(r, cand);
                }
            }
            else
            {
                const int y = y0 + (int)(n * r.interval);
                if (y > 9998 || td::DaysFromCivil(y, 1, 1) > whi + 1)
                    break;
                if (r.bymonth.empty() && !r.byday.empty() && r.bymonthday.empty())
                { // weekday positions counted over the whole year
                    const long long first = td::DaysFromCivil(y, 1, 1), len = td::DaysFromCivil(y + 1, 1, 1) - first;
                    for (auto &b : r.byday)
                    {
                        std::vector<long long> match;
                        for (long long k = 0; k < len; ++k)
                            if (td::WeekdayFromDays(first + k) == b.second)
                                match.push_back(first + k);
                        if (b.first == 0)
                            cand.insert(cand.end(), match.begin(), match.end());
                        else if (b.first > 0 && b.first <= (int)match.size())
                            cand.push_back(match[(size_t)b.first - 1]);
                        else if (b.first < 0 && -b.first <= (int)match.size())
                            cand.push_back(match[match.size() - (size_t)(-b.first)]);
                    }
                    std::sort(cand.begin(), cand.end());
                    cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
                }
                else
                {
                    std::vector<int> months;
                    if (!r.bymonth.empty())
                        months = r.bymonth;
                    else if (r.bymonthday.empty())
                        months.push_back(m0);
                    else
                        for (int m = 1; m <= 12; ++m)
                            months.push_back(m);
                    std::sort(months.begin(), months.end());
                    for (int m : months)
                        if (m >= 1 && m <= 12)
                            MonthDays(r, y, m, d0, cand);
                }
                ApplySetPos(r, cand);
            }
            for (long long day : cand)
                if (!emit(day))
                {
                    done = true;
                    break;
                }
        }
        for (long long x : ev.rd)
            push(x, x + dur);
    }

    // ---- JSON (small, strict enough for Google's API) -----------------------------------------------------------

    struct JsonParser
    {
        const std::string &s;
        size_t i = 0;
        int depth = 0;
        explicit JsonParser(const std::string &x) : s(x) {}
        void Ws()
        {
            while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
                ++i;
        }
        static void PutCp(std::string &o, unsigned long c)
        {
            if (c < 0x80)
                o += (char)c;
            else if (c < 0x800)
            {
                o += (char)(0xC0 | (c >> 6));
                o += (char)(0x80 | (c & 0x3F));
            }
            else if (c < 0x10000)
            {
                o += (char)(0xE0 | (c >> 12));
                o += (char)(0x80 | ((c >> 6) & 0x3F));
                o += (char)(0x80 | (c & 0x3F));
            }
            else
            {
                o += (char)(0xF0 | (c >> 18));
                o += (char)(0x80 | ((c >> 12) & 0x3F));
                o += (char)(0x80 | ((c >> 6) & 0x3F));
                o += (char)(0x80 | (c & 0x3F));
            }
        }
        bool Hex4(unsigned long &v)
        {
            if (i + 4 > s.size())
                return false;
            v = 0;
            for (int k = 0; k < 4; ++k)
            {
                const char c = s[i + k];
                int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                     : c >= 'A' && c <= 'F'   ? c - 'A' + 10
                                                                              : -1;
                if (d < 0)
                    return false;
                v = v * 16 + (unsigned long)d;
            }
            i += 4;
            return true;
        }
        bool Str_(std::string &o)
        {
            if (i >= s.size() || s[i] != '"')
                return false;
            ++i;
            while (i < s.size())
            {
                const char c = s[i++];
                if (c == '"')
                    return true;
                if (c != '\\')
                {
                    o += c;
                    continue;
                }
                if (i >= s.size())
                    return false;
                const char e = s[i++];
                switch (e)
                {
                case 'n':
                    o += '\n';
                    break;
                case 't':
                    o += '\t';
                    break;
                case 'r':
                    o += '\r';
                    break;
                case 'b':
                    o += '\b';
                    break;
                case 'f':
                    o += '\f';
                    break;
                case 'u':
                {
                    unsigned long c1;
                    if (!Hex4(c1))
                        return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u')
                    {
                        i += 2;
                        unsigned long c2;
                        if (!Hex4(c2))
                            return false;
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    PutCp(o, c1);
                    break;
                }
                default:
                    o += e;
                }
            }
            return false;
        }
        bool Value(Json &j)
        {
            if (++depth > 64)
                return false;
            struct D
            {
                int &d;
                ~D() { --d; }
            } guard{depth};
            Ws();
            if (i >= s.size())
                return false;
            const char c = s[i];
            if (c == '{')
            {
                ++i;
                j.t = Json::Obj;
                Ws();
                if (i < s.size() && s[i] == '}')
                {
                    ++i;
                    return true;
                }
                for (;;)
                {
                    Ws();
                    std::string k;
                    if (!Str_(k))
                        return false;
                    Ws();
                    if (i >= s.size() || s[i++] != ':')
                        return false;
                    Json v;
                    if (!Value(v))
                        return false;
                    j.o.push_back({std::move(k), std::move(v)});
                    Ws();
                    if (i >= s.size())
                        return false;
                    if (s[i] == ',')
                    {
                        ++i;
                        continue;
                    }
                    if (s[i] == '}')
                    {
                        ++i;
                        return true;
                    }
                    return false;
                }
            }
            if (c == '[')
            {
                ++i;
                j.t = Json::Arr;
                Ws();
                if (i < s.size() && s[i] == ']')
                {
                    ++i;
                    return true;
                }
                for (;;)
                {
                    Json v;
                    if (!Value(v))
                        return false;
                    j.a.push_back(std::move(v));
                    Ws();
                    if (i >= s.size())
                        return false;
                    if (s[i] == ',')
                    {
                        ++i;
                        continue;
                    }
                    if (s[i] == ']')
                    {
                        ++i;
                        return true;
                    }
                    return false;
                }
            }
            if (c == '"')
            {
                j.t = Json::Str;
                return Str_(j.s);
            }
            if (s.compare(i, 4, "true") == 0)
            {
                i += 4;
                j.t = Json::Bool;
                j.b = true;
                return true;
            }
            if (s.compare(i, 5, "false") == 0)
            {
                i += 5;
                j.t = Json::Bool;
                return true;
            }
            if (s.compare(i, 4, "null") == 0)
            {
                i += 4;
                j.t = Json::Null;
                return true;
            }
            size_t st = i;
            while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E'))
                ++i;
            if (st == i)
                return false;
            j.t = Json::Num;
            j.n = atof(s.substr(st, i - st).c_str());
            return true;
        }
    };
    bool ParseJson(const std::string &s, Json &j)
    {
        JsonParser p(s);
        if (!p.Value(j))
            return false;
        p.Ws();
        return true;
    }
    void JsonOut(const Json &j, std::string &o)
    {
        switch (j.t)
        {
        case Json::Null:
            o += "null";
            break;
        case Json::Bool:
            o += j.b ? "true" : "false";
            break;
        case Json::Num:
        {
            char b[40];
            snprintf(b, sizeof b, "%.0f", j.n);
            o += b;
            break;
        }
        case Json::Str:
        {
            o += '"';
            for (unsigned char c : j.s)
            {
                if (c == '"')
                    o += "\\\"";
                else if (c == '\\')
                    o += "\\\\";
                else if (c == '\n')
                    o += "\\n";
                else if (c == '\r')
                    o += "\\r";
                else if (c == '\t')
                    o += "\\t";
                else if (c < 0x20)
                {
                    char b[8];
                    snprintf(b, sizeof b, "\\u%04x", c);
                    o += b;
                }
                else
                    o += (char)c;
            }
            o += '"';
            break;
        }
        case Json::Arr:
        {
            o += '[';
            for (size_t k = 0; k < j.a.size(); ++k)
            {
                if (k)
                    o += ',';
                JsonOut(j.a[k], o);
            }
            o += ']';
            break;
        }
        case Json::Obj:
        {
            o += '{';
            for (size_t k = 0; k < j.o.size(); ++k)
            {
                if (k)
                    o += ',';
                JsonOut(Json::S(j.o[k].first), o);
                o += ':';
                JsonOut(j.o[k].second, o);
            }
            o += '}';
            break;
        }
        }
    }
    std::string JsonStr(const Json &j)
    {
        std::string o;
        JsonOut(j, o);
        return o;
    }

    // ---- SHA-256, base64url (PKCE) -------------------------------------------------------------------------------
    void Sha256(const unsigned char *data, size_t len, unsigned char out[32])
    {
        static const unsigned K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        unsigned h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
        std::vector<unsigned char> m(data, data + len);
        m.push_back(0x80);
        while (m.size() % 64 != 56)
            m.push_back(0);
        const unsigned long long bits = (unsigned long long)len * 8;
        for (int i = 7; i >= 0; --i)
            m.push_back((unsigned char)(bits >> (i * 8)));
        auto rot = [](unsigned x, int n)
        { return (x >> n) | (x << (32 - n)); };
        for (size_t off = 0; off < m.size(); off += 64)
        {
            unsigned w[64];
            for (int i = 0; i < 16; ++i)
                w[i] = ((unsigned)m[off + i * 4] << 24) | ((unsigned)m[off + i * 4 + 1] << 16) | ((unsigned)m[off + i * 4 + 2] << 8) | m[off + i * 4 + 3];
            for (int i = 16; i < 64; ++i)
            {
                const unsigned s0 = rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ (w[i - 15] >> 3);
                const unsigned s1 = rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }
            unsigned a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; ++i)
            {
                const unsigned S1 = rot(e, 6) ^ rot(e, 11) ^ rot(e, 25), ch = (e & f) ^ (~e & g);
                const unsigned t1 = hh + S1 + ch + K[i] + w[i];
                const unsigned S0 = rot(a, 2) ^ rot(a, 13) ^ rot(a, 22), mj = (a & b) ^ (a & c) ^ (b & c);
                const unsigned t2 = S0 + mj;
                hh = g;
                g = f;
                f = e;
                e = d + t1;
                d = c;
                c = b;
                b = a;
                a = t1 + t2;
            }
            h[0] += a;
            h[1] += b;
            h[2] += c;
            h[3] += d;
            h[4] += e;
            h[5] += f;
            h[6] += g;
            h[7] += hh;
        }
        for (int i = 0; i < 8; ++i)
            for (int k = 0; k < 4; ++k)
                out[i * 4 + k] = (unsigned char)(h[i] >> (24 - k * 8));
    }
    std::string Base64Url(const unsigned char *p, size_t n)
    {
        static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        std::string o;
        for (size_t i = 0; i < n; i += 3)
        {
            unsigned v = (unsigned)p[i] << 16 | (i + 1 < n ? (unsigned)p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
            o += t[(v >> 18) & 63];
            o += t[(v >> 12) & 63];
            if (i + 1 < n)
                o += t[(v >> 6) & 63];
            if (i + 2 < n)
                o += t[v & 63];
        }
        return o;
    }
    std::string UrlEnc(const std::string &s)
    {
        std::string o;
        for (unsigned char c : s)
        {
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
                o += (char)c;
            else
            {
                char b[4];
                snprintf(b, sizeof b, "%%%02X", c);
                o += b;
            }
        }
        return o;
    }

    // ---- inflate + ZIP reader (Google Takeout archives) -----------------------------------------------------------
    struct Inflater
    {
        const unsigned char *in;
        size_t inLen, pos = 0;
        unsigned bitBuf = 0;
        int bitCnt = 0;
        std::string *out;
        size_t limit;
        bool err = false;
        struct Huff
        {
            unsigned short count[16], symbol[288];
        };
        int Bits(int n)
        {
            while (bitCnt < n)
            {
                if (pos >= inLen)
                {
                    err = true;
                    return 0;
                }
                bitBuf |= (unsigned)in[pos++] << bitCnt;
                bitCnt += 8;
            }
            const int v = (int)(bitBuf & ((1u << n) - 1));
            bitBuf >>= n;
            bitCnt -= n;
            return v;
        }
        static void Build(Huff &h, const unsigned char *len, int n)
        {
            memset(h.count, 0, sizeof h.count);
            for (int i = 0; i < n; ++i)
                h.count[len[i]]++;
            h.count[0] = 0;
            unsigned short offs[16];
            offs[1] = 0;
            for (int i = 1; i < 15; ++i)
                offs[i + 1] = (unsigned short)(offs[i] + h.count[i]);
            for (int i = 0; i < n; ++i)
                if (len[i])
                    h.symbol[offs[len[i]]++] = (unsigned short)i;
        }
        int Decode(const Huff &h)
        {
            int code = 0, first = 0, index = 0;
            for (int len = 1; len <= 15; ++len)
            {
                code |= Bits(1);
                if (err)
                    return -1;
                const int count = h.count[len];
                if (code - count < first)
                    return h.symbol[index + (code - first)];
                index += count;
                first += count;
                first <<= 1;
                code <<= 1;
            }
            err = true;
            return -1;
        }
        bool Codes(const Huff &lit, const Huff &dist)
        {
            static const unsigned short lbase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
            static const unsigned short lext[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
            static const unsigned short dbase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
            static const unsigned short dext[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
            for (;;)
            {
                int sym = Decode(lit);
                if (err || sym < 0)
                    return false;
                if (sym < 256)
                    out->push_back((char)sym);
                else if (sym == 256)
                    return true;
                else
                {
                    sym -= 257;
                    if (sym >= 29)
                        return false;
                    const int len = lbase[sym] + Bits(lext[sym]);
                    const int ds = Decode(dist);
                    if (err || ds < 0 || ds >= 30)
                        return false;
                    const size_t d = (size_t)dbase[ds] + (size_t)Bits(dext[ds]);
                    if (err || d > out->size())
                        return false;
                    for (int k = 0; k < len; ++k)
                        out->push_back((*out)[out->size() - d]);
                }
                if (out->size() > limit)
                    return false;
            }
        }
        bool Run()
        {
            for (;;)
            {
                const int last = Bits(1), type = Bits(2);
                if (err)
                    return false;
                if (type == 0)
                {
                    bitBuf = 0;
                    bitCnt = 0;
                    if (pos + 4 > inLen)
                        return false;
                    const unsigned len = in[pos] | (in[pos + 1] << 8), nlen = in[pos + 2] | (in[pos + 3] << 8);
                    pos += 4;
                    if ((len ^ 0xFFFF) != nlen || pos + len > inLen)
                        return false;
                    out->append((const char *)in + pos, len);
                    pos += len;
                }
                else if (type == 1)
                {
                    static Huff lit, dist;
                    static bool init = false;
                    if (!init)
                    {
                        unsigned char l[288];
                        int i = 0;
                        for (; i < 144; ++i)
                            l[i] = 8;
                        for (; i < 256; ++i)
                            l[i] = 9;
                        for (; i < 280; ++i)
                            l[i] = 7;
                        for (; i < 288; ++i)
                            l[i] = 8;
                        Build(lit, l, 288);
                        unsigned char d[30];
                        for (i = 0; i < 30; ++i)
                            d[i] = 5;
                        Build(dist, d, 30);
                        init = true;
                    }
                    if (!Codes(lit, dist))
                        return false;
                }
                else if (type == 2)
                {
                    const int nlen = Bits(5) + 257, ndist = Bits(5) + 1, ncode = Bits(4) + 4;
                    if (err || nlen > 286 || ndist > 30)
                        return false;
                    static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                    unsigned char lengths[320] = {};
                    for (int i = 0; i < ncode; ++i)
                        lengths[order[i]] = (unsigned char)Bits(3);
                    Huff lencode;
                    Build(lencode, lengths, 19);
                    int idx = 0;
                    unsigned char ll[320] = {};
                    while (idx < nlen + ndist)
                    {
                        int sym = Decode(lencode);
                        if (err || sym < 0)
                            return false;
                        if (sym < 16)
                            ll[idx++] = (unsigned char)sym;
                        else
                        {
                            int len = 0, rep;
                            if (sym == 16)
                            {
                                if (idx == 0)
                                    return false;
                                len = ll[idx - 1];
                                rep = 3 + Bits(2);
                            }
                            else if (sym == 17)
                                rep = 3 + Bits(3);
                            else
                                rep = 11 + Bits(7);
                            if (idx + rep > nlen + ndist)
                                return false;
                            while (rep--)
                                ll[idx++] = (unsigned char)len;
                        }
                    }
                    Huff lit, dist;
                    Build(lit, ll, nlen);
                    Build(dist, ll + nlen, ndist);
                    if (!Codes(lit, dist))
                        return false;
                }
                else
                    return false;
                if (last)
                    return !err;
            }
        }
    };
    static bool InflateRaw(const unsigned char *p, size_t n, std::string &out, size_t limit)
    {
        Inflater f;
        f.in = p;
        f.inLen = n;
        f.out = &out;
        f.limit = limit;
        return f.Run();
    }

    static unsigned U16(const unsigned char *p) { return p[0] | (p[1] << 8); }
    static unsigned U32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

    struct ZipEntry
    {
        std::string name;
        unsigned method = 0;
        unsigned long long csize = 0, usize = 0, offset = 0;
    };
    // off + len can wrap around for 64-bit values read from the file, so the range is checked without adding.
    static bool InRange(unsigned long long off, unsigned long long len, size_t size)
    {
        return off <= size && len <= size - off;
    }
    // Reads the central directory. false = not a (supported) ZIP file.
    static bool ZipList(const std::string &z, std::vector<ZipEntry> &out)
    {
        out.clear();
        const unsigned char *d = (const unsigned char *)z.data();
        if (z.size() < 22)
            return false;
        long long eocd = -1;
        for (long long i = (long long)z.size() - 22; i >= 0 && i >= (long long)z.size() - 22 - 65535; --i)
            if (U32(d + i) == 0x06054b50)
            {
                eocd = i;
                break;
            }
        if (eocd < 0)
            return false;
        unsigned long long total = U16(d + eocd + 10), cdSize = U32(d + eocd + 12), cdOff = U32(d + eocd + 16);
        if (total == 0xFFFF || cdOff == 0xFFFFFFFFu || cdSize == 0xFFFFFFFFu) // ZIP64
        {
            if (eocd < 20 || U32(d + eocd - 20) != 0x07064b50)
                return false;
            unsigned long long z64 = (unsigned long long)U32(d + eocd - 20 + 8) | ((unsigned long long)U32(d + eocd - 20 + 12) << 32);
            if (!InRange(z64, 56, z.size()) || U32(d + z64) != 0x06064b50)
                return false;
            total = (unsigned long long)U32(d + z64 + 32) | ((unsigned long long)U32(d + z64 + 36) << 32);
            cdSize = (unsigned long long)U32(d + z64 + 40) | ((unsigned long long)U32(d + z64 + 44) << 32);
            cdOff = (unsigned long long)U32(d + z64 + 48) | ((unsigned long long)U32(d + z64 + 52) << 32);
        }
        unsigned long long p = cdOff;
        for (unsigned long long k = 0; k < total; ++k)
        {
            if (!InRange(p, 46, z.size()) || U32(d + p) != 0x02014b50)
                return false;
            ZipEntry e;
            e.method = U16(d + p + 10);
            e.csize = U32(d + p + 20);
            e.usize = U32(d + p + 24);
            const unsigned nl = U16(d + p + 28), xl = U16(d + p + 30), cl = U16(d + p + 32);
            e.offset = U32(d + p + 42);
            if (!InRange(p, 46ull + nl + xl + cl, z.size()))
                return false;
            e.name.assign((const char *)d + p + 46, nl);
            // ZIP64 extra field
            const unsigned char *x = d + p + 46 + nl;
            for (unsigned xo = 0; xo + 4 <= xl;)
            {
                const unsigned id = U16(x + xo), sz = U16(x + xo + 2);
                if (id == 1)
                {
                    unsigned o = xo + 4;
                    auto rd8 = [&](unsigned long long &v)
                    {
                        if (o + 8 <= xo + 4 + sz && o + 8 <= xl)
                        {
                            v = (unsigned long long)U32(x + o) | ((unsigned long long)U32(x + o + 4) << 32);
                            o += 8;
                        }
                    };
                    if (e.usize == 0xFFFFFFFFu)
                        rd8(e.usize);
                    if (e.csize == 0xFFFFFFFFu)
                        rd8(e.csize);
                    if (e.offset == 0xFFFFFFFFu)
                        rd8(e.offset);
                }
                xo += 4 + sz;
            }
            out.push_back(std::move(e));
            p += 46 + nl + xl + cl;
        }
        return true;
    }
    static bool ZipRead(const std::string &z, const ZipEntry &e, std::string &out, size_t limit)
    {
        const unsigned char *d = (const unsigned char *)z.data();
        out.clear();
        if (!InRange(e.offset, 30, z.size()) || U32(d + e.offset) != 0x04034b50)
            return false;
        const unsigned long long start = e.offset + 30 + U16(d + e.offset + 26) + U16(d + e.offset + 28);
        if (!InRange(start, e.csize, z.size()) || e.usize > limit || (e.method == 0 && e.csize > limit))
            return false;
        if (e.method == 0)
        {
            out.assign((const char *)d + start, (size_t)e.csize);
            return true;
        }
        if (e.method == 8)
            return InflateRaw(d + start, (size_t)e.csize, out, limit);
        return false;
    }

    // ---- store: calendars + events of one mode, persistence, local rules, import merge -----------------------------
    static const wchar_t *const kDefaultName = L"TrayNest (default)";
    // Google's eleven event colours (colorId 1..11) in the order of kPalette[0..10] -> colorId
    const int kGoogleColorId[11] = {11, 4, 6, 5, 2, 10, 7, 9, 1, 3, 8};


    static void EnsureDefault(Store &st)
    {
        Calendar *d = st.FindCal(kDefaultId);
        if (!d)
        {
            Calendar c;
            c.id = kDefaultId;
            c.color = 0x3B82F6;
            st.cals.insert(st.cals.begin(), c);
            d = &st.cals.front();
        }
        d->name = kDefaultName; // can never be renamed
        d->imported = false;
        d->srcKind.clear();
        d->srcUrl.clear();
        const Calendar *l = st.FindCal(st.lastCal);
        if (!l || l->imported)
            st.lastCal = kDefaultId;
    }
    // Where a new event goes: the last-used regular calendar, else TrayNest (default). Never an imported one.
    std::wstring DefaultDestination(const Store &st)
    {
        const Calendar *c = st.FindCal(st.lastCal);
        return c && !c->imported ? c->id : std::wstring(kDefaultId);
    }

    static std::wstring CleanName(std::wstring n)
    {
        n = TrimW(n);
        for (auto &c : n)
            if (c == L'\t' || c == L'\r' || c == L'\n')
                c = L' ';
        if (n.size() > 60)
            n.resize(60);
        return n;
    }
    // Returns an error text, or empty on success.
    static std::wstring AddLocalCalendar(Store &st, const std::wstring &name0, int color, std::wstring *newId = nullptr)
    {
        const std::wstring name = CleanName(name0);
        if (name.empty())
            return L"Enter a name for the calendar.";
        if (EqNoCaseW(name, kDefaultName))
            return L"That name is reserved for the default calendar.";
        for (auto &c : st.cals)
            if (!c.imported && EqNoCaseW(c.name, name))
                return L"A calendar with that name already exists.";
        Calendar c;
        c.id = st.NewCalId();
        c.name = name;
        c.color = color;
        if (newId)
            *newId = c.id;
        st.cals.push_back(c);
        return L"";
    }
    static std::wstring RenameLocalCalendar(Store &st, const std::wstring &id, const std::wstring &name0)
    {
        Calendar *c = st.FindCal(id);
        if (!c)
            return L"Calendar not found.";
        if (id == kDefaultId)
            return L"The default calendar cannot be renamed.";
        const std::wstring name = CleanName(name0);
        if (name.empty())
            return L"Enter a name for the calendar.";
        if (EqNoCaseW(name, kDefaultName))
            return L"That name is reserved for the default calendar.";
        for (auto &o : st.cals)
            if (&o != c && !o.imported && !c->imported && EqNoCaseW(o.name, name))
                return L"A calendar with that name already exists.";
        c->name = name;
        return L"";
    }
    static std::wstring DeleteLocalCalendar(Store &st, const std::wstring &id)
    {
        if (id == kDefaultId)
            return L"The default calendar cannot be deleted.";
        auto it = std::find_if(st.cals.begin(), st.cals.end(), [&](const Calendar &c)
                               { return c.id == id; });
        if (it == st.cals.end())
            return L"Calendar not found.";
        st.cals.erase(it);
        st.evs.erase(std::remove_if(st.evs.begin(), st.evs.end(), [&](const Event &e)
                                    { return e.cal == id; }),
                     st.evs.end());
        if (st.lastCal == id)
            st.lastCal = kDefaultId;
        return L"";
    }
    static int ClearLocalCalendar(Store &st, const std::wstring &id)
    {
        const size_t before = st.evs.size();
        st.evs.erase(std::remove_if(st.evs.begin(), st.evs.end(), [&](const Event &e)
                                    { return e.cal == id; }),
                     st.evs.end());
        return (int)(before - st.evs.size());
    }

    // ---- import merge --------------------------------------------------------------------------------------------------
    struct MergeReport
    {
        int added = 0, updated = 0, unchanged = 0, keptEdited = 0, removed = 0, skipped = 0;
        bool createdCalendar = false, removalSkipped = false;
        std::wstring calName, calId;
    };
    static bool SameContent(const Event &a, const Event &b)
    {
        return a.title == b.title && a.desc == b.desc && a.loc == b.loc && a.allDay == b.allDay && a.s == b.s && a.e == b.e && a.rrule == b.rrule && a.ex == b.ex && a.rd == b.rd && a.color == b.color && a.tz == b.tz;
    }
    // Finds the imported calendar a source belongs to. A URL is its own identity; otherwise the events' UIDs decide
    // (never the file name or the calendar name, so a renamed file is still recognised and two different calendars
    // with the same name are not merged).
    static Calendar *FindImportTarget(Store &st, const IcsResult &r, const std::wstring &srcKind, const std::wstring &url, const std::wstring &fallbackName)
    {
        if (!url.empty())
            for (auto &c : st.cals)
                if (c.imported && c.srcUrl == url)
                    return &c;
        std::map<std::wstring, int> incoming;
        for (auto &e : r.evs)
            incoming[EventKey(e)] = 1;
        Calendar *best = nullptr;
        double bestRatio = 0;
        for (auto &c : st.cals)
        {
            if (!c.imported)
                continue;
            if (!url.empty() && !c.srcUrl.empty() && c.srcUrl != url)
                continue; // a different subscription address is a different calendar
            int shared = 0, have = 0;
            for (auto &e : st.evs)
                if (e.cal == c.id)
                {
                    ++have;
                    if (incoming.count(EventKey(e)))
                        ++shared;
                }
            if (incoming.empty())
            {
                if (have == 0 && c.name == (r.calName.empty() ? fallbackName : r.calName) && c.srcKind == srcKind && !best)
                    best = &c;
                continue;
            }
            if (shared == 0)
                continue;
            const double ratio = (double)shared / (double)incoming.size();
            const double back = have ? (double)shared / (double)have : 0;
            // Both sides must overlap: a small calendar that merely shares one invited event with a big one is a different calendar.
            if (std::min(ratio, back) >= 0.5 && ratio + back > bestRatio)
            {
                bestRatio = ratio + back;
                best = &c;
            }
        }
        return best;
    }

    static MergeReport MergeImport(Store &st, const IcsResult &r, const std::wstring &srcKind, const std::wstring &url, const std::wstring &fallbackName, long long nowMs)
    {
        MergeReport rep;
        rep.skipped = r.skipped;
        Calendar *c = FindImportTarget(st, r, srcKind, url, fallbackName);
        if (!c)
        {
            Calendar nc;
            nc.id = st.NewCalId();
            nc.name = CleanName(r.calName.empty() ? fallbackName : r.calName);
            if (nc.name.empty())
                nc.name = L"Imported calendar";
            nc.color = r.calColor >= 0 ? r.calColor : kPalette[(st.cals.size() + 6) % 11];
            nc.imported = true;
            st.cals.push_back(nc);
            c = &st.cals.back();
            rep.createdCalendar = true;
        }
        c->srcKind = srcKind;
        if (!url.empty())
            c->srcUrl = url;
        c->lastImport = nowMs;
        const std::wstring cid = c->id;
        rep.calId = cid;
        rep.calName = c->name;
        std::map<std::wstring, size_t> existing;
        for (size_t i = 0; i < st.evs.size(); ++i)
            if (st.evs[i].cal == cid)
                existing[EventKey(st.evs[i])] = i;
        std::map<std::wstring, bool> seen;
        std::vector<Event> add;
        for (const Event &in : r.evs)
        {
            const std::wstring k = EventKey(in);
            if (seen.count(k))
                continue; // the same UID twice in one file
            seen[k] = true;
            auto it = existing.find(k);
            if (it == existing.end())
            {
                Event e = in;
                e.cal = cid;
                e.id = st.NewEventId();
                e.edited = false;
                add.push_back(std::move(e));
                ++rep.added;
                continue;
            }
            Event &ex = st.evs[it->second];
            if (ex.edited)
                ++rep.keptEdited;
            else if (SameContent(ex, in))
                ++rep.unchanged;
            else
            {
                const std::wstring keepId = ex.id;
                ex = in;
                ex.id = keepId;
                ex.cal = cid;
                ex.edited = false;
                ++rep.updated;
            }
        }
        // Events that disappeared at the source are only removed when the source was read completely and is not empty:
        // a cut-off download, unreadable entries or an empty answer must never wipe what was imported before.
        rep.removalSkipped = !(r.complete && r.skipped == 0 && !r.evs.empty());
        if (!rep.removalSkipped)
        {
            std::vector<Event> keep;
            for (auto &e : st.evs)
            {
                if (e.cal == cid && !e.edited && !seen.count(EventKey(e)))
                {
                    ++rep.removed;
                    continue;
                }
                keep.push_back(std::move(e));
            }
            st.evs.swap(keep);
        }
        for (auto &e : add)
            st.evs.push_back(std::move(e));
        return rep;
    }

    // ---- serialization (line based, tab separated, escaped) ---------------------------------------------------------------
    std::string Esc8(const std::wstring &w)
    {
        const std::string s = ToUtf8(w);
        std::string o;
        o.reserve(s.size());
        for (char c : s)
        {
            if (c == '\\')
                o += "\\\\";
            else if (c == '\t')
                o += "\\t";
            else if (c == '\n')
                o += "\\n";
            else if (c == '\r')
                o += "\\r";
            else
                o += c;
        }
        return o;
    }
    std::wstring Unesc8(const std::string &s)
    {
        std::string o;
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '\\' && i + 1 < s.size())
            {
                const char n = s[++i];
                o += n == 't' ? '\t' : n == 'n' ? '\n'
                                   : n == 'r'   ? '\r'
                                                : n;
            }
            else
                o += s[i];
        }
        return FromUtf8(o);
    }
    std::string JoinLL(const std::vector<long long> &v)
    {
        std::string o;
        for (size_t i = 0; i < v.size(); ++i)
        {
            if (i)
                o += ',';
            o += std::to_string(v[i]);
        }
        return o;
    }
    std::vector<long long> SplitLL(const std::string &s)
    {
        std::vector<long long> v;
        for (auto &p : SplitS(s, ','))
            if (!p.empty())
                v.push_back(atoll(p.c_str()));
        return v;
    }

    static std::string SerializeStore(const Store &st, const char *magic)
    {
        std::string o = std::string(magic) + " 1\n";
        o += "M\t" + std::to_string(st.nextId) + "\t" + Esc8(st.lastCal) + "\n";
        for (const Calendar &c : st.cals)
            o += "C\t" + Esc8(c.id) + "\t" + Esc8(c.name) + "\t" + std::to_string(c.color) + "\t" + (c.visible ? "1" : "0") + "\t" + (c.imported ? "1" : "0") + "\t" + Esc8(c.srcKind) + "\t" + Esc8(c.srcUrl) + "\t" + std::to_string(c.lastImport) + "\t" + Esc8(c.acct) + "\t" + Esc8(c.gid) + "\t" + Esc8(c.role) + "\t" + (c.primary ? "1" : "0") + "\t" + std::to_string(c.repeatDefault) + "\n";
        for (const Event &e : st.evs)
            o += "E\t" + Esc8(e.id) + "\t" + Esc8(e.cal) + "\t" + Esc8(e.uid) + "\t" + Esc8(e.rid) + "\t" + Esc8(e.title) + "\t" + Esc8(e.desc) + "\t" + Esc8(e.loc) + "\t" + Esc8(e.tz) + "\t" + (e.allDay ? "1" : "0") + "\t" + std::to_string(e.s) + "\t" + std::to_string(e.e) + "\t" + std::to_string(e.color) + "\t" + (e.edited ? "1" : "0") + "\t" + Esc8(e.rrule) + "\t" + JoinLL(e.ex) + "\t" + JoinLL(e.rd) + "\t" + (e.readOnly ? "1" : "0") + "\t" + Esc8(e.etag) + "\n";
        return o;
    }
    // Bad lines are skipped, never fatal. Returns false only when the header is missing.
    static bool ParseStore(const std::string &data, Store &st, const char *magic, int *badLines = nullptr)
    {
        st = Store();
        size_t i = 0;
        bool header = false;
        int bad = 0;
        while (i < data.size())
        {
            size_t e = data.find('\n', i);
            if (e == std::string::npos)
                e = data.size();
            const std::string line = data.substr(i, e - i);
            i = e + 1;
            if (line.empty())
                continue;
            if (!header)
            {
                if (line.compare(0, strlen(magic), magic) != 0)
                    return false;
                header = true;
                continue;
            }
            const std::vector<std::string> f = SplitS(line, '\t');
            auto F = [&](size_t k) -> std::string
            { return k < f.size() ? f[k] : std::string(); };
            if (f[0] == "M" && f.size() >= 2)
            {
                st.nextId = std::max(1LL, atoll(F(1).c_str()));
                st.lastCal = Unesc8(F(2));
            }
            else if (f[0] == "C" && f.size() >= 5)
            {
                Calendar c;
                c.id = Unesc8(F(1));
                c.name = Unesc8(F(2));
                c.color = atoi(F(3).c_str());
                c.visible = F(4) != "0";
                c.imported = F(5) == "1";
                c.srcKind = Unesc8(F(6));
                c.srcUrl = Unesc8(F(7));
                c.lastImport = atoll(F(8).c_str());
                c.acct = Unesc8(F(9));
                c.gid = Unesc8(F(10));
                c.role = Unesc8(F(11));
                c.primary = F(12) == "1";
                c.repeatDefault = atoi(F(13).c_str()) == 4 ? 4 : 0; // (older files have no such field)
                if (c.id.empty())
                    ++bad;
                else
                    st.cals.push_back(std::move(c));
            }
            else if (f[0] == "E" && f.size() >= 13)
            {
                Event ev;
                ev.id = Unesc8(F(1));
                ev.cal = Unesc8(F(2));
                ev.uid = Unesc8(F(3));
                ev.rid = Unesc8(F(4));
                ev.title = Unesc8(F(5));
                ev.desc = Unesc8(F(6));
                ev.loc = Unesc8(F(7));
                ev.tz = Unesc8(F(8));
                ev.allDay = F(9) == "1";
                ev.s = atoll(F(10).c_str());
                ev.e = atoll(F(11).c_str());
                ev.color = atoi(F(12).c_str());
                ev.edited = F(13) == "1";
                ev.rrule = Unesc8(F(14));
                ev.ex = SplitLL(F(15));
                ev.rd = SplitLL(F(16));
                ev.readOnly = F(17) == "1";
                ev.etag = Unesc8(F(18));
                if (ev.id.empty() || ev.cal.empty())
                    ++bad;
                else
                    st.evs.push_back(std::move(ev));
            }
            else
                ++bad;
        }
        if (badLines)
            *badLines = bad;
        // events whose calendar is gone cannot be shown; they stay out of the store but the file is only rewritten on a real change
        return header;
    }

    // ============================ Windows layer ============================
    // Shared state. g_mu guards every store; heavy work (network, parsing) happens outside it.
    std::recursive_mutex g_mu;
    Store g_local, g_google, g_caldav, g_outlook;
    std::atomic<int> g_providerMask{0x0F}; // bit per source shown in the merged calendar (Local, Google, CalDAV, Outlook)
    static std::atomic<int> g_wakeProviders{0}; // provider bits that asked for a sync
    std::atomic<bool> g_forcePull{false};
    std::atomic<bool> g_syncing{false}; // a provider sync is running (drives the spinning sync button)
    std::atomic<unsigned> g_version{1}; // bumped by every change to what the calendar shows
    std::atomic<bool> g_stop{false};    // the mod is unloading: every wait and request must end
    std::atomic<int> g_modal{0};        // a file dialog is open: the panel must not hide itself
    HANDLE g_wake = nullptr;                   // wakes the calendar sync worker
    static std::wstring g_msg;                 // last import / sync message (shown in Calendar settings)
    static std::wstring g_busy;                // what a running job is doing ("" = idle)
    static std::mutex g_msgMu;

    void SetMsg(const std::wstring &m)
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        g_msg = m;
    }
    std::wstring GetMsg()
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        return g_msg;
    }
    void SetBusy(const std::wstring &m)
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        g_busy = m;
    }
    std::wstring GetBusy()
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        return g_busy;
    }
    void Changed() // asks the panel to repaint (safe from any thread)
    {
        HWND h = ui::g_panelWnd.load();
        if (h)
            PostMessageW(h, ui::WM_UI_CALCHANGED, 0, 0);
    }

    static Store &StoreForProvider(int provider)
    {
        switch (provider)
        {
        case kModeGoogle: return g_google;
        case kModeCaldav: return g_caldav;
        case kModeOutlook: return g_outlook;
        default: return g_local;
        }
    }
    const wchar_t *ProviderName(int mode)
    {
        switch (mode)
        {
        case kModeGoogle: return L"Google";
        case kModeCaldav: return L"CalDAV";
        case kModeOutlook: return L"Outlook";
        default: return L"Local";
        }
    }
    bool ProviderShown(int provider)
    {
        if (provider < kModeLocal || provider > kModeOutlook)
            return false;
        return (g_providerMask.load() & (1 << provider)) != 0;
    }
    void SetProviderShown(int provider, bool on)
    {
        if (provider < kModeLocal || provider > kModeOutlook)
            return;
        const int bit = 1 << provider;
        int m = g_providerMask.load();
        m = on ? (m | bit) : (m & ~bit);
        g_providerMask = m;
        Wh_SetIntValue(L"calProviders", m);
        ++g_version;
        if (on && provider != kModeLocal)
            ProviderWake(provider);
        Changed();
    }
    int ProviderMask() { return g_providerMask.load(); }

    // ---- files --------------------------------------------------------------------------------------------------------
    // System DLLs are loaded from System32 only (no search through the application directory or PATH).
    HMODULE LoadSys32(const wchar_t *name)
    {
        return LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    // The calendar files live in the mod's own storage folder (Windhawk removes it with the mod), in a subfolder named by
    // the user's SID with owner-only access: that storage folder is shared by every Windows user of the PC.
    std::wstring DataDir()
    {
        static std::mutex mu; // first use can come from the UI thread and the sync thread at once
        std::lock_guard<std::mutex> lk(mu);
        static std::wstring dir;
        if (!dir.empty())
            return dir;
        wchar_t b[MAX_PATH] = {};
        if (!Wh_GetModStoragePath(b, ARRAYSIZE(b)) || !b[0] || usr::UserSid().empty())
            return dir;
        CreateDirectoryW(b, nullptr); // (already there in most cases)
        const std::wstring p = std::wstring(b) + L"\\" + usr::UserSid();
        usr::OwnerOnly acl(true);
        if (!acl.Get())
            return dir; // without the owner-only access nothing is stored
        CreateDirectoryW(p.c_str(), acl.Get());
        const DWORD at = GetFileAttributesW(p.c_str());
        if (at == INVALID_FILE_ATTRIBUTES || !(at & FILE_ATTRIBUTE_DIRECTORY))
            return dir;
        // Also secure an already-existing SID directory; if its DACL cannot be restricted, fail closed.
        if (!SetFileSecurityW(p.c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, acl.sd))
            return dir;
        dir = p;
        return dir;
    }
    bool ReadFileAll(const std::wstring &path, std::string &out, size_t limit)
    {
        out.clear();
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER sz{};
        bool ok = GetFileSizeEx(h, &sz) && (unsigned long long)sz.QuadPart <= limit;
        if (ok)
        {
            out.resize((size_t)sz.QuadPart);
            size_t got = 0;
            while (got < out.size())
            {
                DWORD n = 0;
                if (!ReadFile(h, &out[got], (DWORD)std::min<size_t>(out.size() - got, 1u << 24), &n, nullptr) || n == 0)
                    break;
                got += n;
            }
            ok = got == out.size();
        }
        CloseHandle(h);
        if (!ok)
            out.clear();
        return ok;
    }
    // Crash-safe replace: temp file, flush, keep the previous version as .bak, then swap in.
    bool WriteFileAtomic(const std::wstring &path, const std::string &data, bool keepBak)
    {
        const std::wstring tmp = path + L".tmp";
        HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        bool ok = true;
        size_t put = 0;
        while (put < data.size() && ok)
        {
            DWORD n = 0;
            ok = WriteFile(h, data.data() + put, (DWORD)std::min<size_t>(data.size() - put, 1u << 24), &n, nullptr) && n > 0;
            put += n;
        }
        ok = ok && FlushFileBuffers(h);
        CloseHandle(h);
        if (!ok)
        {
            DeleteFileW(tmp.c_str());
            return false;
        }
        if (keepBak && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
            CopyFileW(path.c_str(), (path + L".bak").c_str(), FALSE);
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(tmp.c_str());
            return false;
        }
        return true;
    }

    // ---- time zones: named zones through the ICU that ships with Windows 10/11; the PC's own zone through Win32 ---------
    static long long LocalOffsetImpl(long long utcMs)
    {
        const long long lo = -11644473600000LL + kDayMs * 2, hi = 253370764800000LL; // years 1601 .. 9999
        const long long u = std::min(hi, std::max(lo, utcMs));
        const SYSTEMTIME l = td::WallToLocal(u);
        const long long local = td::DaysFromCivil(l.wYear, l.wMonth, l.wDay) * kDayMs + ((l.wHour * 60LL + l.wMinute) * 60LL + l.wSecond) * 1000LL + l.wMilliseconds;
        return local - u;
    }
    struct Icu
    {
        void *(__cdecl *open)(const char16_t *, int, const char *, int, int *) = nullptr;
        void(__cdecl *setMillis)(void *, double, int *) = nullptr;
        int(__cdecl *get)(const void *, int, int *) = nullptr;
        int(__cdecl *tzId)(const void *, char16_t *, int, int *) = nullptr;
        void(__cdecl *close)(void *) = nullptr;
        bool ok = false;
    };
    struct ZoneIcu // ICU of Windows 10/11, loaded on first use and given back in ZoneShutdown
    {
        std::mutex mu;
        Icu icu;
        HMODULE mod = nullptr;
        bool tried = false, closed = false;
        std::map<std::wstring, void *> cache;
        std::map<std::wstring, bool> bad;
    };
    static ZoneIcu &ZI()
    {
        static ZoneIcu z;
        return z;
    }
    static bool ZoneOffsetImpl(const std::wstring &tz, long long utcMs, long long &off)
    {
        ZoneIcu &z = ZI();
        std::lock_guard<std::mutex> l(z.mu);
        if (z.closed)
            return false;
        Icu &icu = z.icu;
        auto &cache = z.cache;
        auto &bad = z.bad;
        if (!z.tried)
        {
            z.tried = true;
            HMODULE m = LoadSys32(L"icu.dll");
            z.mod = m;
            if (m)
            {
                icu.open = (decltype(icu.open))GetProcAddress(m, "ucal_open");
                icu.setMillis = (decltype(icu.setMillis))GetProcAddress(m, "ucal_setMillis");
                icu.get = (decltype(icu.get))GetProcAddress(m, "ucal_get");
                icu.tzId = (decltype(icu.tzId))GetProcAddress(m, "ucal_getTimeZoneID");
                icu.close = (decltype(icu.close))GetProcAddress(m, "ucal_close");
                icu.ok = icu.open && icu.setMillis && icu.get && icu.tzId;
            }
        }
        if (!icu.ok || bad.count(tz))
            return false;
        auto it = cache.find(tz);
        void *c = it != cache.end() ? it->second : nullptr;
        if (!c)
        {
            std::u16string z(tz.begin(), tz.end());
            int st = 0;
            c = icu.open(z.c_str(), (int)z.size(), "en_US", 1 /*UCAL_GREGORIAN*/, &st);
            if (c && st <= 0)
            {
                char16_t id[64] = {};
                int s2 = 0;
                icu.tzId(c, id, 63, &s2);
                if (std::u16string(id) == u"Etc/Unknown" && tz != L"Etc/Unknown")
                {
                    if (icu.close)
                        icu.close(c);
                    c = nullptr;
                }
            }
            else
                c = nullptr;
            if (!c)
            {
                bad[tz] = true;
                return false;
            }
            cache[tz] = c;
        }
        int st = 0;
        icu.setMillis(c, (double)utcMs, &st);
        const int zo = icu.get(c, 15, &st), dst = icu.get(c, 16, &st);
        if (st > 0)
            return false;
        off = (long long)zo + dst;
        return true;
    }
    // Closes the cached ICU calendars and gives icu.dll back. Later lookups simply fail (floating time).
    static void ZoneShutdown()
    {
        ZoneIcu &z = ZI();
        std::lock_guard<std::mutex> l(z.mu);
        z.closed = true;
        if (z.icu.close)
            for (auto &kv : z.cache)
                if (kv.second)
                    z.icu.close(kv.second);
        z.cache.clear();
        z.bad.clear();
        z.icu = Icu();
        if (z.mod)
        {
            FreeLibrary(z.mod);
            z.mod = nullptr;
        }
    }
    static void InstallTimeHooks()
    {
        g_localOffset = LocalOffsetImpl;
        g_zoneOffset = ZoneOffsetImpl;
    }

    // ---- secrets (DPAPI, current user) and randomness -----------------------------------------------------------------
    static HMODULE g_crypt32 = nullptr;
    static std::mutex g_cryptMu;
    static HMODULE Crypt32()
    {
        std::lock_guard<std::mutex> l(g_cryptMu);
        if (!g_crypt32)
            g_crypt32 = LoadSys32(L"crypt32.dll");
        return g_crypt32;
    }
    static void FreeCrypt32()
    {
        std::lock_guard<std::mutex> l(g_cryptMu);
        if (g_crypt32)
        {
            FreeLibrary(g_crypt32);
            g_crypt32 = nullptr;
        }
    }
    struct WkBlob
    {
        DWORD cb;
        BYTE *pb;
    };
    std::string Protect(const std::string &plain, bool protect)
    {
        HMODULE lib = Crypt32();
        using F1 = BOOL(WINAPI *)(WkBlob *, LPCWSTR, WkBlob *, PVOID, PVOID, DWORD, WkBlob *);
        using F2 = BOOL(WINAPI *)(WkBlob *, LPWSTR *, WkBlob *, PVOID, PVOID, DWORD, WkBlob *);
        if (!lib)
            return std::string();
        static unsigned char ent[] = "WinKlok.Google.v1";
        WkBlob in{(DWORD)plain.size(), (BYTE *)plain.data()}, entropy{(DWORD)(sizeof(ent) - 1), ent}, out{0, nullptr};
        BOOL ok;
        if (protect)
        {
            auto f = (F1)GetProcAddress(lib, "CryptProtectData");
            ok = f && f(&in, L"TrayNest", &entropy, nullptr, nullptr, 1 /*UI forbidden*/, &out);
        }
        else
        {
            auto f = (F2)GetProcAddress(lib, "CryptUnprotectData");
            ok = f && f(&in, nullptr, &entropy, nullptr, nullptr, 1, &out);
        }
        if (!ok || !out.pb)
            return std::string();
        std::string r((const char *)out.pb, out.cb);
        LocalFree(out.pb);
        return r;
    }
    std::string SealHex(const std::string &s)
    {
        const std::string b = Protect(s, true);
        return HexOf((const unsigned char *)b.data(), b.size());
    }
    std::string UnsealHex(const std::string &hex)
    {
        std::vector<unsigned char> b;
        if (!UnhexTo(hex, b) || b.empty())
            return std::string();
        return Protect(std::string((const char *)b.data(), b.size()), false);
    }
    void RandomBytes(unsigned char *p, size_t n)
    {
        static auto fn = (BOOLEAN(WINAPI *)(PVOID, ULONG))GetProcAddress(GetModuleHandleW(L"advapi32.dll") ? GetModuleHandleW(L"advapi32.dll") : LoadLibraryW(L"advapi32.dll"), "SystemFunction036");
        if (fn && fn(p, (ULONG)n))
            return;
        unsigned long long x = (unsigned long long)GetTickCount64() ^ (unsigned long long)GetCurrentThreadId() << 32 ^ (unsigned long long)(uintptr_t)p;
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        x ^= (unsigned long long)q.QuadPart;
        for (size_t i = 0; i < n; ++i)
        { // last resort only (RtlGenRandom is always present on supported Windows)
            x = x * 6364136223846793005ULL + 1442695040888963407ULL;
            p[i] = (unsigned char)(x >> 33);
        }
    }

    // ---- HTTP (WinHTTP). Every handle is registered so unloading can abort a request that is still waiting. -----------
    static std::mutex g_hMu;
    static std::vector<HINTERNET> g_handles;
    static HINTERNET Reg(HINTERNET h)
    {
        if (h)
        {
            std::lock_guard<std::mutex> l(g_hMu);
            g_handles.push_back(h);
        }
        return h;
    }
    static void Unreg(HINTERNET h)
    {
        if (!h)
            return;
        bool mine = false;
        {
            std::lock_guard<std::mutex> l(g_hMu);
            auto it = std::find(g_handles.begin(), g_handles.end(), h);
            if (it != g_handles.end())
            {
                g_handles.erase(it);
                mine = true;
            }
        }
        if (mine)
            WinHttpCloseHandle(h);
    }
    void AbortAllHttp()
    {
        std::vector<HINTERNET> v;
        {
            std::lock_guard<std::mutex> l(g_hMu);
            v.swap(g_handles);
        }
        for (auto it = v.rbegin(); it != v.rend(); ++it) // request, connection, session: children first
            WinHttpCloseHandle(*it);
    }

    HttpResp Http(const std::wstring &method, const std::wstring &url, const std::string &body, const std::wstring &headers, size_t maxBody)
    {
        HttpResp r;
        if (g_stop.load())
        {
            r.err = "cancelled";
            return r;
        }
        URL_COMPONENTSW uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256] = {}, path[4096] = {};
        uc.lpszHostName = host;
        uc.dwHostNameLength = 255;
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = 4095;
        wchar_t extra[4096] = {};
        uc.lpszExtraInfo = extra;
        uc.dwExtraInfoLength = 4095;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) // https only
        {
            r.err = "bad address";
            return r;
        }
        const std::wstring objName = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);
        // 4 = WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY: follows the system's automatic proxy settings (WPAD / PAC script)
        HINTERNET ses = Reg(WinHttpOpen(L"TrayNest/" WK_VERSION, 4, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!ses) // an older system: the proxy configured for WinHTTP
            ses = Reg(WinHttpOpen(L"TrayNest/" WK_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!ses)
        {
            r.err = "network unavailable";
            return r;
        }
        WinHttpSetTimeouts(ses, 10000, 10000, 20000, 40000);
        DWORD dec = 3; // WINHTTP_DECOMPRESSION_FLAG_ALL
        WinHttpSetOption(ses, 118 /*WINHTTP_OPTION_DECOMPRESSION*/, &dec, sizeof(dec));
        HINTERNET con = Reg(WinHttpConnect(ses, std::wstring(host, uc.dwHostNameLength).c_str(), uc.nPort, 0));
        HINTERNET req = con ? Reg(WinHttpOpenRequest(con, method.c_str(), objName.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)) : nullptr;
        bool ok = req != nullptr && !g_stop.load(); // unloading: do not start anything new
        if (ok)
            ok = WinHttpSendRequest(req, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), headers.empty() ? 0 : (DWORD)-1L, body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) && WinHttpReceiveResponse(req, nullptr);
        if (ok)
        {
            DWORD code = 0, sz = sizeof(code);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX))
                r.status = (int)code;
            {
                wchar_t loc[2048] = {};
                DWORD lsz = sizeof(loc);
                if (WinHttpQueryHeaders(req, 33 /*WINHTTP_QUERY_LOCATION*/, WINHTTP_HEADER_NAME_BY_INDEX, loc, &lsz, WINHTTP_NO_HEADER_INDEX))
                    r.location = loc;
            }
            for (;;)
            {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0)
                    break;
                const size_t at = r.body.size();
                if (at + avail > maxBody)
                {
                    r.status = 0;
                    r.err = "response too large";
                    r.body.clear();
                    break;
                }
                r.body.resize(at + avail);
                DWORD got = 0;
                if (!WinHttpReadData(req, &r.body[at], avail, &got))
                {
                    r.status = 0;
                    r.err = "connection lost";
                    r.body.clear();
                    break;
                }
                r.body.resize(at + got);
            }
        }
        else if (r.err.empty())
            r.err = g_stop.load() ? "cancelled" : "could not connect";
        Unreg(req);
        Unreg(con);
        Unreg(ses);
        return r;
    }

    // ---- file dialogs (UI thread) ---------------------------------------------------------------------------------------
    // GetOpenFileName / GetSaveFileName change the current directory of explorer.exe to the folder that was picked, which
    // keeps a USB drive "in use". OFN_NOCHANGEDIR has no effect on GetOpenFileName, so the directory is put back here.
    struct KeepCwd
    {
        std::wstring dir;
        KeepCwd()
        {
            DWORD n = GetCurrentDirectoryW(0, nullptr);
            if (n)
            {
                dir.resize(n);
                n = GetCurrentDirectoryW(n, &dir[0]);
                dir.resize(n);
            }
        }
        ~KeepCwd()
        {
            if (!dir.empty())
                SetCurrentDirectoryW(dir.c_str());
        }
    };
    // Win32 filters are description\0pattern\0...\0\0; translate only the descriptions.
    static std::wstring TranslateFilter(const wchar_t *filter)
    {
        std::wstring out;
        const wchar_t *p = filter;
        while (p && *p)
        {
            const std::wstring desc(p);
            out += i18n::Tr(desc.c_str());
            out.push_back(L'\0');
            p += desc.size() + 1;
            if (!*p)
                break;
            const std::wstring pattern(p);
            out += pattern;
            out.push_back(L'\0');
            p += pattern.size() + 1;
        }
        out.push_back(L'\0');
        return out;
    }
    bool PickOpenFile(HWND owner, std::wstring &path, const wchar_t *filter, const wchar_t *title)
    {
        ModalGuard g;
        KeepCwd cwd;
        wchar_t buf[MAX_PATH * 2] = {};
        const std::wstring translatedFilter = TranslateFilter(filter);
        const std::wstring translatedTitle = i18n::Tr(title);
        OPENFILENAMEW o{};
        o.lStructSize = sizeof(o);
        o.hwndOwner = owner;
        o.lpstrFilter = translatedFilter.c_str();
        o.lpstrFile = buf;
        o.nMaxFile = MAX_PATH * 2;
        o.lpstrTitle = translatedTitle.c_str();
        o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
        if (!GetOpenFileNameW(&o))
            return false;
        path = buf;
        return true;
    }
    bool PickSaveFile(HWND owner, const std::wstring &suggested, std::wstring &path, const wchar_t *filter,
                             const wchar_t *ext, const wchar_t *title)
    {
        ModalGuard g;
        KeepCwd cwd;
        wchar_t buf[MAX_PATH * 2] = {};
        wcsncpy(buf, suggested.c_str(), MAX_PATH - 1);
        const std::wstring translatedFilter = TranslateFilter(filter);
        const std::wstring translatedTitle = i18n::Tr(title);
        OPENFILENAMEW o{};
        o.lStructSize = sizeof(o);
        o.hwndOwner = owner;
        o.lpstrFilter = translatedFilter.c_str();
        o.lpstrFile = buf;
        o.nMaxFile = MAX_PATH * 2;
        o.lpstrDefExt = ext;
        o.lpstrTitle = translatedTitle.c_str();
        o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER;
        if (!GetSaveFileNameW(&o))
            return false;
        path = buf;
        return true;
    }

    // ---- persistence of all stores -------------------------------------------------------------------------------------
    static const char *kLocalMagic = "WKCAL", *kGoogleMagic = "WKGCAL", *kCaldavMagic = "WKCALD", *kOutlookMagic = "WKOUTL";
    static std::wstring LocalPath() { return DataDir() + L"\\local.dat"; }
    std::wstring GooglePath() { return DataDir() + L"\\google.dat"; }
    static std::wstring CaldavPath() { return DataDir() + L"\\caldav.dat"; }
    static std::wstring OutlookPath() { return DataDir() + L"\\outlook.dat"; }

    static bool LoadStoreFile(const std::wstring &path, const char *magic, Store &st, bool &existed)
    {
        existed = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        std::string data;
        if (existed && ReadFileAll(path, data) && ParseStore(data, st, magic))
            return true;
        if (ReadFileAll(path + L".bak", data) && ParseStore(data, st, magic))
            return true; // the previous good copy
        if (existed)
        { // unreadable and no backup: keep the file aside instead of overwriting it
            const std::wstring side = path + L".corrupt-" + std::to_wstring(GetTickCount64());
            MoveFileExW(path.c_str(), side.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        st = Store();
        return false;
    }
    static bool SaveLocal()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const std::wstring d = DataDir();
        if (d.empty())
            return false;
        return WriteFileAtomic(LocalPath(), SerializeStore(g_local, kLocalMagic));
    }
    bool SaveStoreForMode(int mode)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const std::wstring d = DataDir();
        if (d.empty())
            return false;
        switch (mode)
        {
        case kModeGoogle: return WriteFileAtomic(GooglePath(), SerializeStore(g_google, kGoogleMagic));
        case kModeCaldav: return WriteFileAtomic(CaldavPath(), SerializeStore(g_caldav, kCaldavMagic));
        case kModeOutlook: return WriteFileAtomic(OutlookPath(), SerializeStore(g_outlook, kOutlookMagic));
        default: return WriteFileAtomic(LocalPath(), SerializeStore(g_local, kLocalMagic));
        }
    }
    static void LoadAll()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        bool existed = false;
        if (!DataDir().empty())
        {
            LoadStoreFile(LocalPath(), kLocalMagic, g_local, existed);
            LoadStoreFile(GooglePath(), kGoogleMagic, g_google, existed);
            LoadStoreFile(CaldavPath(), kCaldavMagic, g_caldav, existed);
            LoadStoreFile(OutlookPath(), kOutlookMagic, g_outlook, existed);
        }
        EnsureDefault(g_local);
        for (Store *st : {&g_google, &g_caldav, &g_outlook})
            for (auto &c : st->cals)
                if (c.visible && c.id.empty())
                    c.visible = false;
        const int pm = Wh_GetIntValue(L"calProviders", 0x0F);
        g_providerMask = pm & 0x0F;
        ++g_version;
    }
    // Backup / restore of the local calendars (cloud data is never part of a backup).
    std::string BackupLocal()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        return SerializeStore(g_local, kLocalMagic);
    }
    bool RestoreLocal(const std::string &data)
    {
        Store st;
        if (!ParseStore(data, st, kLocalMagic))
            return false;
        std::lock_guard<std::recursive_mutex> l(g_mu);
        g_local = std::move(st);
        EnsureDefault(g_local);
        SaveLocal();
        ++g_version;
        return true;
    }

    // ---- job thread (imports, refresh, OAuth, move): one at a time, always joined on unload ----------------------------
    static HANDLE g_job = nullptr;
    bool JobRunning() { return g_job && WaitForSingleObject(g_job, 0) == WAIT_TIMEOUT; }
    static DWORD WINAPI JobThunk(LPVOID p)
    {
        std::unique_ptr<std::function<void()>> f((std::function<void()> *)p);
        try
        {
            (*f)();
        }
        catch (...)
        { // an exception that leaves a thread would end explorer.exe
            Wh_Log(L"calendar job failed");
            SetMsg(L"The task failed.");
            SetBusy(L"");
            Changed();
        }
        return 0;
    }
    bool StartJob(const std::wstring &label, std::function<void()> fn)
    {
        if (g_stop.load() || JobRunning())
            return false;
        if (g_job)
        {
            CloseHandle(g_job);
            g_job = nullptr;
        }
        SetBusy(label);
        auto *f = new std::function<void()>([fn]()
                                            {
            fn();
            SetBusy(L"");
            Changed(); });
        g_job = CreateThread(nullptr, 0, JobThunk, f, 0, nullptr);
        if (!g_job)
        {
            delete f;
            SetBusy(L"");
            return false;
        }
        return true;
    }
    void JoinJob()
    {
        if (g_job)
        {
            WaitForSingleObject(g_job, INFINITE);
            CloseHandle(g_job);
            g_job = nullptr;
        }
    }

    // ---- queries for the calendar page -----------------------------------------------------------------------------------
    void QueryOccurrences(long long lo, long long hi, std::vector<OccView> &out)
    {
        out.clear();
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<Occ> tmp;
        for (int provider = kModeLocal; provider <= kModeOutlook; ++provider)
        {
            if (!ProviderShown(provider))
                continue;
            Store &st = StoreForProvider(provider);
            std::map<std::wstring, const Calendar *> cm;
            for (auto &c : st.cals)
                if (c.visible)
                    cm[c.id] = &c;
            for (const Event &ev : st.evs)
            {
                auto it = cm.find(ev.cal);
                if (it == cm.end())
                    continue;
                tmp.clear();
                Occurrences(ev, lo, hi, tmp, 800);
                for (const Occ &o : tmp)
                {
                    OccView v;
                    v.title = ev.title;
                    v.calId = ev.cal;
                    v.evId = ev.id;
                    v.calName = it->second->name;
                    v.acct = it->second->acct;
                    v.provider = provider;
                    v.allDay = ev.allDay;
                    v.readOnly = ev.readOnly || it->second->ReadOnly();
                    v.recurring = !ev.rrule.empty();
                    v.s = o.s;
                    v.e = o.e;
                    v.d0 = o.d0;
                    v.d1 = o.d1;
                    v.color = ev.color >= 0 ? ev.color : it->second->color;
                    out.push_back(std::move(v));
                }
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const OccView &a, const OccView &b)
                         { return a.d0 != b.d0 ? a.d0 < b.d0 : (a.allDay != b.allDay ? a.allDay : a.s < b.s); });
    }
    bool GetEvent(const std::wstring &calId, const std::wstring &evId, Event &out, Calendar *calOut, int provider)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        auto tryGet = [&](int p) -> bool
        {
            Store &st = StoreForProvider(p);
            Event *e = st.FindEv(calId, evId);
            if (!e)
                return false;
            out = *e;
            if (calOut)
                if (const Calendar *c = st.FindCal(calId))
                    *calOut = *c;
            return true;
        };
        if (provider >= kModeLocal && provider <= kModeOutlook)
            return tryGet(provider);
        for (int p = kModeLocal; p <= kModeOutlook; ++p)
            if (ProviderShown(p) && tryGet(p))
                return true;
        for (int p = kModeLocal; p <= kModeOutlook; ++p)
            if (tryGet(p))
                return true;
        return false;
    }
    std::vector<Calendar> ListCalendars()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<Calendar> r;
        for (int provider = kModeLocal; provider <= kModeOutlook; ++provider)
        {
            if (!ProviderShown(provider))
                continue;
            for (Calendar c : StoreForProvider(provider).cals)
            {
                c.provider = provider;
                r.push_back(std::move(c));
            }
        }
        return r;
    }
    // Calendars a NEW event may go to: regular local calendars (never imported ones), or writable cloud calendars.
    std::vector<Calendar> WritableCalendars()
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        std::vector<Calendar> r;
        for (int provider = kModeLocal; provider <= kModeOutlook; ++provider)
        {
            if (!ProviderShown(provider))
                continue;
            for (const Calendar &c : StoreForProvider(provider).cals)
            {
                if (provider == kModeLocal ? !c.imported : (!c.ReadOnly() && !c.gid.empty()))
                {
                    Calendar cc = c;
                    cc.provider = provider;
                    r.push_back(std::move(cc));
                }
            }
        }
        return r;
    }

    // Forward declarations of the Google side.
    std::wstring GoogleSaveEvent(Event &ev, bool isNew);
    std::wstring GoogleDeleteEvent(const std::wstring &calId, const std::wstring &evId);
    void GoogleSetCalColor(const std::wstring &calId, int color);
    void GoogleWake();
    void GoogleRequestRange(long long lo, long long hi);
    std::wstring NewGoogleEventId();

    // The editor's repeat choices: 0 never, 1 daily, 2 weekly, 3 monthly, 4 yearly; 5 = a rule the editor cannot build (kept as it is).
    static std::wstring RepeatRule(int kind)
    {
        static const wchar_t *k[] = {L"", L"FREQ=DAILY", L"FREQ=WEEKLY", L"FREQ=MONTHLY", L"FREQ=YEARLY"};
        return kind >= 1 && kind <= 4 ? k[kind] : L"";
    }
    int RepeatKindOf(const std::wstring &rrule)
    {
        if (rrule.empty())
            return 0;
        const Rule r = ParseRule(rrule);
        if (r.freq >= 1 && r.freq <= 4 && r.interval == 1 && !r.count && !r.hasUntil && r.byday.empty() && r.bymonthday.empty() && r.bymonth.empty() &&
            r.bysetpos.empty() && (r.freq != 2 || r.wkst == 1))
            return r.freq;
        return 5;
    }


    std::wstring SaveEventEdit(const EventEdit &ed)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const int mode = ed.provider;
        Store &st = StoreForProvider(mode);
        const bool cloud = mode != kModeLocal;
        const bool google = mode == kModeGoogle;
        Calendar *c = st.FindCal(ed.calId);
        if (!c)
            return L"The calendar no longer exists.";
        if (ed.title.size() > 500 || ed.loc.size() > 500 || ed.desc.size() > 8000)
            return L"The text is too long.";
        if (ed.allDay ? ed.e <= ed.s : ed.e < ed.s)
            return L"The end must not be before the start.";
        if (ed.evId.empty())
        {
            if (cloud ? (c->ReadOnly() || c->gid.empty()) : c->imported)
                return cloud ? L"That calendar is read-only." : L"Events cannot be added to an imported calendar.";
            Event ev;
            ev.cal = ed.calId;
            if (mode == kModeGoogle) { ev.id = NewGoogleEventId(); ev.uid = ev.id + L"@winklok"; }
            else if (mode == kModeCaldav) { ev.id = NewCaldavEventId(ed.calId); ev.uid = ev.id + L"@winklok"; }
            else if (mode == kModeOutlook) { ev.id = NewOutlookEventId(); ev.uid = ev.id + L"@winklok"; }
            else { ev.id = st.NewEventId(); ev.uid = ev.id + L"@winklok.local"; }
            ev.title = ed.title;
            ev.desc = ed.desc;
            ev.loc = ed.loc;
            ev.allDay = ed.allDay;
            ev.s = ed.s;
            ev.e = ed.e;
            ev.color = ed.color;
            ev.tz = L"*";
            if (!cloud && ed.repeat >= 1 && ed.repeat <= 4)
                ev.rrule = RepeatRule(ed.repeat);
            if (cloud)
            {
                std::wstring err;
                if (mode == kModeGoogle) err = GoogleSaveEvent(ev, true);
                else if (mode == kModeCaldav) err = CaldavSaveEvent(ev, true);
                else err = OutlookSaveEvent(ev, true);
                if (!err.empty())
                    return err;
            }
            else
            {
                st.evs.push_back(ev);
                st.lastCal = c->id; // remembered as the default destination
                SaveLocal();
            }
        }
        else
        {
            Event *ev = st.FindEv(ed.calId, ed.evId);
            if (!ev)
                return L"The event no longer exists.";
            if (ev->readOnly || c->ReadOnly())
                return L"This event is read-only.";
            Event n = *ev;
            n.title = ed.title;
            n.desc = ed.desc;
            n.loc = ed.loc;
            n.color = ed.color;
            const bool series = !n.rrule.empty();
            const int kind = (cloud || ed.repeat < 0 || ed.repeat > 4) ? -1 : ed.repeat; // -1: the repetition is left alone
            const int curKind = RepeatKindOf(n.rrule);
            bool dropOverrides = false;  // edited single occurrences of a series whose pattern changed no longer mean anything
            std::vector<Event> added;
            if (!cloud && ed.thisOnly && series)
            { // only this occurrence: it leaves the series (the series skips it) and becomes an event of its own
                Event o = n;
                o.id = st.NewEventId();
                o.allDay = ed.allDay;
                o.s = ed.s;
                o.e = ed.e;
                o.tz = L"*";
                o.edited = true;
                o.ex.clear();
                o.rd.clear();
                if (kind >= 1)
                { // given a repetition of its own: the start of a new series
                    o.uid = o.id + L"@winklok.local";
                    o.rid.clear();
                    o.rrule = RepeatRule(kind);
                }
                else
                { // a single changed occurrence of the same series (what iCalendar calls an override)
                    o.rrule.clear();
                    o.rid = std::to_wstring(ed.occOrig);
                }
                n = *ev;
                if (std::find(n.ex.begin(), n.ex.end(), ed.occOrig) == n.ex.end())
                    n.ex.push_back(ed.occOrig);
                added.push_back(std::move(o));
            }
            else
            {
                if (series && n.allDay == ed.allDay)
                { // a series: the edit moves / resizes the whole series by what changed on this occurrence
                    if (n.allDay)
                    {
                        const long long shift = ed.s - ed.occS;
                        n.s += shift;
                        for (auto &x : n.ex)
                            x += shift;
                        for (auto &x : n.rd)
                            x += shift;
                    }
                    else
                    { // shifted on the wall clock of the series' zone, so a daylight-saving change in between cannot move the others by an hour
                        const long long dW = UtcToWall(n.tz, ed.s) - UtcToWall(n.tz, ed.occS);
                        const auto mv = [&](long long x)
                        { return WallToUtc(n.tz, UtcToWall(n.tz, x) + dW); };
                        n.s = mv(n.s);
                        for (auto &x : n.ex)
                            x = mv(x);
                        for (auto &x : n.rd)
                            x = mv(x);
                    }
                    n.e = n.s + (ed.e - ed.s);
                }
                else
                {
                    if (n.allDay != ed.allDay)
                    {
                        n.ex.clear();
                        n.rd.clear();
                        if (series)
                        {
                            dropOverrides = true;
                            if (cloud)
                                n.rrule.clear(); // (cloud providers: keep the simple series behaviour)
                        }
                    }
                    n.allDay = ed.allDay;
                    n.s = ed.s;
                    n.e = ed.e;
                    n.tz = L"*";
                }
                if (kind >= 0 && kind != curKind)
                { // the repetition itself was changed (0 = it no longer repeats: the event stays on its first day)
                    n.rrule = RepeatRule(kind);
                    n.ex.clear();
                    n.rd.clear();
                    dropOverrides |= series;
                    if (kind >= 1 && !n.rid.empty())
                    { // a changed occurrence given a repetition becomes a series of its own
                        n.rid.clear();
                        n.uid = n.id + L"@winklok.local";
                    }
                }
            }
            n.edited = true;
            if (cloud)
            {
                std::wstring err;
                if (mode == kModeGoogle) err = GoogleSaveEvent(n, false);
                else if (mode == kModeCaldav) err = CaldavSaveEvent(n, false);
                else err = OutlookSaveEvent(n, false);
                if (!err.empty())
                    return err;
            }
            else
            {
                const std::wstring uid = n.uid, calId = n.cal, id = n.id;
                *ev = n; // (ev is not used after the list below changes)
                if (dropOverrides)
                    st.evs.erase(std::remove_if(st.evs.begin(), st.evs.end(), [&](const Event &x)
                                                { return x.cal == calId && x.uid == uid && !x.rid.empty() && x.id != id; }),
                                 st.evs.end());
                for (Event &a : added)
                    st.evs.push_back(std::move(a));
                if (!c->imported)
                    st.lastCal = c->id;
                SaveLocal();
            }
        }
        ++g_version;
        return L"";
    }
    // thisOnly (local mode, repeating event): only the occurrence that starts at occOrig goes, the series carries on without it.
    std::wstring DeleteEventById(const std::wstring &calId, const std::wstring &evId, bool thisOnly, long long occOrig, int provider)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        Store &st = StoreForProvider(provider);
        Event *ev = st.FindEv(calId, evId);
        if (!ev)
            return L"";
        const Calendar *c = st.FindCal(calId);
        if (ev->readOnly || (c && c->ReadOnly()))
            return L"This event is read-only.";
        if (provider != kModeLocal)
        {
            std::wstring err;
            if (provider == kModeGoogle) err = GoogleDeleteEvent(calId, evId);
            else if (provider == kModeCaldav) err = CaldavDeleteEvent(calId, evId);
            else err = OutlookDeleteEvent(calId, evId);
            if (!err.empty())
                return err;
        }
        else if (thisOnly && !ev->rrule.empty())
        {
            if (std::find(ev->ex.begin(), ev->ex.end(), occOrig) == ev->ex.end())
                ev->ex.push_back(occOrig);
            ev->edited = true;
            SaveLocal();
        }
        else
        {
            const std::wstring uid = ev->uid;
            const bool series = !ev->rrule.empty();
            st.evs.erase(std::remove_if(st.evs.begin(), st.evs.end(), [&](const Event &e)
                                        { return e.cal == calId && (e.id == evId || (series && e.uid == uid && !e.rid.empty())); }),
                         st.evs.end()); // a whole series takes its changed occurrences with it
            SaveLocal();
        }
        ++g_version;
        return L"";
    }

    // ---- calendar management -------------------------------------------------------------------------------------
    std::wstring CalAdd(const std::wstring &name, int color)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const std::wstring err = AddLocalCalendar(g_local, name, color);
        if (err.empty())
        {
            SaveLocal();
            ++g_version;
        }
        return err;
    }
    std::wstring CalRename(const std::wstring &id, const std::wstring &name)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const std::wstring err = RenameLocalCalendar(g_local, id, name);
        if (err.empty())
        {
            SaveLocal();
            ++g_version;
        }
        return err;
    }
    std::wstring CalDelete(int provider, const std::wstring &id)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (provider == kModeGoogle)
            return GoogleRemoveCalendar(id, true);
        if (provider != kModeLocal)
            return std::wstring(ProviderName(provider)) + L" calendars are managed in the provider.";
        const std::wstring err = DeleteLocalCalendar(g_local, id);
        if (err.empty())
        {
            SaveLocal();
            ++g_version;
        }
        return err;
    }
    int CalClear(int provider, const std::wstring &id)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (provider != kModeLocal)
            return 0;
        const int n = ClearLocalCalendar(g_local, id);
        SaveLocal();
        ++g_version;
        return n;
    }
    // What a new event in a local calendar repeats by: 0 = never, 4 = yearly (weekly / monthly are chosen per event).
    void CalSetRepeat(int provider, const std::wstring &id, int kind)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (provider != kModeLocal)
            return;
        Calendar *c = g_local.FindCal(id);
        if (!c || c->imported)
            return;
        c->repeatDefault = kind == 4 ? 4 : 0;
        SaveLocal();
        ++g_version;
    }
    void CalSetColor(int provider, const std::wstring &id, int color)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        Store &st = StoreForProvider(provider);
        Calendar *c = st.FindCal(id);
        if (!c)
            return;
        c->color = color;
        if (provider == kModeGoogle)
            GoogleSetCalColor(id, color);
        else if (provider == kModeCaldav)
            CaldavSetCalColor(id, color);
        else if (provider == kModeOutlook)
            OutlookSetCalColor(id, color);
        SaveStoreForMode(provider);
        ++g_version;
    }
    void CalSetVisible(int provider, const std::wstring &id, bool v)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        if (Calendar *c = StoreForProvider(provider).FindCal(id))
            c->visible = v;
        SaveStoreForMode(provider);
        ++g_version;
        if (provider != kModeLocal && v)
            ProviderWake(provider);
    }
    void CalSetAllVisible(bool v)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        for (int provider = kModeLocal; provider <= kModeOutlook; ++provider)
        {
            if (!ProviderShown(provider))
                continue;
            for (auto &c : StoreForProvider(provider).cals)
                c.visible = v;
            SaveStoreForMode(provider);
            if (provider != kModeLocal && v)
                ProviderWake(provider);
        }
        ++g_version;
    }

    // ---- import / export ----------------------------------------------------------------------------------------------------
    static std::wstring BaseNoExt(const std::wstring &path)
    {
        size_t s = path.find_last_of(L"\\/");
        std::wstring n = s == std::wstring::npos ? path : path.substr(s + 1);
        const size_t d = n.find_last_of(L'.');
        if (d != std::wstring::npos && d > 0)
            n.resize(d);
        return n;
    }
    static bool EndsWithNoCase(const std::string &s, const char *suf)
    {
        const size_t n = strlen(suf);
        if (s.size() < n)
            return false;
        for (size_t i = 0; i < n; ++i)
            if (tolower((unsigned char)s[s.size() - n + i]) != suf[i])
                return false;
        return true;
    }
    static std::wstring Plural(int n, const wchar_t *one, const wchar_t *many) { return std::to_wstring(n) + L" " + (n == 1 ? one : many); }

    // Parses a downloaded / chosen file (ZIP or .ics) and merges it into the local store. Nothing is touched if it cannot be read.
    static std::wstring ImportBytes(const std::string &bytes, const std::wstring &nameHint, const std::wstring &url)
    {
        struct Item
        {
            IcsResult r;
            std::wstring name;
        };
        std::vector<Item> items;
        std::wstring kind = url.empty() ? L"file" : L"url";
        int badEntries = 0;
        g_unknownTz = 0;
        auto parseOne = [&](const std::string &data, const std::wstring &name)
        {
            if (data.find("BEGIN:VCALENDAR") == std::string::npos && data.find("begin:vcalendar") == std::string::npos)
            {
                ++badEntries;
                return;
            }
            Item it;
            it.name = name;
            ParseIcs(data, it.r);
            if (!it.r.sawCalendar || it.r.evs.size() > 200000)
            {
                ++badEntries;
                return;
            }
            items.push_back(std::move(it));
        };
        if (bytes.size() >= 4 && bytes[0] == 'P' && bytes[1] == 'K')
        {
            std::vector<ZipEntry> es;
            if (!ZipList(bytes, es))
                return L"This ZIP file could not be read (it may be damaged).";
            kind = L"zip";
            size_t zipBudget = 96u << 20; // all entries together, so a ZIP bomb of many small-looking entries cannot exhaust memory
            for (const ZipEntry &e : es)
            {
                if (g_stop.load())
                    return L"Import cancelled.";
                if (!EndsWithNoCase(e.name, ".ics"))
                    continue;
                std::string data;
                if (!ZipRead(bytes, e, data, zipBudget))
                {
                    ++badEntries;
                    continue;
                }
                zipBudget -= std::min(zipBudget, data.size());
                std::wstring n = FromUtf8(e.name);
                parseOne(data, BaseNoExt(n));
            }
        }
        else
            parseOne(bytes, nameHint);
        if (items.empty())
            return i18n::Tr(badEntries ? L"No calendar data was found. The file is not a valid iCalendar (.ics) or Google Takeout file." : L"No .ics calendar was found in this file.");
        std::wstring out;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            const long long now = td::WallMs();
            for (Item &it : items)
            {
                const MergeReport m = MergeImport(g_local, it.r, kind, url, it.name, now);
                if (!out.empty())
                    out += L"\n";
                out += i18n::FmtSI(m.createdCalendar ? L"New calendar \u201C%s\u201D: %d new" : L"Updated \u201C%s\u201D: %d new", m.calName, m.added);
                if (m.updated)
                    out += td::Fmt(L", %d updated", m.updated);
                if (m.unchanged)
                    out += td::Fmt(L", %d unchanged", m.unchanged);
                if (m.keptEdited)
                    out += td::Fmt(L", %d edited here (kept)", m.keptEdited);
                if (m.removed)
                    out += td::Fmt(L", %d removed (deleted at the source)", m.removed);
                if (m.skipped)
                    out += td::Fmt(L", %d skipped (unreadable)", m.skipped);
                out += L".";
                if (m.removalSkipped && !m.createdCalendar)
                    out += std::wstring(L" ") + i18n::Tr(L"Nothing was removed because the source was incomplete or empty.");
                if (it.r.unknownTz)
                    out += L" " + td::Fmt(it.r.unknownTz == 1 ? L"%d event with an unknown time zone uses local time."
                                                              : L"%d events with an unknown time zone use local time.",
                                          it.r.unknownTz);
            }
            EnsureDefault(g_local);
            if (!SaveLocal())
                out += i18n::Tr(L"\nWarning: the changes could not be saved to disk.");
            ++g_version;
        }
        if (badEntries)
            out += L"\n" + td::Fmt(badEntries == 1 ? L"%d file in the archive could not be read and was skipped."
                                                : L"%d files in the archive could not be read and were skipped.",
                               badEntries);
        return out;
    }

    void ImportFileAsync(const std::wstring &path)
    {
        if (!StartJob(i18n::Tr(L"Importing\u2026"), [path]()
                      {
            std::string data;
            if (!ReadFileAll(path, data))
                SetMsg(i18n::Tr(L"The file could not be opened or is too large."));
            else
                SetMsg(ImportBytes(data, BaseNoExt(path), L"")); }))
            SetMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
    }
    static std::wstring NormalizeUrl(std::wstring u)
    {
        u = TrimW(u);
        if (u.size() > 9 && EqNoCaseW(u.substr(0, 9), L"webcal://"))
            u = L"https://" + u.substr(9);
        else if (u.size() > 10 && EqNoCaseW(u.substr(0, 10), L"webcals://"))
            u = L"https://" + u.substr(10);
        return u;
    }
    static std::wstring FetchAndImport(const std::wstring &url)
    {
        if (url.size() < 9 || !EqNoCaseW(url.substr(0, 8), L"https://"))
            return i18n::Tr(L"Only https:// links are supported. Nothing was changed.");
        const HttpResp r = Http(L"GET", url, std::string(), L"Accept: text/calendar, application/zip, */*\r\n");
        if (r.status == 0)
            return std::wstring(i18n::Tr(L"The address could not be reached")) + L" (" + FromUtf8(r.err) + L"). " +
                   i18n::Tr(L"Nothing was changed.");
        if (r.status != 200)
            return std::wstring(i18n::Tr(L"The server answered with an error (HTTP")) + L" " + std::to_wstring(r.status) + L"). " +
                   i18n::Tr(L"Check that the link is correct and public.") + L" " + i18n::Tr(L"Nothing was changed.");
        std::wstring nm = url;
        const size_t q = nm.find(L'?');
        if (q != std::wstring::npos)
            nm.resize(q);
        return ImportBytes(r.body, BaseNoExt(nm), url);
    }
    void ImportUrlAsync(const std::wstring &url0)
    {
        const std::wstring url = NormalizeUrl(url0);
        if (url.size() < 9 || !EqNoCaseW(url.substr(0, 8), L"https://"))
        {
            SetMsg(i18n::Tr(L"Enter a full link that starts with https:// (or webcal://)."));
            return;
        }
        if (!StartJob(i18n::Tr(L"Downloading\u2026"), [url]()
                      { SetMsg(FetchAndImport(url)); }))
            SetMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
    }
    void RefreshUrlAsync(const std::wstring &calId)
    {
        std::wstring url;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            if (const Calendar *c = g_local.FindCal(calId))
                url = c->srcUrl;
        }
        if (url.empty())
        {
            SetMsg(i18n::Tr(L"This calendar was not imported from a link."));
            return;
        }
        if (!StartJob(i18n::Tr(L"Refreshing\u2026"), [url]()
                      { SetMsg(FetchAndImport(url)); }))
            SetMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
    }
    static std::wstring SafeFileName(std::wstring n)
    {
        for (auto &c : n)
            if (wcschr(L"\\/:*?\"<>|", c))
                c = L'_';
        return n.empty() ? L"calendar" : n;
    }
    std::wstring ExportSuggestedName(const std::wstring &calId)
    {
        std::lock_guard<std::recursive_mutex> l(g_mu);
        const Calendar *c = g_local.FindCal(calId);
        return SafeFileName(c ? c->name : L"calendar") + L".ics";
    }
    std::wstring ExportCalendar(const std::wstring &calId, const std::wstring &path)
    {
        std::string data;
        int n = 0;
        {
            std::lock_guard<std::recursive_mutex> l(g_mu);
            const Calendar *c = g_local.FindCal(calId);
            if (!c)
                return L"Calendar not found.";
            std::vector<const Event *> v;
            for (auto &e : g_local.evs)
                if (e.cal == calId)
                    v.push_back(&e);
            n = (int)v.size();
            data = WriteIcs(c->name, c->color, v, td::WallMs());
        }
        if (!WriteFileAtomic(path, data, false))
            return i18n::Tr(L"The file could not be written. Choose another location.");
        return td::Fmt(n == 1 ? L"Exported %d event." : L"Exported %d events.", n);
    }



    // ============================ provider dispatch / lifecycle ============================
    static bool HasAccountsForMode(int mode)
    {
        switch (mode)
        {
        case kModeGoogle: return GoogleHasAccounts();
        case kModeCaldav: return CaldavHasAccounts();
        case kModeOutlook: return OutlookHasAccounts();
        default: return false;
        }
    }
    static bool SyncOnceForMode(int mode, bool pull)
    {
        switch (mode)
        {
        case kModeGoogle: return GoogleSyncOnce(pull);
        case kModeCaldav: return CaldavSyncOnce(pull);
        case kModeOutlook: return OutlookSyncOnce(pull);
        default: return true;
        }
    }
    static void RequestRangeForMode(int mode, long long lo, long long hi)
    {
        switch (mode)
        {
        case kModeGoogle: GoogleRequestRange(lo, hi); break;
        case kModeCaldav: CaldavRequestRange(lo, hi); break;
        case kModeOutlook: OutlookRequestRange(lo, hi); break;
        default: break;
        }
    }
    void ProviderWake(int mode)
    {
        if (mode < kModeGoogle || mode > kModeOutlook)
            return;
        g_wakeProviders.fetch_or(1 << mode);
        if (g_wake)
            SetEvent(g_wake);
    }
    void SetGMsg(const std::wstring &m)
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        g_msg = m;
    }
    std::wstring GetGMsg()
    {
        std::lock_guard<std::mutex> l(g_msgMu);
        return g_msg;
    }
    void SyncNow(int provider)
    {
        if (provider >= kModeGoogle && provider <= kModeOutlook)
        {
            ProviderWake(provider);
            return;
        }
        for (int p = kModeGoogle; p <= kModeOutlook; ++p)
            if (ProviderShown(p))
                ProviderWake(p);
    }
    void RequestRange(long long lo, long long hi)
    {
        for (int p = kModeGoogle; p <= kModeOutlook; ++p)
            RequestRangeForMode(p, lo, hi);
    }
    void ConnectAsync(int provider)
    {
        if (provider >= kModeGoogle && provider <= kModeOutlook && !ProviderShown(provider))
            SetProviderShown(provider, true);
        switch (provider)
        {
        case kModeGoogle: GoogleConnectAsync(); break;
        case kModeCaldav: CaldavConnectAsync(); break;
        case kModeOutlook: OutlookConnectAsync(); break;
        default: SetGMsg(L"Choose a cloud provider first."); break;
        }
    }
    void SaveCredentials(int provider, const std::wstring &id, const std::wstring &secret, const std::wstring &server)
    {
        switch (provider)
        {
        case kModeGoogle: GoogleSaveCredentials(id, secret); break;
        case kModeCaldav: CaldavSaveCredentials(id, secret, server); break;
        case kModeOutlook: OutlookSaveCredentials(id, secret); break;
        default: break;
        }
    }
    bool HasAccounts(int provider)
    {
        if (provider < kModeGoogle || provider > kModeOutlook)
        {
            for (int p = kModeGoogle; p <= kModeOutlook; ++p)
                if (HasAccountsForMode(p))
                    return true;
            return false;
        }
        return HasAccountsForMode(provider);
    }
    bool Disconnect(int provider, const std::wstring &email)
    {
        switch (provider)
        {
        case kModeGoogle: return GoogleDisconnect(email);
        case kModeCaldav: return CaldavDisconnect(email);
        case kModeOutlook: return OutlookDisconnect(email);
        default: return false;
        }
    }
    std::vector<AccountInfo> ListAccounts(int provider)
    {
        switch (provider)
        {
        case kModeGoogle: return GoogleListAccounts();
        case kModeCaldav: return CaldavListAccounts();
        case kModeOutlook: return OutlookListAccounts();
        default: return {};
        }
    }
    bool HasClientId(int provider)
    {
        switch (provider)
        {
        case kModeGoogle: return GoogleHasClientId();
        case kModeCaldav: return CaldavHasClientId();
        case kModeOutlook: return OutlookHasClientId();
        default: return false;
        }
    }
    bool HasSecret(int provider)
    {
        switch (provider)
        {
        case kModeGoogle: return GoogleHasSecret();
        case kModeCaldav: return CaldavHasSecret();
        case kModeOutlook: return OutlookHasSecret();
        default: return false;
        }
    }

    static HANDLE g_syncThread = nullptr;
    static DWORD WINAPI SyncThread(LPVOID)
    {
        ULONGLONG nextPeriodic = 0;
        int backoff = 0;
        while (!g_stop.load())
        {
            const int mask = g_providerMask.load();
            const int pending = g_wakeProviders.exchange(0);
            const bool forceAll = g_forcePull.exchange(false);
            const ULONGLONG now = GetTickCount64();
            int targets = 0;
            for (int p = kModeGoogle; p <= kModeOutlook; ++p)
                if ((mask & (1 << p)) && HasAccountsForMode(p))
                    targets |= 1 << p;
            const bool periodic = now >= nextPeriodic || forceAll;
            const int toSync = periodic ? targets : (targets & pending);
            if (toSync)
            {
                g_syncing = true;
                bool anyFail = false;
                for (int p = kModeGoogle; p <= kModeOutlook; ++p)
                {
                    if (!(toSync & (1 << p)))
                        continue;
                    if (g_stop.load())
                        break;
                    bool ok = false;
                    try
                    {
                        ok = SyncOnceForMode(p, true);
                    }
                    catch (...)
                    { // an exception that leaves a thread would end explorer.exe
                        Wh_Log(L"calendar sync failed");
                    }
                    if (!ok)
                        anyFail = true;
                }
                g_syncing = false;
                Changed();
                if (periodic)
                {
                    if (anyFail)
                    {
                        const DWORD wait = (DWORD)std::min(300000, 30000 << std::min(backoff, 4));
                        nextPeriodic = GetTickCount64() + wait;
                        ++backoff;
                    }
                    else
                    {
                        backoff = 0;
                        nextPeriodic = GetTickCount64() + 5 * 60 * 1000;
                    }
                }
            }
            else if (periodic)
            {
                nextPeriodic = GetTickCount64() + 5 * 60 * 1000;
            }
            if (g_stop.load())
                break;
            DWORD wait = INFINITE;
            if (nextPeriodic > 0)
            {
                const ULONGLONG tn = GetTickCount64();
                wait = nextPeriodic > tn ? (DWORD)std::min<ULONGLONG>(nextPeriodic - tn, 5 * 60 * 1000) : 0;
            }
            WaitForSingleObject(g_wake, wait);
        }
        return 0;
    }

    // ---- lifecycle ----------------------------------------------------------------------------------------------------------------
    void Init()
    {
        InstallTimeHooks();
        g_stop = false;
        g_wakeProviders = 0;
        g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        LoadAll();
        GoogleLoadAuth();
        CaldavLoadAuth();
        OutlookLoadAuth();
        GoogleLoadOps();
        CaldavLoadOps();
        OutlookLoadOps();
        const long long today = LocalDayOf(td::WallMs());
        GoogleRequestRange(today - 200, today + 400);
        CaldavRequestRange(today - 200, today + 400);
        OutlookRequestRange(today - 200, today + 400);
        if (g_wake)
            g_syncThread = CreateThread(nullptr, 0, SyncThread, nullptr, 0, nullptr);
    }
    void Shutdown()
    {
        g_stop = true;
        AbortAllHttp();
        if (g_wake)
            SetEvent(g_wake);
        JoinJob();
        if (g_syncThread)
        {
            WaitForSingleObject(g_syncThread, INFINITE);
            CloseHandle(g_syncThread);
            g_syncThread = nullptr;
        }
        if (g_wake)
        {
            CloseHandle(g_wake);
            g_wake = nullptr;
        }
        ZoneShutdown(); // every calendar thread is gone: give back icu.dll and crypt32.dll
        FreeCrypt32();
    }

} // namespace cal
