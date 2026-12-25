#pragma once

#include "winklok.h"

namespace ui
{
    namespace htmlmd
    {

        std::wstring Trim(const std::wstring &s);
        bool ClipboardMarkdown(HWND owner, std::wstring &md);
        bool SetClipboardText(HWND owner, const std::wstring &text);
    } // namespace htmlmd
} // namespace ui
