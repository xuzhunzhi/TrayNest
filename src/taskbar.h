#pragma once

#include "winklok.h"

namespace tb
{

    bool ContainsNoCase(const wchar_t *hay, const wchar_t *needle);
    bool InstallHooks();
    void CleanupAll();
    bool IsTaskbarWindow(HWND w);
    void OpenWindowsNotifications();
    void PostRefreshAll();
} // namespace tb
