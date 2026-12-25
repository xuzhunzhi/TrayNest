#include "rich_text.h"

#include "ui_window.h"

namespace ui
{
    namespace rich
    {


        std::wstring g_monoFont = L"Consolas", g_mathFont = L"Cambria Math";

        static std::map<std::wstring, FontInfo> g_fonts;
        static std::unordered_map<std::wstring, float> g_widths;

        const FontInfo &Font(const Style &st)
        {
            wchar_t key[64];
            _snwprintf(key, 64, L"%d|%d|%d|%d", (int)(st.size * 10), st.weight, st.italic ? 1 : 0, st.fam);
            key[63] = 0;
            auto it = g_fonts.find(key);
            if (it != g_fonts.end())
                return it->second;
            FontInfo fi;
            const std::wstring &fam = st.fam == F_MONO ? g_monoFont : st.fam == F_MATH ? g_mathFont
                                                                                       : g_uiFont;
            if (g_dw && SUCCEEDED(g_dw->CreateTextFormat(fam.c_str(), nullptr, (DWRITE_FONT_WEIGHT)st.weight, st.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, st.size, i18n::DWriteLocale(), &fi.fmt)) && fi.fmt)
            {
                fi.fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                IDWriteTextLayout *tl = nullptr;
                if (SUCCEEDED(g_dw->CreateTextLayout(L"Hxgy", 4, fi.fmt, 1000.f, 1000.f, &tl)) && tl)
                {
                    DWRITE_LINE_METRICS lm[2];
                    UINT32 n = 0;
                    tl->GetLineMetrics(lm, 2, &n);
                    if (n >= 1)
                    {
                        fi.baseline = lm[0].baseline;
                        fi.height = lm[0].height;
                    }
                    tl->Release();
                }
            }
            if (fi.height <= 0.f)
            {
                fi.baseline = st.size * 0.8f;
                fi.height = st.size * 1.25f;
            }
            return g_fonts.emplace(key, fi).first->second;
        }

        float Width(const std::wstring &s, const Style &st)
        {
            if (s.empty())
                return 0.f;
            const FontInfo &fi = Font(st);
            float w = (float)s.size() * st.size * 0.55f;
            if (!fi.fmt)
                return w;
            std::wstring key = std::to_wstring((int)(st.size * 10)) + L"|" + std::to_wstring(st.weight) + (st.italic ? L"i" : L"n") +
                               std::to_wstring(st.fam) + L"|" + s;
            auto it = g_widths.find(key);
            if (it != g_widths.end())
                return it->second;
            if (g_widths.size() > 40000)
                g_widths.clear();
            IDWriteTextLayout *tl = nullptr;
            if (SUCCEEDED(g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), fi.fmt, 100000.f, fi.height * 2.f, &tl)) && tl)
            {
                DWRITE_TEXT_METRICS m{};
                tl->GetMetrics(&m);
                w = m.widthIncludingTrailingWhitespace;
                tl->Release();
            }
            g_widths[key] = w;
            return w;
        }

        void Release()
        {
            for (auto &kv : g_fonts)
                if (kv.second.fmt)
                    kv.second.fmt->Release();
            g_fonts.clear();
            g_widths.clear();
        }

        static Col OpColor(const Palette &p, int c)
        {
            switch (c)
            {
            case C_SUB:
                return p.sub;
            case C_ACCENT:
                return p.accent;
            case C_CODEBG:
                return Fade(p.text, 0.09f);
            case C_BAR:
                return Fade(p.accent, 0.85f);
            case C_BORDER:
                return Fade(p.text, 0.20f);
            case C_HEAD:
                return Fade(p.text, 0.07f);
            default:
                return p.text;
            }
        }

        // Paints the visible part of an op list. ox/oy translate content space into the current target space;
        // vTop/vBot (target space) cull everything outside the viewport.
        void DrawOps(UiWindow &w, const std::vector<Op> &ops, float ox, float oy, float vTop, float vBot)
        {
            D2D1_MATRIX_3X2_F m0;
            w.rt->GetTransform(&m0);
            for (const Op &o : ops)
            {
                if (o.kind == OP_RECT)
                {
                    if (o.y2 + oy < vTop || o.y + oy > vBot)
                        continue;
                    const D2D1_RECT_F r{o.x + ox, o.y + oy, o.x2 + ox, o.y2 + oy};
                    if (o.th > 0.f)
                        w.RoundFill(r, o.th, OpColor(w.pal, o.color));
                    else
                        w.Fill(r, OpColor(w.pal, o.color));
                }
                else if (o.kind == OP_LINE)
                {
                    if (std::max(o.y, o.y2) + oy < vTop || std::min(o.y, o.y2) + oy > vBot)
                        continue;
                    w.Line(o.x + ox, o.y + oy, o.x2 + ox, o.y2 + oy, OpColor(w.pal, o.color), o.th);
                }
                else
                {
                    const FontInfo &fi = Font(o.st);
                    if (!fi.fmt)
                        continue;
                    const float top = o.y - fi.baseline + oy;
                    if (top + fi.height * std::max(1.f, o.sy) < vTop - fi.height || top > vBot)
                        continue;
                    const D2D1_RECT_F r{o.x + ox, top, o.x + ox + o.x2 + 8.f, top + fi.height};
                    w.Color(OpColor(w.pal, o.color));
                    const bool stretched = o.sx != 1.f || o.sy != 1.f;
                    if (stretched)
                    { // stretch about the glyph's visual centre (the math axis)
                        const float cx = o.x + ox + o.x2 / 2, cy = o.y + oy - 0.25f * o.st.size;
                        D2D1_MATRIX_3X2_F m = m0;
                        m._11 = o.sx;
                        m._22 = o.sy;
                        m._31 = m0._31 + cx - o.sx * cx;
                        m._32 = m0._32 + cy - o.sy * cy;
                        w.rt->SetTransform(&m);
                    }
                    w.rt->DrawText(o.s.c_str(), (UINT32)o.s.size(), fi.fmt, &r, w.br, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
                    if (stretched)
                        w.rt->SetTransform(&m0);
                    if (!o.url.empty())
                        w.Line(o.x + ox, o.y + oy + 0.14f * o.st.size + 1.f, o.x + ox + o.x2, o.y + oy + 0.14f * o.st.size + 1.f, OpColor(w.pal, o.color), 1.f);
                }
            }
        }

        // ---- p5b: markdown + TeX layout logic. Needs: Style, Op, FontInfo, Font(), Width(), Fam, C_* ----
        // (platform independent: only Font() and Width() touch DirectWrite)

        static void AppendCp(std::wstring &s, uint32_t cp)
        {
            if (sizeof(wchar_t) == 2 && cp > 0xFFFF)
            {
                cp -= 0x10000;
                s += (wchar_t)(0xD800 + (cp >> 10));
                s += (wchar_t)(0xDC00 + (cp & 0x3FF));
            }
            else
                s += (wchar_t)cp;
        }

        static void AppendOps(std::vector<Op> &dst, const std::vector<Op> &src, float dx, float dy)
        {
            for (Op o : src)
            {
                o.x += dx;
                o.y += dy;
                if (o.kind != OP_TEXT)
                {
                    o.x2 += dx;
                    o.y2 += dy;
                } // for text x2 is the width
                dst.push_back(std::move(o));
            }
        }
        static Op MkLine(float x1, float y1, float x2, float y2, float th, int color = C_TEXT)
        {
            Op o;
            o.kind = OP_LINE;
            o.x = x1;
            o.y = y1;
            o.x2 = x2;
            o.y2 = y2;
            o.th = th;
            o.color = color;
            return o;
        }
        static Op MkRect(float l, float t, float r, float b, float rad, int color)
        {
            Op o;
            o.kind = OP_RECT;
            o.x = l;
            o.y = t;
            o.x2 = r;
            o.y2 = b;
            o.th = rad;
            o.color = color;
            return o;
        }

        // ============================================================================
        //  TeX math
        // ============================================================================
        enum
        {
            M_ORD = 0,
            M_OP,
            M_BIN,
            M_REL,
            M_OPEN,
            M_CLOSE,
            M_PUNCT,
            M_INNER
        };
        struct MBox
        {
            float w = 0, asc = 0, desc = 0;
            std::vector<Op> ops;
        }; // y: 0 = baseline, positive = down
        struct MCtx
        {
            float size = 16.f;
            int sty = 0;
            int var = 0;
        }; // sty: 0 display, 1 text, 2 script, 3 scriptscript
        struct MAtom
        {
            MBox b;
            int cls = M_ORD;
            bool space = false, big = false, limits = false;
            int forceLim = 0;
        };

        static void GlyphExtent(wchar_t ch, float size, float &asc, float &desc)
        {
            float a = .72f, d = .2f;
            if (ch >= L'0' && ch <= L'9')
            {
                a = .70f;
                d = 0;
            }
            else if (ch >= L'a' && ch <= L'z')
            {
                a = wcschr(L"acemnorsuvwxz", ch) ? .46f : .72f;
                d = wcschr(L"gjpqy", ch) ? .22f : 0.f;
            }
            else if (ch >= L'A' && ch <= L'Z')
            {
                a = .70f;
                d = ch == L'Q' ? .1f : 0.f;
            }
            else if (ch >= 0x3B1 && ch <= 0x3C9)
            {
                a = .55f;
                d = wcschr(L"\u03B2\u03B3\u03B6\u03B7\u03BC\u03BE\u03C1\u03C2\u03C6\u03C7\u03C8", ch) ? .22f : 0.f;
            }
            else if (ch >= 0x391 && ch <= 0x3A9)
            {
                a = .70f;
                d = 0;
            }
            else if (ch && wcschr(L"([{|)]}\u27E8\u27E9\u230A\u230B\u2308\u2309\u2016", ch))
            {
                a = .75f;
                d = .25f;
            }
            else if (ch == L',' || ch == L';')
            {
                a = .1f;
                d = .15f;
            }
            else if (ch == L'.' || ch == 0x22C5 || ch == 0xB7)
            {
                a = .1f;
                d = 0;
            }
            else if (ch && wcschr(L"+-=<>:\u2212\u2264\u2265\u2260\u2248\u00B1\u00D7\u00F7\u2213\u2217\u2208\u2209\u2282\u2283\u2286\u2287\u2192\u2190\u2194\u21D2\u21D0\u21D4\u21A6\u221D\u223C\u2261\u2223", ch))
            {
                a = .55f;
                d = .05f;
            }
            asc = a * size;
            desc = d * size;
        }

        static std::wstring MathAlpha(wchar_t ch, int var)
        {
            std::wstring r;
            const bool up = ch >= L'A' && ch <= L'Z', lo = ch >= L'a' && ch <= L'z';
            if (!up && !lo)
            {
                r += ch;
                return r;
            }
            const int i = up ? ch - L'A' : ch - L'a';
            uint32_t cp = ch;
            switch (var)
            {
            case 0: // math italic
                if (ch == L'h')
                    cp = 0x210E;
                else
                    cp = (up ? 0x1D434 : 0x1D44E) + i;
                break;
            case 2:
                cp = (up ? 0x1D400 : 0x1D41A) + i;
                break; // bold
            case 7:
                cp = (up ? 0x1D468 : 0x1D482) + i;
                break; // bold italic
            case 3:
            { // blackboard
                static const wchar_t *ex = L"C\u2102H\u210DN\u2115P\u2119Q\u211AR\u211DZ\u2124";
                cp = (up ? 0x1D538 : 0x1D552) + i;
                for (const wchar_t *e = ex; up && *e; e += 2)
                    if (*e == ch)
                        cp = e[1];
                break;
            }
            case 4:
            { // script
                static const wchar_t *exu = L"B\u212CE\u2130F\u2131H\u210BI\u2110L\u2112M\u2133R\u211B";
                static const wchar_t *exl = L"e\u212Fg\u210Ao\u2134";
                cp = (up ? 0x1D49C : 0x1D4B6) + i;
                for (const wchar_t *e = up ? exu : exl; *e; e += 2)
                    if (*e == ch)
                        cp = e[1];
                break;
            }
            case 5:
            { // fraktur
                static const wchar_t *ex = L"C\u212DH\u210CI\u2111R\u211CZ\u2128";
                cp = (up ? 0x1D504 : 0x1D51E) + i;
                for (const wchar_t *e = ex; up && *e; e += 2)
                    if (*e == ch)
                        cp = e[1];
                break;
            }
            default:
                break; // upright
            }
            AppendCp(r, cp);
            return r;
        }

        static MBox GlyphBox(const std::wstring &s, wchar_t metricCh, const MCtx &c, int fam = F_MATH, int weight = 400,
                             bool ital = false, float mul = 1.f, int color = C_TEXT)
        {
            MBox b;
            Style st;
            st.size = c.size * mul;
            st.fam = fam;
            st.weight = weight;
            st.italic = ital;
            st.color = color;
            const float w = Width(s, st);
            Op o;
            o.kind = OP_TEXT;
            o.x = 0;
            o.y = 0;
            o.x2 = w;
            o.st = st;
            o.s = s;
            o.color = color;
            b.ops.push_back(o);
            b.w = w;
            GlyphExtent(metricCh, st.size, b.asc, b.desc);
            return b;
        }

        struct SymDef
        {
            const wchar_t *name;
            const wchar_t *text;
            int cls;
        };
        static const SymDef kSyms[] = {
            // Greek
            {L"alpha", L"\u03B1", M_ORD},
            {L"beta", L"\u03B2", M_ORD},
            {L"gamma", L"\u03B3", M_ORD},
            {L"delta", L"\u03B4", M_ORD},
            {L"epsilon", L"\u03B5", M_ORD},
            {L"varepsilon", L"\u03F5", M_ORD},
            {L"zeta", L"\u03B6", M_ORD},
            {L"eta", L"\u03B7", M_ORD},
            {L"theta", L"\u03B8", M_ORD},
            {L"vartheta", L"\u03D1", M_ORD},
            {L"iota", L"\u03B9", M_ORD},
            {L"kappa", L"\u03BA", M_ORD},
            {L"varkappa", L"\u03F0", M_ORD},
            {L"lambda", L"\u03BB", M_ORD},
            {L"mu", L"\u03BC", M_ORD},
            {L"nu", L"\u03BD", M_ORD},
            {L"xi", L"\u03BE", M_ORD},
            {L"omicron", L"\u03BF", M_ORD},
            {L"pi", L"\u03C0", M_ORD},
            {L"varpi", L"\u03D6", M_ORD},
            {L"rho", L"\u03C1", M_ORD},
            {L"varrho", L"\u03F1", M_ORD},
            {L"sigma", L"\u03C3", M_ORD},
            {L"varsigma", L"\u03C2", M_ORD},
            {L"tau", L"\u03C4", M_ORD},
            {L"upsilon", L"\u03C5", M_ORD},
            {L"phi", L"\u03C6", M_ORD},
            {L"varphi", L"\u03D5", M_ORD},
            {L"chi", L"\u03C7", M_ORD},
            {L"psi", L"\u03C8", M_ORD},
            {L"omega", L"\u03C9", M_ORD},
            {L"Gamma", L"\u0393", M_ORD},
            {L"Delta", L"\u0394", M_ORD},
            {L"Theta", L"\u0398", M_ORD},
            {L"Lambda", L"\u039B", M_ORD},
            {L"Xi", L"\u039E", M_ORD},
            {L"Pi", L"\u03A0", M_ORD},
            {L"Sigma", L"\u03A3", M_ORD},
            {L"Upsilon", L"\u03A5", M_ORD},
            {L"Phi", L"\u03A6", M_ORD},
            {L"Psi", L"\u03A8", M_ORD},
            {L"Omega", L"\u03A9", M_ORD},
            // binary operators
            {L"times", L"\u00D7", M_BIN},
            {L"cdot", L"\u22C5", M_BIN},
            {L"pm", L"\u00B1", M_BIN},
            {L"mp", L"\u2213", M_BIN},
            {L"div", L"\u00F7", M_BIN},
            {L"ast", L"\u2217", M_BIN},
            {L"star", L"\u22C6", M_BIN},
            {L"circ", L"\u2218", M_BIN},
            {L"bullet", L"\u2219", M_BIN},
            {L"oplus", L"\u2295", M_BIN},
            {L"ominus", L"\u2296", M_BIN},
            {L"otimes", L"\u2297", M_BIN},
            {L"odot", L"\u2299", M_BIN},
            {L"cup", L"\u222A", M_BIN},
            {L"cap", L"\u2229", M_BIN},
            {L"setminus", L"\u2216", M_BIN},
            {L"wedge", L"\u2227", M_BIN},
            {L"land", L"\u2227", M_BIN},
            {L"vee", L"\u2228", M_BIN},
            {L"lor", L"\u2228", M_BIN},
            {L"sqcup", L"\u2294", M_BIN},
            {L"sqcap", L"\u2293", M_BIN},
            {L"uplus", L"\u228E", M_BIN},
            {L"dagger", L"\u2020", M_BIN},
            {L"ddagger", L"\u2021", M_BIN},
            {L"cdotp", L"\u22C5", M_BIN},
            // relations
            {L"le", L"\u2264", M_REL},
            {L"leq", L"\u2264", M_REL},
            {L"ge", L"\u2265", M_REL},
            {L"geq", L"\u2265", M_REL},
            {L"ne", L"\u2260", M_REL},
            {L"neq", L"\u2260", M_REL},
            {L"approx", L"\u2248", M_REL},
            {L"equiv", L"\u2261", M_REL},
            {L"sim", L"\u223C", M_REL},
            {L"simeq", L"\u2243", M_REL},
            {L"cong", L"\u2245", M_REL},
            {L"propto", L"\u221D", M_REL},
            {L"in", L"\u2208", M_REL},
            {L"notin", L"\u2209", M_REL},
            {L"ni", L"\u220B", M_REL},
            {L"subset", L"\u2282", M_REL},
            {L"supset", L"\u2283", M_REL},
            {L"subseteq", L"\u2286", M_REL},
            {L"supseteq", L"\u2287", M_REL},
            {L"nsubseteq", L"\u2288", M_REL},
            {L"subsetneq", L"\u228A", M_REL},
            {L"supsetneq", L"\u228B", M_REL},
            {L"parallel", L"\u2225", M_REL},
            {L"perp", L"\u22A5", M_REL},
            {L"mid", L"\u2223", M_REL},
            {L"nmid", L"\u2224", M_REL},
            {L"ll", L"\u226A", M_REL},
            {L"gg", L"\u226B", M_REL},
            {L"asymp", L"\u224D", M_REL},
            {L"doteq", L"\u2250", M_REL},
            {L"prec", L"\u227A", M_REL},
            {L"succ", L"\u227B", M_REL},
            {L"preceq", L"\u2AAF", M_REL},
            {L"succeq", L"\u2AB0", M_REL},
            {L"leqslant", L"\u2A7D", M_REL},
            {L"geqslant", L"\u2A7E", M_REL},
            {L"vdash", L"\u22A2", M_REL},
            {L"dashv", L"\u22A3", M_REL},
            {L"models", L"\u22A8", M_REL},
            {L"triangleq", L"\u225C", M_REL},
            {L"ncong", L"\u2247", M_REL},
            {L"to", L"\u2192", M_REL},
            {L"rightarrow", L"\u2192", M_REL},
            {L"leftarrow", L"\u2190", M_REL},
            {L"gets", L"\u2190", M_REL},
            {L"leftrightarrow", L"\u2194", M_REL},
            {L"Rightarrow", L"\u21D2", M_REL},
            {L"Leftarrow", L"\u21D0", M_REL},
            {L"Leftrightarrow", L"\u21D4", M_REL},
            {L"iff", L"\u27FA", M_REL},
            {L"implies", L"\u27F9", M_REL},
            {L"impliedby", L"\u27F8", M_REL},
            {L"mapsto", L"\u21A6", M_REL},
            {L"longmapsto", L"\u27FC", M_REL},
            {L"uparrow", L"\u2191", M_REL},
            {L"downarrow", L"\u2193", M_REL},
            {L"updownarrow", L"\u2195", M_REL},
            {L"Uparrow", L"\u21D1", M_REL},
            {L"Downarrow", L"\u21D3", M_REL},
            {L"longrightarrow", L"\u27F6", M_REL},
            {L"longleftarrow", L"\u27F5", M_REL},
            {L"longleftrightarrow", L"\u27F7", M_REL},
            {L"Longrightarrow", L"\u27F9", M_REL},
            {L"Longleftarrow", L"\u27F8", M_REL},
            {L"Longleftrightarrow", L"\u27FA", M_REL},
            {L"hookrightarrow", L"\u21AA", M_REL},
            {L"hookleftarrow", L"\u21A9", M_REL},
            {L"rightharpoonup", L"\u21C0", M_REL},
            {L"leftharpoonup", L"\u21BD", M_REL},
            {L"nearrow", L"\u2197", M_REL},
            {L"searrow", L"\u2198", M_REL},
            {L"nwarrow", L"\u2196", M_REL},
            {L"swarrow", L"\u2199", M_REL},
            {L"rightleftharpoons", L"\u21CC", M_REL},
            // ordinary symbols
            {L"infty", L"\u221E", M_ORD},
            {L"partial", L"\u2202", M_ORD},
            {L"nabla", L"\u2207", M_ORD},
            {L"forall", L"\u2200", M_ORD},
            {L"exists", L"\u2203", M_ORD},
            {L"nexists", L"\u2204", M_ORD},
            {L"emptyset", L"\u2205", M_ORD},
            {L"varnothing", L"\u2205", M_ORD},
            {L"hbar", L"\u210F", M_ORD},
            {L"ell", L"\u2113", M_ORD},
            {L"Re", L"\u211C", M_ORD},
            {L"Im", L"\u2111", M_ORD},
            {L"aleph", L"\u2135", M_ORD},
            {L"angle", L"\u2220", M_ORD},
            {L"triangle", L"\u25B3", M_ORD},
            {L"prime", L"\u2032", M_ORD},
            {L"degree", L"\u00B0", M_ORD},
            {L"square", L"\u25A1", M_ORD},
            {L"Box", L"\u25A1", M_ORD},
            {L"blacksquare", L"\u25A0", M_ORD},
            {L"checkmark", L"\u2713", M_ORD},
            {L"therefore", L"\u2234", M_ORD},
            {L"because", L"\u2235", M_ORD},
            {L"wp", L"\u2118", M_ORD},
            {L"imath", L"\u0131", M_ORD},
            {L"jmath", L"\u0237", M_ORD},
            {L"top", L"\u22A4", M_ORD},
            {L"bot", L"\u22A5", M_ORD},
            {L"neg", L"\u00AC", M_ORD},
            {L"lnot", L"\u00AC", M_ORD},
            {L"cdots", L"\u22EF", M_INNER},
            {L"ldots", L"\u2026", M_INNER},
            {L"dots", L"\u2026", M_INNER},
            {L"dotsc", L"\u2026", M_INNER},
            {L"dotsb", L"\u22EF", M_INNER},
            {L"vdots", L"\u22EE", M_INNER},
            {L"ddots", L"\u22F1", M_INNER},
            {L"S", L"\u00A7", M_ORD},
            {L"P", L"\u00B6", M_ORD},
            {L"copyright", L"\u00A9", M_ORD},
            {L"dag", L"\u2020", M_ORD},
            {L"ddag", L"\u2021", M_ORD},
            {L"colon", L":", M_PUNCT},
            {L"textdegree", L"\u00B0", M_ORD},
            // delimiters as plain atoms
            {L"{", L"{", M_OPEN},
            {L"}", L"}", M_CLOSE},
            {L"lbrace", L"{", M_OPEN},
            {L"rbrace", L"}", M_CLOSE},
            {L"langle", L"\u27E8", M_OPEN},
            {L"rangle", L"\u27E9", M_CLOSE},
            {L"lfloor", L"\u230A", M_OPEN},
            {L"rfloor", L"\u230B", M_CLOSE},
            {L"lceil", L"\u2308", M_OPEN},
            {L"rceil", L"\u2309", M_CLOSE},
            {L"lbrack", L"[", M_OPEN},
            {L"rbrack", L"]", M_CLOSE},
            {L"|", L"\u2016", M_ORD},
            {L"vert", L"|", M_ORD},
            {L"lvert", L"|", M_OPEN},
            {L"rvert", L"|", M_CLOSE},
            {L"Vert", L"\u2016", M_ORD},
            {L"lVert", L"\u2016", M_OPEN},
            {L"rVert", L"\u2016", M_CLOSE},
            {L"backslash", L"\\", M_ORD},
            // escaped characters
            {L"$", L"$", M_ORD},
            {L"%", L"%", M_ORD},
            {L"&", L"&", M_ORD},
            {L"#", L"#", M_ORD},
            {L"_", L"_", M_ORD},
            {L"mathbin", L"", M_ORD},
        };

        struct BigDef
        {
            const wchar_t *name;
            const wchar_t *text;
            bool limits;
            float tall;
        };
        static const BigDef kBigs[] = {
            {L"sum", L"\u2211", true, 1.f},
            {L"prod", L"\u220F", true, 1.f},
            {L"coprod", L"\u2210", true, 1.f},
            {L"bigcup", L"\u22C3", true, 1.f},
            {L"bigcap", L"\u22C2", true, 1.f},
            {L"bigvee", L"\u22C1", true, 1.f},
            {L"bigwedge", L"\u22C0", true, 1.f},
            {L"bigoplus", L"\u2A01", true, 1.f},
            {L"bigotimes", L"\u2A02", true, 1.f},
            {L"bigodot", L"\u2A00", true, 1.f},
            {L"biguplus", L"\u2A04", true, 1.f},
            {L"int", L"\u222B", false, 1.25f},
            {L"iint", L"\u222C", false, 1.25f},
            {L"iiint", L"\u222D", false, 1.25f},
            {L"oint", L"\u222E", false, 1.25f},
            {L"oiint", L"\u222F", false, 1.25f},
        };

        static const wchar_t *const kFuncs[] = {L"sin", L"cos", L"tan", L"cot", L"sec", L"csc", L"arcsin", L"arccos", L"arctan",
                                                L"sinh", L"cosh", L"tanh", L"coth", L"log", L"ln", L"lg", L"exp", L"lim", L"limsup", L"liminf", L"max", L"min",
                                                L"sup", L"inf", L"det", L"gcd", L"arg", L"deg", L"dim", L"ker", L"hom", L"Pr", L"mod", L"bmod", L"tr", L"rank"};
        static const wchar_t *const kLimitFuncs[] = {L"lim", L"limsup", L"liminf", L"max", L"min", L"sup", L"inf", L"det", L"gcd", L"Pr"};

        static int Mu(int a, int b)
        { // inter-atom spacing in mu (1/18 em)
            static const signed char t[8][8] = {
                /*ORD  */ {0, 3, 4, 5, 0, 0, 0, 3},
                /*OP   */ {3, 3, 0, 5, 0, 0, 0, 3},
                /*BIN  */ {4, 4, 0, 0, 4, 0, 0, 4},
                /*REL  */ {5, 5, 0, 0, 5, 0, 0, 5},
                /*OPEN */ {0, 0, 0, 0, 0, 0, 0, 0},
                /*CLOSE*/ {0, 3, 4, 5, 0, 0, 0, 3},
                /*PUNCT*/ {3, 3, 0, 3, 3, 3, 3, 3},
                /*INNER*/ {3, 3, 4, 5, 3, 0, 3, 3}};
            return t[a][b];
        }

        static MCtx ScriptCtx(const MCtx &c)
        {
            MCtx s = c;
            if (c.sty < 2)
            {
                s.size = c.size * 0.7f;
                s.sty = 2;
            }
            else
            {
                s.size = c.size * 0.714f;
                s.sty = 3;
            }
            return s;
        }

        static MBox Assemble(std::vector<MAtom> &at, const MCtx &c)
        {
            int prev = -1;
            for (size_t i = 0; i < at.size(); ++i)
            { // TeX: a binary operator without a left/right operand is ordinary
                if (at[i].space)
                    continue;
                if (at[i].cls == M_BIN)
                {
                    bool conv = prev < 0 || prev == M_BIN || prev == M_REL || prev == M_OPEN || prev == M_PUNCT || prev == M_OP;
                    if (!conv)
                    {
                        int nx = -1;
                        for (size_t j = i + 1; j < at.size(); ++j)
                            if (!at[j].space)
                            {
                                nx = at[j].cls;
                                break;
                            }
                        conv = nx < 0 || nx == M_REL || nx == M_CLOSE || nx == M_PUNCT;
                    }
                    if (conv)
                        at[i].cls = M_ORD;
                }
                prev = at[i].cls;
            }
            MBox out;
            float x = 0;
            int pc = -1;
            const float unit = c.size / 18.f;
            for (auto &a : at)
            {
                if (!a.space && pc >= 0 && c.sty < 2)
                    x += (float)Mu(pc, a.cls) * unit;
                AppendOps(out.ops, a.b.ops, x, 0);
                x += a.b.w;
                out.asc = std::max(out.asc, a.b.asc);
                out.desc = std::max(out.desc, a.b.desc);
                if (!a.space)
                    pc = a.cls;
            }
            out.w = x;
            return out;
        }

        static MBox Delim(const std::wstring &d, float H, float yc, const MCtx &c)
        {
            MBox b;
            if (d.empty() || d == L".")
                return b;
            Style st;
            st.size = c.size;
            st.fam = F_MATH;
            const float w = Width(d, st), nat = c.size;
            const float sy = std::max(1.f, H / nat);
            Op o;
            o.kind = OP_TEXT;
            o.x = 0;
            o.y = yc + 0.25f * c.size;
            o.x2 = w;
            o.st = st;
            o.s = d;
            o.sy = sy;
            b.ops.push_back(o);
            b.w = w + (sy > 1.4f ? 0.05f * c.size : 0.f);
            const float hh = std::max(H, nat);
            b.asc = hh / 2 - yc;
            b.desc = yc + hh / 2;
            return b;
        }

        static MBox Wrap(const std::wstring &l, const std::wstring &r, const MBox &inner, const MCtx &c, float minH = 0.f)
        {
            float H = inner.asc + inner.desc, yc = (inner.desc - inner.asc) / 2;
            if (H < c.size)
            {
                H = c.size;
                yc = -0.25f * c.size;
            }
            if (minH > H)
            {
                H = minH;
                yc = -0.25f * c.size;
            }
            MBox L = Delim(l, H, yc, c), R = Delim(r, H, yc, c), out;
            const float g = 0.04f * c.size;
            float x = 0;
            AppendOps(out.ops, L.ops, x, 0);
            x += L.w + (L.w > 0 ? g : 0);
            AppendOps(out.ops, inner.ops, x, 0);
            x += inner.w + (R.w > 0 ? g : 0);
            AppendOps(out.ops, R.ops, x, 0);
            x += R.w;
            out.w = x;
            out.asc = std::max({L.asc, inner.asc, R.asc});
            out.desc = std::max({L.desc, inner.desc, R.desc});
            return out;
        }

        static MBox LayoutGrid(std::vector<std::vector<MBox>> &rows, const std::vector<int> &align, const std::vector<float> &gaps,
                               float rowGap, const MCtx &c)
        {
            const float s = c.size;
            size_t nc = 0;
            for (auto &r : rows)
                nc = std::max(nc, r.size());
            MBox out;
            if (nc == 0 || rows.empty())
                return out;
            std::vector<float> cw(nc, 0.f), ra(rows.size(), 0.72f * s), rd(rows.size(), 0.25f * s);
            for (size_t i = 0; i < rows.size(); ++i)
                for (size_t j = 0; j < rows[i].size(); ++j)
                {
                    cw[j] = std::max(cw[j], rows[i][j].w);
                    ra[i] = std::max(ra[i], rows[i][j].asc);
                    rd[i] = std::max(rd[i], rows[i][j].desc);
                }
            float Ht = rowGap * (float)(rows.size() - 1);
            for (size_t i = 0; i < rows.size(); ++i)
                Ht += ra[i] + rd[i];
            std::vector<float> cx(nc, 0.f);
            for (size_t j = 1; j < nc; ++j)
                cx[j] = cx[j - 1] + cw[j - 1] + (j - 1 < gaps.size() ? gaps[j - 1] : s);
            float yTop = -0.25f * s - Ht / 2;
            for (size_t i = 0; i < rows.size(); ++i)
            {
                const float yb = yTop + ra[i];
                for (size_t j = 0; j < rows[i].size(); ++j)
                {
                    const int al = j < align.size() ? align[j] : 1;
                    const float dx = al == 2 ? cw[j] - rows[i][j].w : al == 1 ? (cw[j] - rows[i][j].w) / 2
                                                                              : 0.f;
                    AppendOps(out.ops, rows[i][j].ops, cx[j] + dx, yb);
                }
                yTop += ra[i] + rd[i] + rowGap;
            }
            out.w = cx[nc - 1] + cw[nc - 1];
            out.asc = Ht / 2 + 0.25f * s;
            out.desc = std::max(0.f, Ht / 2 - 0.25f * s);
            return out;
        }

        static std::wstring DelimFromCmd(const std::wstring &n)
        {
            if (n == L"{" || n == L"lbrace")
                return L"{";
            if (n == L"}" || n == L"rbrace")
                return L"}";
            if (n == L"langle")
                return L"\u27E8";
            if (n == L"rangle")
                return L"\u27E9";
            if (n == L"lfloor")
                return L"\u230A";
            if (n == L"rfloor")
                return L"\u230B";
            if (n == L"lceil")
                return L"\u2308";
            if (n == L"rceil")
                return L"\u2309";
            if (n == L"|" || n == L"Vert" || n == L"lVert" || n == L"rVert")
                return L"\u2016";
            if (n == L"vert" || n == L"lvert" || n == L"rvert")
                return L"|";
            if (n == L"lbrack")
                return L"[";
            if (n == L"rbrack")
                return L"]";
            if (n == L"backslash")
                return L"\\";
            if (n == L"uparrow")
                return L"\u2191";
            if (n == L"downarrow")
                return L"\u2193";
            return L"";
        }

        struct MathParser
        {
            const std::wstring &s;
            size_t p = 0;
            int depth = 0;
            explicit MathParser(const std::wstring &str) : s(str) {}

            bool Eof() const { return p >= s.size(); }
            void SkipWs()
            {
                while (p < s.size() && iswspace(s[p]))
                    ++p;
            }
            std::wstring PeekCmdName() const
            { // s[p] == '\\'
                size_t q = p + 1;
                if (q >= s.size())
                    return L"";
                if (iswalpha(s[q]))
                {
                    size_t e = q;
                    while (e < s.size() && iswalpha(s[e]))
                        ++e;
                    return s.substr(q, e - q);
                }
                return s.substr(q, 1);
            }
            std::wstring ReadCmd()
            {
                std::wstring n = PeekCmdName();
                p += 1 + n.size();
                return n;
            }

            std::wstring ReadRawGroup()
            {
                SkipWs();
                if (p >= s.size())
                    return L"";
                if (s[p] != L'{')
                    return std::wstring(1, s[p++]);
                int d = 0;
                size_t q = p;
                for (; q < s.size(); ++q)
                {
                    if (s[q] == L'\\')
                    {
                        ++q;
                        continue;
                    }
                    if (s[q] == L'{')
                        ++d;
                    else if (s[q] == L'}')
                    {
                        if (--d == 0)
                            break;
                    }
                }
                const size_t endq = std::min(q, s.size());
                std::wstring r = s.substr(p + 1, endq > p + 1 ? endq - p - 1 : 0);
                p = q < s.size() ? q + 1 : s.size();
                return r;
            }
            static std::wstring UnescText(const std::wstring &t)
            {
                std::wstring r;
                for (size_t i = 0; i < t.size(); ++i)
                {
                    if (t[i] == L'\\' && i + 1 < t.size() && wcschr(L"$%&#_{} ", t[i + 1]))
                    {
                        r += t[++i];
                        continue;
                    }
                    if (t[i] == L'~')
                    {
                        r += L' ';
                        continue;
                    }
                    r += t[i];
                }
                return r;
            }

            MBox ParseGroupArg(const MCtx &c)
            {
                SkipWs();
                if (Eof())
                    return MBox();
                if (s[p] == L'{')
                {
                    ++p;
                    MBox b = ParseSeq(c);
                    SkipWs();
                    if (p < s.size() && s[p] == L'}')
                        ++p;
                    return b;
                }
                if (s[p] == L'}' || s[p] == L'&')
                    return MBox();
                MAtom a;
                ParseAtom(c, a);
                return a.b;
            }

            MBox ParseScriptArg(const MCtx &c) { return ParseGroupArg(ScriptCtx(c)); }

            MBox ParseSeq(MCtx c)
            {
                if (++depth > 40)
                {
                    --depth;
                    return MBox();
                }
                std::vector<MAtom> atoms;
                while (true)
                {
                    SkipWs();
                    if (Eof())
                        break;
                    const wchar_t ch = s[p];
                    if (ch == L'}' || ch == L'&')
                        break;
                    if (ch == L'\\')
                    {
                        const std::wstring n = PeekCmdName();
                        if (n == L"\\" || n == L"right" || n == L"end")
                            break;
                        if (n == L"displaystyle")
                        {
                            p += 1 + n.size();
                            c.sty = 0;
                            continue;
                        }
                        if (n == L"textstyle")
                        {
                            p += 1 + n.size();
                            c.sty = 1;
                            continue;
                        }
                    }
                    const size_t before = p;
                    MAtom a;
                    if (ParseAtomWithScripts(c, a))
                        atoms.push_back(std::move(a));
                    if (p == before)
                        ++p;
                }
                --depth;
                return Assemble(atoms, c);
            }

            bool ParseAtomWithScripts(const MCtx &c, MAtom &a)
            {
                SkipWs();
                if (Eof() || !ParseAtom(c, a))
                    return false;
                if (a.space)
                    return true;
                for (;;)
                { // \limits / \nolimits
                    const size_t save = p;
                    SkipWs();
                    if (p < s.size() && s[p] == L'\\')
                    {
                        const std::wstring n = PeekCmdName();
                        if (n == L"limits")
                        {
                            p += 7;
                            a.forceLim = 1;
                            continue;
                        }
                        if (n == L"nolimits")
                        {
                            p += 9;
                            a.forceLim = -1;
                            continue;
                        }
                    }
                    p = save;
                    break;
                }
                MBox sup, sub;
                bool hasSup = false, hasSub = false;
                int primes = 0;
                for (;;)
                {
                    const size_t save = p;
                    SkipWs();
                    if (p >= s.size())
                    {
                        p = save;
                        break;
                    }
                    const wchar_t ch = s[p];
                    if (ch == L'^' && !hasSup)
                    {
                        ++p;
                        sup = ParseScriptArg(c);
                        hasSup = true;
                    }
                    else if (ch == L'_' && !hasSub)
                    {
                        ++p;
                        sub = ParseScriptArg(c);
                        hasSub = true;
                    }
                    else if (ch == L'\'' && !hasSup)
                    {
                        ++p;
                        ++primes;
                    }
                    else
                    {
                        p = save;
                        break;
                    }
                    if (primes && hasSup)
                    {
                        primes = 0;
                    }
                }
                if (primes && !hasSup)
                {
                    const MCtx sc = ScriptCtx(c);
                    sup = GlyphBox(std::wstring(primes > 2 ? 2 : (size_t)primes, L'\u2032'), L'\'', sc);
                    hasSup = true;
                }
                if (hasSup || hasSub)
                    a.b = ApplyScripts(a, sup, sub, hasSup, hasSub, c);
                return true;
            }

            static MBox ApplyScripts(const MAtom &a, const MBox &sup, const MBox &sub, bool hasSup, bool hasSub, const MCtx &c)
            {
                const float s = c.size;
                const bool limitsMode = a.big && ((a.limits && c.sty == 0 && a.forceLim >= 0) || a.forceLim == 1);
                MBox out;
                if (limitsMode)
                {
                    const float W = std::max({a.b.w, hasSup ? sup.w : 0.f, hasSub ? sub.w : 0.f});
                    const float gap = 0.12f * s;
                    AppendOps(out.ops, a.b.ops, (W - a.b.w) / 2, 0);
                    out.asc = a.b.asc;
                    out.desc = a.b.desc;
                    if (hasSup)
                    {
                        const float y = -(a.b.asc + gap + sup.desc);
                        AppendOps(out.ops, sup.ops, (W - sup.w) / 2, y);
                        out.asc = std::max(out.asc, -y + sup.asc);
                    }
                    if (hasSub)
                    {
                        const float y = a.b.desc + gap + sub.asc;
                        AppendOps(out.ops, sub.ops, (W - sub.w) / 2, y);
                        out.desc = std::max(out.desc, y + sub.desc);
                    }
                    out.w = W;
                    return out;
                }
                const float x0 = a.b.w + 0.02f * s;
                float supShift = std::max(0.36f * s, a.b.asc - 0.27f * s);
                float subShift = std::max(0.15f * s, a.b.desc + 0.05f * s);
                if (hasSup && hasSub)
                {
                    const float gap = subShift + supShift - sub.asc - sup.desc, need = 0.18f * s;
                    if (gap < need)
                        subShift += need - gap;
                }
                AppendOps(out.ops, a.b.ops, 0, 0);
                out.asc = a.b.asc;
                out.desc = a.b.desc;
                float w = a.b.w;
                if (hasSup)
                {
                    AppendOps(out.ops, sup.ops, x0, -supShift);
                    out.asc = std::max(out.asc, supShift + sup.asc);
                    w = std::max(w, x0 + sup.w);
                }
                if (hasSub)
                {
                    AppendOps(out.ops, sub.ops, x0, subShift);
                    out.desc = std::max(out.desc, subShift + sub.desc);
                    w = std::max(w, x0 + sub.w);
                }
                out.w = w + ((hasSup || hasSub) ? 0.03f * s : 0.f);
                return out;
            }

            static MAtom CharAtom(wchar_t ch, const MCtx &c)
            {
                MAtom a;
                if (c.var == 6)
                {
                    a.b = GlyphBox(std::wstring(1, ch), ch, c, F_UI, 400, false);
                    return a;
                }
                if ((ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z'))
                {
                    a.b = GlyphBox(MathAlpha(ch, c.var), ch, c);
                    return a;
                }
                if (ch >= L'0' && ch <= L'9')
                {
                    std::wstring t;
                    if (c.var == 2 || c.var == 7)
                        AppendCp(t, 0x1D7CE + (ch - L'0'));
                    else if (c.var == 3)
                        AppendCp(t, 0x1D7D8 + (ch - L'0'));
                    else
                        t = std::wstring(1, ch);
                    a.b = GlyphBox(t, ch, c);
                    return a;
                }
                std::wstring t(1, ch);
                switch (ch)
                {
                case L'+':
                    a.cls = M_BIN;
                    break;
                case L'-':
                    a.cls = M_BIN;
                    t = L"\u2212";
                    break;
                case L'*':
                    a.cls = M_BIN;
                    t = L"\u2217";
                    break;
                case L'=':
                case L'<':
                case L'>':
                case L':':
                    a.cls = M_REL;
                    break;
                case L',':
                case L';':
                    a.cls = M_PUNCT;
                    break;
                case L'(':
                case L'[':
                    a.cls = M_OPEN;
                    break;
                case L')':
                case L']':
                    a.cls = M_CLOSE;
                    break;
                default:
                    break;
                }
                a.b = GlyphBox(t, ch, c);
                return a;
            }

            int atomDepth = 0; // nesting of atoms (unbraced arguments such as \\not\\not\\not... recurse once per command)
            bool ParseAtom(const MCtx &c, MAtom &a)
            {
                if (atomDepth >= 64)
                { // absurdly deep: stop parsing here instead of overflowing the stack
                    p = s.size();
                    return false;
                }
                ++atomDepth;
                const bool r = ParseAtomImpl(c, a);
                --atomDepth;
                return r;
            }
            bool ParseAtomImpl(const MCtx &c, MAtom &a)
            {
                SkipWs();
                if (Eof())
                    return false;
                const wchar_t ch = s[p];
                if (ch == L'{')
                {
                    ++p;
                    a.b = ParseSeq(c);
                    SkipWs();
                    if (p < s.size() && s[p] == L'}')
                        ++p;
                    return true;
                }
                if (ch == L'^' || ch == L'_')
                    return true; // empty base; the caller consumes the script
                if (ch == L'\\')
                    return ParseCommand(c, a);
                if (ch == L'~')
                {
                    ++p;
                    a.space = true;
                    a.b.w = 0.33f * c.size;
                    return true;
                }
                ++p;
                a = CharAtom(ch, c);
                return true;
            }

            static void SpaceAtom(MAtom &a, float w)
            {
                a.space = true;
                a.b.w = w;
            }

            bool ParseCommand(const MCtx &c, MAtom &a)
            {
                const std::wstring n = ReadCmd();
                const float s = c.size, u = s / 18.f;
                if (n.empty())
                    return true;
                // ---- spacing
                if (n == L",")
                {
                    SpaceAtom(a, 3 * u);
                    return true;
                }
                if (n == L":" || n == L">")
                {
                    SpaceAtom(a, 4 * u);
                    return true;
                }
                if (n == L";")
                {
                    SpaceAtom(a, 5 * u);
                    return true;
                }
                if (n == L"!")
                {
                    SpaceAtom(a, -3 * u);
                    return true;
                }
                if (n == L" ")
                {
                    SpaceAtom(a, 6 * u);
                    return true;
                }
                if (n == L"quad")
                {
                    SpaceAtom(a, 18 * u);
                    return true;
                }
                if (n == L"qquad")
                {
                    SpaceAtom(a, 36 * u);
                    return true;
                }
                if (n == L"enspace")
                {
                    SpaceAtom(a, 9 * u);
                    return true;
                }
                if (n == L"hspace" || n == L"hspace*")
                {
                    ReadRawGroup();
                    SpaceAtom(a, 18 * u);
                    return true;
                }
                // ---- ignored commands
                if (n == L"nonumber" || n == L"notag" || n == L"hline" || n == L"relax" || n == L"cr" || n == L"hfill" ||
                    n == L"toprule" || n == L"midrule" || n == L"bottomrule" || n == L"limits" || n == L"nolimits" ||
                    n == L"displaystyle" || n == L"textstyle" || n == L"scriptstyle" || n == L"scriptscriptstyle" ||
                    n == L"bigl" || n == L"bigr")
                {
                    SpaceAtom(a, 0);
                    return true;
                }
                if (n == L"tag" || n == L"label" || n == L"color" || n == L"phantom" || n == L"vspace" || n == L"vphantom" ||
                    n == L"hphantom" || n == L"pagecolor" || n == L"textcolor")
                {
                    ReadRawGroup();
                    if (n == L"textcolor")
                        a.b = ParseGroupArg(c); // \textcolor{red}{x}: keep the content
                    else
                        SpaceAtom(a, 0);
                    return true;
                }
                // ---- font / style switches
                static const struct
                {
                    const wchar_t *n;
                    int v;
                } fonts[] = {
                    {L"mathrm", 1}, {L"mathsf", 1}, {L"mathtt", 1}, {L"mathbf", 2}, {L"boldsymbol", 7}, {L"bm", 7}, {L"mathbb", 3}, {L"Bbb", 3}, {L"mathcal", 4}, {L"mathscr", 4}, {L"mathfrak", 5}, {L"mathit", 0}, {L"mathnormal", 0}, {L"pmb", 7}};
                for (auto &f : fonts)
                    if (n == f.n)
                    {
                        MCtx cc = c;
                        cc.var = f.v;
                        a.b = ParseGroupArg(cc);
                        return true;
                    }
                if (n == L"text" || n == L"textrm" || n == L"mbox" || n == L"textnormal" || n == L"textit" || n == L"textbf" ||
                    n == L"textsf" || n == L"texttt" || n == L"hbox")
                {
                    const std::wstring raw = UnescText(ReadRawGroup());
                    a.b = GlyphBox(raw, L'x', c, n == L"texttt" ? F_MONO : F_UI, n == L"textbf" ? 700 : 400, n == L"textit");
                    if (raw.empty())
                        a.b = MBox();
                    return true;
                }
                if (n == L"operatorname" || n == L"mathop" || n == L"operatorname*")
                {
                    const std::wstring raw = UnescText(ReadRawGroup());
                    a.b = GlyphBox(raw, L'l', c);
                    a.cls = M_OP;
                    return true;
                }
                if (n == L"mathbin" || n == L"mathrel" || n == L"mathord")
                {
                    a.b = ParseGroupArg(c);
                    a.cls = n == L"mathbin" ? M_BIN : n == L"mathrel" ? M_REL
                                                                      : M_ORD;
                    return true;
                }
                // ---- fractions
                if (n == L"frac" || n == L"dfrac" || n == L"tfrac" || n == L"cfrac" || n == L"binom" || n == L"dbinom" || n == L"tbinom")
                {
                    MCtx base = c;
                    if (n == L"dfrac" || n == L"cfrac" || n == L"dbinom")
                    {
                        base.sty = 0;
                    }
                    else if (n == L"tfrac" || n == L"tbinom")
                    {
                        base.sty = 1;
                    }
                    const bool binom = n[0] == L'b' || n == L"dbinom" || n == L"tbinom";
                    MCtx cs = base;
                    if (base.sty == 0)
                        cs.sty = 1;
                    else if (base.sty == 1)
                    {
                        cs.sty = 2;
                        cs.size = base.size * 0.7f;
                    }
                    else
                    {
                        cs.sty = 3;
                        cs.size = base.sty == 2 ? base.size * 0.714f : base.size;
                    }
                    MBox num = ParseGroupArg(cs), den = ParseGroupArg(cs);
                    const float th = 0.06f * s, axis = 0.25f * s, gap = base.sty == 0 ? 0.2f * s : 0.12f * s;
                    const float W = std::max(num.w, den.w) + 0.2f * s;
                    const float yn = -axis - th / 2 - gap - num.desc, yd = -axis + th / 2 + gap + den.asc;
                    MBox f;
                    AppendOps(f.ops, num.ops, (W - num.w) / 2, yn);
                    AppendOps(f.ops, den.ops, (W - den.w) / 2, yd);
                    if (!binom)
                        f.ops.push_back(MkLine(0.04f * s, -axis, W - 0.04f * s, -axis, th));
                    f.w = W;
                    f.asc = -yn + num.asc;
                    f.desc = yd + den.desc;
                    a.b = binom ? Wrap(L"(", L")", f, c) : f;
                    a.cls = M_INNER;
                    return true;
                }
                if (n == L"sqrt")
                {
                    MBox idx;
                    bool hasIdx = false;
                    SkipWs();
                    if (p < this->s.size() && this->s[p] == L'[')
                    {
                        const size_t e = this->s.find(L']', p);
                        if (e != std::wstring::npos)
                        {
                            const std::wstring raw = this->s.substr(p + 1, e - p - 1);
                            MathParser sub(raw);
                            MCtx ic = c;
                            ic.size = c.size * 0.5f;
                            ic.sty = 3;
                            idx = sub.ParseSeq(ic);
                            hasIdx = true;
                            p = e + 1;
                        }
                    }
                    MBox body = ParseGroupArg(c);
                    const float th = std::max(0.9f, 0.06f * s);
                    const float ytop = -(body.asc + 0.16f * s), ybot = body.desc + 0.04f * s, ymid = (ytop + ybot) / 2;
                    const float off = hasIdx ? std::max(0.f, idx.w - 0.3f * s) : 0.f;
                    const float x1 = off, x2 = off + 0.14f * s, x3 = off + 0.30f * s, x4 = off + 0.54f * s;
                    MBox r;
                    if (hasIdx)
                        AppendOps(r.ops, idx.ops, std::max(0.f, off - idx.w) + 0.06f * s, ymid - 0.1f * s);
                    r.ops.push_back(MkLine(x1, ymid + 0.05f * s, x2, ymid, th));
                    r.ops.push_back(MkLine(x2, ymid, x3, ybot, th));
                    r.ops.push_back(MkLine(x3, ybot, x4, ytop, th));
                    r.ops.push_back(MkLine(x4, ytop, x4 + body.w + 0.1f * s, ytop, th));
                    AppendOps(r.ops, body.ops, x4 + 0.05f * s, 0);
                    r.w = x4 + body.w + 0.1f * s;
                    r.asc = -ytop + th;
                    r.desc = ybot;
                    a.b = r;
                    return true;
                }
                // ---- \left ... \right and \big family
                if (n == L"left")
                {
                    const std::wstring l = ReadDelim();
                    MBox inner = ParseSeq(c);
                    SkipWs();
                    std::wstring r;
                    if (p < this->s.size() && this->s[p] == L'\\' && PeekCmdName() == L"right")
                    {
                        ReadCmd();
                        r = ReadDelim();
                    }
                    a.b = Wrap(l, r, inner, c);
                    a.cls = M_INNER;
                    return true;
                }
                if (n == L"right")
                {
                    ReadDelim();
                    SpaceAtom(a, 0);
                    return true;
                }
                if (n == L"middle")
                {
                    const std::wstring d = ReadDelim();
                    a.b = GlyphBox(d, L'|', c);
                    return true;
                }
                if (n == L"big" || n == L"Big" || n == L"bigg" || n == L"Bigg")
                {
                    const float k = n == L"big" ? 1.2f : n == L"Big" ? 1.8f
                                                     : n == L"bigg"  ? 2.4f
                                                                     : 3.0f;
                    const std::wstring d = ReadDelim();
                    a.b = Delim(d, k * s, -0.25f * s, c);
                    a.cls = M_ORD;
                    return true;
                }
                // ---- environments
                if (n == L"begin")
                    return ParseEnv(c, a);
                // ---- accents / decorations
                if (n == L"hat" || n == L"widehat" || n == L"tilde" || n == L"widetilde" || n == L"dot" || n == L"ddot" ||
                    n == L"check" || n == L"acute" || n == L"grave" || n == L"breve" || n == L"mathring")
                {
                    const wchar_t *g = n == L"hat" || n == L"widehat" ? L"\u02C6" : n == L"tilde" || n == L"widetilde" ? L"\u02DC"
                                                                                : n == L"dot"                          ? L"\u02D9"
                                                                                : n == L"ddot"                         ? L"\u00A8"
                                                                                : n == L"check"                        ? L"\u02C7"
                                                                                : n == L"acute"                        ? L"\u00B4"
                                                                                : n == L"grave"                        ? L"`"
                                                                                : n == L"breve"                        ? L"\u02D8"
                                                                                                                       : L"\u02DA";
                    MBox base = ParseGroupArg(c);
                    MBox gl = GlyphBox(g, L'^', c);
                    const bool wide = n == L"widehat" || n == L"widetilde";
                    float sx = wide ? std::min(3.f, std::max(1.f, base.w / std::max(0.01f, gl.w))) : 1.f;
                    const float yb = -(base.asc - 0.47f * s);
                    Op o = gl.ops[0];
                    o.sx = sx;
                    const float gw = gl.w * sx;
                    o.x = (base.w - gw) / 2 + (sx > 1.f ? (gw - gl.w) / 2 : 0.f) + 0.04f * s;
                    o.y = yb;
                    MBox r = base;
                    r.ops.push_back(o);
                    r.asc = base.asc + 0.28f * s;
                    a.b = r;
                    return true;
                }
                if (n == L"bar" || n == L"overline" || n == L"underline" || n == L"vec" || n == L"overrightarrow" ||
                    n == L"overleftarrow" || n == L"overbrace" || n == L"underbrace")
                {
                    MBox base = ParseGroupArg(c);
                    MBox r = base;
                    const float th = std::max(0.9f, 0.05f * s);
                    if (n == L"bar" || n == L"overline")
                    {
                        r.ops.push_back(MkLine(0.02f * s, -(base.asc + 0.1f * s), base.w - 0.02f * s, -(base.asc + 0.1f * s), th));
                        r.asc = base.asc + 0.16f * s;
                    }
                    else if (n == L"underline")
                    {
                        r.ops.push_back(MkLine(0, base.desc + 0.12f * s, base.w, base.desc + 0.12f * s, th));
                        r.desc = base.desc + 0.18f * s;
                    }
                    else if (n == L"vec" || n == L"overrightarrow" || n == L"overleftarrow")
                    {
                        const float y = -(base.asc + 0.13f * s), hd = 0.1f * s;
                        const bool left = n == L"overleftarrow";
                        r.ops.push_back(MkLine(0.04f * s, y, base.w, y, th));
                        const float tipx = left ? 0.04f * s : base.w, dir = left ? 1.f : -1.f;
                        r.ops.push_back(MkLine(tipx, y, tipx + dir * hd * 1.2f, y - hd, th));
                        r.ops.push_back(MkLine(tipx, y, tipx + dir * hd * 1.2f, y + hd, th));
                        r.asc = base.asc + 0.24f * s;
                    }
                    else
                    {
                        const bool over = n == L"overbrace";
                        const float yb = over ? -(base.asc + 0.14f * s) : base.desc + 0.14f * s;
                        const float ye = over ? yb + 0.12f * s : yb - 0.12f * s, yp = over ? yb - 0.12f * s : yb + 0.12f * s;
                        const float W = base.w, k = 0.1f * s;
                        r.ops.push_back(MkLine(0, ye, k, yb, th));
                        r.ops.push_back(MkLine(k, yb, W / 2 - k, yb, th));
                        r.ops.push_back(MkLine(W / 2 - k, yb, W / 2, yp, th));
                        r.ops.push_back(MkLine(W / 2, yp, W / 2 + k, yb, th));
                        r.ops.push_back(MkLine(W / 2 + k, yb, W - k, yb, th));
                        r.ops.push_back(MkLine(W - k, yb, W, ye, th));
                        if (over)
                            r.asc = base.asc + 0.3f * s;
                        else
                            r.desc = base.desc + 0.3f * s;
                        a.big = true;
                        a.limits = true;
                        a.forceLim = 1;
                    }
                    a.b = r;
                    return true;
                }
                if (n == L"overset" || n == L"stackrel" || n == L"underset")
                {
                    MBox top = ParseGroupArg(ScriptCtx(c)), base = ParseGroupArg(c);
                    const bool under = n == L"underset";
                    const float W = std::max(top.w, base.w), gap = 0.1f * s;
                    MBox r;
                    AppendOps(r.ops, base.ops, (W - base.w) / 2, 0);
                    r.asc = base.asc;
                    r.desc = base.desc;
                    if (under)
                    {
                        const float y = base.desc + gap + top.asc;
                        AppendOps(r.ops, top.ops, (W - top.w) / 2, y);
                        r.desc = y + top.desc;
                    }
                    else
                    {
                        const float y = -(base.asc + gap + top.desc);
                        AppendOps(r.ops, top.ops, (W - top.w) / 2, y);
                        r.asc = -y + top.asc;
                    }
                    r.w = W;
                    a.b = r;
                    a.cls = M_REL;
                    return true;
                }
                if (n == L"xrightarrow" || n == L"xleftarrow")
                {
                    MBox below;
                    bool hasBelow = false;
                    SkipWs();
                    if (p < this->s.size() && this->s[p] == L'[')
                    {
                        const size_t e = this->s.find(L']', p);
                        if (e != std::wstring::npos)
                        {
                            const std::wstring raw = this->s.substr(p + 1, e - p - 1);
                            MathParser sub(raw);
                            below = sub.ParseSeq(ScriptCtx(c));
                            hasBelow = true;
                            p = e + 1;
                        }
                    }
                    MBox above = ParseGroupArg(ScriptCtx(c));
                    const float W = std::max(above.w, hasBelow ? below.w : 0.f) + 0.8f * s, axis = 0.25f * s, th = std::max(0.9f, 0.05f * s);
                    MBox r;
                    const bool left = n == L"xleftarrow";
                    r.ops.push_back(MkLine(0.05f * s, -axis, W - 0.05f * s, -axis, th));
                    const float tx = left ? 0.05f * s : W - 0.05f * s, dir = left ? 1.f : -1.f, hd = 0.09f * s;
                    r.ops.push_back(MkLine(tx, -axis, tx + dir * hd * 1.4f, -axis - hd, th));
                    r.ops.push_back(MkLine(tx, -axis, tx + dir * hd * 1.4f, -axis + hd, th));
                    const float ya = -axis - 0.1f * s - above.desc;
                    AppendOps(r.ops, above.ops, (W - above.w) / 2, ya);
                    r.asc = -ya + above.asc;
                    r.desc = 0.25f * s;
                    if (hasBelow)
                    {
                        const float yb = -axis + 0.1f * s + below.asc;
                        AppendOps(r.ops, below.ops, (W - below.w) / 2, yb);
                        r.desc = std::max(r.desc, yb + below.desc);
                    }
                    r.w = W;
                    a.b = r;
                    a.cls = M_REL;
                    return true;
                }
                if (n == L"boxed")
                {
                    MBox body = ParseGroupArg(c);
                    const float pad = 0.2f * s, th = std::max(0.9f, 0.05f * s);
                    MBox r;
                    AppendOps(r.ops, body.ops, pad, 0);
                    const float t = -(body.asc + pad), b = body.desc + pad, W = body.w + 2 * pad;
                    r.ops.push_back(MkLine(0, t, W, t, th));
                    r.ops.push_back(MkLine(0, b, W, b, th));
                    r.ops.push_back(MkLine(0, t, 0, b, th));
                    r.ops.push_back(MkLine(W, t, W, b, th));
                    r.w = W;
                    r.asc = -t;
                    r.desc = b;
                    a.b = r;
                    return true;
                }
                if (n == L"not")
                { // \not= etc.: slash through the next symbol
                    MAtom nx;
                    if (ParseAtom(c, nx))
                    {
                        a = nx;
                        a.b.ops.push_back(MkLine(0.1f * a.b.w, a.b.desc, 0.9f * a.b.w, -a.b.asc, std::max(0.9f, 0.05f * s)));
                    }
                    return true;
                }
                // ---- big operators
                for (auto &bo : kBigs)
                    if (n == bo.name)
                    {
                        const float mul = c.sty == 0 ? 1.45f * bo.tall : bo.tall;
                        MBox g = GlyphBox(bo.text, L'+', c, F_MATH, 400, false, mul);
                        Op &o = g.ops[0];
                        o.y = 0.25f * s * (mul - 1.f);
                        const float half = 0.52f * s * mul;
                        g.asc = 0.25f * s + half;
                        g.desc = std::max(0.f, half - 0.25f * s);
                        a.b = g;
                        a.cls = M_OP;
                        a.big = true;
                        a.limits = bo.limits;
                        return true;
                    }
                // ---- named functions
                for (const wchar_t *f : kFuncs)
                    if (n == f)
                    {
                        std::wstring t = n;
                        if (n == L"bmod")
                            t = L"mod";
                        a.b = GlyphBox(t, L'l', c);
                        a.cls = M_OP;
                        for (const wchar_t *lf : kLimitFuncs)
                            if (n == lf)
                            {
                                a.big = true;
                                a.limits = true;
                            }
                        return true;
                    }
                // ---- symbols
                for (auto &sd : kSyms)
                    if (n == sd.name)
                    {
                        std::wstring t = sd.text;
                        if (t.size() == 1 && t[0] >= 0x3B1 && t[0] <= 0x3C9 && c.var == 0)
                        { // italic lowercase Greek
                            std::wstring it;
                            AppendCp(it, 0x1D6FC + (t[0] - 0x3B1));
                            t = it;
                        }
                        else if (t.size() == 1 && c.var == 0 && (t[0] == 0x3F5 || t[0] == 0x3D1 || t[0] == 0x3F0 || t[0] == 0x3D5 || t[0] == 0x3F1 || t[0] == 0x3D6))
                        {
                            const uint32_t cp = t[0] == 0x3F5 ? 0x1D716 : t[0] == 0x3D1 ? 0x1D717
                                                                      : t[0] == 0x3F0   ? 0x1D718
                                                                      : t[0] == 0x3D5   ? 0x1D719
                                                                      : t[0] == 0x3F1   ? 0x1D71A
                                                                                        : 0x1D71B;
                            std::wstring it;
                            AppendCp(it, cp);
                            t = it;
                        }
                        if (t.empty())
                        {
                            SpaceAtom(a, 0);
                            return true;
                        }
                        a.b = GlyphBox(t, sd.text[0], c);
                        a.cls = sd.cls;
                        return true;
                    }
                // ---- unknown: show the command so nothing silently disappears
                a.b = GlyphBox(L"\\" + n, L'x', c, F_UI, 400, false, 0.9f, C_SUB);
                return true;
            }

            std::wstring ReadDelim()
            {
                SkipWs();
                if (Eof())
                    return L"";
                const wchar_t ch = s[p];
                if (ch == L'\\')
                    return DelimFromCmd(ReadCmd());
                ++p;
                return std::wstring(1, ch);
            }

            bool ParseEnv(const MCtx &c, MAtom &a)
            {
                const std::wstring env = ReadRawGroup();
                std::wstring spec;
                if (env == L"array" || env == L"tabular" || env == L"alignat" || env == L"alignat*")
                    spec = ReadRawGroup();
                const bool aligned = env == L"aligned" || env == L"align" || env == L"align*" || env == L"split" || env == L"alignat" ||
                                     env == L"alignat*" || env == L"flalign" || env == L"flalign*" || env == L"eqnarray" || env == L"eqnarray*";
                const bool single = env == L"gather" || env == L"gather*" || env == L"gathered" || env == L"equation" || env == L"equation*" ||
                                    env == L"multline" || env == L"multline*" || env == L"displaymath" || env == L"math";
                MCtx cc = c;
                cc.sty = (aligned || single) ? 0 : 1;
                std::vector<std::vector<MBox>> rows(1);
                for (;;)
                {
                    rows.back().push_back(ParseSeq(cc));
                    SkipWs();
                    if (Eof())
                        break;
                    if (s[p] == L'&')
                    {
                        ++p;
                        continue;
                    }
                    if (s[p] == L'\\')
                    {
                        const std::wstring nn = PeekCmdName();
                        if (nn == L"\\")
                        {
                            p += 2;
                            SkipWs();
                            if (p < this->s.size() && this->s[p] == L'[')
                            {
                                const size_t e = this->s.find(L']', p);
                                p = e == std::wstring::npos ? s.size() : e + 1;
                            }
                            rows.emplace_back();
                            continue;
                        }
                        if (nn == L"end")
                        {
                            p += 4;
                            ReadRawGroup();
                            break;
                        }
                        ReadCmd(); // stray \right etc.
                        continue;
                    }
                    ++p; // stray '}'
                }
                if (rows.size() > 1 && rows.back().size() == 1 && rows.back()[0].ops.empty() && rows.back()[0].w <= 0.f)
                    rows.pop_back();
                const float s2 = c.size;
                std::vector<int> align;
                std::vector<float> gaps;
                std::wstring dl, dr;
                float rowGap = 0.35f * s2;
                size_t nc = 0;
                for (auto &r : rows)
                    nc = std::max(nc, r.size());
                if (aligned)
                {
                    for (size_t j = 0; j < nc; ++j)
                    {
                        align.push_back(j % 2 == 0 ? 2 : 0);
                        gaps.push_back(j % 2 == 0 ? 0.f : 2.f * s2);
                    }
                    rowGap = 0.45f * s2;
                }
                else if (single)
                {
                    align.assign(nc, 1);
                    rowGap = 0.45f * s2;
                }
                else if (env == L"cases" || env == L"dcases" || env == L"rcases")
                {
                    align.assign(nc, 0);
                    gaps.assign(nc, 1.f * s2);
                    if (env == L"rcases")
                        dr = L"}";
                    else
                        dl = L"{";
                }
                else if (env == L"array" || env == L"tabular")
                {
                    for (wchar_t ch : spec)
                        if (ch == L'l')
                            align.push_back(0);
                        else if (ch == L'c')
                            align.push_back(1);
                        else if (ch == L'r')
                            align.push_back(2);
                    gaps.assign(nc, 0.9f * s2);
                }
                else
                { // matrix family
                    align.assign(nc, 1);
                    gaps.assign(nc, 0.9f * s2);
                    if (env == L"pmatrix")
                    {
                        dl = L"(";
                        dr = L")";
                    }
                    else if (env == L"bmatrix")
                    {
                        dl = L"[";
                        dr = L"]";
                    }
                    else if (env == L"Bmatrix")
                    {
                        dl = L"{";
                        dr = L"}";
                    }
                    else if (env == L"vmatrix")
                    {
                        dl = L"|";
                        dr = L"|";
                    }
                    else if (env == L"Vmatrix")
                    {
                        dl = L"\u2016";
                        dr = L"\u2016";
                    }
                }
                MBox g = LayoutGrid(rows, align, gaps, rowGap, c);
                a.b = (dl.empty() && dr.empty()) ? g : Wrap(dl, dr, g, c);
                a.cls = (dl.empty() && dr.empty()) ? M_ORD : M_INNER;
                return true;
            }
        };

        static MBox MathBox(const std::wstring &latex, bool display, float size)
        {
            MathParser mp(latex);
            MCtx c;
            c.size = size;
            c.sty = display ? 0 : 1;
            c.var = 0;
            std::vector<MBox> rows;
            for (int guard = 0; guard < 400; ++guard)
            {
                rows.push_back(mp.ParseSeq(c));
                mp.SkipWs();
                if (mp.Eof())
                    break;
                const wchar_t ch = mp.s[mp.p];
                if (ch == L'\\')
                {
                    if (mp.PeekCmdName() == L"\\")
                    {
                        mp.p += 2;
                        mp.SkipWs();
                        if (mp.p < mp.s.size() && mp.s[mp.p] == L'[')
                        {
                            size_t e = mp.s.find(L']', mp.p);
                            mp.p = e == std::wstring::npos ? mp.s.size() : e + 1;
                        }
                        continue;
                    }
                    mp.ReadCmd(); // stray \right / \end
                }
                else
                    ++mp.p; // stray '}' or '&'
            }
            if (rows.size() == 1)
                return rows[0];
            MBox out;
            float W = 0;
            for (auto &r : rows)
                W = std::max(W, r.w);
            float y = 0;
            for (size_t i = 0; i < rows.size(); ++i)
            {
                const float asc = std::max(rows[i].asc, 0.72f * size), desc = std::max(rows[i].desc, 0.25f * size);
                if (i == 0)
                {
                    y = 0;
                    out.asc = asc;
                }
                else
                    y += rows[i - 1].desc + 0.4f * size + asc;
                AppendOps(out.ops, rows[i].ops, (W - rows[i].w) / 2, y);
                out.desc = y + desc;
            }
            out.w = W;
            return out;
        }

        // ============================================================================
        //  Markdown
        // ============================================================================
        struct Span
        {
            int kind = 0;
            std::wstring s;
            bool bold = false, italic = false, strike = false, link = false, disp = false;
            std::wstring url; // target of a link span
        }; // 0 text 1 code 2 math 3 break

        static std::wstring LTrim(const std::wstring &s)
        {
            size_t i = 0;
            while (i < s.size() && (s[i] == L' ' || s[i] == L'\t'))
                ++i;
            return s.substr(i);
        }
        std::wstring Trim(const std::wstring &s)
        {
            std::wstring r = LTrim(s);
            while (!r.empty() && (r.back() == L' ' || r.back() == L'\t' || r.back() == L'\r'))
                r.pop_back();
            return r;
        }
        static bool StartsAt(const std::wstring &t, size_t p, const wchar_t *lit) { return t.compare(p, wcslen(lit), lit) == 0; }

        static std::vector<Span> ParseInline(const std::wstring &t)
        {
            std::vector<Span> out;
            std::wstring buf;
            bool b = false, it = false, st = false;
            const size_t n = t.size();
            auto flush = [&]()
            {
                if (buf.empty())
                    return;
                Span sp;
                sp.s = buf;
                sp.bold = b;
                sp.italic = it;
                sp.strike = st;
                out.push_back(sp);
                buf.clear();
            };
            auto push = [&](int kind, const std::wstring &s, bool disp = false)
            {
                flush();
                Span sp;
                sp.kind = kind;
                sp.s = s;
                sp.disp = disp;
                out.push_back(sp);
            };
            for (size_t p = 0; p < n;)
            {
                const wchar_t c = t[p];
                if (c == L'\\' && p + 1 < n)
                {
                    const wchar_t d = t[p + 1];
                    if (d == L'\n')
                    { // a backslash at the end of a line is a hard line break
                        push(3, L"");
                        p += 2;
                        continue;
                    }
                    if (d == L'(' || d == L'[')
                    {
                        const size_t e = t.find(d == L'(' ? L"\\)" : L"\\]", p + 2);
                        if (e != std::wstring::npos)
                        {
                            push(2, t.substr(p + 2, e - p - 2), d == L'[');
                            p = e + 2;
                            continue;
                        }
                    }
                    if (wcschr(L"\\`*_{}[]()#+-.!|$~<>&%", d))
                    {
                        buf += d;
                        p += 2;
                        continue;
                    }
                    buf += c;
                    ++p;
                    continue;
                }
                if (c == L'`')
                {
                    size_t k = 0;
                    while (p + k < n && t[p + k] == L'`')
                        ++k;
                    const std::wstring fence(k, L'`');
                    const size_t e = t.find(fence, p + k);
                    if (e != std::wstring::npos)
                    {
                        push(1, Trim(t.substr(p + k, e - p - k)));
                        p = e + k;
                        continue;
                    }
                    buf.append(k, L'`');
                    p += k;
                    continue;
                }
                if (c == L'$')
                {
                    if (p + 1 < n && t[p + 1] == L'$')
                    {
                        const size_t e = t.find(L"$$", p + 2);
                        if (e != std::wstring::npos)
                        {
                            push(2, t.substr(p + 2, e - p - 2), true);
                            p = e + 2;
                            continue;
                        }
                    }
                    else if (p + 1 < n && !iswspace(t[p + 1]))
                    {
                        size_t e = p + 1;
                        bool found = false;
                        while (e < n)
                        {
                            e = t.find(L'$', e);
                            if (e == std::wstring::npos)
                                break;
                            if (t[e - 1] == L'\\')
                            {
                                ++e;
                                continue;
                            }
                            found = true;
                            break;
                        }
                        if (found && e > p + 1 && !iswspace(t[e - 1]) && (e + 1 >= n || !iswdigit(t[e + 1])) &&
                            t.find(L'\n', p) > e)
                        {
                            push(2, t.substr(p + 1, e - p - 1));
                            p = e + 1;
                            continue;
                        }
                    }
                    buf += c;
                    ++p;
                    continue;
                }
                if (c == L'*' || c == L'_')
                {
                    size_t k = 0;
                    while (p + k < n && t[p + k] == c)
                        ++k;
                    const wchar_t prev = p ? t[p - 1] : L' ', next = p + k < n ? t[p + k] : L' ';
                    const bool intra = c == L'_' && iswalnum(prev) && iswalnum(next);
                    const bool lonely = c == L'*' && iswspace(next) && !it && !b;
                    if (intra || lonely || k > 3)
                    {
                        buf.append(k, c);
                        p += k;
                        continue;
                    }
                    flush();
                    if (k == 3)
                    {
                        b = !b;
                        it = !it;
                    }
                    else if (k == 2)
                        b = !b;
                    else
                        it = !it;
                    p += k;
                    continue;
                }
                if (c == L'~' && p + 1 < n && t[p + 1] == L'~')
                {
                    flush();
                    st = !st;
                    p += 2;
                    continue;
                }
                if (c == L'[')
                {
                    const size_t e = t.find(L']', p + 1);
                    if (e != std::wstring::npos && e + 1 < n && t[e + 1] == L'(')
                    {
                        const size_t f = t.find(L')', e + 2);
                        if (f != std::wstring::npos)
                        {
                            flush();
                            Span sp;
                            sp.s = t.substr(p + 1, e - p - 1);
                            sp.bold = b;
                            sp.italic = it;
                            sp.link = true;
                            sp.url = Trim(t.substr(e + 2, f - e - 2));
                            out.push_back(sp);
                            p = f + 1;
                            continue;
                        }
                    }
                }
                if (c == L'h' && (StartsAt(t, p, L"http://") || StartsAt(t, p, L"https://")) && (p == 0 || !iswalnum(t[p - 1])))
                {
                    size_t e = p;
                    while (e < n && !iswspace(t[e]) && t[e] != L'<' && t[e] != L'>' && t[e] != L'"')
                        ++e;
                    while (e > p + 8 && wcschr(L".,;:!?)]}'", t[e - 1]))
                    { // trailing punctuation belongs to the sentence (a ")" only when it has no "(" to close, as in wiki links)
                        if (t[e - 1] == L')' && std::count(t.begin() + p, t.begin() + e, L'(') >= std::count(t.begin() + p, t.begin() + e, L')'))
                            break;
                        --e;
                    }
                    flush();
                    Span sp;
                    sp.s = t.substr(p, e - p);
                    sp.url = sp.s;
                    sp.bold = b;
                    sp.italic = it;
                    sp.link = true;
                    out.push_back(sp);
                    p = e;
                    continue;
                }
                if (c == L'<' && (StartsAt(t, p, L"<http://") || StartsAt(t, p, L"<https://")))
                {
                    const size_t e = t.find(L'>', p);
                    if (e != std::wstring::npos && t.find_first_of(L" \t\n", p) > e)
                    {
                        flush();
                        Span sp;
                        sp.s = t.substr(p + 1, e - p - 1);
                        sp.url = sp.s;
                        sp.bold = b;
                        sp.italic = it;
                        sp.link = true;
                        out.push_back(sp);
                        p = e + 1;
                        continue;
                    }
                }
                if (c == L'<' && (StartsAt(t, p, L"<br>") || StartsAt(t, p, L"<br/>") || StartsAt(t, p, L"<br />")))
                {
                    push(3, L"");
                    p = t.find(L'>', p) + 1;
                    continue;
                }
                if (c == L'\n')
                {
                    push(3, L"");
                    ++p;
                    continue;
                }
                buf += c;
                ++p;
            }
            flush();
            return out;
        }

        enum
        {
            B_PARA,
            B_HEAD,
            B_CODE,
            B_MATH,
            B_LIST,
            B_HR,
            B_TABLE
        };
        struct Block
        {
            int type = B_PARA, level = 0, quote = 0;
            std::wstring marker, text, lang;
            std::vector<Span> spans;
            std::vector<std::vector<std::vector<Span>>> rows;
            std::vector<int> aligns;
        };

        static std::vector<std::wstring> SplitLines(const std::wstring &s)
        {
            std::vector<std::wstring> r;
            std::wstring cur;
            for (wchar_t ch : s)
            {
                if (ch == L'\r')
                    continue;
                if (ch == L'\n')
                {
                    r.push_back(cur);
                    cur.clear();
                }
                else
                    cur += ch;
            }
            r.push_back(cur);
            return r;
        }

        static void StripQuote(const std::wstring &line, int &q, std::wstring &rest)
        {
            size_t p = 0;
            q = 0;
            for (;;)
            {
                size_t s = p;
                while (s < line.size() && line[s] == L' ' && s - p < 3)
                    ++s;
                if (s < line.size() && line[s] == L'>')
                {
                    ++q;
                    p = s + 1;
                    if (p < line.size() && line[p] == L' ')
                        ++p;
                }
                else
                    break;
            }
            rest = line.substr(p);
        }

        static bool IsHr(const std::wstring &t)
        {
            int cnt = 0;
            wchar_t m = 0;
            for (wchar_t ch : t)
            {
                if (ch == L' ')
                    continue;
                if (ch != L'-' && ch != L'*' && ch != L'_')
                    return false;
                if (m && ch != m)
                    return false;
                m = ch;
                ++cnt;
            }
            return cnt >= 3;
        }

        static bool ListMarker(const std::wstring &rest, int &level, std::wstring &marker, std::wstring &text)
        {
            int indent = 0;
            size_t i = 0;
            while (i < rest.size() && (rest[i] == L' ' || rest[i] == L'\t'))
            {
                indent += rest[i] == L'\t' ? 4 : 1;
                ++i;
            }
            const std::wstring t = rest.substr(i);
            if (t.size() >= 2 && (t[0] == L'-' || t[0] == L'*' || t[0] == L'+') && t[1] == L' ')
            {
                level = indent; // raw indentation; ParseBlocks turns it into a nesting level
                marker = L"*";
                text = t.substr(2);
                return true;
            }
            size_t d = 0;
            while (d < t.size() && iswdigit(t[d]))
                ++d;
            if (d > 0 && d <= 9 && d + 1 < t.size() && (t[d] == L'.' || t[d] == L')') && t[d + 1] == L' ')
            {
                level = indent;
                marker = t.substr(0, d) + L".";
                text = t.substr(d + 2);
                return true;
            }
            return false;
        }

        static std::vector<std::wstring> SplitRow(const std::wstring &line)
        {
            std::wstring t = Trim(line);
            if (!t.empty() && t[0] == L'|')
                t.erase(0, 1);
            if (!t.empty() && t.back() == L'|' && (t.size() < 2 || t[t.size() - 2] != L'\\'))
                t.pop_back();
            std::vector<std::wstring> cells;
            std::wstring cur;
            bool inMath = false, inParen = false;
            // A "$" opens maths only when a closing "$" follows (same rule as the inline parser), so prices do not.
            auto opensDollar = [&](size_t at)
            {
                if (at + 1 >= t.size() || iswspace(t[at + 1]) || t[at + 1] == L'$')
                    return false;
                for (size_t e = at + 1; (e = t.find(L'$', e)) != std::wstring::npos; ++e)
                    if (!iswspace(t[e - 1]) && t[e - 1] != L'\\')
                        return true;
                return false;
            };
            for (size_t i = 0; i < t.size(); ++i)
            {
                const wchar_t ch = t[i];
                if (ch == L'\\' && i + 1 < t.size())
                {
                    const wchar_t nx = t[i + 1];
                    if (nx == L'|' && !inMath && !inParen)
                        cur += L'|'; // \| is a literal bar in a table cell
                    else
                    {
                        if (nx == L'(' && !inMath)
                            inParen = true;
                        else if (nx == L')')
                            inParen = false;
                        cur += ch;
                        cur += nx;
                    }
                    ++i;
                    continue;
                }
                if (ch == L'$' && !inParen)
                {
                    if (inMath)
                        inMath = false;
                    else if (opensDollar(i))
                        inMath = true;
                }
                if (ch == L'|' && !inMath && !inParen)
                {
                    cells.push_back(Trim(cur));
                    cur.clear();
                    continue;
                }
                cur += ch;
            }
            cells.push_back(Trim(cur));
            return cells;
        }

        static bool IsTableSep(const std::wstring &line)
        {
            const std::wstring t = Trim(line);
            if (t.find(L'-') == std::wstring::npos)
                return false;
            for (wchar_t ch : t)
                if (ch != L'|' && ch != L'-' && ch != L':' && ch != L' ')
                    return false;
            return t.find(L'|') != std::wstring::npos || t.find(L"---") != std::wstring::npos;
        }

        static bool IsMathEnvStart(const std::wstring &t, std::wstring &name)
        {
            if (!StartsAt(t, 0, L"\\begin{"))
                return false;
            const size_t e = t.find(L'}', 7);
            if (e == std::wstring::npos)
                return false;
            name = t.substr(7, e - 7);
            static const wchar_t *envs[] = {L"aligned", L"align", L"align*", L"equation", L"equation*", L"gather", L"gather*", L"split",
                                            L"multline", L"multline*", L"eqnarray", L"eqnarray*", L"cases", L"pmatrix", L"bmatrix", L"vmatrix", L"matrix",
                                            L"Bmatrix", L"Vmatrix", L"array", L"flalign", L"flalign*", L"alignat", L"alignat*"};
            for (const wchar_t *e2 : envs)
                if (name == e2)
                    return true;
            return false;
        }

        static std::vector<Block> ParseBlocks(const std::wstring &src)
        {
            std::vector<Block> out;
            std::vector<std::wstring> lines = SplitLines(src);
            const size_t N = lines.size();
            // Nesting of list items follows the indentation actually used (2, 3 or 4 spaces per level all work).
            std::vector<int> indentStack;
            auto levelOf = [&](int indent)
            {
                while (!indentStack.empty() && indentStack.back() > indent)
                    indentStack.pop_back();
                if (indentStack.empty() || indentStack.back() < indent)
                    indentStack.push_back(indent);
                return std::min<int>(4, (int)indentStack.size() - 1);
            };
            std::vector<Span> dummy;
            std::wstring para;
            int paraQ = 0;
            bool inPara = false;
            auto flushPara = [&]()
            {
                if (!inPara)
                    return;
                Block b;
                b.type = B_PARA;
                b.quote = paraQ;
                b.spans = ParseInline(para);
                out.push_back(std::move(b));
                para.clear();
                inPara = false;
            };
            auto blockStart = [&](size_t i, const std::wstring &rest)
            {
                const std::wstring t = Trim(rest);
                int lv;
                std::wstring mk, tx, nm;
                if (t.empty())
                    return true;
                if (StartsAt(t, 0, L"```") || StartsAt(t, 0, L"~~~") || StartsAt(t, 0, L"$$") || StartsAt(t, 0, L"\\["))
                    return true;
                if (t[0] == L'#')
                {
                    size_t h = 0;
                    while (h < t.size() && t[h] == L'#')
                        ++h;
                    if (h <= 6 && h < t.size() && t[h] == L' ')
                        return true;
                }
                if (IsHr(t) || ListMarker(rest, lv, mk, tx) || IsMathEnvStart(t, nm))
                    return true;
                if (t.find(L'|') != std::wstring::npos && i + 1 < N && IsTableSep(lines[i + 1]))
                    return true;
                return false;
            };
            for (size_t i = 0; i < N; ++i)
            {
                int q;
                std::wstring rest;
                StripQuote(lines[i], q, rest);
                const std::wstring t = Trim(rest);
                if (inPara && q != paraQ)
                    flushPara();
                if (t.empty())
                {
                    flushPara();
                    continue;
                }
                {
                    int lv0;
                    std::wstring mk0, tx0;
                    if (!ListMarker(rest, lv0, mk0, tx0))
                        indentStack.clear(); // anything but a list item ends the list
                }
                // fenced code
                if (StartsAt(t, 0, L"```") || StartsAt(t, 0, L"~~~"))
                {
                    flushPara();
                    const wchar_t fc = t[0];
                    size_t k = 0;
                    while (k < t.size() && t[k] == fc)
                        ++k;
                    Block b;
                    b.type = B_CODE;
                    b.quote = q;
                    b.lang = Trim(t.substr(k));
                    size_t j = i + 1;
                    for (; j < N; ++j)
                    {
                        int q2;
                        std::wstring r2;
                        StripQuote(lines[j], q2, r2);
                        const std::wstring t2 = Trim(r2);
                        if (t2.size() >= k && t2.find_first_not_of(fc) == std::wstring::npos)
                            break;
                        if (!b.text.empty() || j > i + 1)
                            b.text += L'\n';
                        b.text += (q > 0 ? r2 : lines[j]);
                    }
                    out.push_back(std::move(b));
                    i = j;
                    continue;
                }
                // display math: $$ ... $$, \[ ... \], \begin{env} ... \end{env}
                std::wstring envName;
                const bool dollar = StartsAt(t, 0, L"$$"), brack = StartsAt(t, 0, L"\\["), env = IsMathEnvStart(t, envName);
                if (dollar || brack || env)
                {
                    flushPara();
                    const wchar_t *closer = dollar ? L"$$" : brack ? L"\\]"
                                                                   : nullptr;
                    const std::wstring endTag = env ? L"\\end{" + envName + L"}" : L"";
                    std::wstring first = (dollar || brack) ? t.substr(2) : t;
                    Block b;
                    b.type = B_MATH;
                    b.quote = q;
                    size_t j = i;
                    std::wstring cur = first, rem;
                    for (;;)
                    {
                        const size_t e = env ? cur.find(endTag) : cur.find(closer);
                        if (e != std::wstring::npos)
                        {
                            b.text += cur.substr(0, e + (env ? endTag.size() : 0));
                            rem = cur.substr(e + (env ? endTag.size() : 2)); // what follows the closing delimiter on that line
                            break;
                        }
                        b.text += cur + L'\n';
                        if (++j >= N)
                            break;
                        int q2;
                        std::wstring r2;
                        StripQuote(lines[j], q2, r2);
                        cur = r2;
                    }
                    out.push_back(std::move(b));
                    if (!Trim(rem).empty() && j < N)
                    { // "$$x$$ and then more text": the rest of the line is parsed as a line of its own
                        std::wstring prefix;
                        for (int k = 0; k < q; ++k)
                            prefix += L"> ";
                        lines[j] = prefix + rem;
                        i = j ? j - 1 : (size_t)-1; // the loop's ++i lands on the remainder (it is shorter than the line it came from)
                        continue;
                    }
                    i = std::min(j, N - 1);
                    continue;
                }
                // heading
                if (t[0] == L'#')
                {
                    size_t h = 0;
                    while (h < t.size() && t[h] == L'#')
                        ++h;
                    if (h <= 6 && h < t.size() && t[h] == L' ')
                    {
                        flushPara();
                        Block b;
                        b.type = B_HEAD;
                        b.level = (int)h;
                        b.quote = q;
                        std::wstring txt = Trim(t.substr(h));
                        while (!txt.empty() && txt.back() == L'#')
                            txt.pop_back();
                        b.spans = ParseInline(Trim(txt));
                        out.push_back(std::move(b));
                        continue;
                    }
                }
                if (IsHr(t))
                {
                    flushPara();
                    Block b;
                    b.type = B_HR;
                    b.quote = q;
                    out.push_back(std::move(b));
                    continue;
                }
                // table
                if (t.find(L'|') != std::wstring::npos && i + 1 < N && IsTableSep(lines[i + 1]))
                {
                    flushPara();
                    Block b;
                    b.type = B_TABLE;
                    b.quote = q;
                    auto header = SplitRow(t);
                    for (const std::wstring &sc : SplitRow(lines[i + 1]))
                    {
                        const bool l = !sc.empty() && sc[0] == L':', r = !sc.empty() && sc.back() == L':';
                        b.aligns.push_back(l && r ? 1 : r ? 2
                                                          : 0);
                    }
                    std::vector<std::vector<Span>> hr;
                    for (auto &c : header)
                        hr.push_back(ParseInline(c));
                    b.rows.push_back(std::move(hr));
                    size_t j = i + 2;
                    for (; j < N; ++j)
                    {
                        int q2;
                        std::wstring r2;
                        StripQuote(lines[j], q2, r2);
                        const std::wstring t2 = Trim(r2);
                        if (t2.empty() || t2.find(L'|') == std::wstring::npos)
                            break;
                        std::vector<std::vector<Span>> row;
                        for (auto &c : SplitRow(t2))
                            row.push_back(ParseInline(c));
                        b.rows.push_back(std::move(row));
                    }
                    out.push_back(std::move(b));
                    i = j - 1;
                    continue;
                }
                // list item
                int lv;
                std::wstring mk, tx;
                if (ListMarker(rest, lv, mk, tx))
                {
                    flushPara();
                    Block b;
                    b.type = B_LIST;
                    b.level = levelOf(lv);
                    b.quote = q;
                    b.marker = mk;
                    if (StartsAt(tx, 0, L"[ ] "))
                    {
                        b.marker = L"\u2610";
                        tx = tx.substr(4);
                    }
                    else if (StartsAt(tx, 0, L"[x] ") || StartsAt(tx, 0, L"[X] "))
                    {
                        b.marker = L"\u2611";
                        tx = tx.substr(4);
                    }
                    size_t j = i + 1;
                    for (; j < N; ++j)
                    { // lazy continuation lines
                        int q2;
                        std::wstring r2;
                        StripQuote(lines[j], q2, r2);
                        if (q2 != q || blockStart(j, r2))
                            break;
                        tx += L"\n" + Trim(r2);
                    }
                    b.spans = ParseInline(tx);
                    out.push_back(std::move(b));
                    i = j - 1;
                    continue;
                }
                // paragraph text (single newlines stay line breaks: pasted chat text relies on them)
                if (inPara)
                    para += L"\n" + t;
                else
                {
                    para = t;
                    inPara = true;
                    paraQ = q;
                }
            }
            flushPara();
            return out;
        }

        // ---- inline layout --------------------------------------------------------------------------
        struct Atom
        {
            float w = 0, asc = 0, desc = 0;
            bool space = false, brk = false;
            std::vector<Op> ops;
        };

        static void BuildAtoms(const std::vector<Span> &spans, const Style &base, std::vector<Atom> &out)
        {
            for (const Span &sp : spans)
            {
                if (sp.kind == 3)
                {
                    Atom a;
                    a.brk = true;
                    out.push_back(a);
                    continue;
                }
                if (sp.kind == 2)
                {
                    MBox mb = MathBox(sp.s, sp.disp, base.size);
                    Atom a;
                    a.w = mb.w + 4.f;
                    a.asc = mb.asc;
                    a.desc = mb.desc;
                    AppendOps(a.ops, mb.ops, 2.f, 0);
                    out.push_back(std::move(a));
                    continue;
                }
                Style st = base;
                if (sp.kind == 1)
                {
                    st.fam = F_MONO;
                    st.size = base.size * 0.9f;
                    st.weight = 400;
                    st.italic = false;
                }
                else
                {
                    if (sp.bold)
                        st.weight = std::max(base.weight, 700);
                    if (sp.italic)
                        st.italic = true;
                    if (sp.link)
                        st.color = C_ACCENT;
                }
                const FontInfo &fi = Font(st);
                size_t i = 0;
                const std::wstring &t = sp.s;
                while (i < t.size())
                {
                    const bool sp0 = t[i] == L' ' || t[i] == L'\t';
                    size_t j = i;
                    while (j < t.size() && ((t[j] == L' ' || t[j] == L'\t') == sp0))
                        ++j;
                    Atom a;
                    a.asc = fi.baseline;
                    a.desc = fi.height - fi.baseline;
                    if (sp0)
                    {
                        a.space = true;
                        a.w = Width(L" ", st) * (float)(j - i > 3 ? 3 : (j - i));
                    }
                    else
                    {
                        const std::wstring word = t.substr(i, j - i);
                        const float w = Width(word, st);
                        const float pad = sp.kind == 1 ? 3.f : 0.f;
                        if (sp.kind == 1)
                            a.ops.push_back(MkRect(0, -fi.baseline * 0.95f, w + 2 * pad, (fi.height - fi.baseline) * 0.9f, 3.f, C_CODEBG));
                        Op o;
                        o.kind = OP_TEXT;
                        o.x = pad;
                        o.y = 0;
                        o.x2 = w;
                        o.st = st;
                        o.s = word;
                        o.color = st.color;
                        if (sp.link)
                            o.url = sp.url; // underlined while drawing, so long links can still be split to fit
                        a.ops.push_back(o);
                        if (sp.strike)
                            a.ops.push_back(MkLine(0, -0.3f * st.size, w, -0.3f * st.size, 1.f, st.color));
                        a.w = w + 2 * pad;
                    }
                    out.push_back(std::move(a));
                    i = j;
                }
            }
        }

        // Splits plain over-wide words so nothing is clipped on the right.
        static void SplitWide(std::vector<Atom> &atoms, float width)
        {
            std::vector<Atom> res;
            for (Atom &a : atoms)
            {
                if (a.space || a.brk || a.w <= width || a.ops.size() != 1 || a.ops[0].kind != OP_TEXT || width < 20.f)
                {
                    res.push_back(std::move(a));
                    continue;
                }
                const Op src = a.ops[0];
                std::wstring rem = src.s;
                while (!rem.empty())
                {
                    size_t lo = 1, hi = rem.size();
                    while (lo < hi)
                    { // longest prefix that fits
                        const size_t mid = (lo + hi + 1) / 2;
                        if (Width(rem.substr(0, mid), src.st) <= width)
                            lo = mid;
                        else
                            hi = mid - 1;
                    }
                    Atom piece;
                    Op o = src;
                    o.s = rem.substr(0, lo);
                    o.x = 0;
                    o.x2 = Width(o.s, src.st);
                    piece.w = o.x2;
                    piece.asc = a.asc;
                    piece.desc = a.desc;
                    piece.ops.push_back(o);
                    res.push_back(std::move(piece));
                    rem.erase(0, lo);
                    if (!rem.empty())
                    {
                        Atom br;
                        br.brk = true;
                        res.push_back(br);
                    }
                }
            }
            atoms.swap(res);
        }

        // Greedy line breaking; returns the height used. firstBaseline = baseline of line 1 (relative to y).
        static float LayoutAtoms(std::vector<Atom> &atoms, float x0, float width, float y, float minAsc, float minDesc, int align,
                                 std::vector<Op> &out, float *firstBaseline = nullptr)
        {
            SplitWide(atoms, width);
            const float extra = 0.12f * (minAsc + minDesc);
            float used = 0;
            bool first = true;
            size_t i = 0;
            const size_t N = atoms.size();
            while (i < N)
            {
                while (i < N && atoms[i].space)
                    ++i;
                if (i >= N)
                    break;
                size_t j = i;
                float x = 0;
                if (!atoms[i].brk)
                {
                    while (j < N && !atoms[j].brk)
                    {
                        if (!atoms[j].space && x + atoms[j].w > width + 0.5f && j > i)
                            break;
                        x += atoms[j].w;
                        ++j;
                    }
                }
                size_t e = j;
                while (e > i && atoms[e - 1].space)
                {
                    x -= atoms[e - 1].w;
                    --e;
                }
                float asc = minAsc, desc = minDesc;
                for (size_t k = i; k < e; ++k)
                {
                    asc = std::max(asc, atoms[k].asc);
                    desc = std::max(desc, atoms[k].desc);
                }
                const float baseline = y + used + extra * 0.5f + asc;
                if (first)
                {
                    if (firstBaseline)
                        *firstBaseline = baseline - y;
                    first = false;
                }
                float cx = x0 + (align == 1 ? (width - x) / 2 : align == 2 ? width - x
                                                                           : 0.f);
                for (size_t k = i; k < e; ++k)
                {
                    AppendOps(out, atoms[k].ops, cx, baseline);
                    cx += atoms[k].w;
                }
                used += asc + desc + extra;
                i = (j < N && atoms[j].brk) ? j + 1 : j;
                if (i >= N && j < N && atoms[j].brk)
                    used += minAsc + minDesc + extra; // trailing explicit break
            }
            if (first)
            {
                if (firstBaseline)
                    *firstBaseline = minAsc + extra * 0.5f;
                used = minAsc + minDesc + extra;
            }
            return used;
        }

        static float LayoutSpans(const std::vector<Span> &spans, const Style &st, float x0, float width, float y, int align,
                                 std::vector<Op> &ops, float *firstBaseline = nullptr)
        {
            std::vector<Atom> atoms;
            BuildAtoms(spans, st, atoms);
            const FontInfo &fi = Font(st);
            return LayoutAtoms(atoms, x0, width, y, fi.baseline, fi.height - fi.baseline, align, ops, firstBaseline);
        }

        static std::wstring PlainOf(const std::vector<Span> &spans)
        {
            std::wstring r;
            for (auto &s : spans)
            {
                if (s.kind == 3)
                    r += L' ';
                else
                    r += s.s;
            }
            return r;
        }



        Doc BuildDoc(const std::wstring &src, float W, float base)
        {
            Doc d;
            const std::vector<Block> blocks = ParseBlocks(src);
            float y = 0;
            for (size_t bi = 0; bi < blocks.size(); ++bi)
            {
                const Block &b = blocks[bi];
                const float y0 = y;
                const float x0 = b.quote * 14.f, w = std::max(40.f, W - x0);
                Style bs;
                bs.size = base;
                switch (b.type)
                {
                case B_HEAD:
                {
                    static const float hm[7] = {1.f, 1.65f, 1.4f, 1.2f, 1.08f, 1.f, .95f};
                    if (y > 0)
                        y += base * 0.3f;
                    bs.size = base * hm[std::min(6, std::max(1, b.level))];
                    bs.weight = 700;
                    y += LayoutSpans(b.spans, bs, x0, w, y, 0, d.ops);
                    if (b.level <= 2)
                    {
                        y += 3;
                        d.ops.push_back(MkLine(x0, y, x0 + w, y, 1.f, C_BORDER));
                        y += 3;
                    }
                    break;
                }
                case B_PARA:
                    y += LayoutSpans(b.spans, bs, x0, w, y, 0, d.ops);
                    break;
                case B_LIST:
                {
                    const float mx = x0 + b.level * 18.f, ordered = (b.marker != L"*" && b.marker != L"\u2610" && b.marker != L"\u2611") ? 1.f : 0.f;
                    const float tx = mx + (ordered > 0 ? 24.f : 17.f);
                    float fb = 0;
                    const float h = LayoutSpans(b.spans, bs, tx, std::max(30.f, W - tx), y, 0, d.ops, &fb);
                    std::wstring mk = b.marker;
                    if (mk == L"*")
                        mk = b.level == 0 ? L"\u2022" : b.level == 1 ? L"\u25E6"
                                                                     : L"\u25AA";
                    Op o;
                    o.kind = OP_TEXT;
                    o.st = bs;
                    o.st.color = C_SUB;
                    o.s = mk;
                    o.color = C_SUB;
                    o.x2 = Width(mk, o.st);
                    o.x = ordered > 0 ? tx - 5.f - o.x2 : mx + 2.f;
                    o.y = y + fb;
                    d.ops.push_back(o);
                    y += h;
                    break;
                }
                case B_CODE:
                {
                    Style cs = bs;
                    cs.fam = F_MONO;
                    cs.size = base * 0.88f;
                    const FontInfo &fi = Font(cs);
                    const float cw = std::max(1.f, Width(L"M", cs)), inner = w - 20.f;
                    const int cpl = std::max(8, (int)(inner / cw));
                    std::vector<std::wstring> rows;
                    size_t pos = 0;
                    const std::wstring &tx = b.text;
                    for (;;)
                    {
                        size_t e = tx.find(L'\n', pos);
                        std::wstring line = tx.substr(pos, e == std::wstring::npos ? std::wstring::npos : e - pos);
                        for (auto &ch : line)
                            if (ch == L'\t')
                                ch = L' ';
                        if (line.empty())
                            rows.push_back(L"");
                        for (size_t k = 0; k < line.size(); k += (size_t)cpl)
                            rows.push_back(line.substr(k, (size_t)cpl));
                        if (e == std::wstring::npos)
                            break;
                        pos = e + 1;
                    }
                    const float lh = fi.height * 1.08f, pad = 8.f, labelH = b.lang.empty() ? 0.f : base * 0.75f;
                    const float H = rows.size() * lh + 2 * pad + labelH * 0.6f;
                    d.ops.push_back(MkRect(x0, y, x0 + w, y + H, 6.f, C_CODEBG));
                    if (!b.lang.empty())
                    {
                        Style ls = bs;
                        ls.size = base * 0.72f;
                        ls.color = C_SUB;
                        Op o;
                        o.kind = OP_TEXT;
                        o.st = ls;
                        o.s = b.lang;
                        o.color = C_SUB;
                        o.x2 = Width(b.lang, ls);
                        o.x = x0 + w - 10.f - o.x2;
                        o.y = y + pad + Font(ls).baseline * 0.9f;
                        d.ops.push_back(o);
                    }
                    float ry = y + pad + labelH * 0.3f;
                    for (auto &r : rows)
                    {
                        if (!r.empty())
                        {
                            Op o;
                            o.kind = OP_TEXT;
                            o.st = cs;
                            o.s = r;
                            o.x = x0 + 10.f;
                            o.y = ry + fi.baseline;
                            o.x2 = Width(r, cs);
                            d.ops.push_back(o);
                        }
                        ry += lh;
                    }
                    y += H;
                    break;
                }
                case B_MATH:
                {
                    float sz = base * 1.12f;
                    MBox mb = MathBox(b.text, true, sz);
                    if (mb.w > w && mb.w > 0)
                    {
                        sz = std::max(base * 0.55f, sz * w / mb.w);
                        mb = MathBox(b.text, true, sz);
                    }
                    y += 4.f;
                    AppendOps(d.ops, mb.ops, x0 + std::max(0.f, (w - mb.w) / 2), y + mb.asc);
                    y += mb.asc + mb.desc + 4.f;
                    break;
                }
                case B_HR:
                    y += 6.f;
                    d.ops.push_back(MkLine(x0, y, x0 + w, y, 1.f, C_BORDER));
                    y += 6.f;
                    break;
                case B_TABLE:
                {
                    size_t nc = 0;
                    for (auto &r : b.rows)
                        nc = std::max(nc, r.size());
                    if (!nc)
                        break;
                    std::vector<float> nat(nc, 30.f);
                    for (auto &r : b.rows)
                        for (size_t c = 0; c < r.size(); ++c)
                        {
                            const std::wstring pt = PlainOf(r[c]);
                            Style ms = bs;
                            ms.weight = 700;
                            nat[c] = std::max(nat[c], Width(pt.substr(0, 60), ms) + 18.f);
                        }
                    float total = 0;
                    for (float v : nat)
                        total += v;
                    std::vector<float> cwid(nc);
                    if (total <= w)
                    {
                        for (size_t c = 0; c < nc; ++c)
                            cwid[c] = nat[c] + (w - total) / (float)nc;
                    }
                    else
                    {
                        float sum = 0;
                        for (size_t c = 0; c < nc; ++c)
                        {
                            cwid[c] = std::max(46.f, nat[c] * w / total);
                            sum += cwid[c];
                        }
                        if (sum > w)
                            for (size_t c = 0; c < nc; ++c)
                                cwid[c] *= w / sum;
                    }
                    std::vector<float> cx(nc + 1, 0.f);
                    for (size_t c = 0; c < nc; ++c)
                        cx[c + 1] = cx[c] + cwid[c];
                    const float ty0 = y;
                    std::vector<float> rowY;
                    for (size_t r = 0; r < b.rows.size(); ++r)
                    {
                        rowY.push_back(y);
                        std::vector<Op> tmp;
                        float rh = 0;
                        Style cs = bs;
                        if (r == 0)
                            cs.weight = 700;
                        for (size_t c = 0; c < b.rows[r].size(); ++c)
                        {
                            const int al = c < b.aligns.size() ? b.aligns[c] : 0;
                            rh = std::max(rh, LayoutSpans(b.rows[r][c], cs, x0 + cx[c] + 7.f, std::max(20.f, cwid[c] - 14.f), y + 5.f, al, tmp));
                        }
                        rh += 10.f;
                        if (r == 0)
                            d.ops.push_back(MkRect(x0, y, x0 + cx[nc], y + rh, 0.f, C_HEAD));
                        d.ops.insert(d.ops.end(), tmp.begin(), tmp.end());
                        y += rh;
                        d.ops.push_back(MkLine(x0, y, x0 + cx[nc], y, 1.f, C_BORDER));
                    }
                    d.ops.push_back(MkLine(x0, ty0, x0 + cx[nc], ty0, 1.f, C_BORDER));
                    for (size_t c = 0; c <= nc; ++c)
                        d.ops.push_back(MkLine(x0 + cx[c], ty0, x0 + cx[c], y, 1.f, C_BORDER));
                    break;
                }
                }
                const bool tightNext = b.type == B_LIST && bi + 1 < blocks.size() && blocks[bi + 1].type == B_LIST;
                const float gap = tightNext ? base * 0.25f : base * 0.6f;
                if (b.quote > 0)
                {
                    const bool contNext = bi + 1 < blocks.size() && blocks[bi + 1].quote >= b.quote;
                    for (int l = 1; l <= b.quote; ++l)
                        d.ops.push_back(MkRect((l - 1) * 14.f + 1.f, y0, (l - 1) * 14.f + 4.f, y + (contNext ? gap : 0.f), 1.5f, C_BAR));
                }
                y += gap;
            }
            d.height = y;
            return d;
        }

    } // namespace rich
} // namespace ui
