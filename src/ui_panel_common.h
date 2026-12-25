#pragma once

#include "winklok.h"

#include "engine.h"
#include "ui_api.h"

namespace ui
{

    enum Ids
    {
        ID_TAB = 1,
        ID_CAL_PREV,
        ID_CAL_NEXT,
        ID_CAL_HDR,
        ID_CAL_CELL,
        ID_CAL_TODAY,
        ID_CAL_SYNC,
        ID_SW_TOGGLE,
        ID_SW_LAP,
        ID_SW_RESET,
        ID_TM_STEP,
        ID_TM_START,
        ID_TM_PRESET,
        ID_TM_SAVEPRESET,
        ID_TM_TOGGLE,
        ID_TM_CANCEL,
        ID_TM_PRESET_DELETE,
        ID_AL_ADD,
        ID_AL_ROW,
        ID_AL_TOGGLE,
        ID_AL_DEL,
        ID_AL_STEP,
        ID_AL_DAY,
        ID_AL_SNOOZE,
        ID_AL_SAVE,
        ID_AL_CANCEL,
        ID_AL_PM,
        ID_AL_SOUND,
        ID_AL_SOUND_PLAY,
        ID_NOTE_ADD,
        ID_NOTE_OPEN,
        ID_NOTE_DEL,
        ID_NOTE_BACK,
        ID_NOTE_EDIT,
        ID_NOTE_ZOOM,
        ID_ST_BELL,
        ID_ST_PREVIEW,
        ID_ST_LAYOUT,
        ID_ST_FORMAT,
        ID_ST_ACRYLIC,
        ID_ST_TSOUND,
        ID_ST_TSOUND_PLAY,
        ID_ST_ASOUND,
        ID_ST_ASOUND_PLAY,
        ID_ST_SYNC,
        ID_ABOUT_TOGGLE,
        ID_ABOUT_WINDHAWK,
        ID_ABOUT_GITHUB,
        ID_NOTE_COPY,
        ID_NOTE_LINK,
        ID_ALERT_DISMISS,
        ID_ALERT_SNOOZE,
        ID_ABOUT_ISSUES,
        ID_ST_TAB,
        ID_ST_NOTIFMODE,
        ID_TD_ADD,
        ID_TD_CHECK,
        ID_TD_PLUS,
        ID_TD_TRASH,
        ID_TD_EDIT,
        ID_TD_DEL,
        ID_TD_FILTER,
        ID_TD_CLEARDONE,
        ID_TD_ROW,
        ID_NF_CLEARALL,
        ID_NF_SETTINGS,
        ID_NF_DND,
        ID_NF_GROUP_CLEAR,
        ID_NF_GROUP_MORE,
        ID_NF_DISMISS,
        ID_NF_OPEN,
        ID_NF_OPENWIN,
        ID_STACK_TOGGLE,
        ID_EV_BACK,
        ID_EV_ADD,
        ID_EV_ROW,
        ID_EV_SAVE,
        ID_EV_CANCEL,
        ID_EV_DELETE,
        ID_EV_ALLDAY,
        ID_EV_COLOR,
        ID_EV_CAL,
        ID_EV_REPEAT,
        ID_EV_SCOPE,
        ID_ST_CALSET,
        ID_CS_BACK,
        ID_CS_MODE,
        ID_CS_ALLON,
        ID_CS_ALLOFF,
        ID_CS_VIS,
        ID_CS_ROW,
        ID_CS_COLOR,
        ID_CS_RENAME,
        ID_CS_REPEAT,
        ID_CS_DELETE,
        ID_CS_CLEAR,
        ID_CS_EXPORT,
        ID_CS_REFRESH,
        ID_CS_NEW,
        ID_CS_NEWADD,
        ID_CS_IMPORT,
        ID_CS_URLIMPORT,
        ID_CS_SAVECRED,
        ID_CS_CONNECT,
        ID_CS_DISC,
        ID_CS_SYNC,
        ID_CS_HELP,
        ID_CS_LINK,
        ID_ST_BELLSIDE,
        ID_ST_POSX,
        ID_ST_WEEKS,
        ID_ST_GENSET,
        ID_ST_NOTSET,
        ID_CAL_NEW,
        ID_ST_SECS,
        ID_ST_BACKUP,
        ID_ST_RESTORE,
        ID_ST_NOTESDIR,
        ID_ALERT_ADD,
        ID_NOTE_SEARCH,
        ID_NOTE_EXPORT,
        ID_CS_PROV,
        ID_ST_LANG
    };

    enum EditSlot
    {
        E_TNAME,
        E_TH,
        E_TM,
        E_TS,
        E_AH,
        E_AM,
        E_ALABEL,
        E_NTITLE,
        E_NBODY,
        E_TODO,
        E_EV_TITLE,
        E_EV_SD,
        E_EV_ST,
        E_EV_ED,
        E_EV_ET,
        E_EV_LOC,
        E_EV_DESC,
        E_CS_SERVER,
        E_CS_NAME,
        E_CS_NEW,
        E_CS_URL,
        E_CS_CID,
        E_CS_SEC,
        E_NSEARCH,
        E_COUNT
    };

    // Layout grid (DIPs): 16 outer margin, 8 gap between cards, 14 inner card padding.
    inline constexpr float kPanelW = 372.f;
    inline constexpr float kCalRow = 44.f;       // height of one week row in the month grid
    inline constexpr float kCalClockRowH = 22.f; // one Windows-style secondary-clock row
    // Calendar month grid: a narrow week-number column, then seven equal day cells, inside the 16 px side margins.
    inline constexpr float kCalWeekX = 16.f, kCalWeekW = 32.f, kCalGridX = 48.f, kCalCell = 44.f;
    inline constexpr float kPanelH = 488.f;                                                             // calendar: the page fills it (see CalLay), with or without the seconds clock
    inline constexpr float kTabH = 46.f, kCollapsedH = 46.f;                                            // kCollapsedH: the slim strip the TrayNest panel folds into beside the notifications
    inline constexpr float kTodoDropH = 46.f, kTodoRow = 40.f, kTodoPitch = 44.f, kTodoSectionH = 34.f; // tasks geometry
    inline constexpr float kLapRegionTop = 258.f, kLapTop = 292.f, kLapRow = 36.f;
    enum TabId
    {
        TAB_CAL = 0,
        TAB_SW,
        TAB_TIMER,
        TAB_ALARM,
        TAB_NOTES,
        TAB_SETTINGS,
        TAB_TODO
    };
    inline constexpr int kTabs = td::kTabCount;
    extern const wchar_t *const kTabNames[kTabs];
    extern int kTabOrder[kTabs];

    void LoadTabOrder();
    void SaveTabOrder();

    inline float CalGridX() { return td::g_set.showWeeks.load() ? kCalGridX : 18.f; }
    inline float CalCell() { return td::g_set.showWeeks.load() ? kCalCell : 48.f; }
    inline bool TabVisible(int id) { return id >= 0 && id < kTabs && ((td::g_set.tabMask.load() >> id) & 1) != 0; }
    inline constexpr float kTabAnimMs = 260.f;
    inline constexpr float kGlideMs = 80.f; // scroll glide time constant (mouse wheel, touch, keyboard)
    inline constexpr float kWheelPx = 56.f; // pixels per 120-unit wheel notch
    inline constexpr float kSlideOpenMs = 250.f, kSlideCloseMs = 210.f;
    inline constexpr float kAboutMs = 220.f; // About card expand / collapse

    bool IsShellFlyoutWindow(HWND fg);
    std::wstring Two(int v);

    class FlyoutWindow;
    class PanelWindow;
    extern PanelWindow *g_panel;

    // The notification panel (defined after the main panel): opened above the panel, or on its own.
    void NotifOpenStacked(HMONITOR mon, const MONITORINFO &mi, int panelX, int panelY, int panelW, int bandTop, bool noAct);
    void NotifCloseStacked();                                  // a stacked notification card goes away together with the panel
    void NotifCloseStandalone();                               // the panel takes over from a standalone notification panel
    void ToggleNotifications();                                // the taskbar bell
    void NotifPoll();                                          // keeps the bell's notification count current while the panels are closed
    void NotifFollowStack(int panelX, int panelY, int panelW); // the card above follows a resizing panel
    void StepStackedFlyouts(FlyoutWindow &panel);              // one slide step for the panel and a stacked card together

    LRESULT CALLBACK BodyEditProc(HWND h, UINT m, WPARAM w, LPARAM l, DWORD_PTR dwRefData);
} // namespace ui
