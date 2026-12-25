#pragma once


#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windhawk_utils.h>

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <winsvc.h>
#include <winhttp.h>
#include <commdlg.h>
#include <sddl.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <cstring>
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "i18n.h"

#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>

// ============================================================================
//  WinKlok  -  Copyright (C) 2026 Shifting Whistler
//  Released under the GNU General Public License v3.0 or later (GPL-3.0-or-later).
//  This program is distributed in the hope that it will be useful, but WITHOUT ANY
//  WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
//  PARTICULAR PURPOSE. See <https://www.gnu.org/licenses/gpl-3.0.html>.
//
//  SOURCE MAP (modular C++ sources under src/)
//  src/winklok.h               common includes, product info, shared runtime helpers
//  src/engine.h / .cpp         namespace td: settings, stopwatch, timers, alarms, persistence
//  src/taskbar.h / .cpp        namespace tb: XAML preview injection, taskbar clock/bell hooks
//  src/ui_core.h / ui_core.cpp native UI primitives: Direct2D/DirectWrite, palette, acrylic, input, frame clock
//  src/ui_window.h             UiWindow base class (rendering, hit-testing, touchpad/pointer input)
//  src/sound.h / .cpp          ui::snd: runtime alarm-sound synthesis into in-memory WAVs
//  src/rich_text.h / .cpp      ui::rich: Markdown + LaTeX layout/paint engine (notes preview)
//  src/user.h / .cpp           namespace usr: current-user SID and owner-only ACL helpers
//  src/calendar.h              public calendar API, model and provider modes
//  src/calendar_internal.h     shared calendar/calendar-provider internals
//  src/calendar_core.cpp       store, recurrence, ICS/ZIP, persistence, sync coordinator, local CRUD
//  src/calendar_google.cpp     Google Calendar provider (OAuth + Calendar API)
//  src/calendar_caldav.cpp     CalDAV provider (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, ...)
//  src/calendar_outlook.cpp    Outlook Calendar provider (Microsoft Graph OAuth)
//  src/html_markdown.h / .cpp  ui::htmlmd: clipboard HTML -> Markdown converter (notes paste)
//  src/ui_panel_common.h       panel IDs, layout constants, tab helpers, shared UI prototypes
//  src/flyout_window.h         FlyoutWindow: slide animation and material for the flyouts
//  src/panel_window.h          PanelWindow: calendar, stopwatch, timer, alarm, tasks, notes, settings
//  src/panel.cpp               panel constants, tab order, taskbar focus helper, BodyEditProc
//  src/notifications_db.h/.cpp ui::wpn + ui::dnd: Windows notification database reader, Do Not Disturb
//  src/notif_window.h          NotifWindow: notification flyout
//  src/notifications.cpp       notification-panel glue (open above panel / standalone, polling)
//  src/alerts.h / .cpp         AlertWindow and popup layout for timers/alarms/missed items
//  src/time_sync.h / .cpp      "Sync time now" worker (w32tm, one UAC prompt)
//  src/ui_thread.cpp           UI thread lifetime, panel/notification/alert teardown, toggle requests
//  src/entry.cpp               Windhawk entry points (Wh_ModInit / BeforeUninit / Uninit)
//  src/i18n.h / i18n.cpp       UI translations (built-in zh-CN/zh-TW tables, external .wklang packs)
//  src/00_windhawk_meta.inc    Windhawk metadata + embedded README (kept at the top of the single file)
//  tools/amalgamate.py         concatenates src/ into the distributable WinKlok.wh.cpp
//
//  WinKlok.wh.cpp is generated: edit src/, then run `python tools/amalgamate.py`.
//  The sources also compile unmodified as separate translation units.
// ============================================================================

// ---- product information ---------------------------------------------------
#define WK_NAME L"WinKlok"
#define WK_VERSION L"1.4.0"
#define WK_DEVELOPER L"Shifting Whistler"
#define WK_COPYRIGHT L"\u00A9 2026 Shifting Whistler"
#define WK_LICENSE L"GPL-3.0-or-later"
#define WK_TAGLINE L"A calmer, smarter clock mod for Windows 11 taskbar."
#define WK_WINDHAWK_URL L"https://windhawk.net/mods/winklok-multilingual"
#define WK_GITHUB_URL L"https://github.com/xuzhunzhi/WinKlok"
#define WK_ISSUES_URL L"https://github.com/xuzhunzhi/WinKlok/issues/new/choose" // bug reports and feature suggestions

inline std::atomic<bool> g_shuttingDown{false}; // mod is being unloaded (shared by every translation unit)

// The mod's own module handle. Window classes are registered with it (not with Explorer's handle), so they
// belong to this image and can never outlive it.
inline HINSTANCE ModInst()
{
    static HINSTANCE h = nullptr;
    if (!h)
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ModInst, &h);
    return h ? h : GetModuleHandleW(nullptr);
}

inline bool WkActive()
{
    return !g_shuttingDown.load();
}


