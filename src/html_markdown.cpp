#include "html_markdown.h"

namespace ui
{
    namespace htmlmd
    {

        struct HNode
        {
            std::wstring tag, text;
            std::vector<std::pair<std::wstring, std::wstring>> attrs;
            std::vector<int> kids;
            int parent = -1;
            bool isText = false;
        };

        static std::wstring Lower(std::wstring s)
        {
            for (auto &c : s)
                c = (wchar_t)towlower(c);
            return s;
        }
        static bool IsWs(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r' || c == 0xA0 || c == 0x200B; }
        std::wstring Trim(const std::wstring &s)
        {
            size_t a = 0, b = s.size();
            while (a < b && IsWs(s[a]))
                ++a;
            while (b > a && IsWs(s[b - 1]))
                --b;
            return s.substr(a, b - a);
        }

        static std::wstring DecodeEntities(const std::wstring &s)
        {
            if (s.find(L'&') == std::wstring::npos)
                return s;
            static const struct
            {
                const wchar_t *n;
                wchar_t c;
            } kNamed[] = {{L"amp", L'&'}, {L"lt", L'<'}, {L"gt", L'>'}, {L"quot", L'"'}, {L"apos", L'\''}, {L"nbsp", L' '}, {L"ndash", 0x2013}, {L"mdash", 0x2014}, {L"hellip", 0x2026}, {L"lsquo", 0x2018}, {L"rsquo", 0x2019}, {L"ldquo", 0x201C}, {L"rdquo", 0x201D}, {L"times", 0xD7}, {L"middot", 0xB7}, {L"bull", 0x2022}, {L"copy", 0xA9}, {L"reg", 0xAE}, {L"deg", 0xB0}, {L"plusmn", 0xB1}, {L"rarr", 0x2192}, {L"larr", 0x2190}};
            std::wstring o;
            o.reserve(s.size());
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] != L'&')
                {
                    o += s[i];
                    continue;
                }
                const size_t semi = s.find(L';', i + 1);
                if (semi == std::wstring::npos || semi - i > 10)
                {
                    o += s[i];
                    continue;
                }
                const std::wstring ent = s.substr(i + 1, semi - i - 1);
                unsigned long cp = 0;
                bool ok = false;
                if (!ent.empty() && ent[0] == L'#')
                {
                    wchar_t *e = nullptr;
                    cp = (ent.size() > 1 && (ent[1] == L'x' || ent[1] == L'X')) ? wcstoul(ent.c_str() + 2, &e, 16) : wcstoul(ent.c_str() + 1, &e, 10);
                    ok = e && *e == 0 && cp > 0 && cp < 0x110000;
                }
                else
                    for (auto &k : kNamed)
                        if (ent == k.n)
                        {
                            cp = k.c;
                            ok = true;
                            break;
                        }
                if (!ok)
                {
                    o += s[i];
                    continue;
                }
                if (cp >= 0x10000)
                { // surrogate pair
                    cp -= 0x10000;
                    o += (wchar_t)(0xD800 + (cp >> 10));
                    o += (wchar_t)(0xDC00 + (cp & 0x3FF));
                }
                else
                    o += (wchar_t)cp;
                i = semi;
            }
            return o;
        }

        static bool IsVoid(const std::wstring &t)
        {
            static const wchar_t *const v[] = {L"br", L"hr", L"img", L"meta", L"link", L"input", L"wbr", L"col", L"source", L"area", L"base", L"embed", L"param", L"track"};
            for (auto *x : v)
                if (t == x)
                    return true;
            return false;
        }

        struct Converter
        {
            std::vector<HNode> N;
            static const size_t kMaxNodes = 80000;

            const std::wstring *Attr(int id, const wchar_t *name) const
            {
                for (auto &a : N[id].attrs)
                    if (a.first == name)
                        return &a.second;
                return nullptr;
            }
            bool HasClass(int id, const wchar_t *cls) const
            {
                const std::wstring *c = Attr(id, L"class");
                if (!c)
                    return false;
                const std::wstring padded = L" " + *c + L" ";
                return padded.find(std::wstring(L" ") + cls + L" ") != std::wstring::npos;
            }

            int NewNode(int parent)
            {
                N.emplace_back();
                N.back().parent = parent;
                const int id = (int)N.size() - 1;
                if (parent >= 0)
                    N[parent].kids.push_back(id);
                return id;
            }

            void Parse(const std::wstring &h)
            {
                N.clear();
                N.reserve(2048);
                NewNode(-1); // root
                std::vector<int> st{0};
                const size_t n = h.size();
                size_t i = 0;
                while (i < n && N.size() < kMaxNodes)
                {
                    if (h[i] == L'<')
                    {
                        if (h.compare(i, 4, L"<!--") == 0)
                        {
                            const size_t e = h.find(L"-->", i + 4);
                            i = e == std::wstring::npos ? n : e + 3;
                            continue;
                        }
                        if (i + 1 < n && (h[i + 1] == L'!' || h[i + 1] == L'?'))
                        {
                            const size_t e = h.find(L'>', i);
                            i = e == std::wstring::npos ? n : e + 1;
                            continue;
                        }
                        if (i + 1 < n && h[i + 1] == L'/')
                        {
                            size_t j = i + 2, k = j;
                            while (k < n && h[k] != L'>' && !IsWs(h[k]))
                                ++k;
                            const std::wstring name = Lower(h.substr(j, k - j));
                            const size_t e = h.find(L'>', k);
                            i = e == std::wstring::npos ? n : e + 1;
                            for (size_t d = st.size(); d-- > 1;)
                                if (N[st[d]].tag == name)
                                {
                                    st.resize(d);
                                    break;
                                }
                            continue;
                        }
                        if (i + 1 < n && iswalpha(h[i + 1]))
                        {
                            size_t k = i + 1;
                            while (k < n && !IsWs(h[k]) && h[k] != L'>' && h[k] != L'/')
                                ++k;
                            const int id = NewNode(st.back());
                            N[id].tag = Lower(h.substr(i + 1, k - i - 1));
                            bool selfClose = false;
                            while (k < n && h[k] != L'>')
                            {
                                if (IsWs(h[k]))
                                {
                                    ++k;
                                    continue;
                                }
                                if (h[k] == L'/')
                                {
                                    selfClose = true;
                                    ++k;
                                    continue;
                                }
                                selfClose = false;
                                size_t ns = k;
                                while (k < n && !IsWs(h[k]) && h[k] != L'=' && h[k] != L'>' && h[k] != L'/')
                                    ++k;
                                std::wstring an = Lower(h.substr(ns, k - ns)), av;
                                while (k < n && IsWs(h[k]))
                                    ++k;
                                if (k < n && h[k] == L'=')
                                {
                                    ++k;
                                    while (k < n && IsWs(h[k]))
                                        ++k;
                                    if (k < n && (h[k] == L'"' || h[k] == L'\''))
                                    {
                                        const wchar_t q = h[k++];
                                        const size_t vs = k;
                                        while (k < n && h[k] != q)
                                            ++k;
                                        av = h.substr(vs, k - vs);
                                        if (k < n)
                                            ++k;
                                    }
                                    else
                                    {
                                        const size_t vs = k;
                                        while (k < n && !IsWs(h[k]) && h[k] != L'>')
                                            ++k;
                                        av = h.substr(vs, k - vs);
                                    }
                                }
                                if (!an.empty())
                                    N[id].attrs.emplace_back(an, DecodeEntities(av));
                            }
                            i = k < n ? k + 1 : n;
                            const std::wstring tag = N[id].tag;
                            if (tag == L"script" || tag == L"style")
                            { // raw text element: keep the body (maths scripts need it) and skip past it
                                const size_t e = Lower(h.substr(i, std::min<size_t>(n - i, 200000))).find(L"</" + tag);
                                const size_t end = e == std::wstring::npos ? n : i + e;
                                const int t = NewNode(id);
                                N[t].isText = true;
                                N[t].text = h.substr(i, end - i);
                                const size_t gt = h.find(L'>', end);
                                i = gt == std::wstring::npos ? n : gt + 1;
                                continue;
                            }
                            if (!selfClose && !IsVoid(tag))
                            {
                                if (tag == L"li" && N[st.back()].tag == L"li")
                                    st.pop_back();
                                if ((tag == L"td" || tag == L"th") && (N[st.back()].tag == L"td" || N[st.back()].tag == L"th"))
                                    st.pop_back();
                                if (st.size() < 256)
                                    st.push_back(NewNodeReparent(id, st));
                            }
                            continue;
                        }
                    }
                    size_t e = h.find(L'<', i + 1);
                    if (e == std::wstring::npos)
                        e = n;
                    const int t = NewNode(st.back());
                    N[t].isText = true;
                    N[t].text = DecodeEntities(h.substr(i, e - i));
                    i = e;
                }
            }
            // The element node was created with the stack top as parent before an implicit close adjusted the
            // stack; re-attach it under the (possibly new) top so nesting stays correct.
            int NewNodeReparent(int id, const std::vector<int> &st)
            {
                const int want = st.back();
                if (N[id].parent != want)
                {
                    auto &old = N[N[id].parent].kids;
                    old.erase(std::remove(old.begin(), old.end(), id), old.end());
                    N[id].parent = want;
                    N[want].kids.push_back(id);
                }
                return id;
            }

            static bool Skipped(const std::wstring &t)
            {
                return t == L"script" || t == L"style" || t == L"head" || t == L"svg" || t == L"button" || t == L"noscript" || t == L"template" ||
                       t == L"iframe" || t == L"canvas" || t == L"title" || t == L"select" || t == L"mrow-skip";
            }

            std::wstring RawText(int id) const
            {
                const HNode &n = N[id];
                if (n.isText)
                    return n.text;
                if (n.tag == L"br")
                    return L"\n";
                if (Skipped(n.tag))
                    return L"";
                std::wstring o;
                for (int k : n.kids)
                    o += RawText(k);
                return o;
            }

            int FindTag(int id, const wchar_t *tag, int depth = 0) const
            {
                if (depth > 12)
                    return -1;
                for (int k : N[id].kids)
                {
                    if (!N[k].isText && N[k].tag == tag)
                        return k;
                    const int r = FindTag(k, tag, depth + 1);
                    if (r >= 0)
                        return r;
                }
                return -1;
            }
            int FindAnnotation(int id, int depth = 0) const
            {
                if (depth > 14)
                    return -1;
                for (int k : N[id].kids)
                {
                    if (N[k].isText)
                        continue;
                    if (N[k].tag == L"annotation")
                    {
                        const std::wstring *enc = Attr(k, L"encoding");
                        if (!enc || enc->find(L"tex") != std::wstring::npos)
                            return k;
                    }
                    const int r = FindAnnotation(k, depth + 1);
                    if (r >= 0)
                        return r;
                }
                return -1;
            }

            static std::wstring Math(const std::wstring &tex, bool display)
            {
                std::wstring t = Trim(tex);
                if (t.empty())
                    return L"";
                if (!display) // the inline parser looks for the closing $ on the same line
                    for (wchar_t &ch : t)
                        if (ch == L'\n' || ch == L'\r')
                            ch = L' ';
                return display ? L"\n\n$$\n" + t + L"\n$$\n\n" : L"$" + t + L"$";
            }

            static std::wstring Fence(const std::wstring &code, const std::wstring &lang)
            {
                std::wstring c = code;
                while (!c.empty() && (c.back() == L'\n' || c.back() == L'\r'))
                    c.pop_back();
                size_t s0 = 0;
                while (s0 < c.size() && (c[s0] == L'\n' || c[s0] == L'\r'))
                    ++s0;
                c = c.substr(s0);
                std::wstring f = L"```";
                if (c.find(L"```") != std::wstring::npos)
                    f = L"````";
                return L"\n\n" + f + lang + L"\n" + c + L"\n" + f + L"\n\n";
            }

            static std::wstring Collapse(std::wstring s) // 3+ newlines -> 2, trailing blanks off lines
            {
                std::wstring o;
                o.reserve(s.size());
                int nl = 0;
                for (size_t i = 0; i < s.size(); ++i)
                {
                    wchar_t c = s[i];
                    if (c == L'\r')
                        continue;
                    if (c == L'\n')
                    {
                        while (!o.empty() && o.back() == L' ')
                            o.pop_back();
                        if (++nl > 2)
                            continue;
                    }
                    else
                        nl = 0;
                    o += c;
                }
                return o;
            }

            static std::wstring Indent(const std::wstring &s, const std::wstring &first, const std::wstring &rest)
            {
                std::wstring o = first;
                bool firstLine = true;
                for (size_t i = 0; i <= s.size();)
                {
                    size_t e = s.find(L'\n', i);
                    if (e == std::wstring::npos)
                        e = s.size();
                    const std::wstring line = s.substr(i, e - i);
                    if (!firstLine)
                    {
                        o += L'\n';
                        if (!line.empty())
                            o += rest;
                    }
                    o += line;
                    firstLine = false;
                    i = e + 1;
                }
                return o;
            }

            std::wstring Children(int id, bool pre, bool inLi, int depth)
            {
                std::wstring out;
                if (depth > 120)
                    return out;
                for (int k : N[id].kids)
                {
                    const HNode &c = N[k];
                    if (c.isText)
                    {
                        if (pre)
                        {
                            out += c.text;
                            continue;
                        }
                        std::wstring t;
                        bool lastSpace = out.empty() || out.back() == L'\n' || out.back() == L' ';
                        for (wchar_t ch : c.text)
                        {
                            if (IsWs(ch))
                            {
                                if (!lastSpace)
                                    t += L' ';
                                lastSpace = true;
                            }
                            else
                            {
                                t += ch;
                                lastSpace = false;
                            }
                        }
                        out += t;
                    }
                    else
                        out += Node(k, pre, inLi, depth + 1);
                }
                return out;
            }

            std::wstring Wrap(int id, const wchar_t *mark, bool pre, bool inLi, int depth)
            {
                const std::wstring inner = Children(id, pre, inLi, depth);
                const std::wstring core = Trim(inner);
                if (core.empty())
                    return inner;
                return (IsWs(inner.front()) ? L" " : L"") + std::wstring(mark) + core + mark + (IsWs(inner.back()) ? L" " : L"");
            }

            std::wstring Node(int id, bool pre, bool inLi, int depth)
            {
                const HNode &n = N[id];
                const std::wstring &t = n.tag;
                if (Skipped(t))
                {
                    if (t == L"script")
                    { // MathJax: <script type="math/tex[; mode=display]">
                        const std::wstring *ty = Attr(id, L"type");
                        if (ty && ty->find(L"math/tex") != std::wstring::npos)
                            return Math(RawText(id), ty->find(L"display") != std::wstring::npos);
                    }
                    return L"";
                }
                if (const std::wstring *dm = Attr(id, L"data-math")) // Gemini
                    return Math(*dm, t == L"math-block" || HasClass(id, L"math-block") || HasClass(id, L"display"));
                if (HasClass(id, L"katex-display") || HasClass(id, L"katex") || HasClass(id, L"MathJax_Display"))
                {
                    const int a = FindAnnotation(id);
                    if (a >= 0)
                        return Math(RawText(a), HasClass(id, L"katex-display"));
                    if (HasClass(id, L"katex-display") || HasClass(id, L"katex"))
                        return L""; // a KaTeX span without TeX source: drop the duplicated visual text
                }
                if (t == L"math" || t == L"mjx-container")
                {
                    const int a = FindAnnotation(id);
                    return a >= 0 ? Math(RawText(a), false) : Trim(RawText(id));
                }
                if (t == L"br")
                    return pre ? L"\n" : L"  \n";
                if (t == L"hr")
                    return L"\n\n---\n\n";
                if (t == L"img")
                {
                    const std::wstring *alt = Attr(id, L"alt");
                    return alt ? *alt : L"";
                }
                if (t.size() == 2 && t[0] == L'h' && t[1] >= L'1' && t[1] <= L'6')
                {
                    const std::wstring inner = Trim(Collapse(Children(id, false, false, depth)));
                    if (inner.empty())
                        return L"";
                    return L"\n\n" + std::wstring((size_t)(t[1] - L'0'), L'#') + L" " + inner + L"\n\n";
                }
                if (t == L"strong" || t == L"b")
                    return Wrap(id, L"**", pre, inLi, depth);
                if (t == L"em" || t == L"i")
                    return Wrap(id, L"*", pre, inLi, depth);
                if (t == L"del" || t == L"s" || t == L"strike")
                    return Wrap(id, L"~~", pre, inLi, depth);
                if (t == L"pre")
                {
                    const int code = FindTag(id, L"code");
                    const int src = code >= 0 ? code : id;
                    std::wstring lang;
                    for (int cand : {code, id})
                    {
                        if (cand < 0 || !Attr(cand, L"class"))
                            continue;
                        const std::wstring &cls = *Attr(cand, L"class");
                        size_t p = cls.find(L"language-");
                        const size_t skip = 9;
                        if (p == std::wstring::npos)
                        {
                            p = cls.find(L"lang-");
                            if (p == std::wstring::npos)
                                continue;
                            size_t e = p + 5;
                            while (e < cls.size() && !IsWs(cls[e]))
                                ++e;
                            lang = cls.substr(p + 5, e - p - 5);
                        }
                        else
                        {
                            size_t e = p + skip;
                            while (e < cls.size() && !IsWs(cls[e]))
                                ++e;
                            lang = cls.substr(p + skip, e - p - skip);
                        }
                        break;
                    }
                    return Fence(RawText(src), lang);
                }
                if (t == L"code")
                {
                    const std::wstring raw = RawText(id);
                    if (raw.find(L'\n') != std::wstring::npos)
                        return Fence(raw, L"");
                    const std::wstring core = Trim(raw);
                    if (core.empty())
                        return L"";
                    const std::wstring tick = core.find(L'`') != std::wstring::npos ? L"``" : L"`";
                    return tick + (core.front() == L'`' || core.back() == L'`' ? L" " + core + L" " : core) + tick;
                }
                if (t == L"a")
                {
                    const std::wstring text = Trim(Collapse(Children(id, false, inLi, depth)));
                    const std::wstring *href = Attr(id, L"href");
                    if (!href || text.empty() || (href->compare(0, 4, L"http") != 0 && href->compare(0, 7, L"mailto:") != 0) || text == *href)
                        return text;
                    return L"[" + text + L"](" + *href + L")";
                }
                if (t == L"blockquote")
                {
                    const std::wstring inner = Trim(Collapse(Children(id, false, false, depth)));
                    if (inner.empty())
                        return L"";
                    std::wstring o;
                    for (size_t i = 0; i <= inner.size();)
                    {
                        size_t e = inner.find(L'\n', i);
                        if (e == std::wstring::npos)
                            e = inner.size();
                        o += e > i ? L"> " + inner.substr(i, e - i) : std::wstring(L">");
                        o += L'\n';
                        i = e + 1;
                    }
                    return L"\n\n" + o + L"\n";
                }
                if (t == L"ul" || t == L"ol")
                {
                    const bool ordered = t == L"ol";
                    int num = 1;
                    if (const std::wstring *st = Attr(id, L"start"))
                        num = std::max(1, (int)wcstol(st->c_str(), nullptr, 10));
                    std::wstring items;
                    for (int k : n.kids)
                    {
                        if (N[k].isText || N[k].tag != L"li")
                            continue;
                        const std::wstring inner = Trim(Collapse(Children(k, false, true, depth)));
                        const std::wstring bullet = ordered ? std::to_wstring(num++) + L". " : std::wstring(L"- ");
                        items += Indent(inner, bullet, std::wstring(bullet.size(), L' ')) + L"\n";
                    }
                    if (items.empty())
                        return L"";
                    return inLi ? L"\n" + items : L"\n\n" + items + L"\n";
                }
                if (t == L"table")
                    return Table(id, depth);
                if (t == L"p" || t == L"section" || t == L"article" || t == L"figure" || t == L"details" || t == L"summary" || t == L"header" || t == L"footer")
                    return L"\n\n" + Children(id, pre, inLi, depth) + L"\n\n";
                if (t == L"div" || t == L"li" || t == L"tr" || t == L"dt" || t == L"dd" || t == L"main" || t == L"aside" || t == L"nav" || t == L"center")
                {
                    if (const std::wstring *style = Attr(id, L"style"))
                        if (style->find(L"white-space: pre") != std::wstring::npos || style->find(L"white-space:pre") != std::wstring::npos)
                            return L"\n" + Children(id, true, inLi, depth) + L"\n";
                    return L"\n" + Children(id, pre, inLi, depth) + L"\n";
                }
                return Children(id, pre, inLi, depth); // span, font, sup, sub, label, unknown elements: just the content
            }

            void CollectRows(int id, std::vector<std::vector<std::wstring>> &rows, int depth)
            {
                if (depth > 8)
                    return;
                for (int k : N[id].kids)
                {
                    if (N[k].isText)
                        continue;
                    if (N[k].tag == L"tr")
                    {
                        std::vector<std::wstring> cells;
                        for (int c : N[k].kids)
                        {
                            if (N[c].isText || (N[c].tag != L"td" && N[c].tag != L"th"))
                                continue;
                            std::wstring txt = Trim(Collapse(Children(c, false, true, depth)));
                            std::wstring flat;
                            // A bar inside $...$ stays a plain bar (the table splitter does not cut inside maths, and \| would
                            // turn |x| or P(A|B) into a double bar). A "$" opens maths only when a closing "$" follows.
                            bool inMath = false;
                            auto opensDollar = [&](size_t at)
                            {
                                if (at + 1 >= txt.size() || iswspace(txt[at + 1]) || txt[at + 1] == L'$')
                                    return false;
                                for (size_t e = at + 1; (e = txt.find(L'$', e)) != std::wstring::npos; ++e)
                                    if (!iswspace(txt[e - 1]) && txt[e - 1] != L'\\')
                                        return true;
                                return false;
                            };
                            for (size_t ci = 0; ci < txt.size(); ++ci)
                            {
                                const wchar_t ch = txt[ci];
                                if (ch == L'$' && (ci == 0 || txt[ci - 1] != L'\\'))
                                {
                                    if (inMath)
                                        inMath = false;
                                    else if (opensDollar(ci))
                                        inMath = true;
                                }
                                if (ch == L'\n')
                                    flat += L' ';
                                else if (ch == L'|' && !inMath)
                                    flat += L"\\|";
                                else
                                    flat += ch;
                            }
                            cells.push_back(flat);
                        }
                        if (!cells.empty())
                            rows.push_back(std::move(cells));
                    }
                    else if (N[k].tag == L"thead" || N[k].tag == L"tbody" || N[k].tag == L"tfoot")
                        CollectRows(k, rows, depth + 1);
                }
            }

            std::wstring Table(int id, int depth)
            {
                std::vector<std::vector<std::wstring>> rows;
                CollectRows(id, rows, depth);
                if (rows.empty())
                    return L"";
                size_t cols = 0;
                for (auto &r : rows)
                    cols = std::max(cols, r.size());
                std::wstring o = L"\n\n";
                auto line = [&](const std::vector<std::wstring> &r)
                {
                    o += L"|";
                    for (size_t c = 0; c < cols; ++c)
                        o += L" " + (c < r.size() ? r[c] : std::wstring()) + L" |";
                    o += L"\n";
                };
                line(rows[0]);
                o += L"|";
                for (size_t c = 0; c < cols; ++c)
                    o += L" --- |";
                o += L"\n";
                for (size_t r = 1; r < rows.size(); ++r)
                    line(rows[r]);
                return o + L"\n";
            }
        };

        // Windows "HTML Format" clipboard payload (UTF-8 with a header) -> Markdown. Empty string = nothing usable.
        static std::wstring FromClipboardHtml(const std::string &raw)
        {
            size_t s0 = 0, e0 = raw.size();
            auto readOff = [&](const char *key) -> long
            {
                const size_t p = raw.find(key);
                return p == std::string::npos ? -1 : atol(raw.c_str() + p + strlen(key));
            };
            const long fs = readOff("StartFragment:"), fe = readOff("EndFragment:");
            if (fs > 0 && fe > fs && (size_t)fe <= raw.size())
            {
                s0 = (size_t)fs;
                e0 = (size_t)fe;
            }
            else
            {
                const size_t a = raw.find("<!--StartFragment-->"), b = raw.find("<!--EndFragment-->");
                if (a != std::string::npos && b != std::string::npos && b > a)
                {
                    s0 = a + 20;
                    e0 = b;
                }
                else
                {
                    const size_t h = raw.find('<');
                    s0 = h == std::string::npos ? 0 : h;
                }
            }
            const std::string frag = raw.substr(s0, e0 - s0);
            if (frag.empty())
                return L"";
            const int wn = MultiByteToWideChar(CP_UTF8, 0, frag.data(), (int)frag.size(), nullptr, 0);
            if (wn <= 0)
                return L"";
            std::wstring w((size_t)wn, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, frag.data(), (int)frag.size(), &w[0], wn);
            Converter cv;
            cv.Parse(w);
            std::wstring md = Trim(Converter::Collapse(cv.Children(0, false, false, 0)));
            return md;
        }

        // Plain text copied from a table (rows on lines, cells separated by tabs) -> a Markdown table.
        static std::wstring TabsToTable(const std::wstring &text)
        {
            std::vector<std::wstring> lines;
            size_t i = 0;
            while (i <= text.size())
            {
                size_t e = text.find(L'\n', i);
                if (e == std::wstring::npos)
                    e = text.size();
                std::wstring l = text.substr(i, e - i);
                while (!l.empty() && l.back() == L'\r')
                    l.pop_back();
                if (!l.empty() || e < text.size())
                    lines.push_back(l);
                i = e + 1;
            }
            while (!lines.empty() && lines.back().empty())
                lines.pop_back();
            if (lines.size() < 2)
                return L"";
            size_t cols = 0;
            std::vector<std::vector<std::wstring>> rows;
            for (auto &l : lines)
            {
                if (l.find(L'\t') == std::wstring::npos)
                    return L""; // every line must be a row
                std::vector<std::wstring> cells;
                size_t p = 0;
                for (;;)
                {
                    size_t q = l.find(L'\t', p);
                    cells.push_back(Trim(l.substr(p, q == std::wstring::npos ? std::wstring::npos : q - p)));
                    if (q == std::wstring::npos)
                        break;
                    p = q + 1;
                }
                cols = std::max(cols, cells.size());
                rows.push_back(std::move(cells));
            }
            std::wstring o;
            for (size_t r = 0; r < rows.size(); ++r)
            {
                o += L"|";
                for (size_t c = 0; c < cols; ++c)
                {
                    std::wstring cell = c < rows[r].size() ? rows[r][c] : std::wstring();
                    std::wstring esc;
                    for (wchar_t ch : cell)
                        esc += ch == L'|' ? std::wstring(L"\\|") : std::wstring(1, ch);
                    o += L" " + esc + L" |";
                }
                o += L"\n";
                if (r == 0)
                {
                    o += L"|";
                    for (size_t c = 0; c < cols; ++c)
                        o += L" --- |";
                    o += L"\n";
                }
            }
            return o;
        }

        // Reads the clipboard and returns Markdown if it carries structure worth converting.
        bool ClipboardMarkdown(HWND owner, std::wstring &md)
        {
            static const UINT fmtHtml = RegisterClipboardFormatW(L"HTML Format");
            bool opened = false;
            for (int i = 0; i < 5 && !opened; ++i)
            {
                opened = OpenClipboard(owner) != FALSE;
                if (!opened)
                    Sleep(8);
            }
            if (!opened)
                return false;
            std::string html;
            std::wstring plain;
            constexpr size_t kMaxClipboardHtmlBytes = 8 * 1024 * 1024;
            constexpr size_t kMaxClipboardTextChars = 40000; // matches the note editor's EM_LIMITTEXT
            if (IsClipboardFormatAvailable(fmtHtml))
                if (HANDLE h = GetClipboardData(fmtHtml))
                    if (const char *p = (const char *)GlobalLock(h))
                    {
                        const size_t sz = GlobalSize(h);
                        if (sz > 0 && sz <= kMaxClipboardHtmlBytes)
                            html.assign(p, strnlen(p, sz));
                        GlobalUnlock(h);
                    }
            if (IsClipboardFormatAvailable(CF_UNICODETEXT))
                if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
                    if (const wchar_t *p = (const wchar_t *)GlobalLock(h))
                    {
                        const size_t chars = std::min(GlobalSize(h) / sizeof(wchar_t), kMaxClipboardTextChars);
                        plain.assign(p, wcsnlen(p, chars));
                        GlobalUnlock(h);
                    }
            CloseClipboard();
            if (!html.empty())
            {
                md = FromClipboardHtml(html);
                if (!md.empty())
                    return true;
            }
            md = TabsToTable(plain);
            return !md.empty();
        }

        bool SetClipboardText(HWND owner, const std::wstring &text)
        {
            bool opened = false;
            for (int i = 0; i < 5 && !opened; ++i)
            {
                opened = OpenClipboard(owner) != FALSE;
                if (!opened)
                    Sleep(8);
            }
            if (!opened)
                return false;
            bool ok = false;
            EmptyClipboard();
            HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
            if (g)
            {
                if (wchar_t *p = (wchar_t *)GlobalLock(g))
                {
                    memcpy(p, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
                    GlobalUnlock(g);
                    ok = SetClipboardData(CF_UNICODETEXT, g) != nullptr;
                }
                if (!ok)
                    GlobalFree(g); // on success the clipboard owns the block
            }
            CloseClipboard();
            return ok;
        }
    } // namespace htmlmd
} // namespace ui