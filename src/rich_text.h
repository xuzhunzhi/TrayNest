#pragma once

#include "winklok.h"

namespace ui
{

    class UiWindow;

    namespace rich
    {

        enum Fam
        {
            F_UI = 0,
            F_MONO = 1,
            F_MATH = 2
        };
        enum
        {
            C_TEXT = 0,
            C_SUB,
            C_ACCENT,
            C_CODEBG,
            C_BAR,
            C_BORDER,
            C_HEAD
        };

        struct Style
        {
            float size = 14.f;
            int weight = 400;
            bool italic = false;
            int fam = F_UI;
            int color = 0;
        };
        enum OpKind
        {
            OP_TEXT,
            OP_RECT,
            OP_LINE
        };
        // OP_TEXT: x, y = baseline, x2 = width; OP_RECT: x,y,x2,y2 + th = corner radius; OP_LINE: x,y -> x2,y2 + th.
        struct Op
        {
            OpKind kind = OP_TEXT;
            float x = 0, y = 0, x2 = 0, y2 = 0, th = 1.f, sx = 1.f, sy = 1.f;
            int color = 0;
            Style st;
            std::wstring s;
            std::wstring url; // non-empty on the text of a hyperlink
        };
        struct FontInfo
        {
            IDWriteTextFormat *fmt = nullptr;
            float baseline = 0, height = 0;
        };

        extern std::wstring g_monoFont, g_mathFont;

        const FontInfo &Font(const Style &st);
        float Width(const std::wstring &s, const Style &st);
        void Release();
        void DrawOps(UiWindow &w, const std::vector<Op> &ops, float ox, float oy, float vTop, float vBot);
        std::wstring Trim(const std::wstring &s);

        struct Doc
        {
            std::vector<Op> ops;
            float height = 0;
        };

        Doc BuildDoc(const std::wstring &src, float W, float base);

    } // namespace rich
} // namespace ui
