#include "ui_panel_common.h"
#include "panel_window.h"

#include "engine.h"
#include "taskbar.h"
#include "ui_core.h"

namespace ui
{

    const wchar_t *const kTabNames[kTabs] = {L"Calendar", L"Stopwatch", L"Timer", L"Alarm", L"Notes", L"Settings", L"Tasks"};
    int kTabOrder[kTabs] = {TAB_CAL, TAB_SW, TAB_TIMER, TAB_ALARM, TAB_TODO, TAB_NOTES, TAB_SETTINGS};

    void LoadTabOrder()
    {
        const int v = Wh_GetIntValue(L"tabOrder", -1);
        if (v < 0)
            return;
        int ord[kTabs], seen = 0;
        for (int n = 0; n < kTabs; ++n)
        {
            ord[n] = (v >> (3 * n)) & 7;
            if (ord[n] >= kTabs || ((seen >> ord[n]) & 1))
                return;
            seen |= 1 << ord[n];
        }
        if (ord[kTabs - 1] == TAB_SETTINGS)
            memcpy(kTabOrder, ord, sizeof(ord));
    }
    void SaveTabOrder()
    {
        int v = 0;
        for (int n = 0; n < kTabs; ++n)
            v |= kTabOrder[n] << (3 * n);
        Wh_SetIntValue(L"tabOrder", v);
    }

    bool IsShellFlyoutWindow(HWND fg)
    {
        if (!fg)
            return true;
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (!pid)
            return true;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h)
            return false;
        wchar_t p[MAX_PATH] = {};
        DWORD n = MAX_PATH;
        bool r = false;
        if (QueryFullProcessImageNameW(h, 0, p, &n))
            r = tb::ContainsNoCase(p, L"ShellExperienceHost.exe") || tb::ContainsNoCase(p, L"ShellHost.exe");
        CloseHandle(h);
        return r;
    }

    std::wstring Two(int v) { return td::Fmt(L"%02d", v); }

    PanelWindow *g_panel = nullptr;

    // Note body editor: rich paste, and wheel / touchpad scrolling that reaches the edit directly
    // (pointer-wheel and legacy wheel messages are both taken, so every touchpad driver works).
    LRESULT CALLBACK BodyEditProc(HWND h, UINT m, WPARAM w, LPARAM l, DWORD_PTR)
    {
        PanelWindow *p = g_panel;
        if (p)
        {
            if (m == WM_POINTERDOWN || m == WM_POINTERUPDATE || m == WM_POINTERUP)
                p->HandleTouchpadPointer(m, w); // touchpad contacts over a text field still scroll the panel
            int whenSlot = 0;
            if (m == WM_KEYDOWN && (w == VK_UP || w == VK_DOWN) && p->IsWhenSlot(h, whenSlot))
            {
                p->NudgeWhen(whenSlot, w == VK_UP ? 1 : -1); // date: a day, time: a quarter of an hour
                return 0;
            }
            const bool isBody = p->IsScrollEdit(h); // the note body and the event description take touchpad / wheel themselves
            if (m == WM_MOUSEMOVE || m == WM_SETCURSOR || m == WM_NCHITTEST)
                RouteTouchpadTo(isBody ? h : p->hwnd); // touchpad pointers go to the body editor only while it is under the cursor
            if (h == p->edits[E_NBODY] && m == WM_PASTE && p->PasteIntoBody(h))
                return 0;
            if (isBody && (m == WM_MOUSEWHEEL || m == WM_POINTERWHEEL))
            {
                if (MonoMs() - p->lastTouchpadTick < 350)
                    return 0;
                const int delta = (int)GET_WHEEL_DELTA_WPARAM(w);
                if (delta)
                    p->EditorWheelFromEdit(delta);
                return 0;
            }
        }
        return DefSubclassProc(h, m, w, l);
    }

} // namespace ui