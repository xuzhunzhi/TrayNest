#pragma once

#include "winklok.h"

#include "engine.h"
#include "ui_api.h"
#include "ui_core.h"
#include "ui_window.h"
#include "ui_panel_common.h"
#include "flyout_window.h"
#include "rich_text.h"
#include "calendar.h"
#include "sound.h"
#include "html_markdown.h"
#include "taskbar.h"
#include "notifications_db.h"
#include "time_sync.h"

namespace ui
{

    class PanelWindow : public FlyoutWindow
    {
    public:
        int tab = 0;
        int calView = 0, calYear = 2025, calMonth = 1, calSelY = 0, calSelM = 0, calSelD = 0, yearBase = 2020;
        std::vector<AdditionalClock> additionalClocks; // read-only snapshot of the two Windows secondary clocks
        float panelH = kPanelH;                        // fixed for a given monitor; never follows the selected tab
        float CalendarClockOffset() const { return (float)additionalClocks.size() * kCalClockRowH; }
        // Calendar page: top y of every block. The room the panel has left over is shared evenly between the blocks
        // (date row, optional seconds clock, additional clocks, month header, weekday row, grid, bottom margin).
        struct CalLayout
        {
            float date, sec, clk, hdr, wd, grid;
        };
        CalLayout CalLay() const
        {
            const bool sec = td::g_set.showSeconds.load() != 0;
            const bool clk = !additionalClocks.empty();
            const float dateH = 32.f, secH = 36.f, hdrH = 34.f, wdH = 22.f, gridH = 264.f;
            const float spare = std::max(0.f, panelH - CalendarClockOffset() - 56.f - (dateH + (sec ? secH : 0.f) + hdrH + wdH + gridH));
            // Every gap is `g` times a weight plus a small correction: the text sits at different heights inside its row, so
            // the corrections make the gaps *look* alike (date -> clock tighter, clock -> month row a little tighter still).
            const float w = 3.f + (sec ? 1.f : 0.f) + (clk ? 1.f : 0.f), c = sec ? -5.f : 0.f;
            const float g = std::min(14.f, std::max(0.f, (spare - c) / w));
            const float extra = std::max(0.f, spare - (g * w + c)); // room beyond the largest gap: a little above, the rest below
            CalLayout cl{};
            cl.date = 56.f + extra * 0.4f;
            float y = cl.date + dateH + g - 3.f;
            cl.sec = y;
            if (sec)
                y += secH + g - 5.f;
            cl.clk = y;
            if (clk)
                y += CalendarClockOffset() + g;
            cl.hdr = y;
            cl.wd = cl.hdr + hdrH + g * 0.5f;
            cl.grid = cl.wd + wdH + g * 0.5f + 3.f;
            return cl;
        }
        WORD lastSecShown = 61;
        // Height of the strip the panel folds into beside the notifications: the date row, plus the Windows additional
        // clocks under it (as the native flyout keeps them when its calendar is collapsed).
        float CollapsedH() const { return kCollapsedH + (additionalClocks.empty() ? 0.f : CalendarClockOffset() + 4.f); }
        // panelScroll is the visible position; panelScrollTarget is where it is gliding to.
        // panelScrollStarted != 0 marks "gliding".
        float panelScroll = 0.f, panelScrollFrom = 0.f, panelScrollTarget = 0.f;
        ULONGLONG panelScrollStarted = 0;
        Smooth lapSm;  // stopwatch laps, in pixels
        Smooth prevSm; // notes preview, in pixels
        Smooth edSm;   // notes body / event description, in text lines
        int edScrollSlot = -1; // which edit control currently owns edSm; prevents a stale glide crossing editors
        Smooth calSm;  // calendar: vertical offset of the visible grid from the committed month/year/decade
        ULONGLONG calLastInput = 0, lastStep = 0;
        bool calDiscrete = false;
        float panVelocity = 0.f; // px/ms, for touch and pen momentum
        ULONGLONG panLastTick = 0;
        bool timerPeriodActive = false;
        std::vector<std::wstring> noteLinks; // link targets of the preview hit areas (rebuilt every paint)
        // settings: About card
        bool aboutOpen = false;
        Anim aboutA;
        float settingsAboutTop = 854.f; // y of the About card (kept in step with PaintSettings)
        bool syncBusy = false;

        ULONGLONG contentTransitionStarted = 0, statusStarted = 0, statusUntil = 0, shownAt = 0;
        bool statusTimerActive = false;
        std::wstring statusMsg;

        // scrollable tab bar
        float tabX[kTabs] = {}, tabW[kTabs] = {}, tabTotal = 0.f;
        Anim tabScrollA, indXA, indWA;

        // notes (Markdown files in a local folder; list -> preview -> editor)
        struct Note
        {
            int id = 0;
            std::wstring path; // relative to the notes folder, backslash separated
            std::wstring title, body; // title = file name without .md; body = file contents
            long long modified = 0; // unix seconds (file mtime when read/saved)
            ULONGLONG diskTicks = 0; // last seen file write time (FILETIME ticks)
            unsigned long long diskSize = 0;
            unsigned long long savedHash = 0; // hash of the file bytes we last read or wrote
            bool crlf = false; // keep the line-ending style of the file
            bool missing = false; // file vanished externally while this note was being edited
        };
        std::vector<Note> notes;
        std::map<std::wstring, int> noteIds; // relative path -> stable UI id
        std::wstring notesError; // shown on the notes list when the folder cannot be read/written
        ULONGLONG lastNoteScan = 0;
        int nextNoteId = 1, curNote = 0, noteView = 0; // noteView: 0 list, 1 rich preview, 2 editor
        int noteZoom = 100, pendingFocus = -1, noteDelArmedId = 0;
        bool noteDirty = false, suppressChange = false, docValid = false;
        unsigned noteVersion = 0, docVersion = 0;
        int docNote = 0;
        float docBase = 0.f, bodyLineH = 18.f, descLineH = 16.f;
        ULONGLONG noteDelArmedUntil = 0;
        rich::Doc doc;

        int presetDeleteIndex = -1;
        bool alarmEditing = false, editPM = false;
        td::AlarmItem edit;
        td::PanelSnap snap;
        HWND edits[E_COUNT] = {};
        D2D1_RECT_F editRect[E_COUNT] = {};
        bool editWant[E_COUNT] = {};
        RECT editLast[E_COUNT] = {};
        HFONT fontBig = nullptr, fontNorm = nullptr, fontTitle = nullptr, fontBody = nullptr, fontDesc = nullptr;
        HBRUSH editBrush = nullptr;
        int tickCount = 0;

        ~PanelWindow() override
        {
            EndTimerPeriod();
            for (HFONT f : {fontBig, fontNorm, fontTitle, fontBody, fontDesc})
                if (f)
                    DeleteObject(f);
            if (editBrush)
                DeleteObject(editBrush);
        }

        static bool IsNumericSlot(int i) { return i == E_TH || i == E_TM || i == E_TS || i == E_AH || i == E_AM; }

        bool Create()
        {
            HINSTANCE inst = ModInst();
            CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, kUiClass, L"TrayNest", WS_POPUP | WS_CLIPCHILDREN,
                            0, 0, 100, 100, nullptr, nullptr, inst, this);
            if (!hwnd)
                return false;
            dpi = GetDpiForWindow(hwnd);
            if (!dpi)
                dpi = 96;
            for (int i = 0; i < E_COUNT; ++i)
            {
                DWORD style = WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL;
                int limit = 40;
                if (IsNumericSlot(i))
                {
                    style |= ES_CENTER | ES_NUMBER;
                    limit = 2;
                }
                if (i == E_NTITLE)
                    limit = 120;
                if (i == E_TODO)
                    limit = 200;
                if (i == E_NBODY)
                {
                    style = WS_CHILD | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
                    limit = 40000;
                }
                if (i == E_EV_DESC)
                {
                    style = WS_CHILD | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
                    limit = 8000;
                }
                if (i == E_EV_TITLE || i == E_EV_LOC)
                    limit = 200;
                if (i == E_EV_SD || i == E_EV_ED || i == E_EV_ST || i == E_EV_ET)
                    limit = 24;
                if (i == E_CS_NAME || i == E_CS_NEW)
                    limit = 60;
                if (i == E_CS_URL)
                    limit = 2000;
                if (i == E_CS_SERVER || i == E_CS_CID || i == E_CS_SEC)
                    limit = 300;
                if (i == E_CS_SEC)
                    style |= ES_PASSWORD;
                edits[i] = CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)(100 + i), inst, nullptr);
                if (!edits[i])
                    return false;
                SendMessageW(edits[i], EM_LIMITTEXT, limit, 0);
            }
            for (int i = 0; i < E_COUNT; ++i)
                if (edits[i])
                {
                    WindhawkUtils::SetWindowSubclassFromAnyThread(edits[i], BodyEditProc, 0); // rich paste and wheel input
                }
            ApplyCueBanners();
            SetWindowTextW(edits[E_TH], L"00");
            SetWindowTextW(edits[E_TM], L"05");
            SetWindowTextW(edits[E_TS], L"00");
            LoadNotes();
            LoadTodos();

            LoadTabOrder();
            LayoutTabs();
            ApplyComposition();
            InitTabAnim();
            // Required for Windows to send PT_TOUCHPAD events to this panel. The active handler tracks
            // contacts by pointer ID and ptHimetricLocation; do not replace it with wheel-only fallback.
            // The registration itself is taken while the panel is open (ShowPanel) and released when it closes.
            g_touchpadPanelWindow = hwnd;
            if (ResolveRegisterTouchpadCapableWindow())
                Wh_Log(L"touchpad API found; direct per-pointer HIMETRIC tracking is registered while the panel is open");
            else
                Wh_Log(L"touchpad-capable API not available; two-finger scrolling uses the wheel hook");
            return true;
        }

        // GDI never writes alpha, so on the per-pixel-alpha acrylic surface native edit controls would turn
        // into see-through boxes. Layered children are composited as fully opaque instead.
        void OnMaterialApplied(bool acrylic) override
        {
            for (int i = 0; i < E_COUNT; ++i)
            {
                if (!edits[i])
                    continue;
                LONG_PTR ex = GetWindowLongPtrW(edits[i], GWL_EXSTYLE);
                if (acrylic)
                {
                    if (!(ex & WS_EX_LAYERED))
                        SetWindowLongPtrW(edits[i], GWL_EXSTYLE, ex | WS_EX_LAYERED);
                    SetLayeredWindowAttributes(edits[i], 0, 255, LWA_ALPHA);
                }
                else if (ex & WS_EX_LAYERED)
                    SetWindowLongPtrW(edits[i], GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_LAYERED);
            }
            RebuildGdi();
        }

        void OnCloseBegin() override
        {
            StopTouchpadFling();
            StopFrames(hwnd, TIMER_STACK_ANIM);
        }
        void OnHidden() override
        {
            stackMode = false;
            if (!IsWindowVisible(g_notifWnd.load()))
                RemoveWheelHook();
            ReleaseTouchpadCapability(); // hidden: give the touchpad routing back
            EndTimerPeriod();
        }

        void EndTimerPeriod()
        {
            if (timerPeriodActive)
            {
                timeEndPeriod(1);
                timerPeriodActive = false;
            }
        }

        void RebuildGdi()
        {
            for (HFONT f : {fontBig, fontNorm, fontTitle, fontBody, fontDesc})
                if (f)
                    DeleteObject(f);
            if (editBrush)
                DeleteObject(editBrush);
            const float s = Scale();
            auto mk = [&](float px, int weight)
            {
                return CreateFontW(-(int)(px * s), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, g_uiFont.c_str());
            };
            fontBig = mk(24.f, FW_NORMAL);
            fontNorm = mk(15.f, FW_NORMAL);
            fontTitle = mk(18.f, FW_SEMIBOLD);
            fontBody = mk(15.f, FW_NORMAL);
            fontDesc = mk(13.f, FW_NORMAL); // the event description is a little smaller
            editBrush = CreateSolidBrush(RGB((int)(pal.field.r * 255), (int)(pal.field.g * 255), (int)(pal.field.b * 255)));
            for (int i = 0; i < E_COUNT; ++i)
            {
                HFONT f = (i == E_TH || i == E_TM || i == E_TS || i == E_AH || i == E_AM) ? fontBig
                          : i == E_NTITLE                                                 ? fontTitle
                          : i == E_NBODY                                                  ? fontBody
                          : i == E_EV_DESC                                                ? fontDesc
                          : i == E_EV_TITLE                                               ? fontTitle
                                                                                          : fontNorm;
                if (edits[i])
                    SendMessageW(edits[i], WM_SETFONT, (WPARAM)f, TRUE);
            }
            memset(editLast, 0, sizeof(editLast));
            HDC dc = GetDC(hwnd); // line height of the note editor, for its thin scroll indicator
            HGDIOBJ old = SelectObject(dc, fontBody);
            TEXTMETRICW tm{};
            GetTextMetricsW(dc, &tm);
            SelectObject(dc, old);
            bodyLineH = std::max(8.f, (float)tm.tmHeight / Scale());
            old = SelectObject(dc, fontDesc);
            GetTextMetricsW(dc, &tm);
            SelectObject(dc, old);
            ReleaseDC(hwnd, dc);
            descLineH = std::max(8.f, (float)tm.tmHeight / Scale());
        }

        void OnDpiChanged() override { RebuildGdi(); }

        // ---------------------------------------------------------------- notes (Markdown files in a local folder)
        // Every note is a .md file in the notes folder (default Documents\WinKlok Notes, overridable by "notesDir").
        // The old Windhawk values ("note<id>" = modified|title|body, escaped; "noteIds") are only read once for migration.
        // Edits are written 600 ms after the last keystroke and again whenever the editor is left or the panel closes.
        static std::wstring NoteKey(int id) { return L"note" + std::to_wstring(id); } // legacy keys, migration only
        static std::wstring ToCrlf(const std::wstring &s)
        {
            std::wstring r;
            r.reserve(s.size() + 16);
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] == L'\n' && (i == 0 || s[i - 1] != L'\r'))
                    r += L'\r';
                r += s[i];
            }
            return r;
        }
        std::wstring EditText(int slot)
        {
            int n = GetWindowTextLengthW(edits[slot]);
            std::wstring w((size_t)n + 1, L'\0');
            GetWindowTextW(edits[slot], &w[0], n + 1);
            w.resize((size_t)n);
            return w;
        }
        bool noteSearchOpen = false;
        static std::wstring LowerW(std::wstring s)
        {
            for (wchar_t &c : s)
                c = (wchar_t)towlower(c);
            return s;
        }
        // Indices of the notes the list shows: all of them, or the ones whose title or text holds the search text.
        std::vector<int> NoteShown()
        {
            std::vector<int> v;
            const std::wstring q = noteSearchOpen && edits[E_NSEARCH] ? LowerW(rich::Trim(EditText(E_NSEARCH))) : std::wstring();
            for (size_t i = 0; i < notes.size(); ++i)
                if (q.empty() || LowerW(notes[i].title).find(q) != std::wstring::npos || LowerW(notes[i].body).find(q) != std::wstring::npos)
                    v.push_back((int)i);
            return v;
        }
        float nsK = 0.f, nsFrom = 0.f; // how far the search box has dropped (0 closed .. 1 open), animated like the Tasks input
        ULONGLONG nsStart = 0;
        float NoteSearchK()
        {
            if (nsStart)
            {
                const float t = Clamp01((float)(MonoMs() - nsStart) / 220.f);
                const float to = noteSearchOpen ? 1.f : 0.f;
                nsK = nsFrom + (to - nsFrom) * EaseInOutCubic(t);
                if (t >= 1.f)
                {
                    nsK = to;
                    nsStart = 0;
                    if (!todoDropStart)
                        StopFrames(hwnd, TIMER_TODO_ANIM);
                }
            }
            return nsK;
        }
        void ToggleNoteSearch()
        {
            noteSearchOpen = !noteSearchOpen;
            nsFrom = nsK;
            nsStart = MonoMs();
            StartFrames(hwnd, TIMER_TODO_ANIM);
            if (noteSearchOpen)
                pendingFocus = E_NSEARCH;
            else if (edits[E_NSEARCH])
            {
                SetWindowTextW(edits[E_NSEARCH], L"");
                if (GetFocus() == edits[E_NSEARCH])
                    SetFocus(hwnd);
            }
            ResizePanelToContent();
            Invalidate();
        }
        void ExportNoteMd(const Note &n)
        {
            std::wstring name = n.title.empty() ? std::wstring(L"Untitled") : n.title;
            for (wchar_t &c : name)
                if (c < 32 || wcschr(L"\\/:*?\"<>|", c))
                    c = L'_';
            if (name.size() > 60)
                name.resize(60);
            std::wstring path;
            if (!cal::PickSaveFile(hwnd, name + L".md", path, L"Markdown (*.md)\0*.md\0", L"md", L"Export note"))
                return;
            const std::wstring text = (n.title.empty() ? std::wstring() : L"# " + n.title + L"\n\n") + n.body + L"\n";
            SetStatus(cal::WriteFileAtomic(path, cal::ToUtf8(text), false) ? L"Note exported" : L"Could not write the file");
        }
        Note *FindNote(int id)
        {
            for (auto &n : notes)
                if (n.id == id)
                    return &n;
            return nullptr;
        }
        // Paste into the note body: rich clipboard content (tables, quotes, code, lists, maths) becomes Markdown.
        // Returns false to let the edit control paste the plain text itself.
        bool PasteIntoBody(HWND e)
        {
            std::wstring md;
            if (!htmlmd::ClipboardMarkdown(hwnd, md))
                return false;
            DWORD selA = 0, selB = 0;
            SendMessageW(e, EM_GETSEL, (WPARAM)&selA, (LPARAM)&selB);
            const int len = GetWindowTextLengthW(e);
            const int room = 40000 - (len - (int)(selB - selA));
            md = ToCrlf(md);
            if (room <= 0)
                return true;
            if ((int)md.size() > room)
                md.resize((size_t)room);
            SendMessageW(e, EM_REPLACESEL, TRUE, (LPARAM)md.c_str());
            return true;
        }
        void EditorWheelFromEdit(int delta) { EditorWheel(delta); }
        // The multi-line editor that has the wheel / touchpad on the current page: the note body or the event description.
        int ScrollSlot() const { return tab == 4 && noteView == 2 ? E_NBODY : (tab == 0 && evView == 2 ? E_EV_DESC : -1); }
        void SelectEditorScrollSlot(int slot)
        {
            if (slot == edScrollSlot)
                return;
            edScrollSlot = slot;
            edSm.Jump(slot >= 0 && edits[slot] ? (float)SendMessageW(edits[slot], EM_GETFIRSTVISIBLELINE, 0, 0) : 0.f);
        }
        bool IsScrollEdit(HWND h) const { return h && (h == edits[E_NBODY] || h == edits[E_EV_DESC]); }

        // ---- local Markdown notes vault ---------------------------------------------------------------
        static std::wstring DefaultNotesDir()
        {
            std::wstring base;
            wchar_t docs[MAX_PATH] = {};
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, docs)) && docs[0])
                base = docs;
            if (base.empty())
            {
                wchar_t buf[MAX_PATH] = {};
                if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) && buf[0])
                    base = std::wstring(buf) + L"\\Documents";
                else
                    base = L".";
            }
            while (base.size() > 3 && (base.back() == L'\\' || base.back() == L'/'))
                base.pop_back();
            return base + L"\\WinKlok Notes";
        }
        std::wstring NotesDir()
        {
            std::vector<wchar_t> buf(2048, L'\0');
            const size_t n = Wh_GetStringValue(L"notesDir", buf.data(), buf.size());
            std::wstring dir = (n > 0 && n < buf.size()) ? std::wstring(buf.data(), n) : std::wstring();
            while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/'))
                dir.pop_back();
            bool spaces = true;
            for (wchar_t c : dir)
                if (c != L' ' && c != L'\t')
                {
                    spaces = false;
                    break;
                }
            if (dir.empty() || spaces)
                dir = DefaultNotesDir();
            return dir;
        }
        static bool EnsureDirTree(const std::wstring &dir)
        {
            if (dir.empty())
                return false;
            const int r = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
            if (r != ERROR_SUCCESS && r != ERROR_ALREADY_EXISTS && r != ERROR_FILE_EXISTS)
                return false;
            const DWORD at = GetFileAttributesW(dir.c_str());
            return at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY) != 0;
        }
        static unsigned long long NoteHash(const std::string &b)
        {
            unsigned long long h = 1469598103934665603ULL;
            for (unsigned char c : b)
            {
                h ^= (unsigned long long)c;
                h *= 1099511628211ULL;
            }
            return h;
        }
        static bool Utf8ToWideStrict(const std::string &s, std::wstring &out)
        {
            out.clear();
            if (s.empty())
                return true;
            if (s.size() > (size_t)INT_MAX)
                return false;
            const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
            if (n <= 0)
                return false;
            out.resize((size_t)n);
            return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), &out[0], n) == n;
        }
        static std::string WideToUtf8(const std::wstring &s)
        {
            if (s.empty())
                return std::string();
            const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
            if (n <= 0)
                return std::string();
            std::string out((size_t)n, '\0');
            WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
            return out;
        }
        static std::wstring NoteNormalizeLf(const std::wstring &s)
        {
            std::wstring o;
            o.reserve(s.size());
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] == L'\r')
                {
                    if (i + 1 < s.size() && s[i + 1] == L'\n')
                        continue;
                    o += L'\n';
                }
                else
                    o += s[i];
            }
            return o;
        }
        static std::wstring NoteApplyCrlf(const std::wstring &s)
        {
            std::wstring o;
            o.reserve(s.size() + s.size() / 16 + 8);
            for (wchar_t c : s)
            {
                if (c == L'\n')
                    o += L'\r';
                o += c;
            }
            return o;
        }
        static long long FileTicksToUnixSec(ULONGLONG ticks)
        {
            if (ticks < 116444736000000000ULL)
                return 0;
            return (long long)((ticks - 116444736000000000ULL) / 10000000ULL);
        }
        static void SetNoteFileMtime(const std::wstring &abs, long long unixSec)
        {
            if (unixSec <= 0)
                return;
            HANDLE h = CreateFileW(abs.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE)
                return;
            ULARGE_INTEGER li{};
            li.QuadPart = (unsigned long long)(unixSec + 11644473600LL) * 10000000ULL;
            FILETIME ft{li.LowPart, li.HighPart};
            SetFileTime(h, nullptr, nullptr, &ft);
            CloseHandle(h);
        }
        static bool IsMdFileName(const std::wstring &name)
        {
            if (name.size() <= 3 || name[0] == L'.')
                return false;
            return _wcsicmp(name.c_str() + name.size() - 3, L".md") == 0;
        }
        static std::wstring RelDirOf(const std::wstring &rel)
        {
            const size_t p = rel.find_last_of(L"\\/");
            return p == std::wstring::npos ? std::wstring() : rel.substr(0, p);
        }
        static std::wstring StemOfRel(const std::wstring &rel)
        {
            const size_t p = rel.find_last_of(L"\\/");
            std::wstring name = p == std::wstring::npos ? rel : rel.substr(p + 1);
            if (name.size() > 3 && _wcsicmp(name.c_str() + name.size() - 3, L".md") == 0)
                name.resize(name.size() - 3);
            return name;
        }
        static std::wstring AbsForRel(const std::wstring &dir, const std::wstring &rel)
        {
            return rel.empty() ? dir : dir + L"\\" + rel;
        }
        static std::wstring SanitizeNoteStem(const std::wstring &in)
        {
            std::wstring s = in;
            size_t a = 0, b = s.size();
            while (a < b && (s[a] == L' ' || s[a] == L'\t'))
                ++a;
            while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t'))
                --b;
            s = s.substr(a, b - a);
            for (wchar_t &c : s)
                if (c < 32 || wcschr(L"\\/:*?\"<>|", c))
                    c = L'_';
            while (!s.empty() && (s.back() == L'.' || s.back() == L' '))
                s.pop_back();
            if (s.size() > 100)
                s.resize(100);
            while (!s.empty() && (s.back() == L'.' || s.back() == L' '))
                s.pop_back();
            if (s.empty() || s == L"." || s == L"..")
                s = L"Untitled";
            std::wstring head = s;
            const size_t dot = head.find(L'.');
            if (dot != std::wstring::npos)
                head.resize(dot);
            for (wchar_t &c : head)
                c = (wchar_t)towupper(c);
            static const wchar_t *const kReserved[] = {L"CON", L"PRN", L"AUX", L"NUL", L"COM1", L"COM2", L"COM3", L"COM4", L"COM5",
                                                       L"COM6", L"COM7", L"COM8", L"COM9", L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5",
                                                       L"LPT6", L"LPT7", L"LPT8", L"LPT9"};
            for (const wchar_t *r : kReserved)
                if (head == r)
                {
                    s.insert(s.begin(), L'_');
                    break;
                }
            return s;
        }
        static std::wstring UniqueNoteStem(const std::wstring &dirAbs, const std::wstring &wantStem, const std::wstring &ignoreAbs = std::wstring())
        {
            for (int k = 1; k < 10000; ++k)
            {
                const std::wstring stem = k == 1 ? wantStem : wantStem + L" (" + std::to_wstring(k) + L")";
                const std::wstring cand = dirAbs + L"\\" + stem + L".md";
                if (!ignoreAbs.empty() && _wcsicmp(cand.c_str(), ignoreAbs.c_str()) == 0)
                    return stem;
                if (GetFileAttributesW(cand.c_str()) == INVALID_FILE_ATTRIBUTES)
                    return stem;
            }
            return wantStem + L" (" + std::to_wstring(GetTickCount64() % 100000) + L")";
        }
        static std::wstring ConflictNoteStem(const std::wstring &dirAbs, const std::wstring &stem)
        {
            SYSTEMTIME st{};
            GetLocalTime(&st);
            wchar_t suffix[64] = {};
            swprintf(suffix, 64, L" (conflict %04d-%02d-%02d %02d%02d)", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
            return UniqueNoteStem(dirAbs, stem + suffix);
        }
        struct NoteFileInfo
        {
            std::wstring rel, abs, stem;
            ULONGLONG ticks = 0;
            unsigned long long size = 0;
        };
        static bool ScanNoteDir(const std::wstring &rootAbs, const std::wstring &relDir, std::vector<NoteFileInfo> &out)
        {
            const std::wstring dirAbs = AbsForRel(rootAbs, relDir);
            WIN32_FIND_DATAW fd{};
            const std::wstring pattern = dirAbs + L"\\*";
            HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (h == INVALID_HANDLE_VALUE)
                return GetLastError() == ERROR_FILE_NOT_FOUND; // an empty/missing subfolder is fine; access errors are not
            bool ok = true;
            do
            {
                const wchar_t *name = fd.cFileName;
                if (!wcscmp(name, L".") || !wcscmp(name, L"..") || name[0] == L'.')
                    continue;
                if (name[0] == L'~' && name[1] == L'$')
                    continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                    continue;
                const std::wstring rel = relDir.empty() ? std::wstring(name) : relDir + L"\\" + name;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    if (!ScanNoteDir(rootAbs, rel, out))
                        ok = false;
                    continue;
                }
                if (!IsMdFileName(name))
                    continue;
                NoteFileInfo fi;
                fi.rel = rel;
                fi.abs = AbsForRel(rootAbs, rel);
                fi.stem = std::wstring(name, wcslen(name) - 3);
                fi.ticks = ((ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
                fi.size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
                out.push_back(std::move(fi));
            } while (FindNextFileW(h, &fd));
            FindClose(h);
            return ok;
        }
        static bool LoadNoteContent(const std::wstring &abs, const std::wstring &stem, Note &n)
        {
            std::string raw;
            if (!cal::ReadFileAll(abs, raw, 2u << 20))
                return false;
            size_t off = 0;
            if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF)
                off = 3;
            std::wstring body;
            if (!Utf8ToWideStrict(raw.substr(off), body))
                return false;
            n.title = stem;
            n.body = std::move(body);
            n.crlf = raw.find("\r\n") != std::string::npos;
            n.savedHash = NoteHash(raw);
            return true;
        }
        void MigrateLegacyNotes(const std::wstring &dir)
        {
            if (Wh_GetIntValue(L"migratedNotesV2", 0) != 0)
                return;
            std::vector<wchar_t> buf(100000);
            const size_t count = Wh_GetStringValue(L"noteIds", buf.data(), buf.size());
            bool ok = true;
            if (count > 0 && count < buf.size())
            {
                for (const std::wstring &tok : td::Split(std::wstring(buf.data(), count), L','))
                {
                    const int id = (int)td::ToLL(tok, 0);
                    if (id <= 0)
                        continue;
                    const std::wstring v = td::GetBig(NoteKey(id).c_str());
                    const auto f = td::Split(v, L'|');
                    if (v.empty() || f.size() < 3)
                        continue;
                    const long long modified = td::ToLL(f[0]);
                    const std::wstring title = td::Unesc(f[1]);
                    const std::wstring body = td::Unesc(f[2]);
                    const std::wstring want = SanitizeNoteStem(title);
                    bool done = false; // retry-safe: a file with this stem may already hold the exported body
                    for (int k = 1; k < 100 && !done; ++k)
                    {
                        const std::wstring stem = k == 1 ? want : want + L" (" + std::to_wstring(k) + L")";
                        const std::wstring abs = AbsForRel(dir, stem + L".md");
                        if (GetFileAttributesW(abs.c_str()) == INVALID_FILE_ATTRIBUTES)
                            break;
                        std::string raw;
                        std::wstring body2;
                        if (cal::ReadFileAll(abs, raw, 2u << 20))
                        {
                            const size_t off = (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) ? 3 : 0;
                            if (Utf8ToWideStrict(raw.substr(off), body2) && body2 == body)
                                done = true;
                        }
                    }
                    if (done)
                        continue;
                    const std::wstring stem = UniqueNoteStem(dir, want);
                    const std::wstring abs = AbsForRel(dir, stem + L".md");
                    if (!cal::WriteFileAtomic(abs, WideToUtf8(body), false))
                    {
                        ok = false;
                        break;
                    }
                    if (modified > 0)
                        SetNoteFileMtime(abs, modified);
                    std::string raw;
                    std::wstring check;
                    if (!cal::ReadFileAll(abs, raw, 2u << 20) || !Utf8ToWideStrict(raw, check) || check != body)
                    {
                        ok = false;
                        break;
                    }
                }
            }
            if (ok)
                Wh_SetIntValue(L"migratedNotesV2", 1);
        }
        void RefreshNotesFromDisk(bool allowResize = true)
        {
            lastNoteScan = MonoMs();
            const std::wstring dir = NotesDir();
            if (dir.empty() || !EnsureDirTree(dir))
            {
                notesError = L"Could not open the notes folder";
                Invalidate();
                return;
            }
            std::vector<NoteFileInfo> files;
            if (!ScanNoteDir(dir, L"", files))
            {
                notesError = L"Could not read the notes folder";
                Invalidate();
                return;
            }
            notesError.clear();
            std::map<std::wstring, size_t> existing;
            for (size_t i = 0; i < notes.size(); ++i)
                existing[notes[i].path] = i;
            std::vector<Note> next;
            std::map<std::wstring, int> nextIds;
            bool changed = false, listChanged = false;
            auto editing = [&](int id) { return noteView == 2 && id == curNote; };
            for (const NoteFileInfo &fi : files)
            {
                auto it = existing.find(fi.rel);
                if (it != existing.end())
                {
                    const Note &old = notes[it->second];
                    if (editing(old.id))
                    { // leave the editor's copy alone; FlushNote checks the file hash before overwriting
                        Note keep = old;
                        keep.missing = false;
                        nextIds[keep.path] = keep.id;
                        next.push_back(std::move(keep));
                    }
                    else if (old.diskTicks != fi.ticks || old.diskSize != fi.size)
                    {
                        Note fresh = old;
                        fresh.id = old.id;
                        fresh.path = fi.rel;
                        if (LoadNoteContent(fi.abs, fi.stem, fresh))
                        {
                            fresh.diskTicks = fi.ticks;
                            fresh.diskSize = fi.size;
                            fresh.modified = FileTicksToUnixSec(fi.ticks);
                            fresh.missing = false;
                            changed = true;
                            if (fresh.id == curNote)
                            {
                                docValid = false;
                                ++noteVersion;
                            }
                            nextIds[fi.rel] = fresh.id;
                            next.push_back(std::move(fresh));
                        }
                        else
                        { // unreadable / non-UTF-8 / too large: keep the previous copy and retry on a later scan
                            nextIds[old.path] = old.id;
                            next.push_back(old);
                        }
                    }
                    else
                    {
                        Note keep = old;
                        keep.missing = false;
                        nextIds[keep.path] = keep.id;
                        next.push_back(std::move(keep));
                    }
                }
                else
                {
                    Note n;
                    n.path = fi.rel;
                    if (!LoadNoteContent(fi.abs, fi.stem, n))
                        continue;
                    n.diskTicks = fi.ticks;
                    n.diskSize = fi.size;
                    n.modified = FileTicksToUnixSec(fi.ticks);
                    const auto idIt = noteIds.find(fi.rel);
                    n.id = idIt != noteIds.end() ? idIt->second : nextNoteId++;
                    nextIds[fi.rel] = n.id;
                    next.push_back(std::move(n));
                    changed = true;
                    listChanged = true;
                }
            }
            for (const Note &old : notes)
            {
                bool present = false;
                for (const auto &kv : nextIds)
                    if (kv.second == old.id)
                    {
                        present = true;
                        break;
                    }
                if (present)
                    continue;
                if (editing(old.id) && noteDirty)
                { // the file vanished while it had unsaved edits: keep it so saving can recreate it
                    Note keep = old;
                    keep.missing = true;
                    nextIds[keep.path] = keep.id;
                    next.push_back(std::move(keep));
                    continue;
                }
                changed = true;
                listChanged = true;
                if (old.id == curNote)
                {
                    curNote = 0;
                    noteView = 0;
                    docValid = false;
                    ++noteVersion;
                }
            }
            std::stable_sort(next.begin(), next.end(), [](const Note &a, const Note &b)
                             { return a.modified > b.modified; });
            if (!listChanged)
            {
                if (next.size() != notes.size())
                    listChanged = changed = true;
                else
                    for (size_t i = 0; i < next.size(); ++i)
                        if (next[i].id != notes[i].id || next[i].title != notes[i].title || next[i].path != notes[i].path ||
                            next[i].modified != notes[i].modified || next[i].body != notes[i].body)
                        {
                            listChanged = changed = true;
                            break;
                        }
            }
            noteIds = std::move(nextIds);
            if (changed || listChanged)
            {
                notes = std::move(next);
                ++noteVersion;
                docValid = false;
                if (listChanged && allowResize)
                    ResizePanelToContent();
                if (allowResize)
                    Invalidate();
            }
        }
        bool WriteNoteFile(Note &n)
        {
            const std::wstring dir = NotesDir();
            if (dir.empty() || !EnsureDirTree(dir))
            {
                notesError = L"Could not open the notes folder";
                return false;
            }
            const std::wstring oldRel = n.path;
            const std::wstring relDir = RelDirOf(oldRel);
            const std::wstring dirAbs = AbsForRel(dir, relDir);
            if (!EnsureDirTree(dirAbs))
            {
                notesError = L"Could not open the notes folder";
                return false;
            }
            const std::wstring oldAbs = AbsForRel(dir, oldRel);
            const std::wstring oldStem = StemOfRel(oldRel);
            const DWORD oldAttr = oldAbs.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(oldAbs.c_str());
            bool oldExists = oldAttr != INVALID_FILE_ATTRIBUTES && (oldAttr & FILE_ATTRIBUTE_DIRECTORY) == 0;
            if (oldExists)
            {
                std::string raw;
                const bool same = cal::ReadFileAll(oldAbs, raw, 2u << 20) && NoteHash(raw) == n.savedHash;
                if (!same)
                { // an external editor changed the file after we last read/wrote it: keep that version as a conflict copy
                    const std::wstring cstem = ConflictNoteStem(dirAbs, oldStem);
                    const std::wstring cAbs = AbsForRel(dirAbs, cstem + L".md");
                    if (!MoveFileExW(oldAbs.c_str(), cAbs.c_str(), 0))
                    {
                        notesError = L"Could not save note (file in use)";
                        return false;
                    }
                    oldExists = false;
                }
            }
            const std::wstring wantStem = SanitizeNoteStem(n.title);
            std::wstring targetStem;
            bool caseOnly = false;
            if (oldExists && wantStem == oldStem)
                targetStem = oldStem;
            else if (oldExists && _wcsicmp(wantStem.c_str(), oldStem.c_str()) == 0)
            {
                targetStem = wantStem;
                caseOnly = true;
            }
            else
                targetStem = UniqueNoteStem(dirAbs, wantStem, oldExists ? oldAbs : std::wstring());
            const std::wstring targetRel = relDir.empty() ? targetStem + L".md" : relDir + L"\\" + targetStem + L".md";
            const std::wstring targetAbs = AbsForRel(dir, targetRel);
            if (oldExists)
            {
                if (caseOnly)
                {
                    const std::wstring tmp = oldAbs + L".rename";
                    if (!MoveFileExW(oldAbs.c_str(), tmp.c_str(), 0) || !MoveFileExW(tmp.c_str(), targetAbs.c_str(), 0))
                    {
                        if (GetFileAttributesW(tmp.c_str()) != INVALID_FILE_ATTRIBUTES)
                            MoveFileExW(tmp.c_str(), oldAbs.c_str(), 0);
                        notesError = L"Could not rename note";
                        return false;
                    }
                }
                else if (_wcsicmp(oldAbs.c_str(), targetAbs.c_str()) != 0)
                {
                    if (!MoveFileExW(oldAbs.c_str(), targetAbs.c_str(), 0))
                    {
                        notesError = L"Could not rename note";
                        return false;
                    }
                }
            }
            std::wstring text = NoteNormalizeLf(n.body);
            if (n.crlf)
                text = NoteApplyCrlf(text);
            const std::string bytes = WideToUtf8(text);
            if (!cal::WriteFileAtomic(targetAbs, bytes, false))
            {
                notesError = L"Could not save note";
                return false;
            }
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (GetFileAttributesExW(targetAbs.c_str(), GetFileExInfoStandard, &fad))
            {
                n.diskTicks = ((ULONGLONG)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
                n.diskSize = ((unsigned long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
                n.modified = FileTicksToUnixSec(n.diskTicks);
            }
            else
                n.modified = td::WallMs() / 1000;
            n.savedHash = NoteHash(bytes);
            n.path = targetRel;
            n.title = targetStem;
            n.missing = false;
            notesError.clear();
            if (oldRel != targetRel)
            {
                const auto it = noteIds.find(oldRel);
                if (it != noteIds.end() && it->second == n.id)
                    noteIds.erase(it);
                noteIds[targetRel] = n.id;
            }
            if (noteView == 2 && curNote == n.id && edits[E_NTITLE])
            { // the title box should show the real (sanitized / de-duplicated) file name
                if (EditText(E_NTITLE) != n.title)
                {
                    suppressChange = true;
                    SetWindowTextW(edits[E_NTITLE], n.title.c_str());
                    SendMessageW(edits[E_NTITLE], EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
                    suppressChange = false;
                }
            }
            return true;
        }
        void SortNotes()
        {
            std::stable_sort(notes.begin(), notes.end(), [](const Note &a, const Note &b)
                             { return a.modified > b.modified; });
        }
        void LoadNotes()
        {
            notes.clear();
            noteIds.clear();
            nextNoteId = 1;
            curNote = 0;
            noteView = 0;
            noteDirty = false;
            docValid = false;
            notesError.clear();
            lastNoteScan = 0;
            noteZoom = std::min(250, std::max(60, Wh_GetIntValue(L"noteZoom", 100)));
            const std::wstring dir = NotesDir();
            if (dir.empty() || !EnsureDirTree(dir))
            {
                notesError = L"Could not open the notes folder";
                return;
            }
            MigrateLegacyNotes(dir);
            RefreshNotesFromDisk(false);
        }
        void ChooseNotesFolder()
        {
            BROWSEINFOW bi{};
            bi.hwndOwner = hwnd;
            bi.lpszTitle = i18n::Tr(L"Choose the notes folder");
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_USENEWUI;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (!pidl)
                return;
            wchar_t path[MAX_PATH] = {};
            const bool ok = SHGetPathFromIDListW(pidl, path) != FALSE;
            CoTaskMemFree(pidl);
            if (!ok || !path[0])
                return;
            FlushNote();
            Wh_SetStringValue(L"notesDir", path);
            curNote = 0;
            noteView = 0;
            docValid = false;
            noteDirty = false;
            ++noteVersion;
            LoadNotes();
            SetStatus(L"Notes folder changed");
            ResizePanelToContent();
            Invalidate();
        }
        void OpenNotesFolder()
        {
            const std::wstring dir = NotesDir();
            if (EnsureDirTree(dir))
                ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }

        void FlushNote()
        {
            if (hwnd)
                KillTimer(hwnd, TIMER_NOTE_SAVE);
            if (!noteDirty)
                return;
            Note *n = FindNote(curNote);
            if (!n)
            {
                noteDirty = false;
                return;
            }
            if (noteView == 2 && curNote == n->id)
            {
                n->title = EditText(E_NTITLE);
                n->body = EditText(E_NBODY);
            }
            if (WriteNoteFile(*n))
            {
                noteDirty = false;
                ++noteVersion;
                docValid = false;
                Invalidate();
            }
            else
            {
                if (hwnd)
                    SetTimer(hwnd, TIMER_NOTE_SAVE, 2000, nullptr);
                SetStatus(notesError.empty() ? L"Could not save note" : notesError);
            }
        }
        void OnNoteTextChanged()
        {
            if (suppressChange || noteView != 2)
                return;
            Note *n = FindNote(curNote);
            if (!n)
                return;
            n->title = EditText(E_NTITLE);
            n->body = EditText(E_NBODY);
            n->modified = td::WallMs() / 1000;
            noteDirty = true;
            ++noteVersion;
            SetTimer(hwnd, TIMER_NOTE_SAVE, 600, nullptr);
            Invalidate();
        }
        void NoteTransition()
        {
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            edSm.Jump(0.f);
            edScrollSlot = -1;
            prevSm.Jump(0.f);
            StartContentTransition();
            ResizePanelToContent();
        }
        void EnterEdit(int id, int focusSlot)
        {
            FlushNote();
            Note *n = FindNote(id);
            if (!n)
                return;
            curNote = id;
            suppressChange = true;
            SetWindowTextW(edits[E_NTITLE], n->title.c_str());
            SetWindowTextW(edits[E_NBODY], ToCrlf(n->body).c_str());
            suppressChange = false;
            noteDirty = false;
            noteView = 2;
            pendingFocus = focusSlot;
            NoteTransition();
        }
        void NewNote()
        {
            FlushNote();
            const std::wstring dir = NotesDir();
            if (dir.empty() || !EnsureDirTree(dir))
            {
                SetStatus(L"Could not open the notes folder");
                return;
            }
            const std::wstring stem = UniqueNoteStem(dir, L"Untitled");
            const std::wstring rel = stem + L".md";
            const std::wstring abs = AbsForRel(dir, rel);
            if (!cal::WriteFileAtomic(abs, std::string(), false))
            {
                SetStatus(L"Could not create note");
                return;
            }
            Note n;
            n.id = nextNoteId++;
            n.path = rel;
            n.title = stem;
            n.crlf = false;
            n.savedHash = NoteHash(std::string());
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (GetFileAttributesExW(abs.c_str(), GetFileExInfoStandard, &fad))
            {
                n.diskTicks = ((ULONGLONG)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
                n.diskSize = ((unsigned long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
                n.modified = FileTicksToUnixSec(n.diskTicks);
            }
            if (n.modified == 0)
                n.modified = td::WallMs() / 1000;
            notes.insert(notes.begin(), n);
            noteIds[rel] = n.id;
            ++noteVersion;
            docValid = false;
            EnterEdit(n.id, E_NTITLE);
        }
        void OpenNote(int id)
        {
            FlushNote();
            curNote = id;
            noteView = 1;
            docValid = false;
            prevSm.Jump(0.f);
            NoteTransition();
        }
        void LeaveEdit()
        {
            FlushNote();
            noteView = 1;
            docValid = false;
            prevSm.Jump(0.f);
            NoteTransition();
        }
        void BackToList()
        {
            FlushNote();
            noteView = 0;
            SortNotes();
            RefreshNotesFromDisk();
            NoteTransition();
        }
        void DeleteNote(int id)
        {
            FlushNote();
            Note *n = FindNote(id);
            if (!n)
                return;
            const std::wstring dir = NotesDir();
            const std::wstring abs = AbsForRel(dir, n->path);
            if (GetFileAttributesW(abs.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                if (!DeleteFileW(abs.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
                {
                    SetStatus(L"Could not delete note");
                    return;
                }
            }
            const std::wstring path = n->path;
            notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note &x)
                                       { return x.id == id; }),
                        notes.end());
            noteIds.erase(path);
            if (curNote == id)
            {
                curNote = 0;
                noteDirty = false;
            }
            if (noteView != 0)
            {
                noteView = 0;
                NoteTransition();
            }
            ++noteVersion;
            docValid = false;
            ResizePanelToContent();
            Invalidate();
        }
        void SetNoteZoom(int z)
        {
            noteZoom = std::min(250, std::max(60, z));
            Wh_SetIntValue(L"noteZoom", noteZoom);
            docValid = false;
            Invalidate();
        }

        // ---- rich preview geometry / scrolling
        float PreviewViewH() const { return (panelH - 96.f) - 20.f; }
        float PreviewMax() const { return std::max(0.f, doc.height + 6.f - PreviewViewH()); }
        float PreviewNow() const { return prevSm.pos; }
        void PreviewScrollTo(float t)
        {
            prevSm.target = std::min(PreviewMax(), std::max(0.f, t));
            KickScroll();
        }
        void EnsureDoc()
        {
            Note *n = FindNote(curNote);
            if (!n)
                return;
            const float base = 14.5f * (float)noteZoom / 100.f;
            if (docValid && docNote == curNote && docVersion == noteVersion && docBase == base)
                return;
            doc = rich::BuildDoc(n->body, 324.f, base);
            docValid = true;
            docNote = curNote;
            docVersion = noteVersion;
            docBase = base;
            prevSm.Jump(std::min(PreviewMax(), std::max(0.f, prevSm.target)));
        }

        // Placeholders are native edit-box text, so they are not drawn through Text() and need
        // to be refreshed explicitly when the language changes.
        void ApplyCueBanners()
        {
            auto cue = [&](int slot, const wchar_t *text)
            {
                if (edits[slot])
                    SendMessageW(edits[slot], 0x1501 /*EM_SETCUEBANNER*/, TRUE, (LPARAM)text);
            };
            cue(E_TNAME, i18n::Tr(L"Timer name (optional)"));
            cue(E_ALABEL, i18n::Tr(L"Alarm name (optional)"));
            cue(E_NTITLE, i18n::Tr(L"Title"));
            cue(E_TODO, i18n::Tr(L"Add a task"));
            cue(E_EV_TITLE, i18n::Tr(L"Add title"));
            cue(E_EV_LOC, i18n::Tr(L"Add location"));
            cue(E_CS_NAME, i18n::Tr(L"Calendar name"));
            cue(E_CS_NEW, i18n::Tr(L"New calendar name"));
            cue(E_CS_URL, i18n::Tr(L"iCalendar link (https://\u2026)"));
            const bool google = csProvider == cal::kModeGoogle;
            const bool caldav = csProvider == cal::kModeCaldav;
            if (caldav)
            {
                cue(E_CS_SERVER, i18n::Tr(L"CalDAV server URL (empty = https://caldav.icloud.com/)"));
                cue(E_CS_CID, i18n::Tr(cal::HasClientId(csProvider) ? L"Username saved. Type to replace" : L"Username / Apple ID"));
                cue(E_CS_SEC, i18n::Tr(cal::HasSecret(csProvider) ? L"Password saved (encrypted). Type to replace" : L"Password / app-specific password"));
            }
            else if (!google)
            {
                cue(E_CS_SERVER, L"");
                cue(E_CS_CID, i18n::Tr(cal::HasClientId(csProvider) ? L"Client ID saved. Type to replace" : L"Application (client) ID"));
                cue(E_CS_SEC, L"");
            }
            else
            {
                cue(E_CS_SERVER, L"");
                cue(E_CS_CID, i18n::Tr(cal::HasClientId(csProvider) ? L"Client ID saved. Type to replace" : L"Client ID"));
                cue(E_CS_SEC, i18n::Tr(cal::HasSecret(csProvider) ? L"Secret saved (encrypted). Type to replace" : L"Client Secret (stored encrypted)"));
            }
        }

        void SetStatus(const std::wstring &s)
        {
            statusMsg = s;
            statusStarted = MonoMs();
            statusUntil = statusStarted + 4000;
            if (hwnd)
                StartFrames(hwnd, TIMER_STATUS_ANIM);
            statusTimerActive = true;
            ResizePanelToContent();
            Invalidate();
        }

        // -------------------------- tab bar geometry ---------------------
        // Positions of the visible tabs, in display order (hidden tabs take no room). Indexed by tab id.
        void LayoutTabs()
        {
            const float pad = 30.f; // text width + horizontal padding per tab; wider than the panel => scrollable
            float x = 6.f;
            for (int i = 0; i < kTabs; ++i)
                tabX[i] = tabW[i] = 0.f;
            for (int n = 0; n < kTabs; ++n)
            {
                const int id = kTabOrder[n];
                if (!TabVisible(id))
                    continue;
                tabX[id] = x;
                tabW[id] = std::max(64.f, MeasureText(i18n::Tr(kTabNames[id]), 12.5f, 600) + pad);
                x += tabW[id];
            }
            tabTotal = x + 6.f;
            if (!TabVisible(tab)) // the remembered tab was hidden: fall back to the first shown one
                for (int n = 0; n < kTabs; ++n)
                    if (TabVisible(kTabOrder[n]))
                    {
                        tab = kTabOrder[n];
                        break;
                    }
        }
        // Settings > Tabs: show or hide one tab (Settings itself always stays).
        void ToggleTabVisible(int id)
        {
            if (id < 0 || id >= kTabs || id == TAB_SETTINGS)
                return;
            td::g_set.tabMask = td::g_set.tabMask.load() ^ (1 << id);
            td::g_set.Save();
            LayoutTabs();
            if (!TabVisible(tab))
                tab = TAB_SETTINGS;
            InitTabAnim();
            Invalidate();
        }
        // Stacked mode gives the right end of the tab bar to the collapse chevron.
        float TabBarW() const { return kPanelW - (stackMode ? 36.f : 0.f); }
        float TabMax() const { return std::max(0.f, tabTotal - TabBarW()); }
        float TabScrollNow() const { return std::min(TabMax(), std::max(0.f, tabScrollA.Value(kTabAnimMs, true))); }
        float CenterScroll(int i) const
        {
            return std::min(TabMax(), std::max(0.f, tabX[i] + tabW[i] / 2 - TabBarW() / 2));
        }
        void InitTabAnim()
        {
            indXA.Set(tabX[tab] + tabW[tab] * 0.25f);
            indWA.Set(tabW[tab] * 0.5f);
            tabScrollA.Set(CenterScroll(tab));
            if (hwnd)
                StopFrames(hwnd, TIMER_TAB_ANIM);
        }
        void StartTabTimer()
        {
            if (hwnd)
                StartFrames(hwnd, TIMER_TAB_ANIM);
        }

        // Selecting a tab slides the bar so the tab sits in the middle and its neighbours are revealed.
        void SelectTab(int i)
        {
            if (!TabVisible(i))
                return;
            const float cs = TabScrollNow(), cx = indXA.Value(kTabAnimMs, false), cw = indWA.Value(kTabAnimMs, false);
            const bool changed = i != tab;
            tab = i;
            indXA.Go(tabX[i] + tabW[i] * 0.25f, cx);
            indWA.Go(tabW[i] * 0.5f, cw);
            tabScrollA.Go(CenterScroll(i), cs);
            StartTabTimer();
            if (!changed && i == TAB_SETTINGS && settingsSub)
            {
                CloseCalSettings();
                return;
            }
            if (!changed && i == TAB_CAL && evView)
            {
                CloseEditor();
                return;
            }
            if (!changed)
                return;
            StopTouchpadFling(); // a previous page's inertia must not scroll the newly selected page
            pendingFocus = -1;   // a focus request of the page being left must not grab the next one
            alarmEditing = false;
            evView = 0;
            settingsSub = 0;
            StopPreviewSound();
            FlushNote();
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            lapSm.Jump(0.f);
            CalResetSlide();
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            StartContentTransition();
            ResizePanelToContent();
        }

        // -------------------------- responsive panel geometry ---------------------
        static std::wstring PresetLabel(const td::PresetItem &p)
        {
            return p.name.empty() ? td::FmtDuration(p.secs * 1000) : p.name;
        }
        float LayoutPresets(std::vector<D2D1_RECT_F> *rects, D2D1_RECT_F *saveR, float y0) const
        {
            float x = 16, y = y0;
            const float h = 30;
            int rows = 1;
            for (size_t i = 0; i < snap.presets.size(); ++i)
            {
                float w = std::max(52.f, MeasureText(PresetLabel(snap.presets[i]), 12.f, 400) + 26.f);
                float total = w + (presetDeleteIndex == (int)i ? 22.f : 0.f);
                if (x + total > 356 && x > 16)
                {
                    x = 16;
                    y += h + 8;
                    ++rows;
                }
                if (rows > 3)
                    break;
                if (rects)
                    rects->push_back(RF(x, y, w, h));
                x += total + 8;
            }
            const float w = 74;
            if (x + w > 356 && x > 16)
            {
                x = 16;
                y += h + 8;
                ++rows;
            }
            if (rows <= 3 && saveR)
                *saveR = RF(x, y, w, h);
            return y + h;
        }

        float ContentBottomEstimate() const
        {
            switch (tab)
            {
            case 0:
                if (evView == 1)
                    return std::max(panelH, 100.f + (float)dayOccs.size() * 58.f + 16.f);
                if (evView == 2)
                    return panelH;
                return panelH - 2.f; // CalLay keeps the calendar grid inside the fixed panel, with a small bottom margin
            case 2:
            {
                float y = LayoutPresets(nullptr, nullptr, 228.f) + 32.f + 40.f + 18.f;
                if (!snap.timers.empty())
                    y += 26.f + (float)snap.timers.size() * 64.f - 4.f;
                return std::max(350.f, y + 16.f);
            }
            case 3:
                if (alarmEditing)
                    return 468.f + 16.f;
                return snap.alarms.empty() ? 190.f : 102.f + (float)snap.alarms.size() * 70.f + 8.f;
            case 4:
                if (noteView == 0)
                    return notes.empty() ? panelH : (92.f + 40.f * nsK) + (float)notes.size() * 60.f + 8.f;
                return panelH;
            case TAB_TODO:
                return std::max(panelH, TodoBottom() + 10.f);
            case TAB_SETTINGS:
                if (settingsSub)
                    return calSetBottom;
                return settingsAboutTop + AboutHeight() + 18.f; // settings stack, About card last
            default:
                return panelH;
            }
        }

        float ContentViewportBottom() const
        {
            // Non-calendar pages give up a bottom strip while a transient status message is visible.
            return std::max(58.f, panelH - ((!statusMsg.empty() && tab != 0) ? 30.f : 0.f));
        }

        float PanelScrollMax() const
        {
            if (tab == 1 || (tab == 4 && noteView != 0))
                return 0.f; // laps / note preview / editor scroll on their own
            return std::max(0.f, ContentBottomEstimate() - ContentViewportBottom());
        }

        float ContentTransitionProgress() const
        {
            return contentTransitionStarted ? EaseOutCubic((float)(MonoMs() - contentTransitionStarted) / 225.f) : 1.f;
        }
        float ContentTransitionOffset() const { return contentTransitionStarted ? 9.f * (1.f - ContentTransitionProgress()) : 0.f; }
        float ContentTransitionOpacity() const { return 0.22f + 0.78f * ContentTransitionProgress(); } // never a blank flash

        float StatusOpacity() const
        {
            if (statusMsg.empty())
                return 0.f;
            const ULONGLONG now = MonoMs();
            return std::min(EaseOutCubic((float)(now - statusStarted) / 170.f),
                            Clamp01((float)(statusUntil > now ? statusUntil - now : 0) / 190.f));
        }

        void StartContentTransition()
        {
            contentTransitionStarted = MonoMs();
            if (hwnd)
                StartFrames(hwnd, TIMER_CONTENT_ANIM);
            Invalidate();
        }

        // ---------------------------------------------------------------- smooth scrolling
        // Input only moves a *target*; StepScrollers() (run once per painted frame, using the real frame time)
        // glides the visible position towards it. Pixel positions are snapped to whole device pixels when drawn.
        void KickScroll()
        {
            if (hwnd)
                StartFrames(hwnd, TIMER_SCROLL_ANIM);
            Invalidate();
        }

        void ScrollTo(float target)
        {
            panelScrollTarget = std::min(PanelScrollMax(), std::max(0.f, target));
            if (std::fabs(panelScrollTarget - panelScroll) < 0.05f)
            {
                panelScroll = panelScrollTarget;
                panelScrollStarted = 0;
                return;
            }
            panelScrollStarted = MonoMs();
            KickScroll();
        }

        float LapViewH() const { return std::max(40.f, ContentViewportBottom() - 12.f - kLapTop); }
        float LapMax() const { return std::max(0.f, (float)snap.laps.size() * kLapRow - 4.f - LapViewH()); }

        // calendar sliding: month grid (6 rows of 44), or the 4 x 3 year / decade grid (3 rows of 84)
        float CalGridH() const { return calView == 0 ? 264.f : 252.f; }
        bool CalStepAllowed(int dir) const
        {
            if (calView == 0)
            {
                const int idx = calYear * 12 + (calMonth - 1) + dir;
                return idx >= 1601 * 12 && idx <= 9998 * 12 + 11;
            }
            if (calView == 1)
                return calYear + dir >= 1601 && calYear + dir <= 9998;
            return yearBase + dir * 10 >= 1600 && yearBase + dir * 10 <= 9990;
        }
        void CalCommit(int dir)
        {
            if (calView == 0)
            {
                calMonth += dir;
                if (calMonth < 1)
                {
                    calMonth = 12;
                    --calYear;
                }
                if (calMonth > 12)
                {
                    calMonth = 1;
                    ++calYear;
                }
            }
            else if (calView == 1)
                calYear += dir;
            else
                yearBase += dir * 10;
        }
        // First day (days since 1970) of the first grid row of a month: the week that holds its 1st.
        long long CalBaseDays(int y, int m) const
        {
            return td::DaysFromCivil(y, m, 1) - ((WeekdayOf(y, m, 1) - FirstDayOfWeekSun() + 7) % 7);
        }
        // Rows between the first grid row of the committed month and that of the month `dir` away (negative for earlier).
        int CalMonthRows(int dir) const
        {
            int y = calYear, m = calMonth + dir;
            if (m < 1)
            {
                m = 12;
                --y;
            }
            else if (m > 12)
            {
                m = 1;
                ++y;
            }
            return (int)((CalBaseDays(y, m) - CalBaseDays(calYear, calMonth)) / 7);
        }
        // Wheel / touchpad. Month view: one wheel notch scrolls exactly one week row and a precision touchpad moves the
        // grid as far as the fingers (it settles on a whole row afterwards). Year / decade pages still move a page per notch.
        void CalWheel(float delta, bool discrete)
        {
            const float H = CalGridH();
            calDiscrete = discrete;
            float t;
            if (calView == 0)
                t = calSm.target - delta / (float)WHEEL_DELTA * (discrete ? kCalRow : kWheelPx);
            else
                t = calSm.target - delta / (float)WHEEL_DELTA * (discrete ? H : kWheelPx);
            const float lim = calView == 0 ? kCalRow * 14.f : H * 3.f;
            calSm.target = std::min(lim, std::max(-lim, t));
            calLastInput = MonoMs();
            KickScroll();
        }
        void CalSlide(int dir)
        { // arrow buttons: one month (month view) or one page
            calDiscrete = true;
            const float step = calView == 0 ? (float)CalMonthRows(dir) * kCalRow : (float)dir * CalGridH();
            const float lim = calView == 0 ? kCalRow * 14.f : CalGridH() * 3.f;
            calSm.target = std::min(lim, std::max(-lim, calSm.target + step));
            calLastInput = MonoMs();
            KickScroll();
        }
        void CalResetSlide() { calSm.Jump(0.f); }

        // Scrolls the notes editor by lines (a native EDIT can only move whole lines; the glide animates them).
        void EditorWheel(float delta)
        {
            const int slot = ScrollSlot();
            SelectEditorScrollSlot(slot);
            HWND e = slot >= 0 ? edits[slot] : nullptr;
            if (!e)
                return;
            if (!edSm.Active())
                edSm.Jump((float)SendMessageW(e, EM_GETFIRSTVISIBLELINE, 0, 0));
            const int total = (int)SendMessageW(e, EM_GETLINECOUNT, 0, 0);
            const int vis = std::max(1, (int)(RH(editRect[slot]) / (slot == E_NBODY ? bodyLineH : descLineH)));
            const float maxFirst = (float)std::max(0, total - vis);
            edSm.target = std::min(maxFirst, std::max(0.f, edSm.target - delta / (float)WHEEL_DELTA * 3.f));
            KickScroll();
        }

        void StepScrollers()
        {
            const ULONGLONG now = MonoMs();
            const float dt = lastStep ? std::min(50.f, (float)(now - lastStep)) : fclk::PeriodMs();
            lastStep = now;
            bool any = AdvanceTouchpadFling(dt);
            // Fingers on the pad: the content is the fingers' (1:1, no lag). Momentum after release: a light glide so the
            // integrated steps look fluid. Everything else keeps the usual glide.
            const float tau = tpFlingActive ? 30.f : (now - lastTouchpadTick < kTouchpadDirectMs ? 1.f : kGlideMs);

            if (panelScrollStarted)
            {
                const float mx = std::max(0.f, PanelScrollMax());
                if (!aboutA.Running(kAboutMs) && !helpA.Running(kAboutMs))
                    panelScrollTarget = std::min(panelScrollTarget, mx);
                Smooth m;
                m.pos = panelScroll;
                m.target = panelScrollTarget;
                if (m.Step(dt, tau))
                    any = true;
                else
                    panelScrollStarted = 0;
                panelScroll = std::min(m.pos, mx);
            }
            panelScroll = std::min(panelScroll, std::max(0.f, PanelScrollMax()));
            if (tab == 1)
            {
                lapSm.target = std::min(LapMax(), std::max(0.f, lapSm.target));
                any |= lapSm.Step(dt, tau);
                lapSm.pos = std::min(LapMax(), std::max(0.f, lapSm.pos));
            }
            if (tab == 4 && noteView == 1)
            {
                prevSm.target = std::min(PreviewMax(), std::max(0.f, prevSm.target));
                any |= prevSm.Step(dt, tau);
                prevSm.pos = std::min(PreviewMax(), std::max(0.f, prevSm.pos));
            }
            const int scrollSlot = ScrollSlot();
            SelectEditorScrollSlot(scrollSlot);
            if (scrollSlot >= 0 && edits[scrollSlot] && edSm.Active())
            {
                any |= edSm.Step(dt, tau * 0.8f);
                const int want = (int)std::lround(edSm.pos);
                const int cur = (int)SendMessageW(edits[scrollSlot], EM_GETFIRSTVISIBLELINE, 0, 0);
                if (want != cur)
                    SendMessageW(edits[scrollSlot], EM_LINESCROLL, 0, want - cur);
            }
            if (tab == 0 && (calSm.Active() || calSm.pos != 0.f))
            {
                const float H = CalGridH();
                const float unit = calView == 0 ? kCalRow : H; // settle on a whole row (month view) or page
                if (!calDiscrete && now - calLastInput > 110)
                    calSm.target = std::round(calSm.target / unit) * unit;
                any |= calSm.Step(dt, tau * 1.15f);
                if (calView == 0)
                { // the month in the header is the one the middle of the visible weeks belongs to
                    for (int guard = 0; guard < 4; ++guard)
                    {
                        const long long oldBase = CalBaseDays(calYear, calMonth);
                        const long long rowStart = oldBase + 7LL * (long long)std::floor(calSm.pos / kCalRow + 2.5f);
                        int ey, em, ed;
                        td::CivilFromDays(rowStart + 3, ey, em, ed);
                        if (ey == calYear && em == calMonth)
                            break;
                        if (ey < 1601 || ey > 9998)
                        {
                            calSm.Jump(0.f);
                            break;
                        }
                        calYear = ey;
                        calMonth = em;
                        const float shift = (float)((CalBaseDays(calYear, calMonth) - oldBase) / 7) * kCalRow;
                        calSm.pos -= shift;
                        calSm.target -= shift;
                    }
                }
                else
                    while (calSm.pos > H * 0.5f && CalStepAllowed(1))
                    {
                        CalCommit(1);
                        calSm.pos -= H;
                        calSm.target -= H;
                    }
                while (calView != 0 && calSm.pos < -H * 0.5f && CalStepAllowed(-1))
                {
                    CalCommit(-1);
                    calSm.pos += H;
                    calSm.target += H;
                }
                if (calView != 0 && !CalStepAllowed(1))
                {
                    calSm.target = std::min(calSm.target, 0.f);
                    calSm.pos = std::min(calSm.pos, 0.f);
                }
                if (calView != 0 && !CalStepAllowed(-1))
                {
                    calSm.target = std::max(calSm.target, 0.f);
                    calSm.pos = std::max(calSm.pos, 0.f);
                }
            }
            if (!any)
            {
                lastStep = 0;
                if (hwnd)
                    StopFrames(hwnd, TIMER_SCROLL_ANIM);
            }
        }

        void AdvanceScrollAnimation()
        {
            if (!hwnd || !IsWindowVisible(hwnd))
            {
                if (hwnd)
                    StopFrames(hwnd, TIMER_SCROLL_ANIM);
                lastStep = 0;
                return;
            }
            Invalidate(); // the glide itself is advanced while painting, in step with the display
        }

        // ---- precision touchpad: raw two-finger movement -> the same OnWheel path as a mouse wheel
        bool tpFlingActive = false, tpFlingHorizontal = false;
        float tpFlingVelocity = 0.f, tpFlingX = 0.f, tpFlingY = 0.f; // velocity in DIP/ms
        ULONGLONG tpFlingStarted = 0, tpFlingLastTick = 0;

        void StopTouchpadFling()
        {
            tpFlingActive = false;
            tpFlingVelocity = 0.f;
            tpFlingStarted = tpFlingLastTick = 0;
        }

        // Integrate release velocity over real frame time and decay it exponentially. Each small displacement
        // is still routed through OnWheel, so all existing surfaces/bounds retain their normal behavior.
        bool AdvanceTouchpadFling(float frameDt)
        {
            if (!tpFlingActive)
                return false;
            const ULONGLONG now = MonoMs();
            float dt = frameDt;
            if (tpFlingLastTick)
                dt = std::min(32.f, std::max(1.f, (float)(now - tpFlingLastTick)));
            else
                dt = std::min(32.f, std::max(1.f, dt));
            tpFlingLastTick = now;

            // Distance covered this frame, passed on as a fraction of a wheel step (nothing is rounded away).
            const float units = tpFlingVelocity * dt * ((float)WHEEL_DELTA / kWheelPx);
            ScrollUnits(units, tpFlingX, tpFlingY, tpFlingHorizontal, false);

            // Velocity decays exponentially (320 ms time constant): the speed fades out smoothly rather than stopping,
            // and a flick of ordinary speed coasts a few hundred DIPs.
            tpFlingVelocity *= std::exp(-dt / 320.f);
            if (now - tpFlingStarted >= 2200 || std::fabs(tpFlingVelocity) < 0.012f)
            {
                StopTouchpadFling();
                return true;
            }
            return true;
        }

        void OnTouchpadScroll(float dx, float dy, float x, float y) override
        {
            StopTouchpadFling();                           // a new finger movement always takes control from the old fling
            const float k = (float)WHEEL_DELTA / kWheelPx; // DIP -> wheel units (kept fractional)
            if (y < 47.f)                                  // over the tab bar: horizontal movement scrolls the tabs
                ScrollUnits(-dx * k, x, y, true, false);
            else
                ScrollUnits(dy * k, x, y, false, false);
            KickScroll();
        }
        void OnTouchpadScrollEnd(float vx, float vy, float x, float y) override
        {
            StopTouchpadFling();
            const bool bar = y < 47.f;
            // Convert centroid velocity to the wheel-delta direction used by ScrollUnits.
            const float v = bar ? -vx : vy;
            if (std::fabs(v) < 0.03f) // a slow release (under ~10 DIPs of coasting) just stops where the fingers left it
                return;
            tpFlingActive = true;
            tpFlingHorizontal = bar;
            tpFlingVelocity = std::min(1.6f, std::max(-1.6f, v)); // coasting distance is about velocity x 320 ms

            tpFlingX = x;
            tpFlingY = y;
            tpFlingStarted = tpFlingLastTick = MonoMs();
            KickScroll();
        }

        // ---- touch / pen
        int PointerPanAxisAt(float, float y) const override
        {
            if (y < 48.f)
                return TabMax() > 0.5f ? 2 : 0;
            if (y >= ContentViewportBottom())
                return 0;
            if (tab == 1)
                return (y >= kLapRegionTop && LapMax() > 0.5f) ? 1 : 0;
            if (tab == 4 && noteView == 2)
                return 0;
            if (tab == 4 && noteView == 1)
                return (y >= 88.f && PreviewMax() > 0.5f) ? 1 : 0;
            return PanelScrollMax() > 0.5f ? 1 : 0;
        }

        void OnPointerPan(float dx, float dy, float, float) override
        {
            if (pointerPanAxis == 2)
            { // tab bar follows the finger / pen
                tabScrollA.Set(std::min(TabMax(), std::max(0.f, TabScrollNow() - dx)));
                Invalidate();
                return;
            }
            const ULONGLONG now = MonoMs();
            const float dtMs = panLastTick ? std::max(1.f, (float)(now - panLastTick)) : 16.f;
            panLastTick = now;
            panVelocity = 0.6f * panVelocity + 0.4f * (dy / dtMs);
            // Direct manipulation tracks the finger/pen 1:1; momentum is added when it is lifted.
            if (tab == 1 && pointerDownY >= kLapRegionTop)
            {
                lapSm.Jump(std::min(LapMax(), std::max(0.f, lapSm.pos - dy)));
                Invalidate();
                return;
            }
            if (tab == 4 && noteView == 1)
            {
                prevSm.Jump(std::min(PreviewMax(), std::max(0.f, prevSm.pos - dy)));
                Invalidate();
                return;
            }
            const float target = std::min(PanelScrollMax(), std::max(0.f, panelScroll - dy));
            panelScroll = panelScrollFrom = panelScrollTarget = target;
            panelScrollStarted = 0;
            Invalidate();
        }

        void OnPointerPanEnd() override
        {
            const ULONGLONG now = MonoMs();
            const bool fresh = panLastTick && now - panLastTick < 90; // a rested finger carries no momentum
            const float fling = fresh ? -panVelocity * 260.f : 0.f;
            panLastTick = 0;
            panVelocity = 0.f;
            if (pointerPanAxis != 1 || std::fabs(fling) < 8.f)
                return;
            if (tab == 1)
                lapSm.target = std::min(LapMax(), std::max(0.f, lapSm.pos + fling));
            else if (tab == 4 && noteView == 1)
                prevSm.target = std::min(PreviewMax(), std::max(0.f, prevSm.pos + fling));
            else
            {
                panelScrollTarget = panelScroll;
                ScrollTo(panelScroll + fling);
                return;
            }
            KickScroll();
        }

        void ResizePanelToContent()
        {
            // Historical name: content may change, but the flyout height never follows the selected page.
            if (!hwnd)
                return;
            snap = td::g_eng.Snapshot();
            const float maxScroll = PanelScrollMax();
            panelScroll = std::min(std::max(0.f, panelScroll), maxScroll);
            panelScrollTarget = std::min(std::max(0.f, panelScrollTarget), maxScroll);
            if (std::fabs(panelScrollTarget - panelScroll) < 0.1f)
            {
                panelScroll = panelScrollTarget;
                panelScrollStarted = 0;
                StopFrames(hwnd, TIMER_SCROLL_ANIM);
            }
            Invalidate();
        }

        // ---------------------------------------------------------------- show / hide
        void ShowPanel(bool noAct, bool withNotif = false)
        {
            POINT cur{};
            GetCursorPos(&cur);
            HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (!mon || !GetMonitorInfoW(mon, &mi))
                return;
            if (!IsWindowVisible(hwnd)) // a hidden window is parked on the target monitor to learn its DPI
                SetWindowPos(hwnd, nullptr, mi.rcWork.left + 20, mi.rcWork.top + 20, 50, 50, SWP_NOZORDER | SWP_NOACTIVATE);
            UINT nd = GetDpiForWindow(hwnd);
            if (nd && nd != dpi)
            {
                dpi = nd;
                ReleaseTarget();
            }
            currentFade = 1.f;
            StopTouchpadFling();
            StopFrames(hwnd, TIMER_STACK_ANIM);
            todoDropOpen = false; // a fresh start for the Tasks input
            todoDropK = 0.f;
            todoDropStart = 0;
            todoEditId = 0;
            SetWindowTextW(edits[E_TODO], L"");
            noteSearchOpen = false; // the note list starts without its search box
            nsK = 0.f;
            nsStart = 0;
            SetWindowTextW(edits[E_NSEARCH], L"");
            StopFrames(hwnd, TIMER_TODO_ANIM);
            stackMode = withNotif; // stacked: collapse chevron in the tab bar, slides in from the right
            collapsed = withNotif && Wh_GetIntValue(L"stackCollapsed", 0) != 0;
            stackK = collapsed ? 1.f : 0.f;
            ApplyComposition();
            snap = td::g_eng.Snapshot();

            SYSTEMTIME now;
            GetLocalTime(&now);
            additionalClocks = ReadAdditionalClocks(); // follow the current Windows Additional Clocks settings
            calView = 0;
            calYear = now.wYear;
            calMonth = now.wMonth;
            calSelY = now.wYear;
            calSelM = now.wMonth;
            calSelD = now.wDay;
            alarmEditing = false;
            lapSm.Jump(0.f);
            prevSm.Jump(0.f);
            edSm.Jump(0.f);
            edScrollSlot = -1;
            CalResetSlide();
            panVelocity = 0.f;
            panLastTick = 0;
            if (noteView == 2)
                noteView = 1; // reopen on the preview, never mid-edit
            lastNoteScan = 0; // rescan the notes folder on the next tick
            docValid = false;
            noteDelArmedUntil = 0;
            InstallWheelHook();
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            hoverId = hoverParam = 0;
            hoverTracks.clear();
            InitTabAnim();
            noActMode = noAct;
            shownAt = MonoMs();
            if (tickMs != 100)
            { // open: back to the fast tick right away
                tickMs = 100;
                SetTimer(hwnd, TIMER_TICK, 100, nullptr);
            }
            int topLine = 0;
            dockTop = TaskbarOnTop(mon, mi, topLine);
            panelWorkBottom = dockTop ? topLine : TaskbarBandTop(mon, mi, Scale()); // never below the area a (possibly auto-hidden) taskbar occupies
            if (!timerPeriodActive)
            { // finer timer resolution while the panel is open keeps scrolling and sliding even
                timeBeginPeriod(1);
                timerPeriodActive = true;
            }

            const float scale = Scale();
            const float workH = (float)(dockTop ? mi.rcWork.bottom - panelWorkBottom : panelWorkBottom - mi.rcWork.top) / scale;
            panelH = std::min(kPanelH + CalendarClockOffset(), std::max(140.f, workH - 24.f));
            const int w = (int)std::lround(kPanelW * scale), h = (int)std::lround((collapsed ? CollapsedH() : panelH) * scale);
            const int margin = (int)std::lround(12.f * scale);
            const int x = FlyoutLeft(mi, w, margin);
            const int y = dockTop ? panelWorkBottom + margin : std::max(static_cast<int>(mi.rcWork.top), panelWorkBottom - h - margin);
            slideHorizontal = withNotif && td::g_set.panelX.load() == 0; // moved off the corner: the stack rises from the taskbar instead
            slideClipX = mi.rcMonitor.right;
            slideUseClip = !slideHorizontal || MonitorOnRight(mi);
            if (slideHorizontal)
            { // the stack slides in from the right edge: no taskbar to slide out from behind
                slideTaskbar = nullptr;
                slideUnder = false;
                slideClipY = panelWorkBottom;
            }
            else if (!(IsWindowVisible(hwnd) && panelAnimation == PanelAnimationState::Closing))
                FindSlideTaskbar(mon, mi); // a panel re-opened mid-close keeps the taskbar it is already sliding behind
            holdCloak = withNotif;         // stacked: stay invisible until the card above is ready too
            BeginOpenAnimation(x, y, w, h, noAct);
            holdCloak = false;
            RouteTouchpadTo(hwnd); // the panel is on screen now: take the touchpad registration
            if (withNotif)
                NotifOpenStacked(mon, mi, x, y, w, panelWorkBottom, noAct);
            ReleaseCloak(); // (also when there was no card to wait for)
        }

        void HidePanel()
        {
            CancelDrags();
            FlushNote();
            StopPreviewSound();
            BeginCloseAnimation();
            NotifCloseStacked(); // after the panel's own close has started, so both share one start time
        }

        void Toggle(bool noAct)
        {
            if (IsOpen())
                HidePanel();
            else
            {
                NotifCloseStandalone();
                ShowPanel(noAct, td::g_set.notifMode.load() == 1); // "Above TrayNest": the clock opens the whole stack
            }
        }

        void StopPreviewSound()
        {
            if (!snd::g_ringing)
                snd::Stop();
        }
        void PreviewSound(int sound)
        {
            if (!snd::g_ringing)
                snd::Play(sound, false);
        }

        // ---------------------------------------------------------------- tick
        void AddAlertFor(const td::RingEvent &e);                  // defined below
        void AddMissedAlert(const std::vector<td::MissedItem> &m); // defined below
        void KeepAlertsPlaced();                                   // defined below

        UINT tickMs = 100; // current interval of TIMER_TICK

        // While the panel is open it needs the fast tick (animations, touchpad routing). While it is hidden the
        // tick only has to be there when the next timer or alarm is due (and at least once a second).
        void UpdateTickInterval()
        {
            UINT want = 100;
            if (!IsWindowVisible(hwnd))
            {
                const long long d = td::g_eng.MsUntilNextDue();
                want = d < 0 ? 1000u : (UINT)std::min<long long>(1000, std::max<long long>(15, d));
            }
            if (want != tickMs)
            {
                tickMs = want;
                SetTimer(hwnd, TIMER_TICK, want, nullptr);
            }
        }

        void OnTick()
        {
            auto evs = td::g_eng.Tick();
            for (auto &e : evs)
                AddAlertFor(e);
            {
                auto missedNow = td::g_eng.TakeMissed(); // one popup for everything that was missed
                if (!missedNow.empty())
                    AddMissedAlert(missedNow);
            }
            UpdateTickInterval();
            KeepAlertsPlaced();
            NotifPoll();
            if (!IsWindowVisible(hwnd))
                return;
            if (tab == TAB_NOTES && noteView != 2 && MonoMs() - lastNoteScan >= 1000)
                RefreshNotesFromDisk(); // pick up edits made by external Markdown editors
            {
                POINT cp{};
                if (GetCursorPos(&cp))
                {
                    HWND at = WindowFromPoint(cp);
                    if (at && IsScrollEdit(at) && IsWindowVisible(at))
                        RouteTouchpadTo(at);
                    else if (at == hwnd)
                        RouteTouchpadTo(hwnd);
                }
            }
            if (!evs.empty())
                ResizePanelToContent();
            ++tickCount;
            if (noActMode)
            {
                HWND fg = GetForegroundWindow();
                if (fg == hwnd || (fg && IsChild(hwnd, fg)))
                    noActMode = false;
                else if (MonoMs() - shownAt > 800 && !IsShellFlyoutWindow(fg))
                {
                    HidePanel();
                    return;
                }
            }
            const ULONGLONG now = MonoMs();
            if (!statusMsg.empty() && now >= statusUntil)
            {
                statusMsg.clear();
                statusStarted = 0;
                statusTimerActive = false;
                StopFrames(hwnd, TIMER_STATUS_ANIM);
                ResizePanelToContent();
            }
            else if (!statusMsg.empty() && statusUntil - now <= 280 && !statusTimerActive)
            {
                StartFrames(hwnd, TIMER_STATUS_ANIM);
                statusTimerActive = true;
            }
            if (noteDelArmedUntil && now >= noteDelArmedUntil)
            {
                noteDelArmedUntil = 0;
                noteDelArmedId = 0;
                Invalidate();
            }
            if ((todoDelArmedUntil && now >= todoDelArmedUntil) || (todoClearArmedUntil && now >= todoClearArmedUntil))
            {
                if (todoDelArmedUntil && now >= todoDelArmedUntil)
                {
                    todoDelArmedUntil = 0;
                    todoDelArmedId = 0;
                }
                if (todoClearArmedUntil && now >= todoClearArmedUntil)
                    todoClearArmedUntil = 0;
                Invalidate();
            }
            if (tab == TAB_CAL && evView == 0 && td::g_set.showSeconds.load())
            { // the seconds clock repaints exactly when the second changes
                SYSTEMTIME st{};
                GetLocalTime(&st);
                if (st.wSecond != lastSecShown)
                {
                    lastSecShown = st.wSecond;
                    Invalidate();
                }
            }
            if (tab == 1 || tab == 2 || tab == 3 || !statusMsg.empty() || tickCount % 10 == 0)
                Invalidate();
        }

        // ---------------------------------------------------------------- edits
        int GetEditInt(int slot)
        {
            wchar_t b[16] = {};
            GetWindowTextW(edits[slot], b, 16);
            return (int)wcstol(b, nullptr, 10);
        }
        void SetEditInt(int slot, int v) { SetWindowTextW(edits[slot], Two(v).c_str()); }
        void StepEdit(int slot, int delta, int lo, int hi)
        {
            int v = GetEditInt(slot) + delta;
            if (v > hi)
                v = lo;
            if (v < lo)
                v = hi;
            SetEditInt(slot, v);
            Invalidate();
        }
        void UseEdit(int slot, D2D1_RECT_F field, float padX, float padY)
        {
            const bool focus = GetFocus() == edits[slot];
            RoundFill(field, 6.f, pal.field);
            RoundStroke(field, 6.f, focus ? pal.accent : pal.border, focus ? 2.f : 1.f);
            editRect[slot] = Inset(field, padX, padY);
            editWant[slot] = true;
        }
        void ApplyEdits()
        {
            const float scale = Scale();
            const float offset = SnapPx(ContentTransitionOffset() - panelScroll);
            const float viewportTop = 48.f, viewportBottom = ContentViewportBottom();
            const bool hold = false; // the panel slides instead of fading, so native children can always be shown
            for (int i = 0; i < E_COUNT; ++i)
            {
                if (!edits[i])
                    continue;
                if (editWant[i] && !hold)
                {
                    D2D1_RECT_F rr = editRect[i];
                    rr.top += offset;
                    rr.bottom += offset;
                    if (rr.top < viewportTop || rr.bottom > viewportBottom)
                    {
                        if (IsWindowVisible(edits[i]))
                            ShowWindow(edits[i], SW_HIDE);
                        continue;
                    }
                    RECT px{(LONG)std::lround(rr.left * scale), (LONG)std::lround(rr.top * scale),
                            (LONG)std::lround(RW(rr) * scale), (LONG)std::lround(RH(rr) * scale)}; // x, y, w, h
                    if (!IsWindowVisible(edits[i]) || memcmp(&px, &editLast[i], sizeof(RECT)) != 0)
                    {
                        SetWindowPos(edits[i], HWND_TOP, px.left, px.top, px.right, px.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
                        editLast[i] = px;
                    }
                    if (pendingFocus == i && IsWindowVisible(edits[i]))
                    {
                        SetFocus(edits[i]);
                        pendingFocus = -1;
                    }
                }
                else if (IsWindowVisible(edits[i]))
                {
                    ShowWindow(edits[i], SW_HIDE);
                }
            }
        }

        float HitTestY(float y) const override
        {
            if (y < 48.f)
                return y; // the tab strip stays in screen coordinates; only the page scrolls
            if (y >= ContentViewportBottom())
                return 1000000.f;
            return y + panelScroll - ContentTransitionOffset();
        }

        // ---------------------------------------------------------------- painting
        // Whole device pixels: sub-pixel translation makes text shimmer while content moves.
        float SnapPx(float dip) const
        {
            const float sc = Scale();
            return std::round(dip * sc) / sc;
        }

        void Paint() override
        {
            if (tab == TAB_SW || tab == TAB_TIMER || tab == TAB_ALARM) // only these pages read the engine state
                snap = td::g_eng.Snapshot();
            StepScrollers();
            for (int i = 0; i < E_COUNT; ++i)
                editWant[i] = false;
            drawOpacity = 1.f;
            if (collapsed && stackK > 0.98f)
            { // folded into the strip: the page and its native text fields are hidden
                PaintCollapsedStrip();
                ApplyEdits();
                return;
            }
            PaintTabs();

            // The page is clipped independently from the fixed tab strip and status line.
            const float viewportBottom = ContentViewportBottom();
            D2D1_MATRIX_3X2_F originalTransform{};
            rt->GetTransform(&originalTransform);
            rt->PushAxisAlignedClip(RF(0, 47.f, kPanelW, std::max(1.f, viewportBottom - 47.f)), D2D1_ANTIALIAS_MODE_ALIASED);
            D2D1_MATRIX_3X2_F contentTransform = originalTransform;
            contentTransform._32 += SnapPx(ContentTransitionOffset() - panelScroll);
            rt->SetTransform(&contentTransform);
            drawOpacity = ContentTransitionOpacity();
            switch (tab)
            {
            case 0:
                if (evView == 1)
                    PaintEventDay();
                else if (evView == 2)
                    PaintEventForm();
                else
                    PaintCalendar();
                break;
            case 1:
                PaintStopwatch();
                break;
            case 2:
                PaintTimer();
                break;
            case 3:
                PaintAlarm();
                break;
            case TAB_NOTES:
                PaintNotes();
                break;
            case TAB_TODO:
                PaintTodo();
                break;
            default:
                if (settingsSub == 1)
                    PaintCalSettings();
                else if (settingsSub == 2)
                    PaintNotifSettings();
                else if (settingsSub == 3)
                    PaintGeneralSettings();
                else
                    PaintSettings();
                break;
            }
            rt->SetTransform(&originalTransform);
            rt->PopAxisAlignedClip();
            drawOpacity = 1.f;

            const float maxScroll = PanelScrollMax();
            if (maxScroll > 0.5f)
            { // quiet scroll thumb
                const float trackTop = 54.f, trackH = std::max(12.f, viewportBottom - 6.f - trackTop);
                const float thumbH = std::min(trackH, std::max(24.f, trackH * ((viewportBottom - 48.f) / (ContentBottomEstimate() - 48.f))));
                const float thumbY = trackTop + (trackH - thumbH) * (panelScroll / maxScroll);
                RoundFill(RF(kPanelW - 6.f, trackTop, 2.f, trackH), 1.f, pal.border);
                RoundFill(RF(kPanelW - 6.f, thumbY, 2.f, thumbH), 1.f, pal.sub);
            }
            if (!statusMsg.empty() && tab != 0)
                Text(statusMsg, RF(16, panelH - 26, kPanelW - 32, 18), 11.5f, 400, Fade(pal.sub, StatusOpacity()), 1, 1);
            ApplyEdits();
        }

        void PaintTabs()
        {
            const float sc = TabScrollNow();
            rt->PushAxisAlignedClip(RF(0, 0, TabBarW(), kTabH), D2D1_ANTIALIAS_MODE_ALIASED);
            for (int n = 0; n < kTabs; ++n)
            {
                const int i = kTabOrder[n];
                if (!TabVisible(i))
                    continue;
                D2D1_RECT_F r = RF(tabX[i] - sc + 3, 5, tabW[i] - 6, 34);
                const bool sel = tab == i;
                const float hov = HoverAmount(ID_TAB, i);
                if (!sel && hov > 0.001f)
                    RoundFill(r, 6.f, Fade(pal.cardHover, hov));
                Text(kTabNames[i], r, 12.5f, sel ? 600 : 400, sel ? pal.accent : pal.text, 1, 1);
                D2D1_RECT_F h = r; // only the visible part of a partly scrolled tab is clickable
                h.left = std::max(h.left, 0.f);
                h.right = std::min(h.right, TabBarW());
                if (h.right > h.left)
                    AddHit(h, ID_TAB, i);
            }
            RoundFill(RF(indXA.Value(kTabAnimMs, false) - sc, 40, indWA.Value(kTabAnimMs, false), 3), 1.5f, pal.accent);
            rt->PopAxisAlignedClip();
            if (stackMode) // fold the panel away so the notifications above get its room
                FlatIcon(RF(kPanelW - 36.f, 6, 30, 34), ID_STACK_TOGGLE, 0, L"\uE70D", 12.f);
            Line(0, 46.5f, kPanelW, 46.5f, pal.border, 1.f);
        }

        // ---- calendar --------------------------------------------------------------------------
        // Month view: continuous weeks. Row r (0 = the week holding the 1st of the committed month) is drawn relative
        // to the clipped grid top, so the grid moves one week at a time and the next month continues below.
        void PaintCalRows(float offset, const SYSTEMTIME &now, float clipTop, float clipBottom)
        {
            const int fdow = FirstDayOfWeekSun(), weekRule = FirstWeekRule();
            const long long base = CalBaseDays(calYear, calMonth);
            const int r0 = (int)std::floor(offset / kCalRow) - 1;
            EnsureOcc(base + 7LL * r0, base + 7LL * (r0 + 10));
            for (int r = r0; r <= r0 + 9; ++r)
            {
                const float cy = clipTop + 2.f + (float)r * kCalRow + 22.f - offset;
                if (cy < clipTop - 22.f || cy > clipBottom + 22.f)
                    continue; // outside the visible window
                const long long rowStart = base + 7LL * r;
                int y0, m0, d0;
                td::CivilFromDays(rowStart, y0, m0, d0);
                if (y0 < 1601 || y0 > 9998)
                    continue;
                if (td::g_set.showWeeks.load())
                    Text(std::to_wstring(td::WeekNumberOfRow(rowStart, fdow, weekRule)), RF(kCalWeekX, cy - 18, kCalWeekW, 36), 12.f, 400,
                         Fade(pal.accent, 0.8f), 1, 1);
                for (int c = 0; c < 7; ++c)
                {
                    int y, m, d;
                    td::CivilFromDays(rowStart + c, y, m, d);
                    const bool inMonth = (y == calYear && m == calMonth);
                    const float cx = CalGridX() + (float)c * CalCell() + CalCell() / 2;
                    const int code = y * 10000 + m * 100 + d;
                    const bool isToday = (y == now.wYear && m == now.wMonth && d == now.wDay);
                    const bool isSel = (y == calSelY && m == calSelM && d == calSelD);
                    const float hov = HoverAmount(ID_CAL_CELL, code);
                    Col fg = inMonth ? pal.text : Fade(pal.sub, 0.55f);
                    if (isToday)
                    {
                        Circle(cx, cy, 18.f, pal.accent);
                        fg = pal.onAccent;
                    }
                    else if (hov > 0.001f)
                        Circle(cx, cy, 18.f, Fade(pal.cardHover, hov));
                    if (isSel && !isToday)
                        CircleStroke(cx, cy, 17.f, pal.accent, 2.f);
                    DayRing(rowStart + c, cx, cy);
                    if (hoverId == ID_CAL_CELL && hoverParam == code)
                    {
                        hoverCx = cx;
                        hoverCy = cy;
                        hoverCellSeen = true;
                    }
                    Text(std::to_wstring(d), RF(cx - CalCell() / 2, cy - 18, CalCell(), 36), 13.5f, isToday ? 600 : 400, fg, 1, 1);
                    if (cy > clipTop && cy < clipBottom)
                        AddHit(RF(cx - CalCell() / 2, cy - 22, CalCell(), 44), ID_CAL_CELL, code);
                }
            }
        }

        // One page of the year / decade views, drawn `shift` px below its resting place so pages can slide.
        // view 1: the months of `year`; view 2: the 12 years starting at ybase - 1.
        void PaintCalPage(int view, int year, int month, int ybase, float shift, const SYSTEMTIME &now,
                          float clipTop, float clipBottom)
        {
            (void)month; // the month view is painted by PaintCalRows; this draws the 4 x 3 year / decade pages
            // 4 x 3 grid: 79-wide cells with 8 gaps fill the 340 content width exactly.
            for (int i = 0; i < 12; ++i)
            {
                const int c = i % 4, r = i / 4;
                D2D1_RECT_F cell = RF(16.f + c * 87, clipTop + 4.f + r * 84 + shift, 79, 76);
                if (cell.bottom < clipTop || cell.top > clipBottom)
                    continue;
                std::wstring label;
                bool cur, dim = false;
                int param;
                if (view == 1)
                {
                    SYSTEMTIME st{};
                    st.wYear = (WORD)year;
                    st.wMonth = (WORD)(i + 1);
                    st.wDay = 1;
                    label = DateStr(st, L"MMM");
                    cur = (year == now.wYear && i + 1 == now.wMonth);
                    param = i + 1;
                }
                else
                {
                    param = ybase - 1 + i;
                    label = std::to_wstring(param);
                    cur = (param == now.wYear);
                    dim = (param < ybase || param > ybase + 9);
                }
                const float hov = HoverAmount(ID_CAL_CELL, param);
                RoundFill(cell, 8.f, cur ? pal.accent : Mix(pal.card, pal.cardHover, hov));
                if (!cur)
                    RoundStroke(cell, 8.f, pal.border, 1.f);
                Text(label, cell, 14.f, 600, cur ? pal.onAccent : (dim ? pal.sub : pal.text), 1, 1);
                const float mid = (cell.top + cell.bottom) * 0.5f;
                if (mid > clipTop && mid < clipBottom)
                    AddHit(cell, ID_CAL_CELL, param);
            }
        }

        // Sync button: the arrows turn while the worker syncs (or for at least one turn after a press). Whole turns only, eased,
        // so the icon always comes to rest upright. Returns the angle in degrees.
        ULONGLONG syncSpinStart = 0, syncSpinMin = 0, syncStopCycle = 0;
        bool syncSpinning = false;
        float SyncSpinAngle()
        {
            const ULONGLONG now = MonoMs();
            const bool want = cal::g_syncing.load() || now < syncSpinMin;
            if (!syncSpinning)
            {
                if (!want)
                    return 0.f;
                syncSpinning = true;
                syncSpinStart = now;
                syncStopCycle = ~0ULL;
            }
            const ULONGLONG cyc = (now - syncSpinStart) / 900;
            if (want)
                syncStopCycle = ~0ULL;
            else if (syncStopCycle == ~0ULL)
                syncStopCycle = cyc + 1; // finish the turn that is under way
            if (!want && cyc >= syncStopCycle)
            {
                syncSpinning = false;
                return 0.f;
            }
            StartFrames(hwnd, TIMER_SYNC_SPIN);
            return 360.f * EaseInOutCubic((float)((now - syncSpinStart) % 900) / 900.f);
        }

        void PaintCalendar()
        {
            SYSTEMTIME now{}, utc{};
            GetLocalTime(&now);
            GetSystemTime(&utc);
            const CalLayout cl = CalLay();
            hoverCellSeen = false;
            const bool gSync = cal::HasAccounts() && (cal::ProviderShown(cal::kModeGoogle) || cal::ProviderShown(cal::kModeCaldav) || cal::ProviderShown(cal::kModeOutlook));
            // Date row: the date on the left, then (Google mode) the sync button and the new-event "+" flush with the right margin.
            Text(FitText(DateStr(now, L"dddd, MMMM d"), 20.f, 600, gSync ? 270.f : 300.f), RF(16, cl.date, gSync ? 276.f : 306.f, 32), 20.f, 600, pal.text, 0, 1);
            FlatIcon(RF(322, cl.date - 1.f, 34, 34), ID_CAL_NEW, 0, L"\uE710");
            if (gSync)
            { // manual sync, Google mode only: a quiet round button
                const float cx = 306.f, cy = cl.date + 16.f, d = 28.f, hov = HoverAmount(ID_CAL_SYNC);
                const D2D1_RECT_F sb = RF(cx - d / 2, cy - d / 2, d, d);
                Circle(cx, cy, d / 2, Mix(pal.card, pal.cardHover, hov));
                CircleStroke(cx, cy, d / 2 - 0.5f, Mix(pal.border, pal.accent, 0.45f * hov), 1.f);
                const float ang = SyncSpinAngle() * 3.14159265f / 180.f, cs = std::cos(ang), sn = std::sin(ang);
                D2D1_MATRIX_3X2_F m0{}, m = {};
                rt->GetTransform(&m0);
                const float tx = cx - cx * cs + cy * sn, ty = cy - cx * sn - cy * cs; // rotation about the button centre, then the page transform
                m._11 = cs * m0._11 + sn * m0._21;
                m._12 = cs * m0._12 + sn * m0._22;
                m._21 = -sn * m0._11 + cs * m0._21;
                m._22 = -sn * m0._12 + cs * m0._22;
                m._31 = tx * m0._11 + ty * m0._21 + m0._31;
                m._32 = tx * m0._12 + ty * m0._22 + m0._32;
                rt->SetTransform(&m);
                Text(L"\uE895", sb, 13.f, 400, Mix(pal.text, pal.accent, 0.5f * hov), 1, 1, true);
                rt->SetTransform(&m0);
                AddHit(sb, ID_CAL_SYNC);
            }
            if (td::g_set.showSeconds.load())
                Text(td::FmtTimeSec(now), RF(16, cl.sec, 340, 36), 26.f, 600, pal.text, 0, 1); // like the Windows 11 flyout; OnTick repaints it every second

            // Same hierarchy as the Windows 11 flyout: date, additional clocks, then the month calendar.
            for (size_t i = 0; i < additionalClocks.size(); ++i)
            {
                const float y = cl.clk + (float)i * kCalClockRowH;
                const std::wstring value = FormatAdditionalClock(additionalClocks[i], utc, now);
                TextRaw(FitText(additionalClocks[i].label, 12.5f, 400, 136.f),
                        RF(16.f, y, 136.f, kCalClockRowH), 12.5f, 400, pal.text, 0, 1);
                Text(FitText(value, 12.5f, 400, 200.f),
                     RF(156.f, y, 200.f, kCalClockRowH), 12.5f, 400, pal.text, 2, 1);
            }

            std::wstring title;
            if (calView == 0)
            {
                SYSTEMTIME st{};
                st.wYear = (WORD)calYear;
                st.wMonth = (WORD)calMonth;
                st.wDay = 1;
                title = DateStr(st, L"MMMM yyyy");
            }
            else if (calView == 1)
                title = std::to_wstring(calYear);
            else
                title = std::to_wstring(yearBase) + L" \u2013 " + std::to_wstring(yearBase + 9);
            D2D1_RECT_F hdr = RF(10, cl.hdr, 230, 34);
            const float hh = HoverAmount(ID_CAL_HDR);
            if (hh > 0.001f)
                RoundFill(hdr, 6.f, Fade(pal.cardHover, hh));
            Text(title, Inset(hdr, 8, 0), 15.f, 600, pal.text, 0, 1);
            AddHit(hdr, ID_CAL_HDR);
            { // "today": a small target left of the month arrows
                const D2D1_RECT_F tr = RF(250, cl.hdr, 34, 34);
                const float th = HoverAmount(ID_CAL_TODAY), tx = 267.f, ty = cl.hdr + 17.f;
                if (th > 0.001f)
                    RoundFill(tr, 6.f, Fade(pal.cardHover, th));
                CircleStroke(tx, ty, 5.5f, pal.text, 1.3f);
                Circle(tx, ty, 1.8f, pal.text);
                Line(tx, ty - 9.f, tx, ty - 6.f, pal.text, 1.3f);
                Line(tx, ty + 6.f, tx, ty + 9.f, pal.text, 1.3f);
                Line(tx - 9.f, ty, tx - 6.f, ty, pal.text, 1.3f);
                Line(tx + 6.f, ty, tx + 9.f, ty, pal.text, 1.3f);
                AddHit(tr, ID_CAL_TODAY);
            }
            FlatIcon(RF(286, cl.hdr, 34, 34), ID_CAL_PREV, 0, L"\uE70E");
            FlatIcon(RF(322, cl.hdr, 34, 34), ID_CAL_NEXT, 0, L"\uE70D");

            if (calView == 0)
            {
                const int fdow = FirstDayOfWeekSun();
                for (int c = 0; c < 7; ++c)
                {
                    std::wstring n = WeekdayName((fdow + c) % 7, L"ddd");
                    if (n.size() > 2)
                        n.resize(2);
                    Text(n, RF(CalGridX() + c * CalCell(), cl.wd, CalCell(), 22), 12.f, 400, Fade(pal.accent, 0.8f), 1, 1);
                }
                if (td::g_set.showWeeks.load())
                    Text(L"Wk", RF(kCalWeekX, cl.wd, kCalWeekW, 22), 12.f, 400, Fade(pal.accent, 0.8f), 1, 1);
            }

            // Pages above / below the committed one slide through a clipped window, like the Windows calendar.
            const float H = CalGridH();
            const float clipTop = calView == 0 ? cl.grid : cl.wd + 14.f; // (the year and decade pages have no weekday row)
            const float clipBottom = clipTop + H + (calView == 0 ? 2.f : 8.f);
            const float off = SnapPx(calSm.pos);
            rt->PushAxisAlignedClip(RF(0, clipTop, kPanelW, clipBottom - clipTop), D2D1_ANTIALIAS_MODE_ALIASED);
            if (calView == 0)
                PaintCalRows(off, now, clipTop, clipBottom);
            for (int k = -1; k <= 1 && calView != 0; ++k)
            {
                int y = calYear, m = calMonth, yb = yearBase;
                if (calView == 1)
                {
                    y += k;
                    if (y < 1601 || y > 9998)
                        continue;
                }
                else
                {
                    yb += k * 10;
                    if (yb < 1600 || yb > 9990)
                        continue;
                }
                PaintCalPage(calView, y, m, yb, (float)k * H - off, now, clipTop, clipBottom);
            }
            rt->PopAxisAlignedClip();
            PaintHoverCard();
        }

        void CalClick(int id, int param)
        {
            SYSTEMTIME now;
            GetLocalTime(&now);
            if (id == ID_CAL_HDR)
            {
                CalResetSlide();
                if (calView == 0)
                    calView = 1;
                else if (calView == 1)
                {
                    calView = 2;
                    yearBase = calYear / 10 * 10;
                }
                else
                    calView = 0;
            }
            else if (id == ID_CAL_PREV || id == ID_CAL_NEXT)
            {
                const int dir = id == ID_CAL_NEXT ? 1 : -1;
                if (CalStepAllowed(dir))
                    CalSlide(dir); // slides one page; the month / year / decade commits mid-way
                return;
            }
            else if (id == ID_CAL_CELL)
            {
                if (calView != 0)
                    CalResetSlide();
                if (calView == 0)
                {
                    calSelY = param / 10000;
                    calSm.Jump(0.f);
                    calSelM = (param / 100) % 100;
                    calSelD = param % 100;
                    calYear = calSelY;
                    calMonth = calSelM;
                    // Double-click (same place, within the system double-click time) opens the event editor for the date of the first click.
                    POINT pt{};
                    GetCursorPos(&pt);
                    const ULONGLONG nowTick = MonoMs();
                    if (lastClkDay && nowTick - lastClkTick <= (ULONGLONG)GetDoubleClickTime() &&
                        std::abs(pt.x - lastClkPt.x) <= GetSystemMetrics(SM_CXDOUBLECLK) && std::abs(pt.y - lastClkPt.y) <= GetSystemMetrics(SM_CYDOUBLECLK))
                    {
                        const long long d = lastClkDay;
                        lastClkDay = 0;
                        OpenDayEditor(d);
                        return;
                    }
                    lastClkDay = td::DaysFromCivil(calSelY, calSelM, calSelD);
                    lastClkTick = nowTick;
                    lastClkPt = pt;
                }
                else if (calView == 1)
                {
                    calMonth = param;
                    calView = 0;
                }
                else
                {
                    calYear = param;
                    calView = 1;
                }
            }
            else if (id == ID_CAL_SYNC)
            {
                if (!cal::HasAccounts())
                {
                    SetStatus(L"Connect a cloud calendar account first.");
                    return;
                }
                cal::SyncNow();
                syncSpinMin = MonoMs() + 900; // at least one full turn, so a quick sync still gives feedback
                SyncSpinAngle();
                return;
            }
            else if (id == ID_CAL_NEW)
            { // a new event on the selected date
                const long long d = td::DaysFromCivil(calSelY, calSelM, calSelD);
                evDay = d;
                cal::QueryOccurrences(d, d + 1, dayOccs);
                evView = 1;
                evDelArmedUntil = 0;
                NewEventForm(d, true); // (reports itself when no calendar can take events: the day list is then shown)
                if (evView == 1)
                    EvTransition();
                return;
            }
            else if (id == ID_CAL_TODAY)
            {
                CalResetSlide();
                calView = 0;
                calYear = now.wYear;
                calMonth = now.wMonth;
                calSelY = now.wYear;
                calSelM = now.wMonth;
                calSelD = now.wDay;
            }
            Invalidate(); // in-place update: no page slide/fade for every date click
        }

        // ======================= calendar events (rings, hover card, day list, event form) =======================
        unsigned occVer = 0;
        long long occLo = 0, occHi = 0;
        std::vector<cal::OccView> occ;
        std::map<long long, std::vector<int>> occDay;
        int evView = 0; // 0 = calendar, 1 = events of a day, 2 = event form
        long long evDay = 0;
        std::vector<cal::OccView> dayOccs;
        std::wstring evCalId, evId, evCalName, evErr;
        std::vector<cal::Calendar> evChoices;
        int evChoice = 0, evColor = -1, evProvider = cal::kModeLocal;
        std::wstring evAccount;
        bool evAllDay = false, evReadOnly = false, evRecurring = false, evFromList = false;
        long long evOccS = 0, evPrevWall = 0;
        // Repeat (local mode): evRepeat is what the selector shows (0 none, 1 daily, 2 weekly, 3 monthly, 4 yearly, 5 a custom rule that is kept);
        // evRepeatSeries what the event had when it was opened; evScope 0 = the whole series, 1 = only the opened occurrence.
        int evRepeat = 0, evRepeatSeries = 0, evRepeatAll = 0, evScope = 0;
        bool evRepeatCustom = false, evRepeatTouched = false;
        static const wchar_t *RepeatName(int k)
        {
            static const wchar_t *n[] = {L"None", L"Daily", L"Weekly", L"Monthly", L"Yearly", L"Custom"};
            return n[k < 0 ? 0 : k > 5 ? 5 : k];
        }
        bool EvLocal() const { return evProvider == cal::kModeLocal; }
        ULONGLONG evDelArmedUntil = 0, evErrUntil = 0;
        long long lastClkDay = 0;
        ULONGLONG lastClkTick = 0;
        POINT lastClkPt{};
        int hoverCardCode = 0;
        ULONGLONG hoverCardSince = 0;
        float hoverCx = 0.f, hoverCy = 0.f;
        bool hoverCellSeen = false;

        void RearmRepaint(int ms) { SetTimer(hwnd, TIMER_CAL_REARM, (UINT)ms, nullptr); } // repaint once an armed button has expired

        void EnsureOcc(long long lo, long long hi)
        {
            const unsigned v = cal::g_version.load();
            if (v == occVer && lo >= occLo && hi <= occHi)
                return;
            occLo = lo - 40;
            occHi = hi + 40;
            occVer = v;
            cal::QueryOccurrences(occLo, occHi, occ);
            occDay.clear();
            for (size_t i = 0; i < occ.size(); ++i)
                for (long long d = std::max(occ[i].d0, occLo); d <= occ[i].d1 && d < occHi && d < occ[i].d0 + 400; ++d)
                    occDay[d].push_back((int)i);
            cal::RequestRange(lo, hi);
        }

        // Thin hollow ring around a date: one coloured segment per event (a single event is a full circle).
        void EventRing(float cx, float cy, float r, const std::vector<int> &cols, float w)
        {
            const int n = (int)cols.size();
            if (n == 0)
                return;
            if (n == 1)
            {
                CircleStroke(cx, cy, r, Hex((unsigned)cols[0]), w);
                return;
            }
            std::vector<ID2D1PathGeometry *> &geo = g_ringGeo[n * 1000 + (int)(r * 10.f)];
            if (geo.empty() && g_d2d)
            {
                const float PI = 3.14159265f, seg = 2.f * PI / (float)n, gap = n <= 8 ? 0.17f : 0.07f;
                for (int i = 0; i < n; ++i)
                {
                    const float a0 = -PI / 2.f + (float)i * seg + gap / 2.f, a1 = a0 + seg - gap;
                    ID2D1PathGeometry *g = nullptr;
                    if (FAILED(g_d2d->CreatePathGeometry(&g)) || !g)
                        g = nullptr;
                    ID2D1GeometrySink *sk = nullptr;
                    if (g && SUCCEEDED(g->Open(&sk)) && sk)
                    {
                        sk->BeginFigure(D2D1_POINT_2F{r * std::cos(a0), r * std::sin(a0)}, D2D1_FIGURE_BEGIN_HOLLOW);
                        D2D1_ARC_SEGMENT arc{D2D1_POINT_2F{r * std::cos(a1), r * std::sin(a1)}, D2D1_SIZE_F{r, r}, 0.f,
                                             D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL};
                        sk->AddArc(&arc);
                        sk->EndFigure(D2D1_FIGURE_END_OPEN);
                        sk->Close();
                        sk->Release();
                    }
                    else if (g)
                    {
                        g->Release();
                        g = nullptr;
                    }
                    geo.push_back(g); // (a null entry is simply skipped when drawing)
                }
            }
            D2D1_MATRIX_3X2_F m0{}, m;
            rt->GetTransform(&m0);
            m = m0;
            m._31 += cx * m0._11 + cy * m0._21; // translate to the date, through the page transform
            m._32 += cx * m0._12 + cy * m0._22;
            rt->SetTransform(&m);
            for (int i = 0; i < n && i < (int)geo.size(); ++i)
                if (geo[(size_t)i])
                {
                    Color(Hex((unsigned)cols[(size_t)i]));
                    rt->DrawGeometry(geo[(size_t)i], br, w, nullptr);
                }
            rt->SetTransform(&m0);
        }
        void DayRing(long long day, float cx, float cy)
        {
            auto it = occDay.find(day);
            if (it == occDay.end())
                return;
            std::vector<int> cols;
            for (int idx : it->second)
            {
                if (cols.size() >= 16)
                    break;
                cols.push_back(occ[(size_t)idx].color);
            }
            EventRing(cx, cy, 20.f, cols, 1.6f);
        }

        static SYSTEMTIME StOfDay(long long day)
        {
            int y, m, d;
            td::CivilFromDays(day, y, m, d);
            SYSTEMTIME st{};
            st.wYear = (WORD)y;
            st.wMonth = (WORD)m;
            st.wDay = (WORD)d;
            return st;
        }
        static std::wstring TimeLabel(const cal::OccView &o, long long day)
        {
            if (o.allDay)
                return i18n::Tr(L"All day");
            const long long ws = cal::UtcToWall(L"*", o.s), we = cal::UtcToWall(L"*", std::max(o.e, o.s));
            auto hm = [](long long w)
            {
                const long long m = (w - cal::FloorDiv(w, cal::kDayMs) * cal::kDayMs) / 60000;
                return td::FmtTimeOfDay((int)(m / 60), (int)(m % 60));
            };
            const long long sd = cal::FloorDiv(ws, cal::kDayMs), ed = cal::FloorDiv(we, cal::kDayMs);
            if (sd == ed)
                return hm(ws) + L" \u2013 " + hm(we);
            if (day == sd)
                return hm(ws) + L" \u2192";
            if (day == ed)
                return L"\u2192 " + hm(we);
            return i18n::Tr(L"All day");
        }

        // The floating card of a date with events: up to five, then "+N more".
        void PaintHoverCard()
        {
            if (calView != 0 || evView != 0 || hoverId != ID_CAL_CELL || hoverParam == 0)
            {
                hoverCardCode = 0;
                return;
            }
            if (hoverParam != hoverCardCode)
            {
                hoverCardCode = hoverParam;
                hoverCardSince = MonoMs();
                SetTimer(hwnd, TIMER_CAL_HOVER, 250, nullptr); // a little over the 220 ms below, so the tick never lands early
            }
            if (MonoMs() - hoverCardSince < 220 || calSm.Active() || !hoverCellSeen)
                return;
            const long long day = td::DaysFromCivil(hoverCardCode / 10000, (hoverCardCode / 100) % 100, hoverCardCode % 100);
            auto it = occDay.find(day);
            if (it == occDay.end() || it->second.empty())
                return;
            const int total = (int)it->second.size(), shown = std::min(5, total);
            const float w = 246.f, rowH = 24.f, h = 30.f + rowH * (float)shown + (total > shown ? 22.f : 6.f);
            float x = std::min(kPanelW - w - 8.f, std::max(8.f, hoverCx - w / 2.f));
            float y = hoverCy + 28.f;
            if (y + h > panelH - 10.f)
                y = hoverCy - 28.f - h;
            const D2D1_RECT_F card = RF(x, y, w, h);
            const Col solid = Hex(pal.dark ? 0x2C2C2C : 0xFBFBFB);
            RoundFill(RF(x + 1, y + 2, w, h), 9.f, Fade(Hex(0x000000), 0.18f)); // soft drop shadow
            RoundFill(card, 8.f, solid);
            RoundStroke(card, 8.f, pal.border, 1.f);
            Text(DateStr(StOfDay(day), L"ddd, MMM d"), RF(x + 12, y + 4, w - 24, 24), 12.f, 600, pal.sub, 0, 1);
            for (int k = 0; k < shown; ++k)
            {
                const cal::OccView &o = occ[(size_t)it->second[(size_t)k]];
                const float ry = y + 30.f + rowH * (float)k;
                RoundFill(RF(x + 12, ry + 4, 4, rowH - 8), 2.f, Hex((unsigned)o.color));
                const std::wstring tl = TimeLabel(o, day);
                const float tw = std::min(86.f, MeasureText(tl, 11.f, 400) + 4.f);
                const std::wstring ptag = cal::ProviderName(o.provider);
                const float ptw = MeasureText(ptag, 9.f, 400) + 4.f;
                TextRaw(FitText(o.title.empty() ? std::wstring(i18n::Tr(L"(No title)")) : o.title, 12.5f, 400, std::max(30.f, w - 40.f - tw - ptw - 14.f)), RF(x + 24, ry, std::max(30.f, w - 40.f - tw - ptw - 10.f), rowH), 12.5f, 400, pal.text, 0, 1);
                Text(ptag, RF(x + w - 12.f - tw - 4.f - ptw, ry, ptw, rowH), 9.f, 400, pal.sub, 2, 1);
                Text(tl, RF(x + w - 12.f - tw, ry, tw, rowH), 11.f, 400, pal.sub, 2, 1);
            }
            if (total > shown)
                Text(td::Fmt(L"+%d more", total - shown), RF(x + 24, y + 30.f + rowH * (float)shown, w - 36, 20), 11.5f, 600, pal.accent, 0, 1);
        }

        // ---- date / time text <-> values (the order of day, month and year follows the Windows regional settings)
        static int DateOrder()
        {
            int v = 0;
            if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IDATE | LOCALE_RETURN_NUMBER, (LPWSTR)&v, sizeof(v) / sizeof(WCHAR)) == 0)
                return 0;
            return v; // 0 = M/D/Y, 1 = D/M/Y, 2 = Y/M/D
        }
        static std::wstring FmtDay(long long day)
        {
            int y, m, d;
            td::CivilFromDays(day, y, m, d);
            const int o = DateOrder();
            return o == 2 ? td::Fmt(L"%04d/%02d/%02d", y, m, d) : o == 1 ? td::Fmt(L"%02d/%02d/%04d", d, m, y)
                                                                         : td::Fmt(L"%02d/%02d/%04d", m, d, y);
        }
        static bool ParseDay(const std::wstring &s, long long &day)
        {
            int g[3] = {}, len[3] = {}, n = 0;
            for (size_t i = 0; i < s.size() && n < 4;)
            {
                if (!iswdigit(s[i]))
                {
                    ++i;
                    continue;
                }
                int v = 0, l = 0;
                while (i < s.size() && iswdigit(s[i]) && l < 6)
                {
                    v = v * 10 + (s[i] - L'0');
                    ++i;
                    ++l;
                }
                if (n < 3)
                {
                    g[n] = v;
                    len[n] = l;
                }
                ++n;
            }
            if (n != 3)
                return false;
            int y, m, d;
            const int o = len[0] == 4 ? 2 : DateOrder();
            if (o == 2)
            {
                y = g[0];
                m = g[1];
                d = g[2];
            }
            else if (o == 1)
            {
                d = g[0];
                m = g[1];
                y = g[2];
            }
            else
            {
                m = g[0];
                d = g[1];
                y = g[2];
            }
            if (y < 100)
                y += 2000;
            if (y < 1601 || y > 9998 || m < 1 || m > 12 || d < 1 || d > 31)
                return false;
            static const int dim[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            if (d > dim[m - 1])
                return false;
            day = td::DaysFromCivil(y, m, d);
            int y2, m2, d2;
            td::CivilFromDays(day, y2, m2, d2);
            return m2 == m && d2 == d; // rejects 29 February of a common year
        }
        static std::wstring FmtTod(int minutes) { return td::FmtTimeOfDay(minutes / 60, minutes % 60); }
        static bool ParseTod(const std::wstring &s, int &minutes)
        {
            int g[2] = {-1, -1}, n = 0;
            // Recognise the active locale's am/pm designators ("AM"/"PM", "上午"/"下午", ...) as well as
            // the letters a/p. An empty designator never matches anything.
            const wchar_t *loc = i18n::LocaleName();
            const wchar_t *locName = loc ? loc : LOCALE_NAME_USER_DEFAULT;
            wchar_t amDs[32] = {}, pmDs[32] = {};
            GetLocaleInfoEx(locName, LOCALE_S1159, amDs, ARRAYSIZE(amDs));
            GetLocaleInfoEx(locName, LOCALE_S2359, pmDs, ARRAYSIZE(pmDs));
            bool pm = pmDs[0] && s.find(pmDs) != std::wstring::npos;
            bool am = amDs[0] && s.find(amDs) != std::wstring::npos;
            const bool designatorMatched = pm || am;
            for (size_t i = 0; i < s.size();)
            {
                if (iswdigit(s[i]))
                {
                    int v = 0, l = 0;
                    while (i < s.size() && iswdigit(s[i]) && l < 4)
                    {
                        v = v * 10 + (s[i] - L'0');
                        ++i;
                        ++l;
                    }
                    if (n < 2)
                        g[n] = v;
                    if (n == 0 && l >= 3) // "930" / "1430"
                    {
                        g[1] = g[0] % 100;
                        g[0] /= 100;
                        n = 1;
                    }
                    ++n;
                }
                else
                {
                    if (!designatorMatched)
                    {
                        const wchar_t c = (wchar_t)towlower(s[i]);
                        if (c == L'p')
                            pm = true;
                        if (c == L'a')
                            am = true;
                    }
                    ++i;
                }
            }
            if (n < 1 || g[0] < 0)
                return false;
            int h = g[0], m = g[1] < 0 ? 0 : g[1];
            if (pm && !am && h < 12)
                h += 12;
            if (am && !pm && h == 12)
                h = 0;
            if (h > 23 || m > 59)
                return false;
            minutes = h * 60 + m;
            return true;
        }
        bool ReadWhen(int dateSlot, int timeSlot, long long &wall, bool allDay)
        {
            long long day;
            if (!ParseDay(EditText(dateSlot), day))
                return false;
            int mins = 0;
            if (!allDay && !ParseTod(EditText(timeSlot), mins))
                return false;
            wall = day * cal::kDayMs + (long long)mins * 60000LL;
            return true;
        }
        void WriteWhen(int dateSlot, int timeSlot, long long wall)
        {
            const long long day = cal::FloorDiv(wall, cal::kDayMs);
            SetWindowTextW(edits[dateSlot], FmtDay(day).c_str());
            SetWindowTextW(edits[timeSlot], FmtTod((int)((wall - day * cal::kDayMs) / 60000)).c_str());
        }
        // Up / Down in a date or time box nudges it (a day, or a quarter of an hour).
        void NudgeWhen(int slot, int dir)
        {
            const bool isDate = slot == E_EV_SD || slot == E_EV_ED;
            const int ds = (slot == E_EV_SD || slot == E_EV_ST) ? E_EV_SD : E_EV_ED, ts = ds == E_EV_SD ? E_EV_ST : E_EV_ET;
            long long wall;
            if (!ReadWhen(ds, ts, wall, evAllDay))
                return;
            const long long day0 = cal::FloorDiv(wall, cal::kDayMs); // the day the box was on
            wall += isDate ? (long long)dir * cal::kDayMs : (long long)dir * 15 * 60000LL;
            if (!evAllDay && !isDate) // a time nudge stays within that day (00:00 .. 23:59)
                wall = std::min(std::max(wall, day0 * cal::kDayMs), day0 * cal::kDayMs + cal::kDayMs - 60000LL);
            WriteWhen(ds, ts, wall);
            if (ds == E_EV_SD)
                OnStartEdited();
            Invalidate();
        }
        // Changing the start moves the end with it (like Google Calendar), so the length stays the same.
        void OnStartEdited()
        {
            long long ns, ne;
            if (!ReadWhen(E_EV_SD, E_EV_ST, ns, evAllDay))
                return;
            if (evPrevWall && ReadWhen(E_EV_ED, E_EV_ET, ne, evAllDay))
                WriteWhen(E_EV_ED, E_EV_ET, ne + (ns - evPrevWall));
            evPrevWall = ns;
        }
        void NormalizeWhen(int slot)
        {
            const bool isDate = slot == E_EV_SD || slot == E_EV_ED;
            if (isDate)
            {
                long long d;
                if (ParseDay(EditText(slot), d))
                    SetWindowTextW(edits[slot], FmtDay(d).c_str());
            }
            else
            {
                int m;
                if (ParseTod(EditText(slot), m))
                    SetWindowTextW(edits[slot], FmtTod(m).c_str());
            }
            if (slot == E_EV_SD || slot == E_EV_ST)
                OnStartEdited();
        }
        void EvError(const std::wstring &m)
        {
            evErr = m;
            evErrUntil = MonoMs() + 5000;
            RearmRepaint(3700);
            Invalidate();
        }

        // ---- opening / closing the editor
        void EvTransition()
        {
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            StartContentTransition();
            ResizePanelToContent();
        }
        void OpenDayEditor(long long day)
        {
            tab = TAB_CAL;
            evDay = day;
            cal::QueryOccurrences(day, day + 1, dayOccs);
            evView = 1;
            evDelArmedUntil = 0;
            if (dayOccs.empty() && !cal::WritableCalendars().empty())
            {
                NewEventForm(day, false);
                return;
            }
            EvTransition();
        }
        void CloseEditor()
        {
            evView = 0;
            evDelArmedUntil = 0;
            for (int s : {E_EV_TITLE, E_EV_SD, E_EV_ST, E_EV_ED, E_EV_ET, E_EV_LOC, E_EV_DESC})
                if (edits[s] && GetFocus() == edits[s])
                    SetFocus(hwnd);
            EvTransition();
        }
        void SetEvEditsReadOnly(bool ro)
        {
            for (int s : {E_EV_TITLE, E_EV_SD, E_EV_ST, E_EV_ED, E_EV_ET, E_EV_LOC, E_EV_DESC})
                SendMessageW(edits[s], EM_SETREADONLY, ro ? TRUE : FALSE, 0);
        }
        void NewEventForm(long long day, bool fromList)
        {
            evChoices = cal::WritableCalendars();
            if (evChoices.empty())
            {
                if (fromList)
                    EvError(L"No calendar can receive new events.");
                return;
            }
            std::wstring want;
            {
                std::lock_guard<std::recursive_mutex> l(cal::g_mu);
                want = cal::DefaultDestination(cal::g_local);
            }
            evChoice = 0;
            for (size_t i = 0; i < evChoices.size(); ++i)
                if ((evChoices[i].id == want && evChoices[i].provider == cal::kModeLocal) ||
                    (want.empty() && evChoices[i].primary))
                    evChoice = (int)i;
            evId.clear();
            evCalId = evChoices[(size_t)evChoice].id;
            evCalName = evChoices[(size_t)evChoice].name;
            evProvider = evChoices[(size_t)evChoice].provider;
            evAccount = evChoices[(size_t)evChoice].acct;
            evAllDay = false;
            evReadOnly = false;
            evRecurring = false;
            evColor = -1;
            evOccS = 0;
            evScope = evRepeatAll = evRepeatSeries = 0;
            evRepeatCustom = evRepeatTouched = false;
            evRepeat = evChoices[(size_t)evChoice].repeatDefault; // the calendar's own default (Settings > Calendar settings)
            evFromList = fromList;
            SetEvEditsReadOnly(false);
            SetWindowTextW(edits[E_EV_TITLE], L"");
            SetWindowTextW(edits[E_EV_LOC], L"");
            SetWindowTextW(edits[E_EV_DESC], L"");
            SYSTEMTIME now{};
            GetLocalTime(&now);
            int startMin = ((int)now.wHour + 1) * 60; // the next full hour
            long long d = day;
            if (td::DaysFromCivil(now.wYear, now.wMonth, now.wDay) != day)
                startMin = 9 * 60;
            else if (startMin >= 24 * 60)
            {
                startMin = 23 * 60;
            }
            WriteWhen(E_EV_SD, E_EV_ST, d * cal::kDayMs + (long long)startMin * 60000LL);
            WriteWhen(E_EV_ED, E_EV_ET, d * cal::kDayMs + (long long)(startMin + 60) * 60000LL);
            evPrevWall = d * cal::kDayMs + (long long)startMin * 60000LL;
            evErr.clear();
            evDelArmedUntil = 0;
            evView = 2;
            pendingFocus = E_EV_TITLE;
            EvTransition();
        }
        void OpenEventForm(const cal::OccView &o)
        {
            cal::Event ev;
            cal::Calendar c;
            if (!cal::GetEvent(o.calId, o.evId, ev, &c, o.provider))
            {
                EvError(L"That event no longer exists.");
                return;
            }
            evId = ev.id;
            evCalId = ev.cal;
            evCalName = c.name;
            evProvider = o.provider;
            evAccount = o.acct;
            evChoices.clear();
            evAllDay = ev.allDay;
            evColor = ev.color;
            evRecurring = !ev.rrule.empty();
            evReadOnly = ev.readOnly || c.ReadOnly();
            evOccS = o.s;
            evScope = evRepeatAll = 0;
            evRepeatTouched = false;
            evRepeat = evRepeatSeries = cal::RepeatKindOf(ev.rrule);
            evRepeatCustom = evRepeat == 5;
            evFromList = true;
            SetEvEditsReadOnly(evReadOnly);
            SetWindowTextW(edits[E_EV_TITLE], ev.title.c_str());
            SetWindowTextW(edits[E_EV_LOC], ev.loc.c_str());
            SetWindowTextW(edits[E_EV_DESC], ToCrlf(ev.desc).c_str());
            if (o.allDay)
            {
                WriteWhen(E_EV_SD, E_EV_ST, o.s * cal::kDayMs);
                WriteWhen(E_EV_ED, E_EV_ET, std::max(o.s, o.e - 1) * cal::kDayMs);
                evPrevWall = o.s * cal::kDayMs;
            }
            else
            {
                const long long ws = cal::UtcToWall(L"*", o.s), we = cal::UtcToWall(L"*", std::max(o.e, o.s));
                WriteWhen(E_EV_SD, E_EV_ST, ws);
                WriteWhen(E_EV_ED, E_EV_ET, we);
                evPrevWall = ws;
            }
            evErr.clear();
            evDelArmedUntil = 0;
            evView = 2;
            EvTransition();
        }
        void SaveEventForm()
        {
            if (evReadOnly)
                return;
            cal::EventEdit ed;
            ed.provider = evProvider;
            ed.calId = evCalId;
            ed.evId = evId;
            ed.title = TrimTitle(EditText(E_EV_TITLE));
            ed.desc = FromCrlf(EditText(E_EV_DESC));
            ed.loc = TrimTitle(EditText(E_EV_LOC));
            ed.allDay = evAllDay;
            ed.color = evColor;
            long long ws, we;
            if (!ReadWhen(E_EV_SD, E_EV_ST, ws, evAllDay))
            {
                EvError(L"Check the start date and time.");
                return;
            }
            if (!ReadWhen(E_EV_ED, E_EV_ET, we, evAllDay))
            {
                EvError(L"Check the end date and time.");
                return;
            }
            if (evAllDay)
            {
                ed.s = cal::FloorDiv(ws, cal::kDayMs);
                ed.e = cal::FloorDiv(we, cal::kDayMs) + 1;
            }
            else
            {
                ed.s = cal::WallToUtc(L"*", ws);
                ed.e = cal::WallToUtc(L"*", we);
            }
            if (ed.e < ed.s || (evAllDay && ed.e <= ed.s))
            {
                EvError(L"The end must not be before the start.");
                return;
            }
            ed.occS = evOccS;
            ed.occOrig = evOccS;
            ed.occAllDay = evAllDay;
            if (EvLocal())
            {
                ed.thisOnly = evRecurring && evScope == 1;
                ed.repeat = (evId.empty() || ed.thisOnly || evRepeat != evRepeatSeries) ? std::min(evRepeat, 4) : -1; // -1: the repetition stays as it was
            }
            if (!evId.empty())
            { // the occurrence being edited: for an all-day series its first day
                cal::Event cur;
                if (cal::GetEvent(evCalId, evId, cur, nullptr, evProvider) && cur.allDay != evAllDay)
                    ed.occS = ed.s;
            }
            const std::wstring err = cal::SaveEventEdit(ed);
            if (!err.empty())
            {
                EvError(err);
                return;
            }
            evDay = evAllDay ? ed.s : cal::LocalDayOf(ed.s);
            const long long dayShown = evDay;
            calSelY = calSelM = calSelD = 0;
            int y, m, d;
            td::CivilFromDays(dayShown, y, m, d);
            calSelY = y;
            calSelM = m;
            calSelD = d;
            cal::QueryOccurrences(evDay, evDay + 1, dayOccs);
            evView = 1;
            evDelArmedUntil = 0;
            EvTransition();
        }
        void DeleteEventForm()
        {
            const ULONGLONG now = MonoMs();
            if (evId.empty() || evReadOnly)
                return;
            if (now < evDelArmedUntil)
            {
                const std::wstring err = cal::DeleteEventById(evCalId, evId, EvLocal() && evRecurring && evScope == 1, evOccS, evProvider);
                if (!err.empty())
                {
                    EvError(err);
                    return;
                }
                cal::QueryOccurrences(evDay, evDay + 1, dayOccs);
                evView = 1;
                evDelArmedUntil = 0;
                EvTransition();
                return;
            }
            evDelArmedUntil = now + 3000;
            RearmRepaint(3700);
        }
        static std::wstring TrimTitle(const std::wstring &s)
        {
            size_t a = 0, b = s.size();
            while (a < b && iswspace(s[a]))
                ++a;
            while (b > a && iswspace(s[b - 1]))
                --b;
            return s.substr(a, b - a);
        }
        static std::wstring FromCrlf(const std::wstring &s)
        {
            std::wstring r;
            r.reserve(s.size());
            for (size_t i = 0; i < s.size(); ++i)
                if (!(s[i] == L'\r' && i + 1 < s.size() && s[i + 1] == L'\n'))
                    r += s[i];
            return TrimTitle(r);
        }

        // ---- the events of one day (select, add)
        void PaintEventDay()
        {
            FlatIcon(RF(8, 50, 34, 34), ID_EV_BACK, 0, L"\uE72B", 14.f);
            Text(DateStr(StOfDay(evDay), L"dddd, MMMM d"), RF(46, 50, 270, 34), 17.f, 600, pal.text, 0, 1);
            const bool canAdd = !cal::WritableCalendars().empty();
            if (canAdd)
                FlatIcon(RF(322, 50, 34, 34), ID_EV_ADD, 0, L"\uE710", 14.f);
            float y = 94.f;
            if (!evErr.empty() && MonoMs() < evErrUntil)
                Text(evErr, RF(16, 82, 340, 16), 11.f, 400, pal.danger, 0, 1);
            if (dayOccs.empty())
            {
                Text(canAdd ? L"No events on this day. Press + to add one." : L"No events on this day.", RF(24, 150, kPanelW - 48, 40), 12.5f, 400, pal.sub, 1, 0, false, true);
                return;
            }
            for (size_t i = 0; i < dayOccs.size(); ++i)
            {
                const cal::OccView &o = dayOccs[i];
                const D2D1_RECT_F r = RF(16, y, 340, 52);
                RoundFill(r, 8.f, Mix(pal.card, pal.cardHover, HoverAmount(ID_EV_ROW, (int)i)));
                RoundStroke(r, 8.f, pal.border, 1.f);
                RoundFill(RF(24, y + 9, 4, 34), 2.f, Hex((unsigned)o.color));
                const float tw = o.recurring ? 250.f : 262.f; // room for the repeat mark
                TextRaw(FitText(o.title.empty() ? std::wstring(i18n::Tr(L"(No title)")) : o.title, 13.5f, 600, tw), RF(38, y + 6, tw + 8.f, 22), 13.5f, 600, pal.text, 0, 1);
                const std::wstring evSub = TimeLabel(o, evDay) + L"  \u00B7  " + o.calName + L"  \u00B7  " + i18n::Tr(cal::ProviderName(o.provider)) +
                                           (o.acct.empty() ? L"" : L"  \u00B7  " + o.acct);
                TextRaw(FitText(evSub, 11.5f, 400, tw), RF(38, y + 27, tw + 8.f, 20), 11.5f, 400, pal.sub, 0, 1);
                if (o.recurring)
                    Text(L"\uE8EE", RF(294, y, 24, 52), 10.f, 400, pal.sub, 1, 1, true);
                Text(o.readOnly ? L"\uE72E" : L"\uE76C", RF(318, y, 30, 52), 11.f, 400, pal.sub, 1, 1, true);
                AddHit(r, ID_EV_ROW, (int)i);
                y += 58.f;
            }
        }

        // ---- the event form
        void PaintEventForm()
        {
            FlatIcon(RF(8, 50, 34, 34), ID_EV_BACK, 0, L"\uE72B", 14.f);
            Text(evId.empty() ? L"New event" : evReadOnly ? L"Event"
                                                          : L"Edit event",
                 RF(46, 50, 140, 34), 17.f, 600, pal.text, 0, 1);
            if (!evErr.empty() && MonoMs() < evErrUntil)
                Text(evErr, RF(150, 50, 206, 34), 11.f, 400, pal.danger, 2, 1, false, true);
            else if (evReadOnly)
                Text(L"Read-only", RF(150, 50, 206, 34), 11.5f, 400, pal.sub, 2, 1);
            else if (evRecurring && EvLocal())
            { // which occurrences a change or a delete is for
                Chip(RF(166, 54, 90, 26), ID_EV_SCOPE, 1, L"This event", evScope == 1);
                Chip(RF(266, 54, 90, 26), ID_EV_SCOPE, 0, L"All events", evScope == 0);
            }
            else if (evRecurring)
                Text(L"Repeats \u00B7 edits change the whole series", RF(150, 50, 206, 34), 11.f, 400, pal.sub, 2, 1, false, true);
            UseEdit(E_EV_TITLE, RF(16, 90, 340, 38), 10, 7);
            Text(L"All day", RF(18, 134, 52, 26), 13.f, 400, pal.text, 0, 1);
            if (EvLocal())
            { // All day on the left, Repeat < Weekly > on the right
                if (!evReadOnly)
                    UiWindow::Toggle(76, 137, ID_EV_ALLDAY, evAllDay);
                else
                    Text(evAllDay ? L"Yes" : L"No", RF(72, 134, 50, 26), 12.5f, 400, pal.sub, 0, 1);
                Text(L"Repeat", RF(188, 134, 48, 26), 12.5f, 400, pal.sub, 0, 1);
                if (!evReadOnly)
                {
                    FlatIcon(RF(236, 134, 30, 26), ID_EV_REPEAT, 0, L"\uE76B", 12.f);
                    Text(RepeatName(evRepeat), RF(266, 134, 60, 26), 13.f, 600, pal.text, 1, 1);
                    FlatIcon(RF(326, 134, 30, 26), ID_EV_REPEAT, 1, L"\uE76C", 12.f);
                }
                else
                    Text(RepeatName(evRepeat), RF(266, 134, 90, 26), 12.5f, 400, pal.sub, 2, 1);
            }
            else if (!evReadOnly)
                UiWindow::Toggle(316, 137, ID_EV_ALLDAY, evAllDay);
            else
                Text(evAllDay ? L"Yes" : L"No", RF(256, 134, 100, 26), 12.5f, 400, pal.sub, 2, 1);
            Text(L"Start", RF(18, 166, 44, 34), 12.5f, 400, pal.sub, 0, 1);
            Text(L"End", RF(18, 206, 44, 34), 12.5f, 400, pal.sub, 0, 1);
            UseEdit(E_EV_SD, RF(64, 166, evAllDay ? 292.f : 168.f, 34), 8, 7);
            UseEdit(E_EV_ED, RF(64, 206, evAllDay ? 292.f : 168.f, 34), 8, 7);
            if (!evAllDay)
            {
                UseEdit(E_EV_ST, RF(240, 166, 116, 34), 8, 7);
                UseEdit(E_EV_ET, RF(240, 206, 116, 34), 8, 7);
            }
            // calendar
            Text(L"Calendar", RF(18, 246, 60, 30), 12.5f, 400, pal.sub, 0, 1);
            const bool pick = evId.empty() && evChoices.size() > 1;
            Circle(96, 261, 6.f, Hex((unsigned)(evChoice >= 0 && evChoice < (int)evChoices.size() ? evChoices[(size_t)evChoice].color : 0x3B82F6)));
            if (evId.empty() && evChoice >= 0 && evChoice < (int)evChoices.size())
                evCalName = evChoices[(size_t)evChoice].name;
            const std::wstring calShow = evCalName + L"  \u00B7  " + i18n::Tr(cal::ProviderName(evProvider)) +
                                          (evAccount.empty() ? L"" : L"  \u00B7  " + evAccount);
            TextRaw(FitText(calShow, 13.f, 600, pick ? 170.f : 240.f), RF(108, 246, pick ? 176.f : 246.f, 30), 13.f, 600, pal.text, 0, 1);
            if (pick)
            {
                FlatIcon(RF(290, 246, 32, 30), ID_EV_CAL, 0, L"\uE76B", 12.f);
                FlatIcon(RF(324, 246, 32, 30), ID_EV_CAL, 1, L"\uE76C", 12.f);
            }
            // colour
            Text(L"Colour", RF(18, 284, 60, 24), 12.5f, 400, pal.sub, 0, 1);
            for (int i = -1; i < 11; ++i)
            {
                const float cx = 84.f + (float)(i + 1) * 23.5f + 8.f, cy = 296.f;
                const int col = i < 0 ? -1 : cal::kPalette[i];
                const bool sel = evColor == col;
                if (i < 0)
                {
                    CircleStroke(cx, cy, 7.f, pal.sub, 1.5f); // the calendar's own colour
                    Line(cx - 4.5f, cy + 4.5f, cx + 4.5f, cy - 4.5f, pal.sub, 1.3f);
                }
                else
                    Circle(cx, cy, 7.5f, Hex((unsigned)col));
                if (sel)
                    CircleStroke(cx, cy, 10.f, pal.text, 1.6f);
                if (!evReadOnly)
                    AddHit(RF(cx - 11.f, cy - 12.f, 22.f, 24.f), ID_EV_COLOR, i + 1);
            }
            UseEdit(E_EV_LOC, RF(16, 316, 340, 34), 10, 7);
            Text(L"Description", RF(18, 354, 200, 14), 10.5f, 400, pal.sub, 0, 1);
            UseEdit(E_EV_DESC, RF(16, 370, 340, 56), 10, 6);
            editRect[E_EV_DESC].right -= 6.f; // room for the thin scroll indicator
            {
                const int total = (int)SendMessageW(edits[E_EV_DESC], EM_GETLINECOUNT, 0, 0);
                const int first = (int)SendMessageW(edits[E_EV_DESC], EM_GETFIRSTVISIBLELINE, 0, 0);
                const int vis = std::max(1, (int)(RH(editRect[E_EV_DESC]) / descLineH));
                if (total > vis)
                {
                    const float trackH = 56.f - 12.f, thumbH = std::max(14.f, trackH * (float)vis / (float)total);
                    const float f = Clamp01((float)first / (float)std::max(1, total - vis));
                    RoundFill(RF(16.f + 340.f - 7.f, 376.f + (trackH - thumbH) * f, 2.f, thumbH), 1.f, Fade(pal.sub, 0.8f));
                }
            }
            // buttons
            if (evReadOnly)
                Btn(RF(16, 436, 340, 38), ID_EV_CANCEL, 0, L"Close", 0, 13.5f);
            else if (evId.empty())
            {
                Btn(RF(16, 436, 166, 38), ID_EV_SAVE, 0, L"Save", 1, 13.5f);
                Btn(RF(190, 436, 166, 38), ID_EV_CANCEL, 0, L"Cancel", 0, 13.5f);
            }
            else
            {
                const bool armed = MonoMs() < evDelArmedUntil;
                Btn(RF(16, 436, 104, 38), ID_EV_SAVE, 0, L"Save", 1, 13.5f);
                Btn(RF(128, 436, 104, 38), ID_EV_CANCEL, 0, L"Cancel", 0, 13.5f);
                const bool wholeSeries = evRecurring && EvLocal() && evScope == 0;
                Btn(RF(240, 436, 116, 38), ID_EV_DELETE, 0, armed ? L"Confirm?" : (wholeSeries ? L"Delete all" : L"Delete"), armed ? 3 : 0, 13.5f);
            }
        }

        void EvClick(int id, int param)
        {
            switch (id)
            {
            case ID_EV_BACK:
            case ID_EV_CANCEL:
                if (evView == 2 && evFromList)
                {
                    cal::QueryOccurrences(evDay, evDay + 1, dayOccs);
                    evView = 1;
                    evDelArmedUntil = 0;
                    EvTransition();
                }
                else
                    CloseEditor();
                return;
            case ID_EV_ADD:
                NewEventForm(evDay, true);
                return;
            case ID_EV_ROW:
                if (param >= 0 && param < (int)dayOccs.size())
                    OpenEventForm(dayOccs[(size_t)param]);
                return;
            case ID_EV_SAVE:
                SaveEventForm();
                return;
            case ID_EV_DELETE:
                DeleteEventForm();
                break;
            case ID_EV_ALLDAY:
            {
                long long ws, we;
                const bool okS = ReadWhen(E_EV_SD, E_EV_ST, ws, evAllDay), okE = ReadWhen(E_EV_ED, E_EV_ET, we, evAllDay);
                evAllDay = !evAllDay;
                if (okS && okE)
                { // keep the dates; switching to a timed event gives it a one-hour slot at the start's time
                    const long long ds = cal::FloorDiv(ws, cal::kDayMs), de = cal::FloorDiv(we, cal::kDayMs);
                    if (!evAllDay)
                    {
                        const long long start = ds * cal::kDayMs + 9 * 3600000LL;
                        WriteWhen(E_EV_SD, E_EV_ST, start);
                        WriteWhen(E_EV_ED, E_EV_ET, de == ds ? start + 3600000LL : de * cal::kDayMs + 10 * 3600000LL);
                        evPrevWall = start;
                    }
                    else
                    {
                        WriteWhen(E_EV_SD, E_EV_ST, ds * cal::kDayMs);
                        WriteWhen(E_EV_ED, E_EV_ET, de * cal::kDayMs);
                        evPrevWall = ds * cal::kDayMs;
                    }
                }
                break;
            }
            case ID_EV_COLOR:
                evColor = param == 0 ? -1 : cal::kPalette[param - 1];
                break;
            case ID_EV_REPEAT:
            {
                const int n = (evRepeatCustom && evScope == 0) ? 6 : 5; // "Custom" only while the event has such a rule
                evRepeat = (evRepeat + (param ? 1 : -1) + n) % n;
                evRepeatTouched = true;
                break;
            }
            case ID_EV_SCOPE:
                if (param != evScope && evRecurring)
                { // "This event" starts from no repetition of its own; going back restores the series' choice
                    if (param == 1)
                    {
                        evRepeatAll = evRepeat;
                        evRepeat = 0;
                    }
                    else
                        evRepeat = evRepeatAll;
                    evScope = param;
                    evDelArmedUntil = 0;
                }
                break;
            case ID_EV_CAL:
                if (!evChoices.empty())
                {
                    evChoice = (evChoice + (param ? 1 : -1) + (int)evChoices.size()) % (int)evChoices.size();
                    evCalId = evChoices[(size_t)evChoice].id;
                    evCalName = evChoices[(size_t)evChoice].name;
                    evProvider = evChoices[(size_t)evChoice].provider;
                    evAccount = evChoices[(size_t)evChoice].acct;
                    if (evId.empty() && !evRepeatTouched)
                        evRepeat = evChoices[(size_t)evChoice].repeatDefault;
                }
                break;
            }
            Invalidate();
        }

        // ======================= Settings > Calendar settings =======================
        int settingsSub = 0; // 0 = Settings, 1 = Calendar settings
        std::vector<cal::Calendar> csList;
        std::vector<std::wstring> csLinks;
        std::wstring csOpen; // the calendar whose details are expanded
        int csOpenProvider = -1;
        int csProvider = cal::kModeGoogle; // provider shown in the cloud-account setup card
        bool csNewOpen = false, csHelpOpen = false;
        Anim helpA;            // Help card expand / collapse (same tween as the About card)
        float csHelpTop = 0.f; // y of the Help card (kept in step with PaintCalSettings)
        float calSetBottom = 1200.f;
        ULONGLONG csArmedUntil = 0;
        std::wstring csArmedKind, csArmedId, csRowMsg;

        static float WrapH(const std::wstring &s, float size, float width, int weight = 400)
        {
            if (s.empty())
                return 0.f;
            const wchar_t *shown = i18n::Tr(s.c_str());
            IDWriteTextFormat *f = GetFormat(size, weight, 0, 0, false, true);
            IDWriteTextLayout *tl = nullptr;
            if (!f || FAILED(g_dw->CreateTextLayout(shown, (UINT32)wcslen(shown), f, width, 2000.f, &tl)) || !tl)
                return size * 1.4f;
            DWRITE_TEXT_METRICS m{};
            tl->GetMetrics(&m);
            tl->Release();
            return std::ceil(m.height) + 2.f;
        }
        // A paragraph of wrapped text; returns its height.
        float Para(float y, const std::wstring &s, float size, Col c, float x = 16.f, float w = 340.f)
        {
            const float h = WrapH(s, size, w);
            Text(s, RF(x, y, w, h), size, 400, c, 0, 0, false, true);
            return h;
        }
        float LinkRow(float y, const wchar_t *label, const wchar_t *url, float x = 16.f, float w = 340.f)
        {
            const int idx = (int)csLinks.size();
            csLinks.push_back(url);
            const D2D1_RECT_F r = RF(x, y, w, 26);
            const float hov = HoverAmount(ID_CS_LINK, idx);
            if (hov > 0.001f)
                RoundFill(r, 6.f, Fade(pal.cardHover, hov));
            Text(L"\uE71B", RF(x + 6, y, 20, 26), 11.f, 400, pal.accent, 1, 1, true);
            Text(label, RF(x + 28, y, w - 34, 26), 12.5f, 600, pal.accent, 0, 1);
            AddHit(r, ID_CS_LINK, idx);
            return 28.f;
        }
        bool Armed(const wchar_t *kind, const std::wstring &id) const { return csArmedKind == kind && csArmedId == id && MonoMs() < csArmedUntil; }
        void Arm(const wchar_t *kind, const std::wstring &id)
        {
            csArmedKind = kind;
            csArmedId = id;
            csArmedUntil = MonoMs() + 3500;
            RearmRepaint(3700);
        }

        void UpdateCredCues()
        { // the boxes stay empty once saved: the cue text says that something is stored
            ApplyCueBanners();
        }
        // sub: 1 = Calendar settings, 2 = Notification settings, 3 = General settings
        void OpenCalSettings(int sub = 1)
        {
            settingsSub = sub;
            calSetBottom = panelH; // the previous sub-page's height must not size this one until it has been painted
            csOpen.clear();
            csOpenProvider = -1;
            csNewOpen = false;
            csRowMsg.clear();
            UpdateCredCues();
            NoteTransition();
        }
        // breadcrumb: Settings > <title>
        void SubHeader(const wchar_t *title)
        {
            const float tw = MeasureText(i18n::Tr(L"Settings"), 12.5f, 600);
            const D2D1_RECT_F r = RF(12, 52, tw + 16, 28);
            const float hov = HoverAmount(ID_CS_BACK);
            if (hov > 0.001f)
                RoundFill(r, 6.f, Fade(pal.cardHover, hov));
            Text(L"Settings", r, 12.5f, 600, pal.accent, 1, 1);
            AddHit(r, ID_CS_BACK);
            Text(L"\uE76C", RF(12 + tw + 14, 52, 18, 28), 9.f, 400, pal.sub, 1, 1, true);
            Text(title, RF(12 + tw + 34, 52, 240, 28), 14.f, 600, pal.text, 0, 1);
        }
        void CloseCalSettings()
        {
            settingsSub = 0;
            NoteTransition();
        }

        float HelpT() const { return helpA.Value(kAboutMs, false); } // already eased
        // Help text. Numbered steps (badge + wrapped text), the links under the step they belong to, a divider between
        // the two guides. draw = false only measures. Returns the height.
        float HelpBody(float by, bool draw)
        {
            const float x0 = 30.f, w0 = 312.f, tx = x0 + 28.f, tw = w0 - 28.f;
            float yy = by;
            int n = 0;
            auto section = [&](const wchar_t *t, bool first)
            {
                if (!first)
                {
                    if (draw)
                        Fill(RF(x0, yy + 4.f, w0, 1.f), pal.border);
                    yy += 18.f;
                }
                if (draw)
                    Text(t, RF(x0, yy, w0, 22), 13.5f, 600, pal.text, 0, 1);
                yy += 28.f;
                n = 0;
            };
            auto step = [&](const wchar_t *t, bool hasLink)
            {
                ++n;
                auto it = helpWrapH.find(t); // the guide is fixed text: measure each step once
                if (it == helpWrapH.end())
                    it = helpWrapH.emplace(t, WrapH(t, 12.f, tw)).first;
                const float ph = std::max(18.f, it->second);
                if (draw)
                {
                    Circle(x0 + 9.f, yy + 9.f, 9.f, Mix(pal.cardHover, pal.accent, 0.3f));
                    Text(std::to_wstring(n), RF(x0, yy, 18.f, 18.f), 10.f, 600, pal.text, 1, 1);
                    Text(t, RF(tx, yy, tw, ph), 12.f, 400, pal.sub, 0, 0, false, true);
                }
                yy += ph + (hasLink ? 2.f : 10.f);
            };
            auto link = [&](const wchar_t *l, const wchar_t *u)
            {
                if (draw)
                    LinkRow(yy, l, u, tx - 10.f, x0 + w0 - tx + 10.f);
                yy += 36.f;
            };
            section(L"Import and export Google Calendar data", true);
            step(L"All calendars at once: open Google Takeout, press \u201CDeselect all\u201D, tick Calendar, then Create export. Download the ZIP and choose it under Import file. Every calendar inside is added separately.", true);
            link(L"Open Google Takeout", L"https://takeout.google.com/");
            step(L"One calendar as a link: in Google Calendar open Settings, choose the calendar, then Integrate calendar. Copy the \u201CPublic address in iCal format\u201D or the \u201CSecret address in iCal format\u201D and paste it next to Import link. The link is downloaded once; press Refresh on the calendar to update it. Keep secret addresses private.", true);
            link(L"Open Google Calendar settings", L"https://calendar.google.com/calendar/r/settings");
            step(L"Re-importing the same file or link never creates duplicates, and events you edited here are kept. To get a file out of TrayNest, open a calendar and press Export .ics.", true);
            link(L"Google Calendar Help Center", L"https://support.google.com/calendar");
            section(L"Set up Google Calendar Sync", false);
            step(L"Create a project in the Google Cloud Console (any name).", true);
            link(L"Create a Google Cloud project", L"https://console.cloud.google.com/projectcreate");
            step(L"Turn on the Google Calendar API for that project.", true);
            link(L"Enable the Google Calendar API", L"https://console.cloud.google.com/apis/library/calendar-json.googleapis.com");
            step(L"Configure the OAuth consent screen: choose External, enter an app name and your e-mail, and add your own Google account under Test users. While the app stays in Testing, Google asks you to sign in again every 7 days.", true);
            link(L"Open the OAuth consent screen", L"https://console.cloud.google.com/apis/credentials/consent");
            step(L"On the consent screen open Data access, choose Add or remove scopes and tick: .../auth/calendar (See, edit, share and permanently delete all calendars). This one scope covers events, the calendar list and deleting calendars.", false);
            step(L"Open Credentials, choose Create credentials > OAuth client ID, set the application type to Desktop app and create it. Copy the Client ID and the Client secret.", true);
            link(L"Open Credentials", L"https://console.cloud.google.com/apis/credentials");
            step(L"Paste both above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Google.", false);
            if (draw)
                Fill(RF(x0, yy + 2.f, w0, 1.f), pal.border);
            yy += 12.f;
            section(L"Set up CalDAV (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, \u2026)", false);
            step(L"iCloud: open your Apple Account, sign in, and under Sign-In and Security choose App-Specific Passwords. Generate one for TrayNest. Use https://caldav.icloud.com/ as the server URL.", true);
            link(L"Open Apple Account", L"https://appleid.apple.com/account/manage");
            step(L"Other servers: Nextcloud https://your-host/remote.php/dav/ , Fastmail https://caldav.fastmail.com/ , Yandex https://caldav.yandex.ru/ , Zoho from Settings > Synchronize > CalDAV, or the CalDAV URL from your provider. Use an app password where the provider requires one.", false);
            step(L"Enter the server URL, your username / Apple ID and password, press Save credentials, then Connect account.", false);
            if (draw)
                Fill(RF(x0, yy + 2.f, w0, 1.f), pal.border);
            yy += 12.f;
            section(L"Set up Outlook Calendar", false);
            step(L"Open Microsoft Entra admin center, App registrations, New registration. Choose accounts in any organizational directory and personal Microsoft accounts, then Register. Add Microsoft Graph delegated permissions Calendars.ReadWrite and User.Read under API permissions.", true);
            link(L"Open App registrations", L"https://entra.microsoft.com/#view/Microsoft_AAD_RegisteredApps/ApplicationsListBlade");
            step(L"Copy the Application (client) ID. Under Authentication add the Mobile and desktop applications platform with redirect URI http://localhost, and turn Allow public client flows to Yes.", true);
            step(L"Enter the Application (client) ID above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Outlook.", false);
            if (draw)
                Fill(RF(x0, yy + 2.f, w0, 1.f), pal.border);
            yy += 12.f;
            const wchar_t *note = L"TrayNest contains no credentials of its own. Yours are stored encrypted for your Windows account and are only sent to the service you connect.";
            const float nh = WrapH(note, 11.f, w0);
            if (draw)
                Text(note, RF(x0, yy, w0, nh), 11.f, 400, pal.sub, 0, 0, false, true);
            yy += nh;
            return yy - by;
        }
        std::map<const wchar_t *, float> helpWrapH;
        float helpFullH = -1.f;
        float HelpFullH()
        {
            if (helpFullH < 0.f)
                helpFullH = 66.f + HelpBody(0.f, false) + 14.f;
            return helpFullH;
        }

        void PaintCalSettings()
        {
            csLinks.clear();
            csList = cal::ListCalendars();
            const std::wstring busy = cal::GetBusy();
            SubHeader(L"Calendar settings");
            float y = 92.f;

            // ---- sources (all shown at once, each with its platform tag in the list)
            SettingRow(y, 100, L"Calendar sources", L"Show calendars from these sources together.");
            Chip(RF(30, y + 58, 77, 26), ID_CS_MODE, cal::kModeLocal, L"Local", cal::ProviderShown(cal::kModeLocal));
            Chip(RF(111, y + 58, 77, 26), ID_CS_MODE, cal::kModeGoogle, L"Google", cal::ProviderShown(cal::kModeGoogle));
            Chip(RF(192, y + 58, 77, 26), ID_CS_MODE, cal::kModeCaldav, L"CalDAV", cal::ProviderShown(cal::kModeCaldav));
            Chip(RF(273, y + 58, 77, 26), ID_CS_MODE, cal::kModeOutlook, L"Outlook", cal::ProviderShown(cal::kModeOutlook));
            y += 108.f;
            SettingRow(y, 56, L"Week numbers", L"Show the week column in the calendar");
            UiWindow::Toggle(302, y + 18, ID_ST_WEEKS, td::g_set.showWeeks.load() != 0);
            y += 64.f;

            // ---- calendars from every visible source
            Text(L"Calendars", RF(18, y, 190, 28), 14.f, 600, pal.text, 0, 1);
            Btn(RF(216, y + 1, 68, 26), ID_CS_ALLON, 0, L"Show all", 2, 11.5f);
            Btn(RF(288, y + 1, 68, 26), ID_CS_ALLOFF, 0, L"Hide all", 2, 11.5f);
            y += 34.f;
            if (csList.empty())
                y += Para(y, L"No calendars in the selected sources.", 12.f, pal.sub, 20.f, 330.f) + 6.f;
            for (size_t i = 0; i < csList.size(); ++i)
            {
                const cal::Calendar &c = csList[i];
                const int provider = c.provider;
                const bool local = provider == cal::kModeLocal;
                const bool google = provider == cal::kModeGoogle;
                const bool open = csOpen == c.id && csOpenProvider == provider;
                const D2D1_RECT_F row = RF(16, y, 340, 40);
                RoundFill(row, 8.f, Mix(pal.card, pal.cardHover, HoverAmount(ID_CS_ROW, (int)i)));
                RoundStroke(row, 8.f, pal.border, 1.f);
                AddHit(row, ID_CS_ROW, (int)i);
                const D2D1_RECT_F box = RF(26, y + 11, 18, 18);
                if (c.visible)
                {
                    RoundFill(box, 4.f, pal.accent);
                    Text(L"\uE73E", box, 11.f, 400, pal.onAccent, 1, 1, true);
                }
                else
                    RoundStroke(box, 4.f, pal.sub, 1.4f);
                AddHit(RF(18, y, 36, 40), ID_CS_VIS, (int)i);
                Circle(66, y + 20, 6.5f, Hex((unsigned)c.color));
                std::wstring tag = i18n::Tr(cal::ProviderName(provider));
                if (provider != cal::kModeLocal && !c.acct.empty())
                    tag += L" \u00B7 " + c.acct;
                if (c.imported)
                    tag += std::wstring(L" \u00B7 ") + i18n::Tr(L"Imported");
                else if (c.ReadOnly())
                    tag += std::wstring(L" \u00B7 ") + i18n::Tr(L"Read-only");
                const float tagW = std::min(178.f, MeasureText(tag, 10.5f, 400) + 8.f);
                TextRaw(FitText(c.name, 13.f, 600, std::max(54.f, 224.f - tagW)), RF(82, y, std::max(60.f, 230.f - tagW), 40), 13.f, 600, pal.text, 0, 1);
                TextRaw(FitText(tag, 10.5f, 400, tagW - 4.f), RF(318.f - tagW - 4.f, y, tagW, 40), 10.5f, 400, pal.sub, 2, 1);
                Text(open ? L"\uE70E" : L"\uE70D", RF(322, y, 28, 40), 10.f, 400, pal.sub, 1, 1, true);
                y += 44.f;
                if (!open)
                    continue;
                // ---- details of the opened calendar
                float h = 44.f + 34.f;
                const bool def = local && c.id == cal::kDefaultId, regular = local && !def;
                const bool repRow = local && !c.imported;
                const bool gOwner = google && c.role == L"owner";
                if (local)
                    h += 34.f + (regular || c.imported ? 40.f : 0.f) + (repRow ? 52.f : 0.f);
                else if (gOwner)
                    h += 36.f;
                const D2D1_RECT_F det = RF(16, y, 340, h);
                RoundFill(det, 8.f, Fade(pal.card, 0.7f));
                RoundStroke(det, 8.f, pal.border, 1.f);
                for (int s = 0; s < 11; ++s)
                {
                    const float cx = 36.f + (float)s * 30.f, cy = y + 22.f;
                    Circle(cx, cy, 9.f, Hex((unsigned)cal::kPalette[s]));
                    if (c.color == cal::kPalette[s])
                        CircleStroke(cx, cy, 12.f, pal.text, 1.6f);
                    AddHit(RF(cx - 13, cy - 14, 26, 28), ID_CS_COLOR, (int)i * 16 + s);
                }
                float by = y + 44.f;
                if (local)
                {
                    if (repRow)
                    {
                        Text(L"Repeat new events", RF(26, by, 190, 30), 12.5f, 400, pal.sub, 0, 1);
                        FlatIcon(RF(216, by, 30, 30), ID_CS_REPEAT, (int)i, L"\uE76B", 12.f);
                        Text(RepeatName(c.repeatDefault), RF(246, by, 70, 30), 13.f, 600, pal.text, 1, 1);
                        FlatIcon(RF(316, by, 30, 30), ID_CS_REPEAT, (int)i, L"\uE76C", 12.f);
                        Text(L"Weekly and monthly repeats are set on each event.", RF(26, by + 28.f, 320, 16), 10.5f, 400, pal.sub, 0, 1);
                        by += 52.f;
                    }
                    if (regular || c.imported)
                    {
                        UseEdit(E_CS_NAME, RF(26, by, 230, 32), 8, 6);
                        Btn(RF(264, by, 82, 32), ID_CS_RENAME, (int)i, L"Rename", 0, 12.f);
                        by += 40.f;
                    }
                    const int nb = 2 + (c.srcUrl.empty() ? 0 : 1);
                    const float bwid = (320.f - 8.f * (float)(nb - 1)) / (float)nb;
                    float bx = 26.f;
                    Btn(RF(bx, by, bwid, 30), ID_CS_EXPORT, (int)i, L"Export .ics", 0, 12.f);
                    bx += bwid + 8.f;
                    if (!c.srcUrl.empty())
                    {
                        Btn(RF(bx, by, bwid, 30), ID_CS_REFRESH, (int)i, busy.empty() ? L"Refresh" : L"\u2026", 0, 12.f);
                        bx += bwid + 8.f;
                    }
                    if (def)
                        Btn(RF(bx, by, bwid, 30), ID_CS_CLEAR, (int)i, Armed(L"clear", c.id) ? L"Confirm clear" : L"Clear events", Armed(L"clear", c.id) ? 3 : 0, 12.f);
                    else
                        Btn(RF(bx, by, bwid, 30), ID_CS_DELETE, (int)i, Armed(L"del", c.id) ? L"Confirm" : L"Delete", Armed(L"del", c.id) ? 3 : 0, 12.f);
                }
                else
                {
                    const wchar_t *note = google ? (c.ReadOnly() ? L"Read-only calendar. Colour changes are sent to Google Calendar." : L"Colour changes are sent to Google Calendar.")
                                                 : (c.ReadOnly() ? L"Read-only calendar. Colour changes are stored locally." : L"Colour changes are stored locally.");
                    Text(note, RF(26, by - 2, 320, 30), 11.f, 400, pal.sub, 0, 1);
                    if (gOwner)
                    {
                        const bool clear = c.primary;
                        const int bid = clear ? ID_CS_CLEAR : ID_CS_DELETE;
                        const bool armed = Armed(clear ? L"clear" : L"del", c.id);
                        Btn(RF(26, by + 32.f, 320, 30), bid, (int)i, armed ? L"Confirm" : (clear ? L"Clear events" : L"Delete calendar"), armed ? 3 : 0, 12.f);
                    }
                }
                y += h + 8.f;
            }
            if (!csRowMsg.empty())
                y += Para(y, csRowMsg, 11.5f, pal.sub, 20.f, 330.f) + 4.f;

            // ---- new local calendar
            if (!csNewOpen)
                Btn(RF(16, y, 340, 34), ID_CS_NEW, 0, L"+  New calendar", 0, 13.f);
            else
            {
                UseEdit(E_CS_NEW, RF(16, y, 250, 34), 10, 7);
                Btn(RF(274, y, 82, 34), ID_CS_NEWADD, 0, L"Add", 1, 13.f);
            }
            y += 46.f;

            // ---- local import / export
            SettingRow(y, 196, L"Import and export (local)", L"Google Takeout ZIP, .ics files or an iCalendar link.");
            Btn(RF(30, y + 56, 312, 32), ID_CS_IMPORT, 0, L"Import file (.zip or .ics)\u2026", 0, 12.5f);
            UseEdit(E_CS_URL, RF(30, y + 98, 222, 32), 8, 6);
            Btn(RF(260, y + 98, 82, 32), ID_CS_URLIMPORT, 0, L"Import link", 0, 11.5f);
            Text(L"A link is downloaded once. Use Refresh on that calendar to fetch it again. Export is on each local calendar.", RF(30, y + 136, 312, 52), 11.f, 400, pal.sub, 0, 0, false, true);
            y += 204.f;

            // ---- cloud account setup (independent of which sources are currently shown)
            Text(L"Cloud accounts", RF(18, y, 190, 28), 14.f, 600, pal.text, 0, 1);
            y += 34.f;
            Chip(RF(30, y, 103, 26), ID_CS_PROV, cal::kModeGoogle, L"Google", csProvider == cal::kModeGoogle);
            Chip(RF(139, y, 103, 26), ID_CS_PROV, cal::kModeCaldav, L"CalDAV", csProvider == cal::kModeCaldav);
            Chip(RF(248, y, 103, 26), ID_CS_PROV, cal::kModeOutlook, L"Outlook", csProvider == cal::kModeOutlook);
            y += 38.f;
            {
                const bool sgoogle = csProvider == cal::kModeGoogle;
                const bool scal = csProvider == cal::kModeCaldav;
                const auto accounts = cal::ListAccounts(csProvider);
                const int fields = scal ? 3 : sgoogle ? 2 : 1;
                const float h = 212.f + (float)(fields - 2) * 38.f + (float)accounts.size() * 34.f;
                const wchar_t *title = sgoogle ? L"Google Calendar Sync (Advanced)" : scal ? L"CalDAV (iCloud, Nextcloud, Fastmail, \u2026)" : L"Outlook Calendar (Microsoft Graph)";
                const wchar_t *sub = sgoogle ? L"Use your own Google Cloud OAuth client (Desktop app)."
                                    : scal ? L"Server URL, username and password / app-specific password."
                                           : L"Use your own Microsoft Entra app (public client).";
                SettingRow(y, h, title, sub);
                float gy = y + 52.f;
                if (scal)
                {
                    UseEdit(E_CS_SERVER, RF(30, gy, 312, 32), 8, 6);
                    gy += 38.f;
                }
                UseEdit(E_CS_CID, RF(30, gy, 312, 32), 8, 6);
                gy += 38.f;
                if (fields >= 2)
                {
                    UseEdit(E_CS_SEC, RF(30, gy, 312, 32), 8, 6);
                    gy += 38.f;
                }
                Btn(RF(30, gy, 150, 32), ID_CS_SAVECRED, 0, L"Save credentials", 0, 12.f);
                const wchar_t *connectLabel = accounts.empty() ? L"Connect account" : L"Add account";
                Btn(RF(192, gy, 150, 32), ID_CS_CONNECT, 0, connectLabel, 1, 12.f);
                gy += 40.f;
                for (size_t i = 0; i < accounts.size(); ++i)
                {
                    std::wstring label = accounts[i].email;
                    if (!accounts[i].detail.empty())
                    {
                        const size_t p = accounts[i].detail.find(L"://");
                        std::wstring d = p == std::wstring::npos ? accounts[i].detail : accounts[i].detail.substr(p + 3);
                        if (!d.empty() && d.back() == L'/')
                            d.pop_back();
                        label += L"  \u00B7  " + d;
                    }
                    TextRaw(FitText(label, 12.f, 400, 220.f), RF(30, gy, 226, 30), 12.f, 400, pal.text, 0, 1);
                    Btn(RF(262, gy, 80, 28), ID_CS_DISC, (int)i, L"Disconnect", 0, 11.f);
                    gy += 34.f;
                }
                Btn(RF(30, gy, 312, 32), ID_CS_SYNC, 0, L"Sync now", 0, 12.5f);
                gy += 40.f;
                y += h + 8.f;
            }
            {
                std::wstring m = cal::GetGMsg();
                if (!busy.empty())
                    m = busy;
                if (!m.empty())
                    y += Para(y, m, 11.5f, pal.text, 20.f, 330.f) + 10.f;
            }

            // ---- Help (expandable card: same look and motion as the About card in Settings)
            {
                const float t = HelpT();
                csHelpTop = y;
                const float full = (csHelpOpen || t > 0.f) ? HelpFullH() : 62.f;
                const float cardH = 62.f + (full - 62.f) * t;
                const D2D1_RECT_F card = RF(16, y, 340, cardH), head = RF(16, y, 340, 62);
                const float hov = HoverAmount(ID_CS_HELP);
                RoundFill(card, 8.f, Mix(pal.card, pal.cardHover, hov * (1.f - t)));
                RoundStroke(card, 8.f, pal.border, 1.f);
                AddHit(head, ID_CS_HELP);
                rt->PushAxisAlignedClip(Inset(card, 1, 1), D2D1_ANTIALIAS_MODE_ALIASED);
                Text(L"Help", RF(30, y + 10, 200, 22), 14.5f, 600, pal.text, 0, 1);
                Text(L"Importing calendars and cloud sync setup", RF(30, y + 32, 280, 20), 11.f, 400, pal.sub, 0, 1);
                const float a1 = Clamp01((t - 0.35f) / 0.65f);
                if (a1 > 0.01f)
                {
                    const float savedOpacity = drawOpacity;
                    const size_t h0 = hits.size();
                    drawOpacity = savedOpacity * a1; // text, badges and links fade in together
                    HelpBody(y + 66.f, true);
                    drawOpacity = savedOpacity;
                    if (t <= 0.6f) // links only become clickable once the card is mostly open
                        hits.erase(hits.begin() + (std::ptrdiff_t)h0, hits.end());
                }
                rt->PopAxisAlignedClip();
                Text(t < 0.5f ? L"\uE70D" : L"\uE70E", RF(316, y, 28, 62), 11.f, 400, pal.sub, 1, 1, true);
                y += cardH + 8.f;
            }
            calSetBottom = y + 12.f;
        }

        void CsClick(int id, int param)
        {
            auto calAt = [&](int i) -> const cal::Calendar *
            { return i >= 0 && i < (int)csList.size() ? &csList[(size_t)i] : nullptr; };
            switch (id)
            {
            case ID_CS_BACK:
                CloseCalSettings();
                return;
            case ID_CS_MODE:
                cal::SetProviderShown(param, !cal::ProviderShown(param));
                break;
            case ID_CS_PROV:
                if (param >= cal::kModeGoogle && param <= cal::kModeOutlook)
                {
                    csProvider = param;
                    SetWindowTextW(edits[E_CS_SERVER], L"");
                    SetWindowTextW(edits[E_CS_CID], L"");
                    SetWindowTextW(edits[E_CS_SEC], L"");
                    csRowMsg.clear();
                    UpdateCredCues();
                }
                break;
            case ID_CS_ALLON:
            case ID_CS_ALLOFF:
                cal::CalSetAllVisible(id == ID_CS_ALLON);
                break;
            case ID_CS_VIS:
                if (auto *c = calAt(param))
                    cal::CalSetVisible(c->provider, c->id, !c->visible);
                break;
            case ID_CS_ROW:
                if (auto *c = calAt(param))
                {
                    const bool same = csOpen == c->id && csOpenProvider == c->provider;
                    csOpen = same ? std::wstring() : c->id;
                    csOpenProvider = same ? -1 : c->provider;
                    csRowMsg.clear();
                    if (!csOpen.empty())
                        SetWindowTextW(edits[E_CS_NAME], c->name.c_str());
                }
                break;
            case ID_CS_COLOR:
                if (auto *c = calAt(param / 16))
                    if (param % 16 < 11)
                        cal::CalSetColor(c->provider, c->id, cal::kPalette[param % 16]);
                break;
            case ID_CS_REPEAT:
                if (auto *c = calAt(param))
                    cal::CalSetRepeat(c->provider, c->id, c->repeatDefault == 4 ? 0 : 4);
                break;
            case ID_CS_RENAME:
                if (auto *c = calAt(param))
                {
                    const std::wstring err = cal::CalRename(c->id, EditText(E_CS_NAME));
                    if (!err.empty())
                        SetStatus(err);
                }
                break;
            case ID_CS_DELETE:
                if (auto *c = calAt(param))
                {
                    if (!Armed(L"del", c->id))
                    {
                        Arm(L"del", c->id);
                        SetStatus(L"Click Confirm to delete this calendar and its events");
                    }
                    else
                    {
                        const std::wstring err = cal::CalDelete(c->provider, c->id);
                        if (!err.empty())
                            SetStatus(err);
                        else if (c->provider == cal::kModeGoogle)
                            SetStatus(L"Calendar deleted. Updating Google\u2026");
                        csOpen.clear();
                        csOpenProvider = -1;
                        csArmedUntil = 0;
                    }
                }
                break;
            case ID_CS_CLEAR:
                if (auto *c = calAt(param))
                {
                    if (!Armed(L"clear", c->id))
                    {
                        Arm(L"clear", c->id);
                        SetStatus(L"Click Confirm to remove every event");
                    }
                    else
                    {
                        if (c->provider == cal::kModeGoogle)
                        {
                            const std::wstring err = cal::GoogleRemoveCalendar(c->id, false);
                            SetStatus(err.empty() ? L"Events removed. Updating Google\u2026" : err);
                        }
                        else
                        {
                            const int n = cal::CalClear(c->provider, c->id);
                            SetStatus(td::Fmt(n == 1 ? L"Removed %d event" : L"Removed %d events", n));
                        }
                        csArmedUntil = 0;
                    }
                }
                break;
            case ID_CS_EXPORT:
                if (auto *c = calAt(param))
                {
                    std::wstring path;
                    if (cal::PickSaveFile(hwnd, cal::ExportSuggestedName(c->id), path))
                        csRowMsg = cal::ExportCalendar(c->id, path);
                }
                break;
            case ID_CS_REFRESH:
                if (auto *c = calAt(param))
                    cal::RefreshUrlAsync(c->id);
                break;
            case ID_CS_NEW:
                csNewOpen = true;
                SetWindowTextW(edits[E_CS_NEW], L"");
                pendingFocus = E_CS_NEW;
                break;
            case ID_CS_NEWADD:
            {
                if (!cal::ProviderShown(cal::kModeLocal))
                    cal::SetProviderShown(cal::kModeLocal, true);
                const std::wstring err = cal::CalAdd(EditText(E_CS_NEW), cal::kPalette[4]);
                if (!err.empty())
                    SetStatus(err);
                if (err.empty())
                    csNewOpen = false;
                break;
            }
            case ID_CS_IMPORT:
            {
                std::wstring path;
                if (cal::PickOpenFile(hwnd, path))
                    cal::ImportFileAsync(path);
                break;
            }
            case ID_CS_URLIMPORT:
                cal::ImportUrlAsync(EditText(E_CS_URL));
                break;
            case ID_CS_SAVECRED:
            case ID_CS_CONNECT:
            {
                const bool isCaldav = csProvider == cal::kModeCaldav;
                const bool entered = !EditText(E_CS_CID).empty() || !EditText(E_CS_SEC).empty() || (isCaldav && !EditText(E_CS_SERVER).empty());
                cal::SaveCredentials(csProvider, EditText(E_CS_CID), EditText(E_CS_SEC), isCaldav ? EditText(E_CS_SERVER) : std::wstring());
                SetWindowTextW(edits[E_CS_SERVER], L"");
                SetWindowTextW(edits[E_CS_CID], L""); // saved: the boxes empty and their cue text says so
                SetWindowTextW(edits[E_CS_SEC], L"");
                UpdateCredCues();
                if (id == ID_CS_CONNECT)
                    cal::ConnectAsync(csProvider);
                else if (entered)
                    SetStatus(L"Credentials saved");
                else
                    SetStatus(csProvider == cal::kModeCaldav ? L"Enter your CalDAV username and password first"
                              : csProvider == cal::kModeOutlook ? L"Enter your Application (client) ID first"
                                                                 : L"Enter a Client ID and Secret first");
                break;
            }
            case ID_CS_DISC:
            {
                const auto accounts = cal::ListAccounts(csProvider);
                if (param >= 0 && param < (int)accounts.size())
                {
                    if (cal::Disconnect(csProvider, accounts[(size_t)param].id))
                        cal::SetGMsg(std::wstring(i18n::Tr(L"Disconnected")) + L" " + accounts[(size_t)param].email + L".");
                    else
                        cal::SetGMsg(i18n::Tr(L"Another task is still running. Try again in a moment."));
                }
                break;
            }
            case ID_CS_SYNC:
                if (!cal::HasAccounts(csProvider))
                    cal::SetGMsg(i18n::FmtS(L"Connect a %s account first.", i18n::Tr(cal::ProviderName(csProvider))));
                else
                {
                    cal::SyncNow(csProvider);
                    cal::SetGMsg(i18n::Tr(L"Syncing\u2026"));
                }
                break;
            case ID_CS_HELP:
                csHelpOpen = !csHelpOpen;
                helpA.Go(csHelpOpen ? 1.f : 0.f, HelpT());
                StartFrames(hwnd, TIMER_ABOUT_ANIM);
                if (csHelpOpen)
                { // glide down so the whole expanded card is visible (as the About card does)
                    panelScrollTarget = std::max(0.f, csHelpTop + HelpFullH() + 12.f - ContentViewportBottom());
                    panelScrollStarted = MonoMs();
                    KickScroll();
                }
                return;
            case ID_CS_LINK:
                if (param >= 0 && param < (int)csLinks.size())
                    ShellExecuteW(nullptr, L"open", csLinks[(size_t)param].c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                return;
            }
            ResizePanelToContent();
            Invalidate();
        }
        // Enter inside one of the calendar-settings text boxes.
        bool CalSettingsEnter()
        {
            if (tab != TAB_SETTINGS || settingsSub != 1)
                return false;
            const HWND f = GetFocus();
            if (f == edits[E_CS_URL])
                CsClick(ID_CS_URLIMPORT, 0);
            else if (f == edits[E_CS_CID] || f == edits[E_CS_SEC] || f == edits[E_CS_SERVER])
                CsClick(ID_CS_SAVECRED, 0);
            else if (f == edits[E_CS_NEW])
                CsClick(ID_CS_NEWADD, 0);
            else if (f == edits[E_CS_NAME])
            {
                for (size_t i = 0; i < csList.size(); ++i)
                    if (csList[i].id == csOpen)
                        CsClick(ID_CS_RENAME, (int)i);
            }
            else
                return false;
            return true;
        }
        bool IsWhenSlot(HWND h, int &slot) const
        {
            for (int s : {E_EV_SD, E_EV_ST, E_EV_ED, E_EV_ET})
                if (edits[s] == h)
                {
                    slot = s;
                    return true;
                }
            return false;
        }

        // ---- stopwatch ---------------------------------------------------------------------------------
        void PaintStopwatch()
        {
            Text(td::FmtStopwatch(snap.swMs, true), RF(0, 66, kPanelW, 90), 58.f, 600, pal.text, 1, 1);
            const float cy = 206;
            IconBtn(kPanelW / 2 - 90, cy, 52, ID_SW_RESET, 0, L"\uE777", 0, 18.f);
            IconBtn(kPanelW / 2, cy, 70, ID_SW_TOGGLE, 0, snap.swRunning ? L"\uE769" : L"\uE768", 1, 24.f);
            IconBtn(kPanelW / 2 + 90, cy, 52, ID_SW_LAP, 0, L"\uE7C1", 0, 18.f);
            if (snap.laps.empty())
            {
                Text(L"Start the stopwatch, then press the flag to record laps.", RF(24, 276, kPanelW - 48, 40), 12.f, 400,
                     pal.sub, 1, 0, false, true);
                return;
            }
            Text(L"Laps", RF(20, kLapRegionTop + 2, 200, 24), 13.f, 600, pal.text, 0, 1);
            const int total = (int)snap.laps.size();
            const float off = SnapPx(lapSm.pos);
            const float viewTop = kLapTop - 4.f, viewBottom = kLapTop + LapViewH();
            rt->PushAxisAlignedClip(RF(0, viewTop, kPanelW, viewBottom - viewTop), D2D1_ANTIALIAS_MODE_ALIASED);
            for (int v = 0; v < total; ++v) // row v shows the v-th newest lap
            {
                const float top = kLapTop + v * kLapRow - off;
                if (top + kLapRow < viewTop)
                    continue;
                if (top > viewBottom)
                    break;
                const int idx = total - 1 - v;
                const long long tot = snap.laps[idx], split = tot - (idx > 0 ? snap.laps[idx - 1] : 0);
                D2D1_RECT_F r = RF(16, top, 340, kLapRow - 4);
                RoundFill(r, 6.f, pal.card);
                RoundStroke(r, 6.f, pal.border, 1.f);
                Text(td::Fmt(L"Lap %d", idx + 1), RF(30, r.top, 70, RH(r)), 13.f, 400, pal.sub, 0, 1);
                Text(td::FmtStopwatch(split, true), RF(100, r.top, 120, RH(r)), 14.f, 600, pal.text, 1, 1);
                Text(td::FmtStopwatch(tot, true), RF(220, r.top, 112, RH(r)), 13.f, 400, pal.sub, 2, 1);
            }
            rt->PopAxisAlignedClip();
        }

        // ---- timer -----------------------------------------------------------------------------------------
        void PaintTimer()
        {
            UseEdit(E_TNAME, RF(16, 58, 340, 36), 10, 7);
            static const wchar_t *labels[3] = {L"hours", L"min", L"sec"};
            for (int i = 0; i < 3; ++i)
            {
                const float bx = 28.f + i * 110; // 28 | 96 | 14 | 96 | 14 | 96 | 28
                FlatIcon(RF(bx, 102, 96, 24), ID_TM_STEP, i * 2 + 1, L"\uE70E");
                UseEdit(E_TH + i, RF(bx, 126, 96, 50), 4, 6);
                FlatIcon(RF(bx, 176, 96, 24), ID_TM_STEP, i * 2, L"\uE70D");
                Text(labels[i], RF(bx, 200, 96, 16), 11.f, 400, pal.sub, 1, 1);
            }
            std::vector<D2D1_RECT_F> rects;
            D2D1_RECT_F saveR{0, 0, 0, 0};
            const float pb = LayoutPresets(&rects, &saveR, 228.f);
            for (size_t i = 0; i < rects.size(); ++i)
            {
                Chip(rects[i], ID_TM_PRESET, (int)i, PresetLabel(snap.presets[i]), false, false);
                if (presetDeleteIndex == (int)i)
                    FlatIcon(RF(rects[i].right + 2.f, rects[i].top, 20.f, RH(rects[i])), ID_TM_PRESET_DELETE, (int)i, L"\uE711", 10.f);
            }
            if (saveR.right > saveR.left)
                Chip(saveR, ID_TM_SAVEPRESET, 0, L"+ Save", false);
            Text(L"Right-click a preset to show its remove button", RF(16, pb + 6, 340, 16), 10.5f, 400, pal.sub, 0, 0, false, true);
            float y = pb + 32;
            Btn(RF(16, y, 340, 40), ID_TM_START, 0, L"Start", 1, 15.f);
            y += 40 + 18;
            if (snap.timers.empty())
                return;
            Text(L"Running timers", RF(20, y, 200, 22), 13.f, 600, pal.text, 0, 1);
            y += 26;
            for (size_t idx = 0; idx < snap.timers.size(); ++idx)
            {
                const td::TimerView &t = snap.timers[idx];
                D2D1_RECT_F r = RF(16, y + (float)idx * 64, 340, 60);
                RoundFill(r, 8.f, pal.card);
                RoundStroke(r, 8.f, pal.border, 1.f);
                std::wstring sub = t.name.empty() ? std::wstring(i18n::Tr(L"Timer")) : t.name;
                if (!t.running)
                    sub += std::wstring(L"  \u00B7  ") + i18n::Tr(L"paused");
                else if (t.endWall)
                {
                    SYSTEMTIME e = td::WallToLocal(t.endWall);
                    sub += std::wstring(L"  \u00B7  ") + i18n::Tr(L"ends") + L" " + td::FmtTimeOfDay(e.wHour, e.wMinute); // honours 12 h / 24 h
                }
                TextRaw(sub, RF(30, r.top + 6, 200, 16), 11.5f, 400, pal.sub, 0, 1);
                Text(td::FmtClock((t.remainMs + 999) / 1000 * 1000), RF(30, r.top + 20, 190, 26), 21.f, 600, pal.text, 0, 1);
                Progress(RF(30, r.bottom - 11, 200, 3), t.totalMs > 0 ? 1.f - (float)t.remainMs / (float)t.totalMs : 0.f);
                const float mid = r.top + RH(r) / 2;
                IconBtn(286, mid, 32, ID_TM_TOGGLE, t.id, t.running ? L"\uE769" : L"\uE768", 0, 13.f);
                IconBtn(326, mid, 32, ID_TM_CANCEL, t.id, L"\uE711", 0, 12.f);
            }
        }

        void StartTimerFromEdits()
        {
            const int h = GetEditInt(E_TH), m = GetEditInt(E_TM), s = GetEditInt(E_TS);
            const long long ms = ((h * 60LL + m) * 60LL + s) * 1000LL;
            if (ms < 1000)
            {
                SetStatus(L"Set a time first");
                return;
            }
            wchar_t nm[64] = {};
            GetWindowTextW(edits[E_TNAME], nm, 64);
            td::g_eng.TimerStart(nm, ms);
            SetWindowTextW(edits[E_TNAME], L"");
            Invalidate();
        }

        void ApplyPreset(int idx)
        {
            if (idx < 0 || idx >= (int)snap.presets.size())
                return;
            const long long secs = snap.presets[idx].secs;
            SetEditInt(E_TH, (int)std::min(99LL, secs / 3600));
            SetEditInt(E_TM, (int)((secs / 60) % 60));
            SetEditInt(E_TS, (int)(secs % 60));
            const std::wstring &nm = snap.presets[idx].name;
            SetWindowTextW(edits[E_TNAME], nm.c_str());
        }

        void SavePresetFromEdits()
        {
            const long long secs = GetEditInt(E_TH) * 3600LL + GetEditInt(E_TM) * 60LL + GetEditInt(E_TS);
            if (secs < 1)
            {
                SetStatus(L"Set a time first");
                return;
            }
            wchar_t nm[64] = {};
            GetWindowTextW(edits[E_TNAME], nm, 64);
            td::g_eng.PresetAdd(nm, secs);
            SetStatus(L"Preset saved");
        }

        // ---- alarm -----------------------------------------------------------------------------------------------
        static std::wstring DaysText(unsigned days)
        {
            if (days == 0)
                return i18n::Tr(L"Once");
            if (days == 0x7F)
                return i18n::Tr(L"Every day");
            std::wstring o;
            const int fdow = FirstDayOfWeekSun();
            for (int c = 0; c < 7; ++c)
            {
                const int d = (fdow + c) % 7;
                if (!(days & (1u << d)))
                    continue;
                if (!o.empty())
                    o += L", ";
                o += WeekdayName(d, L"ddd");
            }
            return o;
        }

        void OpenAlarmEditor(int id)
        {
            edit = td::AlarmItem();
            bool found = false;
            for (auto &a : snap.alarms)
                if (a.id == id)
                {
                    edit = a;
                    found = true;
                    break;
                }
            if (!found)
            {
                SYSTEMTIME now;
                GetLocalTime(&now);
                edit.id = 0;
                edit.hh = now.wHour;
                edit.mm = now.wMinute;
                edit.days = 0;
                edit.enabled = true;
                edit.snoozeMin = td::g_set.alarmSnooze.load(); // last used snooze
                edit.label.clear();
                edit.sound = td::g_set.alarmSound.load(); // last used / default sound
            }
            if (td::g_set.Use24())
                SetEditInt(E_AH, edit.hh);
            else
            {
                int h12 = edit.hh % 12;
                SetEditInt(E_AH, h12 == 0 ? 12 : h12);
                editPM = edit.hh >= 12;
            }
            SetEditInt(E_AM, edit.mm);
            SetWindowTextW(edits[E_ALABEL], edit.label.c_str());
            alarmEditing = true;
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            ResizePanelToContent();
            StartContentTransition();
        }

        void CloseAlarmEditor()
        {
            alarmEditing = false;
            StopPreviewSound();
            panelScroll = panelScrollFrom = panelScrollTarget = 0.f;
            panelScrollStarted = 0;
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            ResizePanelToContent();
            StartContentTransition();
        }

        void SaveAlarmFromEditor()
        {
            const int v = GetEditInt(E_AH);
            if (td::g_set.Use24())
                edit.hh = std::min(23, std::max(0, v));
            else
                edit.hh = std::min(12, std::max(1, v)) % 12 + (editPM ? 12 : 0);
            edit.mm = std::min(59, std::max(0, GetEditInt(E_AM)));
            wchar_t nm[64] = {};
            GetWindowTextW(edits[E_ALABEL], nm, 64);
            edit.label = nm;
            edit.enabled = true;
            td::g_eng.AlarmSave(edit);
            // The tone and snooze just chosen become the defaults for the next alarm.
            td::g_set.alarmSound = std::min(td::kSoundCount - 1, std::max(0, edit.sound));
            td::g_set.alarmSnooze = std::min(60, std::max(1, edit.snoozeMin));
            td::g_set.Save();
            CloseAlarmEditor();
        }

        void PaintAlarm()
        {
            if (alarmEditing)
            {
                PaintAlarmEditor();
                return;
            }
            Text(L"Alarms", RF(16, 54, 200, 36), 20.f, 600, pal.text, 0, 1);
            IconBtn(kPanelW - 33, 72, 34, ID_AL_ADD, 0, L"\uE710", 1, 14.f);
            if (snap.alarms.empty())
            {
                Text(L"No alarms yet. Press + to add one.", RF(24, 140, kPanelW - 48, 30), 13.f, 400, pal.sub, 1, 1);
                return;
            }
            for (size_t idx = 0; idx < snap.alarms.size(); ++idx)
            {
                const td::AlarmItem &a = snap.alarms[idx];
                D2D1_RECT_F r = RF(16, 102 + (float)idx * 70, 340, 62);
                RoundFill(r, 8.f, Mix(pal.card, pal.cardHover, HoverAmount(ID_AL_ROW, a.id)));
                RoundStroke(r, 8.f, pal.border, 1.f);
                AddHit(r, ID_AL_ROW, a.id);
                Text(td::FmtTimeOfDay(a.hh, a.mm), RF(30, r.top + 5, 190, 32), 24.f, 600, a.enabled ? pal.text : pal.sub, 0, 1);
                const std::wstring sub = (a.label.empty() ? std::wstring() : a.label + L"  \u00B7  ") + DaysText(a.days);
                TextRaw(sub, RF(30, r.top + 37, 220, 18), 11.5f, 400, pal.sub, 0, 1);
                FlatIcon(RF(258, r.top + 15, 32, 32), ID_AL_DEL, a.id, L"\uE74D", 14.f);
                UiWindow::Toggle(302, r.top + 21, ID_AL_TOGGLE, a.enabled, a.id);
            }
        }

        void PaintAlarmEditor()
        {
            const bool use24 = td::g_set.Use24();
            Text(edit.id ? L"Edit alarm" : L"New alarm", RF(16, 54, 300, 30), 20.f, 600, pal.text, 0, 1);

            // Hour / minute pickers, centred as a group (an AM/PM column joins them in 12 h mode).
            const float hx = use24 ? 88.f : 39.f, mx = hx + 108.f;
            for (int i = 0; i < 2; ++i)
            {
                const float bx = i == 0 ? hx : mx;
                FlatIcon(RF(bx, 90, 88, 24), ID_AL_STEP, i * 2 + 1, L"\uE70E");
                UseEdit(E_AH + i, RF(bx, 114, 88, 52), 4, 8);
                FlatIcon(RF(bx, 166, 88, 24), ID_AL_STEP, i * 2, L"\uE70D");
            }
            Text(L":", RF(hx + 88, 114, 20, 52), 28.f, 600, pal.text, 1, 1);
            Text(L"hours", RF(hx, 190, 88, 16), 11.f, 400, pal.sub, 1, 1);
            Text(L"min", RF(mx, 190, 88, 16), 11.f, 400, pal.sub, 1, 1);
            if (!use24)
            {
                Chip(RF(mx + 102, 114, 84, 24), ID_AL_PM, 0, L"AM", !editPM);
                Chip(RF(mx + 102, 142, 84, 24), ID_AL_PM, 1, L"PM", editPM);
            }
            UseEdit(E_ALABEL, RF(16, 216, 340, 36), 10, 7);

            const int fdow = FirstDayOfWeekSun();
            for (int c = 0; c < 7; ++c)
            {
                const int d = (fdow + c) % 7;
                std::wstring n = WeekdayName(d, L"ddd");
                if (n.size() > 3)
                    n.resize(3);
                Chip(RF(20.f + c * 48, 262, 44, 30), ID_AL_DAY, d, n, (edit.days & (1u << d)) != 0);
            }
            Text(L"No days selected: rings once", RF(16, 296, 340, 14), 10.5f, 400, pal.sub, 0, 1);

            // Snooze + sound rows share one card style; their controls are right-aligned to the card padding.
            auto card = [&](float y, const wchar_t *label)
            {
                D2D1_RECT_F c = RF(16, y, 340, 44);
                RoundFill(c, 8.f, pal.card);
                RoundStroke(c, 8.f, pal.border, 1.f);
                Text(label, RF(30, y, 90, 44), 14.f, 400, pal.text, 0, 1);
            };
            card(320, L"Snooze");
            FlatIcon(RF(212, 326, 32, 32), ID_AL_SNOOZE, 0, L"\uE70D", 12.f);
            Text(td::Fmt(L"%d min", edit.snoozeMin), RF(244, 320, 66, 44), 13.f, 600, pal.text, 1, 1);
            FlatIcon(RF(310, 326, 32, 32), ID_AL_SNOOZE, 1, L"\uE70E", 12.f);

            card(372, L"Sound");
            FlatIcon(RF(118, 378, 32, 32), ID_AL_SOUND, 0, L"\uE76B", 12.f);
            Text(td::kSoundNames[std::min(td::kSoundCount - 1, std::max(0, edit.sound))], RF(150, 372, 124, 44), 12.5f, 600, pal.text, 1, 1);
            FlatIcon(RF(274, 378, 32, 32), ID_AL_SOUND, 1, L"\uE76C", 12.f);
            IconBtn(326, 394, 32, ID_AL_SOUND_PLAY, 0, L"\uE768", 1, 12.f);

            Btn(RF(16, 428, 166, 40), ID_AL_SAVE, 0, L"Save", 1, 14.f);
            Btn(RF(190, 428, 166, 40), ID_AL_CANCEL, 0, L"Cancel", 0, 14.f);
        }

        // ---- notes: list, rich preview, editor ------------------------------------------------------------------------
        static std::wstring Snippet(const std::wstring &body)
        {
            size_t i = 0;
            while (i < body.size())
            {
                const size_t e = body.find_first_of(L"\r\n", i);
                std::wstring line = body.substr(i, e == std::wstring::npos ? std::wstring::npos : e - i);
                size_t k = 0;
                while (k < line.size() && wcschr(L" \t#>*-_`$|", line[k]))
                    ++k;
                line = line.substr(k);
                if (!line.empty())
                {
                    if (line.size() > 110)
                        line.resize(110);
                    return line;
                }
                if (e == std::wstring::npos)
                    break;
                i = e + 1;
            }
            return L"";
        }

        void DeleteIcon(D2D1_RECT_F r, int noteId)
        {
            const bool armed = noteDelArmedId == noteId && MonoMs() < noteDelArmedUntil;
            const float hov = HoverAmount(ID_NOTE_DEL, noteId);
            if (armed)
                RoundFill(r, 6.f, Mix(pal.danger, pal.dangerHover, hov));
            else if (hov > 0.001f)
                RoundFill(r, 6.f, Fade(pal.cardHover, hov));
            Text(L"\uE74D", r, 12.f, 400, armed ? Hex(0xFFFFFF) : pal.text, 1, 1, true);
            AddHit(r, ID_NOTE_DEL, noteId);
        }

        void PaintNotes()
        {
            if (noteView != 0 && !FindNote(curNote))
                noteView = 0;
            if (noteView == 1)
                PaintNotePreview();
            else if (noteView == 2)
                PaintNoteEditor();
            else
                PaintNoteList();
        }

        void PaintNoteList()
        {
            Text(L"Notes", RF(14, 52, 150, 30), 17.f, 600, pal.text, 0, 1);
            IconBtn(349, 67, 28, ID_NOTE_ADD, 0, L"\uE710", 1, 13.f);
            FlatIcon(RF(304, 52, 30, 30), ID_NOTE_SEARCH, 0, L"\uE721", 13.f); // search (Ctrl+F)
            const float sk = NoteSearchK();
            if (sk > 0.002f)
                UseEdit(E_NSEARCH, RF(16, 88, 340, 30.f * sk), 10.f, std::min(6.f, 30.f * sk * 0.18f));
            if (notes.empty())
            {
                Text(notesError.empty() ? std::wstring(L"No notes yet. Press + to add one.") : notesError,
                     RF(24, 130, 324, 40), 13.f, 400, pal.sub, 1, 1);
                return;
            }
            const std::vector<int> shown = NoteShown();
            const float top0 = 92.f + 40.f * sk;
            if (shown.empty())
            {
                Text(L"No matching notes", RF(24, top0 + 24.f, 324, 30), 13.f, 400, pal.sub, 1, 1);
                return;
            }
            for (size_t k = 0; k < shown.size(); ++k)
            {
                const Note &n = notes[(size_t)shown[k]];
                D2D1_RECT_F r = RF(8, top0 + (float)k * 60.f, 356, 54);
                RoundFill(r, 8.f, Mix(pal.card, pal.cardHover, HoverAmount(ID_NOTE_OPEN, n.id)));
                RoundStroke(r, 8.f, pal.border, 1.f);
                AddHit(r, ID_NOTE_OPEN, n.id);
                const SYSTEMTIME when = td::WallToLocal(n.modified * 1000);
                Text(DateStr(when, L"MMM d"), RF(r.right - 108, r.top + 8, 70, 18), 10.5f, 400, pal.sub, 2, 1);
                const std::wstring noteTitle = n.title.empty() ? std::wstring(i18n::Tr(L"Untitled")) : n.title;
                TextRaw(noteTitle, RF(20, r.top + 8, 236, 20), 13.5f, 600,
                        n.title.empty() ? pal.sub : pal.text, 0, 1);
                const std::wstring snip = Snippet(n.body);
                TextRaw(snip.empty() ? std::wstring(i18n::Tr(L"Empty note")) : snip, RF(20, r.top + 29, 300, 18), 11.5f, 400, pal.sub, 0, 1);
                DeleteIcon(RF(r.right - 34, r.top + 14, 26, 26), n.id);
            }
        }

        void PaintNotePreview()
        {
            Note *n = FindNote(curNote);
            FlatIcon(RF(4, 51, 30, 30), ID_NOTE_BACK, 0, L"\uE72B", 13.f);
            TextRaw(n->title.empty() ? std::wstring(i18n::Tr(L"Untitled")) : n->title, RF(38, 50, 138, 32), 14.f, 600, pal.text, 0, 1);
            FlatIcon(RF(178, 51, 26, 30), ID_NOTE_ZOOM, 0, L"\uE76B", 11.f);
            Text(std::to_wstring(noteZoom) + L"%", RF(204, 50, 42, 32), 11.5f, 600, pal.sub, 1, 1);
            FlatIcon(RF(246, 51, 26, 30), ID_NOTE_ZOOM, 1, L"\uE76C", 11.f);
            FlatIcon(RF(272, 51, 22, 30), ID_NOTE_EXPORT, 0, L"\uE74E", 12.f); // export as .md
            FlatIcon(RF(294, 51, 30, 30), ID_NOTE_COPY, 0, L"\uE8C8", 13.f); // copy the body text (not the title)
            FlatIcon(RF(334, 51, 30, 30), ID_NOTE_EDIT, 0, L"\uE70F", 13.f);

            const float cardH = panelH - 96.f;
            const D2D1_RECT_F card = RF(8, 88, 356, cardH);
            RoundFill(card, 8.f, pal.card);
            RoundStroke(card, 8.f, pal.border, 1.f);
            EnsureDoc();
            if (n->body.empty() || rich::Trim(n->body).empty())
            {
                Text(L"Empty note. Tap the pencil to write or paste something.", RF(24, 120, 324, 40), 12.f, 400, pal.sub, 1, 0, false, true);
                return;
            }
            const float scroll = SnapPx(PreviewNow());
            rt->PushAxisAlignedClip(RF(9, 89, 354, cardH - 2), D2D1_ANTIALIAS_MODE_ALIASED);
            rich::DrawOps(*this, doc.ops, 20.f, 98.f - scroll, 89.f, 88.f + cardH);
            rt->PopAxisAlignedClip();
            // Only the link text itself is clickable (each word of a link is its own hit area).
            noteLinks.clear();
            for (const rich::Op &o : doc.ops)
            {
                if (o.kind != rich::OP_TEXT || o.url.empty() || noteLinks.size() >= 400)
                    continue;
                const rich::FontInfo &fi = rich::Font(o.st);
                const float top = 98.f - scroll + o.y - fi.baseline, bottom = top + fi.height;
                if (bottom < 89.f || top > 88.f + cardH - 2.f)
                    continue;
                noteLinks.push_back(o.url);
                AddHit(RF(20.f + o.x, std::max(89.f, top), o.x2, std::min(88.f + cardH - 2.f, bottom) - std::max(89.f, top)), ID_NOTE_LINK,
                       (int)noteLinks.size() - 1);
            }
            const float mx = PreviewMax();
            if (mx > 0.5f)
            { // very thin scroll indicator
                const float trackTop = 96.f, trackH = cardH - 16.f;
                const float thumbH = std::min(trackH, std::max(22.f, trackH * PreviewViewH() / (doc.height + 6.f)));
                RoundFill(RF(card.right - 5.f, trackTop + (trackH - thumbH) * (scroll / mx), 2.f, thumbH), 1.f, Fade(pal.sub, 0.8f));
            }
        }

        void PaintNoteEditor()
        {
            Note *n = FindNote(curNote);
            FlatIcon(RF(4, 51, 30, 30), ID_NOTE_BACK, 0, L"\uE72B", 13.f);
            const int chars = (int)(n->title.size() + n->body.size());
            Text(td::Fmt(chars == 1 ? L"%d character  \u00B7  saved automatically"
                                    : L"%d characters  \u00B7  saved automatically", chars),
                 RF(38, 50, 280, 32), 11.5f, 400, pal.sub, 0, 1);
            DeleteIcon(RF(334, 52, 28, 28), n->id);
            UseEdit(E_NTITLE, RF(8, 88, 356, 34), 10, 6);
            const float by = 128.f, bh = panelH - 8.f - by;
            const D2D1_RECT_F bf = RF(8, by, 356, bh);
            UseEdit(E_NBODY, bf, 10, 8);
            editRect[E_NBODY].right -= 6.f; // room for the thin scroll indicator
            const int total = (int)SendMessageW(edits[E_NBODY], EM_GETLINECOUNT, 0, 0);
            const int first = (int)SendMessageW(edits[E_NBODY], EM_GETFIRSTVISIBLELINE, 0, 0);
            const int vis = std::max(1, (int)(RH(editRect[E_NBODY]) / bodyLineH));
            if (total > vis)
            {
                const float trackTop = by + 8.f, trackH = bh - 16.f;
                const float thumbH = std::max(18.f, trackH * (float)vis / (float)total);
                const float f = Clamp01((float)first / (float)std::max(1, total - vis));
                RoundFill(RF(bf.right - 6.f, trackTop + (trackH - thumbH) * f, 2.f, thumbH), 1.f, Fade(pal.sub, 0.8f));
            }
        }

        // ---------------------------------------------------------------- stacked mode: collapse / extend
        // With the notification panel above, the TrayNest panel can fold into a slim strip (date + chevron) and the
        // notification panel grows into the room it frees, like the native flyout. The choice is remembered.
        bool stackMode = false, collapsed = false;
        float stackK = 0.f; // 0 = full panel, 1 = strip
        float stackAnimFrom = 0.f, stackAnimTo = 0.f;
        ULONGLONG stackAnimStart = 0;
        int stackXPx = 0, stackWPx = 0, stackBottomPx = 0;

        float CurPanelH() const { return panelH + (CollapsedH() - panelH) * stackK; }
        void ApplyStackGeometry()
        {
            const int hpx = (int)std::lround(CurPanelH() * Scale()), ypx = dockTop ? stackBottomPx : stackBottomPx - hpx; // (top bar: the anchor is the top edge)
            SetWindowPos(hwnd, nullptr, stackXPx, ypx, stackWPx, hpx, SWP_NOZORDER | SWP_NOACTIVATE);
            NotifFollowStack(stackXPx, ypx, stackWPx);
            Invalidate();
        }
        void ToggleCollapse()
        {
            if (!stackMode || !IsWindowVisible(hwnd) || panelAnimation != PanelAnimationState::Idle)
                return;
            collapsed = !collapsed;
            Wh_SetIntValue(L"stackCollapsed", collapsed ? 1 : 0);
            StopTouchpadFling();
            RECT r{};
            GetWindowRect(hwnd, &r);
            stackXPx = r.left;
            stackWPx = r.right - r.left;
            stackBottomPx = dockTop ? r.top : r.bottom; // the panel stays anchored next to the taskbar; its far edge moves
            stackAnimFrom = stackK;
            stackAnimTo = collapsed ? 1.f : 0.f;
            stackAnimStart = MonoMs();
            StartFrames(hwnd, TIMER_STACK_ANIM);
        }
        void AdvanceStack()
        {
            const float t = Clamp01((float)(MonoMsD() - (double)stackAnimStart) / 260.f);
            stackK = stackAnimFrom + (stackAnimTo - stackAnimFrom) * EaseInOutCubic(t);
            if (t >= 1.f)
            {
                stackK = stackAnimTo;
                StopFrames(hwnd, TIMER_STACK_ANIM);
            }
            ApplyStackGeometry();
        }
        void PaintCollapsedStrip()
        {
            SYSTEMTIME now{}, utc{};
            GetLocalTime(&now);
            GetSystemTime(&utc);
            const float stripH = CollapsedH();
            const float hov = HoverAmount(ID_STACK_TOGGLE);
            if (hov > 0.001f)
                RoundFill(RF(4, 4, kPanelW - 8, stripH - 8), 6.f, Fade(pal.cardHover, hov));
            Text(DateStr(now, L"dddd, MMMM d"), RF(16, 0, 300, kCollapsedH), 14.5f, 600, pal.text, 0, 1);
            Text(L"\uE70E", RF(kPanelW - 42, 0, 30, kCollapsedH), 12.f, 400, pal.sub, 1, 1, true);
            // The additional clocks stay visible under the date, laid out exactly like the calendar page does.
            for (size_t i = 0; i < additionalClocks.size(); ++i)
            {
                const float y = kCollapsedH - 10.f + (float)i * kCalClockRowH;
                const std::wstring value = FormatAdditionalClock(additionalClocks[i], utc, now);
                TextRaw(FitText(additionalClocks[i].label, 12.5f, 400, 136.f), RF(16.f, y, 136.f, kCalClockRowH), 12.5f, 400, pal.text, 0, 1);
                Text(FitText(value, 12.5f, 400, 200.f), RF(156.f, y, 200.f, kCalClockRowH), 12.5f, 400, pal.text, 2, 1);
            }
            AddHit(RF(0, 0, kPanelW, stripH), ID_STACK_TOGGLE);
        }

        // ---------------------------------------------------------------- tasks
        // Storage: one value ("todos"), a line per task: id|done|0|0|created|text. (The two zero fields belonged to
        // earlier drafts - starred / due date - and are kept so lists saved by them stay readable.)
        struct Todo
        {
            int id = 0;
            bool done = false;
            long long created = 0; // unix seconds
            std::wstring text;
        };
        std::vector<Todo> todos;
        int nextTodoId = 1, todoFilter = 0 /*0 all, 1 active, 2 done*/, todoEditId = 0, todoDelArmedId = 0;
        bool todoDropOpen = false; // the "new task" input that drops down under the header
        float todoDropK = 0.f, todoDropFrom = 0.f;
        ULONGLONG todoDropStart = 0, todoDelArmedUntil = 0, todoClearArmedUntil = 0;
        static const size_t kMaxTodos = 300;

        Todo *FindTodo(int id)
        {
            for (auto &t : todos)
                if (t.id == id)
                    return &t;
            return nullptr;
        }
        static std::wstring TodoStamp(long long created)
        {
            if (created <= 0)
                return L"";
            const SYSTEMTIME st = td::WallToLocal(created * 1000);
            return std::wstring(i18n::Tr(L"Created")) + L" " + DateStr(st, L"MMM d, yyyy") + L"  \u00B7  " + td::FmtTimeOfDay(st.wHour, st.wMinute);
        }

        void SaveTodos()
        {
            std::wstring o = L"v1\n";
            for (const Todo &t : todos)
                o += std::to_wstring(t.id) + L"|" + (t.done ? L"1" : L"0") + L"|0|0|" + std::to_wstring(t.created) + L"|" + td::Esc(t.text) + L"\n";
            std::replace(o.begin(), o.end(), L'\n', L';');
            td::PutBig(L"todos", o);
            Wh_SetIntValue(L"todoNext", nextTodoId);
        }
        void LoadTodos()
        {
            todos.clear();
            const auto lines = td::SplitRecords(td::GetBig(L"todos"));
            int maxId = 0;
            for (size_t i = 1; i < lines.size() && todos.size() < kMaxTodos; ++i)
            {
                const auto f = td::Split(lines[i], L'|');
                if (f.size() < 6)
                    continue;
                Todo t;
                t.id = (int)td::ToLL(f[0]);
                if (t.id <= 0)
                    continue;
                t.done = f[1] == L"1";
                t.created = td::ToLL(f[4]);
                t.text = td::ClampName(td::Unesc(f[5]), 200);
                maxId = std::max(maxId, t.id);
                todos.push_back(std::move(t));
            }
            nextTodoId = std::max(maxId + 1, Wh_GetIntValue(L"todoNext", 1));
        }

        // Newest first. Completed tasks are listed separately, below the open ones.
        std::vector<int> TodoIndices(bool done) const
        {
            std::vector<int> idx;
            for (int i = (int)todos.size() - 1; i >= 0; --i)
                if (todos[i].done == done)
                    idx.push_back(i);
            return idx;
        }
        // Bottom edge of the page content (page coordinates), for the scroll range.
        float TodoBottom() const
        {
            const std::vector<int> a = TodoIndices(false), d = TodoIndices(true);
            float y = 88.f + kTodoDropH * todoDropK + 26.f + 12.f;
            const bool showA = todoFilter != 2, showD = todoFilter != 1 && !d.empty();
            if (showA)
                y += (float)a.size() * kTodoPitch;
            if (showD)
                y += kTodoSectionH + (float)d.size() * kTodoPitch;
            if ((!showA || a.empty()) && !showD)
                y += 40.f; // the "nothing here" line
            return y;
        }

        // The input drops down (open) or folds away (closed) with a short ease.
        float TodoDrop()
        {
            if (todoDropStart)
            {
                const float t = Clamp01((float)(MonoMs() - todoDropStart) / 220.f);
                const float to = todoDropOpen ? 1.f : 0.f;
                todoDropK = todoDropFrom + (to - todoDropFrom) * EaseInOutCubic(t);
                if (t >= 1.f)
                {
                    todoDropK = to;
                    todoDropStart = 0;
                    StopFrames(hwnd, TIMER_TODO_ANIM);
                }
            }
            return todoDropK;
        }
        void SetTodoDrop(bool open)
        {
            if (open)
                pendingFocus = E_TODO; // the cursor is in the box straight away, even while it is still dropping
            if (todoDropOpen == open)
                return;
            todoDropOpen = open;
            todoDropFrom = todoDropK;
            todoDropStart = MonoMs();
            StartFrames(hwnd, TIMER_TODO_ANIM);
            if (open)
                ScrollTo(0.f);
            else
            {
                todoEditId = 0;
                SetWindowTextW(edits[E_TODO], L"");
            }
        }

        void AddTodoFromInput()
        {
            const std::wstring text = td::ClampName(rich::Trim(EditText(E_TODO)), 200);
            if (text.empty())
                return;
            if (todoEditId)
            { // saving an edit
                if (Todo *t = FindTodo(todoEditId))
                    t->text = text;
                SaveTodos();
                SetTodoDrop(false);
                ResizePanelToContent();
                Invalidate();
                return;
            }
            if (todos.size() >= kMaxTodos)
            {
                SetStatus(L"The task list is full");
                return;
            }
            Todo t;
            t.id = nextTodoId++;
            t.text = text;
            t.created = td::WallMs() / 1000;
            todos.push_back(std::move(t));
            SetWindowTextW(edits[E_TODO], L"");
            pendingFocus = E_TODO; // ready for the next task
            SaveTodos();
            ResizePanelToContent();
            Invalidate();
        }

        // One small icon button (header and task rows share it).
        void TodoIcon(D2D1_RECT_F r, int id, int param, const wchar_t *glyph, Col c, bool armed = false)
        {
            const float hov = HoverAmount(id, param);
            if (armed)
                RoundFill(r, 6.f, Mix(pal.danger, pal.dangerHover, hov));
            else if (hov > 0.001f)
                RoundFill(r, 6.f, Fade(pal.cardHover, hov));
            Text(glyph, r, 13.f, 400, armed ? Hex(0xFFFFFF) : c, 1, 1, true);
            AddHit(r, id, param);
        }

        void PaintTodoRow(const Todo &t, float y)
        {
            const D2D1_RECT_F row = RF(16, y, 340, kTodoRow);
            RoundFill(row, 8.f, Mix(pal.card, pal.cardHover, HoverAmount(ID_TD_ROW, t.id)));
            RoundStroke(row, 8.f, pal.border, 1.f);
            AddHit(row, ID_TD_ROW, t.id);

            const float cx = 36.f, cy = y + kTodoRow / 2;
            if (t.done)
            {
                Circle(cx, cy, 8.5f, pal.accent);
                Text(L"\uE73E", RF(cx - 8.5f, cy - 8.5f, 17, 17), 9.5f, 400, pal.onAccent, 1, 1, true);
            }
            else
                CircleStroke(cx, cy, 8.f, Mix(pal.sub, pal.accent, HoverAmount(ID_TD_CHECK, t.id)), 1.5f);
            AddHit(RF(cx - 16, cy - 16, 32, 32), ID_TD_CHECK, t.id);

            const std::wstring title = FitText(t.text, 13.f, 600, 222.f);
            TextRaw(title, RF(56, y + 4, 226, 18), 13.f, 600, t.done ? pal.sub : pal.text, 0, 1);
            if (t.done)
                Line(56, y + 13, 56 + MeasureText(title, 13.f, 600), y + 13, Fade(pal.sub, 0.9f), 1.f);
            Text(TodoStamp(t.created), RF(56, y + 22, 226, 14), 10.5f, 400, pal.sub, 0, 1);

            const bool armed = todoDelArmedId == t.id && MonoMs() < todoDelArmedUntil;
            TodoIcon(RF(288, y + 6, 28, 28), ID_TD_EDIT, t.id, L"\uE70F", pal.sub);
            TodoIcon(RF(320, y + 6, 28, 28), ID_TD_DEL, t.id, L"\uE74D", pal.sub, armed);
        }

        void PaintTodo()
        {
            const float baseOpacity = drawOpacity;
            const float k = TodoDrop();
            const ULONGLONG now = MonoMs();
            const bool clearArmed = todoClearArmedUntil && now < todoClearArmedUntil;

            // header: title, then exactly two icons - add (turns into a cross while the input is open) and delete all
            Text(L"Tasks", RF(14, 52, 100, 32), 17.f, 600, pal.text, 0, 1);
            if (clearArmed)
                Text(L"Click again to delete all tasks", RF(100, 52, 182, 32), 11.5f, 400, pal.danger, 2, 1);
            TodoIcon(RF(288, 54, 32, 28), ID_TD_PLUS, 0, todoDropOpen ? L"\uE711" : L"\uE710", pal.text);
            TodoIcon(RF(324, 54, 32, 28), ID_TD_TRASH, 0, L"\uE74D", pal.text, clearArmed);

            // the drop-down input
            if (k > 0.002f)
            {
                const float fh = 34.f * k;
                UseEdit(E_TODO, RF(16, 88, 292, fh), 10.f, std::min(6.f, fh * 0.18f));
                IconBtn(339.f, 88.f + fh / 2, 34.f * k, ID_TD_ADD, 0, todoEditId ? L"\uE73E" : L"\uE710", 1, 14.f * k);
            }

            // "View" label on the left, the filter chips on the right
            const float fy = 88.f + kTodoDropH * k;
            Text(L"View", RF(18, fy, 80, 26), 12.f, 400, pal.sub, 0, 1);
            Chip(RF(190, fy, 44, 26), ID_TD_FILTER, 0, L"All", todoFilter == 0);
            Chip(RF(240, fy, 58, 26), ID_TD_FILTER, 1, L"Active", todoFilter == 1);
            Chip(RF(304, fy, 52, 26), ID_TD_FILTER, 2, L"Done", todoFilter == 2);

            float y = fy + 26.f + 12.f;
            const std::vector<int> active = TodoIndices(false), done = TodoIndices(true);
            const bool showA = todoFilter != 2, showD = todoFilter != 1 && !done.empty();
            if (showA)
                for (int ix : active)
                {
                    PaintTodoRow(todos[ix], y);
                    y += kTodoPitch;
                }
            if (showD)
            { // completed tasks sink below their own sub-header and are shown dimmed
                Text(L"Completed tasks", RF(18, y, 200, 30), 12.5f, 600, pal.sub, 0, 1);
                Btn(RF(286, y + 2, 70, 26), ID_TD_CLEARDONE, 0, L"Delete", 0, 12.f);
                y += kTodoSectionH;
                drawOpacity = baseOpacity * 0.5f;
                for (int ix : done)
                {
                    PaintTodoRow(todos[ix], y);
                    y += kTodoPitch;
                }
                drawOpacity = baseOpacity;
            }
            if ((!showA || active.empty()) && !showD)
            {
                const wchar_t *msg = todos.empty() ? L"No tasks yet. Tap + to add one." : todoFilter == 2 ? L"No completed tasks."
                                                                                                          : L"No active tasks.";
                Text(msg, RF(24, y + 4, 324, 30), 13.f, 400, pal.sub, 1, 1);
            }
        }

        // ---- settings ------------------------------------------------------------------------------------------------
        void SettingRow(float y, float h, const wchar_t *title, const wchar_t *desc)
        {
            D2D1_RECT_F r = RF(16, y, 340, h);
            RoundFill(r, 8.f, pal.card);
            RoundStroke(r, 8.f, pal.border, 1.f);
            Text(title, RF(30, y + 9, 260, 20), 14.f, 600, pal.text, 0, 1);
            if (desc && *desc)
                Text(desc, RF(30, y + 30, 310, 18), 11.f, 400, pal.sub, 0, 1);
        }

        // Sound picker row: previous / name / next, and an audition button.
        void SoundRow(float y, const wchar_t *title, int sound, int idPick, int idPlay)
        {
            SettingRow(y, 78, title, L"");
            FlatIcon(RF(30, y + 36, 32, 32), idPick, 0, L"\uE76B", 12.f);
            Text(td::kSoundNames[std::min(td::kSoundCount - 1, std::max(0, sound))], RF(62, y + 36, 190, 32), 13.f, 600, pal.text, 1, 1);
            FlatIcon(RF(252, y + 36, 32, 32), idPick, 1, L"\uE76C", 12.f);
            IconBtn(318, y + 52, 32, idPlay, 0, L"\uE768", 1, 12.f);
        }

        float AboutT() const { return aboutA.Value(kAboutMs, false); } // already eased
        float AboutHeight(float t = -1.f) const
        {
            if (t < 0.f)
                t = AboutT();
            return 62.f + (272.f - 62.f) * t;
        }

        void PaintAbout(float y)
        {
            const float t = AboutT();
            const D2D1_RECT_F card = RF(16, y, 340, AboutHeight(t));
            const D2D1_RECT_F head = RF(16, y, 340, 62);
            const float hov = HoverAmount(ID_ABOUT_TOGGLE);
            RoundFill(card, 8.f, Mix(pal.card, pal.cardHover, hov * (1.f - t)));
            RoundStroke(card, 8.f, pal.border, 1.f);
            AddHit(head, ID_ABOUT_TOGGLE);

            rt->PushAxisAlignedClip(Inset(card, 1, 1), D2D1_ANTIALIAS_MODE_ALIASED);
            // Collapsed header: name + copyright on the left, version + chevron on the right.
            const float a0 = 1.f - Clamp01(t * 2.2f);
            Text(WK_NAME, RF(30, y + 10, 200, 22), 14.5f, 600, Fade(pal.text, a0), 0, 1);
            Text(WK_COPYRIGHT, RF(30, y + 32, 220, 20), 11.f, 400, Fade(pal.sub, a0), 0, 1);
            Text(L"v" WK_VERSION, RF(236, y + 10, 70, 42), 12.f, 400, Fade(pal.sub, a0), 2, 1);

            // Expanded content uses a single left edge and a consistent row rhythm.
            const float a1 = Clamp01((t - 0.35f) / 0.65f);
            Text(L"About " WK_NAME, RF(30, y + 10, 240, 22), 14.5f, 600, Fade(pal.text, a1), 0, 1);
            Text(WK_TAGLINE, RF(30, y + 33, 310, 20), 11.5f, 400, Fade(pal.sub, a1), 0, 1);

            const wchar_t *rowName[3] = {L"Version", L"Developer", L"License"};
            const wchar_t *rowValue[3] = {WK_VERSION, WK_DEVELOPER, WK_LICENSE};
            for (int i = 0; i < 3; ++i)
            {
                const float ry = y + 68 + 25.f * (float)i;
                Text(rowName[i], RF(30, ry, 82, 22), 12.5f, 400, Fade(pal.sub, a1), 0, 1);
                Text(rowValue[i], RF(122, ry, 220, 22), 12.5f, 400, Fade(pal.text, a1), 0, 1);
            }

            // Icon (16 px) + 8 px + label are centred as one group inside the button, on the button's middle line.
            auto labelGroup = [&](const D2D1_RECT_F &b, const wchar_t *label, float &iconCx, float &iconCy)
            {
                const float iconW = 16.f, gap = 8.f, tw = MeasureText(i18n::Tr(label), 12.f, 600);
                const float x0 = b.left + ((b.right - b.left) - (iconW + gap + tw)) / 2;
                iconCx = x0 + iconW / 2;
                iconCy = (b.top + b.bottom) / 2;
                Text(label, RF(x0 + iconW + gap, b.top, tw + 4.f, b.bottom - b.top), 12.f, 600, Fade(pal.text, a1), 0, 1);
            };

            if (a1 > 0.01f)
            {
                // Two equal-width links, aligned to the same inner margins as the metadata rows.
                const D2D1_RECT_F windhawk = RF(30, y + 152, 152, 34);
                const D2D1_RECT_F github = RF(190, y + 152, 152, 34);
                const Col logoWhite = Fade(C(0.96f, 0.96f, 0.96f), a1);

                const float windhawkHover = HoverAmount(ID_ABOUT_WINDHAWK);
                const Col windhawkFill = Fade(Mix(pal.cardHover, pal.accent, 0.16f + 0.14f * windhawkHover), a1);
                RoundFill(windhawk, 6.f, windhawkFill);
                RoundStroke(windhawk, 6.f, Fade(Mix(pal.border, pal.accent, 0.35f + 0.25f * windhawkHover), a1), 1.f);

                // Clean, scalable website/globe icon using the built-in Windows icon font.
                float wx, wy;
                labelGroup(windhawk, L"Windhawk Page", wx, wy);
                Text(L"\uE774", RF(wx - 11.f, wy - 12.f, 22.f, 24.f), 15.f, 400, logoWhite, 1, 1, true);

                const float githubHover = HoverAmount(ID_ABOUT_GITHUB);
                RoundFill(github, 6.f, Fade(Mix(pal.cardHover, pal.accent, 0.16f + 0.14f * githubHover), a1));
                RoundStroke(github, 6.f, Fade(Mix(pal.border, pal.accent, 0.35f + 0.25f * githubHover), a1), 1.f);

                // Small Octocat-inspired GitHub mark, drawn with the existing Direct2D primitives.
                float gx, gy;
                labelGroup(github, L"GitHub Repo", gx, gy);
                const Col githubBg = Fade(Mix(pal.cardHover, pal.accent, 0.16f + 0.14f * githubHover), a1);
                Circle(gx, gy, 5.7f, Fade(pal.text, a1));
                Line(gx - 4.0f, gy - 2.3f, gx - 5.0f, gy - 6.3f, Fade(pal.text, a1), 2.2f);
                Line(gx - 5.0f, gy - 6.3f, gx - 1.5f, gy - 4.8f, Fade(pal.text, a1), 2.2f);
                Line(gx + 4.0f, gy - 2.3f, gx + 5.0f, gy - 6.3f, Fade(pal.text, a1), 2.2f);
                Line(gx + 5.0f, gy - 6.3f, gx + 1.5f, gy - 4.8f, Fade(pal.text, a1), 2.2f);
                Circle(gx - 1.9f, gy - 0.4f, 0.65f, githubBg);
                Circle(gx + 1.9f, gy - 0.4f, 0.65f, githubBg);
                Line(gx - 1.8f, gy + 4.4f, gx - 2.3f, gy + 6.4f, Fade(pal.text, a1), 1.8f);
                Line(gx + 1.8f, gy + 4.4f, gx + 2.3f, gy + 6.4f, Fade(pal.text, a1), 1.8f);

                if (t > 0.6f)
                {
                    AddHit(windhawk, ID_ABOUT_WINDHAWK);
                    AddHit(github, ID_ABOUT_GITHUB);
                }
            }

            if (a1 > 0.01f)
            {
                // Full-width third button, under the two links (same inner margins, same fill and outline).
                const D2D1_RECT_F issues = RF(30, y + 194, 312, 34);
                const float issuesHover = HoverAmount(ID_ABOUT_ISSUES);
                RoundFill(issues, 6.f, Fade(Mix(pal.cardHover, pal.accent, 0.16f + 0.14f * issuesHover), a1));
                RoundStroke(issues, 6.f, Fade(Mix(pal.border, pal.accent, 0.35f + 0.25f * issuesHover), a1), 1.f);
                float ix, iy;
                labelGroup(issues, L"Report a bug or suggest a feature", ix, iy); // a small "!" in a ring
                CircleStroke(ix, iy, 7.f, Fade(pal.text, a1), 1.5f);
                Text(L"!", RF(ix - 7, iy - 8, 14, 16), 11.f, 700, Fade(pal.text, a1), 1, 1);
                if (t > 0.6f)
                    AddHit(issues, ID_ABOUT_ISSUES);
            }

            Fill(RF(30, y + 240, 312, 1), Fade(pal.border, a1));
            Text(WK_COPYRIGHT, RF(30, y + 246, 312, 22), 11.f, 400, Fade(pal.sub, a1), 0, 1);
            rt->PopAxisAlignedClip();
            // Chevron (rotates by swapping glyphs half-way).
            Text(t < 0.5f ? L"\uE70D" : L"\uE70E", RF(316, y + 10, 28, 42), 11.f, 400, pal.sub, 1, 1, true);
        }

        void PaintSettings()
        {
            float y = 58;
            auto nav = [&](const wchar_t *t, const wchar_t *d, int id)
            {
                const D2D1_RECT_F cr = RF(16, y, 340, 56);
                SettingRow(y, 56, t, d);
                const float ch = HoverAmount(id);
                if (ch > 0.001f)
                    RoundFill(cr, 8.f, Fade(pal.cardHover, ch * 0.6f));
                Text(L"\uE76C", RF(316, y, 28, 56), 11.f, 400, pal.sub, 1, 1, true);
                AddHit(cr, id);
                y += 64;
            };
            nav(L"General settings", L"Tabs, time format, horizontal position and look", ID_ST_GENSET);
            nav(L"Notification settings", L"Notification icon and panel", ID_ST_NOTSET);
            nav(L"Calendar settings", L"Events, calendars, import and Google sync", ID_ST_CALSET);
            Btn(RF(16, y, 340, 38), ID_ST_SYNC, 0, syncBusy ? L"Syncing time\u2026" : L"Sync time now", 0, 13.5f);
            y += 38 + 30; // a little air between the function and the About card
            settingsAboutTop = y;
            PaintAbout(y);
        }

        void PaintNotifSettings()
        {
            auto &S = td::g_set;
            SubHeader(L"Notification settings");
            float y = 92.f;
            SettingRow(y, 70, L"Notification panel", L"");
            Chip(RF(30, y + 36, 150, 26), ID_ST_NOTIFMODE, 0, L"Separate panel", S.notifMode.load() == 0);
            Chip(RF(192, y + 36, 150, 26), ID_ST_NOTIFMODE, 1, L"Above TrayNest", S.notifMode.load() == 1);
            y += 78;
            SettingRow(y, 88, L"Notification icon", L"Off, always shown, or only with notifications");
            Chip(RF(30, y + 52, 98, 26), ID_ST_BELL, 0, L"Off", S.showBell.load() == 0);
            Chip(RF(137, y + 52, 98, 26), ID_ST_BELL, 1, L"On", S.showBell.load() == 1);
            Chip(RF(244, y + 52, 98, 26), ID_ST_BELL, 2, L"When notified", S.showBell.load() == 2);
            y += 96;
            SettingRow(y, 70, L"Icon position", L"");
            Chip(RF(30, y + 36, 150, 26), ID_ST_BELLSIDE, 0, L"Left of the clock", S.bellSide.load() == 0);
            Chip(RF(192, y + 36, 150, 26), ID_ST_BELLSIDE, 1, L"Right of the clock", S.bellSide.load() == 1);
            y += 78;
            calSetBottom = y + 12.f;
        }

        // ---- General settings: tabs can be dragged into a new order, the panel position is a slider ----
        int tabDragId = -1, tabDragSlot = 0;
        bool tabDragging = false, posDrag = false;
        void CancelDrags()
        { // the mouse was taken away mid-drag (another window, a menu, Alt+Tab, the panel closing): nothing stays held or hidden
            if (posDrag)
            {
                posDrag = false;
                td::g_set.Save();
            }
            const bool was = tabDragging;
            tabDragId = -1;
            tabDragging = false;
            if (was)
                Invalidate();
        }
        float tabDragDownX = 0.f, tabDragDownY = 0.f, tabDragX = 0.f, tabDragY = 0.f, tabChipsTop = 0.f;
        int PosMax() const
        { // screen pixels between the right and the left position of the panel on this monitor
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi))
                return 400;
            const float s = Scale();
            return std::max(0, (int)(mi.rcWork.right - mi.rcWork.left) - (int)std::lround(kPanelW * s) - 2 * (int)std::lround(12.f * s));
        }
        void SetPosFromX(float x)
        { // the thumb on the right = the panel on the right
            td::g_set.panelX = (int)std::lround((1.f - std::min(1.f, std::max(0.f, (x - 68.f) / 236.f))) * (float)PosMax());
            Invalidate();
        }
        int TabSlotAt(float x, float y) const
        {
            const int col = std::max(0, std::min(2, (int)((x - 30.f) / 106.f))), row = std::max(0, std::min(1, (int)((y - tabChipsTop) / 32.f)));
            return std::min(row * 3 + col, kTabs - 2);
        }
        void CommitTabDrag()
        {
            std::vector<int> ord;
            for (int k = 0; k < kTabs; ++k)
                if (kTabOrder[k] != TAB_SETTINGS && kTabOrder[k] != tabDragId)
                    ord.push_back(kTabOrder[k]);
            ord.insert(ord.begin() + std::min<size_t>((size_t)tabDragSlot, ord.size()), tabDragId);
            for (size_t k = 0; k < ord.size(); ++k)
                kTabOrder[k] = ord[k];
            kTabOrder[kTabs - 1] = TAB_SETTINGS;
            SaveTabOrder();
            LayoutTabs();
            InitTabAnim();
        }

        // One file with the notes, tasks, alarms, timer presets and local calendars (nothing from Google mode).
        void BackupExport()
        {
            std::wstring path;
            if (!cal::PickSaveFile(hwnd, L"TrayNest backup.wkbak", path, L"TrayNest backup (*.wkbak)\0*.wkbak\0", L"wkbak", L"Export TrayNest data"))
                return;
            FlushNote();
            std::wstring o = L"WKBACKUP1\n";
            for (const Note &n : notes)
                o += L"NOTE|" + std::to_wstring(n.id) + L"|" + std::to_wstring(n.modified) + L"|" + td::Esc(n.title) + L"|" + td::Esc(n.body) + L"\n";
            for (const Todo &t : todos)
                o += L"TODO|" + std::to_wstring(t.id) + L"|" + (t.done ? L"1" : L"0") + L"|" + std::to_wstring(t.created) + L"|" + td::Esc(t.text) + L"\n";
            o += td::g_eng.BackupLines();
            o += L"CAL\n"; // everything after this line is the local calendar store
            std::string data = cal::ToUtf8(o);
            data += cal::BackupLocal();
            SetStatus(cal::WriteFileAtomic(path, data, false) ? L"Backup saved" : L"Could not write the file");
        }
        void BackupRestore()
        {
            std::wstring path;
            if (!cal::PickOpenFile(hwnd, path, L"TrayNest backup (*.wkbak)\0*.wkbak\0All files\0*.*\0", L"Restore TrayNest data"))
                return;
            std::string raw;
            const size_t cut = cal::ReadFileAll(path, raw, 64u << 20) ? raw.find("\nCAL\n") : std::string::npos;
            if (cut == std::string::npos || raw.compare(0, 10, "WKBACKUP1\n") != 0)
            {
                SetStatus(L"This is not a TrayNest backup");
                return;
            }
            {
                cal::ModalGuard mg;
                if (MessageBoxW(hwnd, i18n::Tr(L"Replace your notes, tasks, alarms, timer presets and local calendars with this backup?"), L"TrayNest",
                                MB_YESNO | MB_ICONQUESTION) != IDYES)
                    return;
            }
            const std::vector<std::wstring> lines = td::Split(cal::FromUtf8(raw.substr(0, cut + 1)), L'\n');
            std::vector<Note> nn;
            std::vector<Todo> tt;
            int maxT = 0;
            for (size_t i = 1; i < lines.size(); ++i)
            {
                const auto f = td::Split(lines[i], L'|');
                if (f.size() < 5)
                    continue;
                if (f[0] == L"NOTE")
                {
                    Note n;
                    n.id = (int)td::ToLL(f[1]);
                    if (n.id <= 0)
                        continue;
                    n.modified = td::ToLL(f[2]);
                    n.title = td::Unesc(f[3]);
                    n.body = td::Unesc(f[4]);
                    nn.push_back(std::move(n));
                }
                else if (f[0] == L"TODO" && tt.size() < kMaxTodos)
                {
                    Todo t;
                    t.id = (int)td::ToLL(f[1]);
                    if (t.id <= 0)
                        continue;
                    t.done = f[2] == L"1";
                    t.created = td::ToLL(f[3]);
                    t.text = td::ClampName(td::Unesc(f[4]), 200);
                    maxT = std::max(maxT, t.id);
                    tt.push_back(std::move(t));
                }
            }
            if (!cal::RestoreLocal(raw.substr(cut + 5)))
            {
                SetStatus(L"The calendars in this backup could not be read");
                return;
            }
            FlushNote();
            const std::wstring notesDir = NotesDir();
            bool notesOk = !notesDir.empty() && EnsureDirTree(notesDir);
            if (notesOk)
            {
                for (const Note &o : notes) // the backup replaces the notes that are loaded from the vault
                {
                    const std::wstring abs = AbsForRel(notesDir, o.path);
                    if (GetFileAttributesW(abs.c_str()) != INVALID_FILE_ATTRIBUTES)
                        DeleteFileW(abs.c_str());
                }
                for (const Note &bn : nn)
                {
                    const std::wstring stem = UniqueNoteStem(notesDir, SanitizeNoteStem(bn.title));
                    const std::wstring abs = AbsForRel(notesDir, stem + L".md");
                    std::wstring text = NoteNormalizeLf(bn.body);
                    if (bn.body.find(L"\r\n") != std::wstring::npos)
                        text = NoteApplyCrlf(text);
                    if (!cal::WriteFileAtomic(abs, WideToUtf8(text), false))
                    {
                        notesOk = false;
                        break;
                    }
                    if (bn.modified > 0)
                        SetNoteFileMtime(abs, bn.modified);
                }
            }
            notes.clear();
            noteIds.clear();
            curNote = 0;
            noteView = 0;
            noteDirty = false;
            docValid = false;
            nextNoteId = 1;
            if (notesOk)
                RefreshNotesFromDisk(false);
            ++noteVersion;
            todos = std::move(tt);
            nextTodoId = std::max(nextTodoId, maxT + 1);
            SaveTodos();
            td::g_eng.RestoreLines(lines);
            tb::PostRefreshAll();
            ResizePanelToContent();
            Invalidate();
            SetStatus(notesOk ? L"Backup restored" : L"Backup restored, but notes could not be written");
        }

        void PaintGeneralSettings()
        {
            auto &S = td::g_set;
            SubHeader(L"General settings");
            float y = 92.f;
            SettingRow(y, 56, L"Taskbar previews", L"Stopwatch / timer next to the clock");
            UiWindow::Toggle(302, y + 18, ID_ST_PREVIEW, S.showPreviews.load() != 0);
            y += 64;

            SettingRow(y, 70, L"Language", L"Applies immediately");
            FlatIcon(RF(30, y + 36, 32, 32), ID_ST_LANG, -1, L"\uE76B", 12.f);
            TextRaw(i18n::PackName(i18n::CurrentPackIndex()), RF(66, y + 36, 200, 32), 13.f, 600, pal.text, 1, 1);
            FlatIcon(RF(278, y + 36, 32, 32), ID_ST_LANG, 1, L"\uE76C", 12.f);
            y += 78;

            SettingRow(y, 122, L"Visible tabs", L"Click to show or hide, drag to reorder");
            {
                std::vector<int> ord;
                for (int k = 0; k < kTabs; ++k)
                    if (kTabOrder[k] != TAB_SETTINGS) // Settings always stays, so it can always be turned back on
                        ord.push_back(kTabOrder[k]);
                if (tabDragging)
                { // live preview: the dragged tab already sits in its new slot
                    ord.erase(std::find(ord.begin(), ord.end(), tabDragId));
                    ord.insert(ord.begin() + std::min<size_t>((size_t)tabDragSlot, ord.size()), tabDragId);
                }
                tabChipsTop = y + 52.f;
                for (size_t n = 0; n < ord.size(); ++n)
                    if (!(tabDragging && ord[n] == tabDragId))
                        Chip(RF(30.f + (float)(n % 3) * 106.f, tabChipsTop + (float)(n / 3) * 32.f, 100, 26), ID_ST_TAB, ord[n], kTabNames[ord[n]], TabVisible(ord[n]));
                if (tabDragging)
                    Chip(RF(tabDragX - 50.f, tabDragY - 13.f, 100, 26), ID_ST_TAB, tabDragId, kTabNames[tabDragId], TabVisible(tabDragId));
            }
            y += 130;

            SettingRow(y, 70, L"Time format", L"");
            Chip(RF(30, y + 36, 150, 26), ID_ST_FORMAT, 0, L"12-hour", !S.Use24());
            Chip(RF(192, y + 36, 150, 26), ID_ST_FORMAT, 1, L"24-hour", S.Use24());
            y += 78;
            SettingRow(y, 56, L"Clock with seconds", L"At the top of the Calendar page");
            UiWindow::Toggle(302, y + 18, ID_ST_SECS, S.showSeconds.load() != 0);
            y += 64;
            SettingRow(y, 70, L"Panel material", L""); // only visible effect when Windows transparency effects are on
            Chip(RF(30, y + 36, 150, 26), ID_ST_ACRYLIC, 1, L"Acrylic blur", S.acrylic.load() != 0);
            Chip(RF(192, y + 36, 150, 26), ID_ST_ACRYLIC, 0, L"Simple", S.acrylic.load() == 0);
            y += 78;
            {
                const int mx = PosMax(), cur = std::min(S.panelX.load(), mx);
                SettingRow(y, 92, L"Panel horizontal position", L"Slide along the screen. Right is the default.");
                Text(cur == 0 ? L"Right edge" : cur >= mx ? L"Left edge"
                                                          : td::Fmt(L"%d px from right", cur),
                     RF(190, y + 9, 150, 20), 12.f, 600, pal.sub, 2, 1);
                FlatIcon(RF(30, y + 52, 30, 30), ID_ST_POSX, 0, L"\uE738", 12.f);
                FlatIcon(RF(312, y + 52, 30, 30), ID_ST_POSX, 1, L"\uE710", 12.f);
                const float f = mx > 0 ? 1.f - (float)cur / (float)mx : 1.f;
                RoundFill(RF(68, y + 65, 236, 4), 2.f, pal.track);
                RoundFill(RF(68, y + 65, 236.f * f, 4), 2.f, pal.accent);
                Circle(68.f + 236.f * f, y + 67, 8.f, pal.accent);
                AddHit(RF(60, y + 52, 252, 30), ID_ST_POSX, 2);
                y += 100;
            }
            SettingRow(y, 70, L"Preview layout", L"");
            Chip(RF(30, y + 36, 150, 26), ID_ST_LAYOUT, 0, L"Side by side", S.stacked.load() == 0);
            Chip(RF(192, y + 36, 150, 26), ID_ST_LAYOUT, 1, L"Stacked (compact)", S.stacked.load() == 1);
            y += 78;
            SoundRow(y, L"Default timer sound", S.timerSound.load(), ID_ST_TSOUND, ID_ST_TSOUND_PLAY);
            y += 86;
            SoundRow(y, L"Default alarm sound", S.alarmSound.load(), ID_ST_ASOUND, ID_ST_ASOUND_PLAY);
            y += 86;
            {
                const std::wstring ndir = NotesDir();
                SettingRow(y, 108, L"Notes folder", L"Markdown files, editable in any local editor");
                TextRaw(FitText(ndir, 11.f, 400, 310.f), RF(30, y + 49, 310, 16), 11.f, 400, pal.sub, 0, 1);
                Chip(RF(30, y + 72, 150, 26), ID_ST_NOTESDIR, 0, L"Change\u2026", false);
                Chip(RF(192, y + 72, 150, 26), ID_ST_NOTESDIR, 1, L"Open folder", false);
                y += 116;
            }
            SettingRow(y, 88, L"Backup", L"Notes, tasks, alarms, presets, local calendars");
            Chip(RF(30, y + 52, 150, 26), ID_ST_BACKUP, 0, L"Export\u2026", false);
            Chip(RF(192, y + 52, 150, 26), ID_ST_RESTORE, 0, L"Restore\u2026", false);
            y += 96;
            calSetBottom = y + 12.f;
        }

        // ---------------------------------------------------------------- input
        void TabWheel(float delta, bool horizontal)
        {
            if (TabMax() < 0.5f)
                return;
            const float d = horizontal ? delta : -delta; // wheel up scrolls the bar left
            tabScrollA.Go(std::min(TabMax(), std::max(0.f, tabScrollA.to + d * 0.45f)), TabScrollNow());
            StartTabTimer();
        }

        void OnWheel(int delta, float x, float y, bool horizontal) override
        {
            ScrollUnits((float)delta, x, y, horizontal, (delta % WHEEL_DELTA) == 0);
        }

        // delta is in wheel units (WHEEL_DELTA = one notch = kWheelPx px). Precision touchpads pass fractions straight
        // through, so slow finger movement is neither rounded to whole steps nor amplified.
        void ScrollUnits(float delta, float, float y, bool horizontal, bool discrete)
        {
            if (delta == 0.f || (collapsed && stackK > 0.5f))
                return;
            if (y < 47.f)
            {
                TabWheel(delta, horizontal);
                return;
            } // mouse wheel / touchpad over the tab bar
            if (horizontal || y >= ContentViewportBottom())
                return;
            if (tab == 1)
            { // only the lap list scrolls; the clock and controls stay put
                if (y < kLapRegionTop || snap.laps.empty())
                    return;
                lapSm.target = std::min(LapMax(), std::max(0.f, lapSm.target - delta * (kWheelPx / (float)WHEEL_DELTA)));
                KickScroll();
                return;
            }
            if (tab == 4 && noteView == 1)
            {
                if (y >= 88.f)
                    PreviewScrollTo(prevSm.target - delta * (kWheelPx / (float)WHEEL_DELTA));
                return;
            }
            if (tab == 4 && noteView == 2)
            { // editor: three lines per notch, smooth glide
                if (y >= 88.f)
                    EditorWheel(delta);
                return;
            }
            if (tab == 0 && evView == 2 && edits[E_EV_DESC])
            { // the event description scrolls like the note editor (smooth glide, three lines per notch) while the pointer is over it
                POINT cp{};
                RECT er{};
                if (IsWindowVisible(edits[E_EV_DESC]) && GetCursorPos(&cp) && GetWindowRect(edits[E_EV_DESC], &er) && PtInRect(&er, cp))
                {
                    EditorWheel(delta);
                    return;
                }
            }
            if (PanelScrollMax() > 0.5f)
            { // continuous: precision touchpads deliver many small deltas
                ScrollTo(panelScrollTarget - delta * (kWheelPx / (float)WHEEL_DELTA));
                return;
            }
            if (tab == 0 && evView == 0)
                CalWheel(delta, discrete); // calendar: weeks (month view) or pages slide smoothly
        }

        void OnClick(int id, int param, bool right) override
        {
            if (right)
            {
                if (id == ID_TM_PRESET && param >= 0 && param < (int)snap.presets.size())
                {
                    presetDeleteIndex = param;
                    Invalidate(); // reveal only that preset's remove affordance in place
                }
                return;
            }
            switch (id)
            {
            case ID_TAB:
                SelectTab(param);
                return;
            case ID_EV_BACK:
            case ID_EV_ADD:
            case ID_EV_ROW:
            case ID_EV_SAVE:
            case ID_EV_CANCEL:
            case ID_EV_DELETE:
            case ID_EV_ALLDAY:
            case ID_EV_COLOR:
            case ID_EV_CAL:
            case ID_EV_REPEAT:
            case ID_EV_SCOPE:
                EvClick(id, param);
                return;
            case ID_ST_CALSET:
                OpenCalSettings();
                return;
            case ID_ST_NOTSET:
                OpenCalSettings(2);
                return;
            case ID_ST_GENSET:
                OpenCalSettings(3);
                return;
            case ID_CS_BACK:
            case ID_CS_MODE:
            case ID_CS_ALLON:
            case ID_CS_ALLOFF:
            case ID_CS_VIS:
            case ID_CS_ROW:
            case ID_CS_COLOR:
            case ID_CS_RENAME:
            case ID_CS_REPEAT:
            case ID_CS_DELETE:
            case ID_CS_CLEAR:
            case ID_CS_EXPORT:
            case ID_CS_REFRESH:
            case ID_CS_NEW:
            case ID_CS_NEWADD:
            case ID_CS_IMPORT:
            case ID_CS_URLIMPORT:
            case ID_CS_SAVECRED:
            case ID_CS_CONNECT:
            case ID_CS_DISC:
            case ID_CS_SYNC:
            case ID_CS_PROV:
            case ID_CS_HELP:
            case ID_CS_LINK:
                CsClick(id, param);
                return;
            case ID_CAL_PREV:
            case ID_CAL_NEXT:
            case ID_CAL_HDR:
            case ID_CAL_CELL:
            case ID_CAL_TODAY:
            case ID_CAL_NEW:
            case ID_CAL_SYNC:
                CalClick(id, param);
                return;
            case ID_SW_TOGGLE:
                td::g_eng.SwToggle();
                tb::PostRefreshAll();
                break;
            case ID_SW_LAP:
                td::g_eng.SwLap();
                break;
            case ID_SW_RESET:
                td::g_eng.SwReset();
                tb::PostRefreshAll();
                break;
            case ID_TM_STEP:
            {
                const int field = param / 2, dir = (param % 2) ? 1 : -1;
                if (field == 0)
                    StepEdit(E_TH, dir, 0, 99);
                else
                    StepEdit(E_TM + field - 1, dir, 0, 59);
                return;
            }
            case ID_TM_START:
                StartTimerFromEdits();
                tb::PostRefreshAll();
                break;
            case ID_TM_PRESET:
                presetDeleteIndex = -1;
                ApplyPreset(param);
                break;
            case ID_TM_PRESET_DELETE:
                if (param >= 0 && param < (int)snap.presets.size())
                {
                    td::g_eng.PresetDelete((size_t)param);
                    presetDeleteIndex = -1;
                    snap = td::g_eng.Snapshot();
                }
                break;
            case ID_TM_SAVEPRESET:
                SavePresetFromEdits();
                break;
            case ID_TM_TOGGLE:
                td::g_eng.TimerToggle(param);
                tb::PostRefreshAll();
                break;
            case ID_TM_CANCEL:
                td::g_eng.TimerCancel(param);
                tb::PostRefreshAll();
                break;
            case ID_AL_ADD:
                OpenAlarmEditor(0);
                return;
            case ID_AL_ROW:
                OpenAlarmEditor(param);
                return;
            case ID_AL_TOGGLE:
            {
                bool cur = false;
                for (auto &a : snap.alarms)
                    if (a.id == param)
                        cur = a.enabled;
                td::g_eng.AlarmSetEnabled(param, !cur);
                break;
            }
            case ID_AL_DEL:
                td::g_eng.AlarmDelete(param);
                break;
            case ID_AL_STEP:
            {
                const int field = param / 2, dir = (param % 2) ? 1 : -1;
                if (field == 0)
                {
                    if (td::g_set.Use24())
                        StepEdit(E_AH, dir, 0, 23);
                    else
                        StepEdit(E_AH, dir, 1, 12);
                }
                else
                    StepEdit(E_AM, dir, 0, 59);
                return;
            }
            case ID_AL_PM:
                editPM = param == 1;
                break;
            case ID_AL_DAY:
                edit.days ^= (1u << param);
                break;
            case ID_AL_SNOOZE:
            {
                static const int opts[] = {1, 2, 3, 5, 10, 15, 20, 30, 45, 60};
                int idx = 4;
                for (int i = 0; i < 10; ++i)
                    if (opts[i] == edit.snoozeMin)
                        idx = i;
                edit.snoozeMin = opts[std::min(9, std::max(0, idx + (param ? 1 : -1)))];
                break;
            }
            case ID_AL_SOUND:
                edit.sound = (edit.sound + (param ? 1 : -1) + td::kSoundCount) % td::kSoundCount;
                StopPreviewSound();
                PreviewSound(edit.sound); // audition on every change
                break;
            case ID_AL_SOUND_PLAY:
                StopPreviewSound();
                PreviewSound(edit.sound);
                break;
            case ID_ST_TSOUND:
                td::g_set.timerSound = (td::g_set.timerSound.load() + (param ? 1 : -1) + td::kSoundCount) % td::kSoundCount;
                td::g_set.Save();
                StopPreviewSound();
                PreviewSound(td::g_set.timerSound.load());
                break;
            case ID_ST_TSOUND_PLAY:
                StopPreviewSound();
                PreviewSound(td::g_set.timerSound.load());
                break;
            case ID_ST_ASOUND:
                td::g_set.alarmSound = (td::g_set.alarmSound.load() + (param ? 1 : -1) + td::kSoundCount) % td::kSoundCount;
                td::g_set.Save();
                StopPreviewSound();
                PreviewSound(td::g_set.alarmSound.load());
                break;
            case ID_ST_ASOUND_PLAY:
                StopPreviewSound();
                PreviewSound(td::g_set.alarmSound.load());
                break;
            case ID_ABOUT_TOGGLE:
                aboutOpen = !aboutOpen;
                aboutA.Go(aboutOpen ? 1.f : 0.f, AboutT());
                {
                    StartFrames(hwnd, TIMER_ABOUT_ANIM);
                    if (aboutOpen)
                    { // glide down so the whole expanded card is visible
                        panelScrollTarget = std::max(0.f, settingsAboutTop + AboutHeight(1.f) + 18.f - ContentViewportBottom());
                        panelScrollStarted = MonoMs();
                        KickScroll();
                    }
                }
                return;
            case ID_ABOUT_WINDHAWK:
                ShellExecuteW(nullptr, L"open", WK_WINDHAWK_URL, nullptr, nullptr, SW_SHOWNORMAL);
                return;
            case ID_ABOUT_GITHUB:
                ShellExecuteW(nullptr, L"open", WK_GITHUB_URL, nullptr, nullptr, SW_SHOWNORMAL);
                return;
            case ID_AL_SAVE:
                SaveAlarmFromEditor();
                return;
            case ID_AL_CANCEL:
                CloseAlarmEditor();
                return;
            case ID_TD_ADD:
                AddTodoFromInput();
                return;
            case ID_TD_PLUS:
                SetTodoDrop(!todoDropOpen);
                break;
            case ID_TD_TRASH:
            { // delete all tasks: the first click arms the button, the second deletes
                const ULONGLONG now = MonoMs();
                if (todos.empty())
                    break;
                if (todoClearArmedUntil && now < todoClearArmedUntil)
                {
                    todos.clear();
                    todoClearArmedUntil = 0;
                    SetTodoDrop(false);
                    SaveTodos();
                }
                else
                    todoClearArmedUntil = now + 3000;
                break;
            }
            case ID_TD_FILTER:
                todoFilter = param;
                ScrollTo(0.f);
                break;
            case ID_TD_CLEARDONE:
                todos.erase(std::remove_if(todos.begin(), todos.end(), [](const Todo &t)
                                           { return t.done; }),
                            todos.end());
                SaveTodos();
                if (todoEditId && !FindTodo(todoEditId))
                    SetTodoDrop(false); // the task being edited was a completed one and is gone: close the input
                break;
            case ID_TD_CHECK:
            case ID_TD_ROW:
                if (Todo *t = FindTodo(param))
                {
                    t->done = !t->done;
                    SaveTodos();
                }
                break;
            case ID_TD_EDIT:
                if (Todo *t = FindTodo(param))
                {
                    todoEditId = t->id;
                    SetWindowTextW(edits[E_TODO], t->text.c_str());
                    SetTodoDrop(true);
                }
                break;
            case ID_TD_DEL:
            { // two clicks: the first arms the button (red), the second deletes
                const ULONGLONG now = MonoMs();
                if (todoDelArmedId == param && now < todoDelArmedUntil)
                {
                    todos.erase(std::remove_if(todos.begin(), todos.end(), [&](const Todo &t)
                                               { return t.id == param; }),
                                todos.end());
                    if (todoEditId == param)
                        SetTodoDrop(false);
                    todoDelArmedId = 0;
                    todoDelArmedUntil = 0;
                    SaveTodos();
                    break;
                }
                todoDelArmedId = param;
                todoDelArmedUntil = now + 3000;
                break;
            }
            case ID_ST_TAB:
                ToggleTabVisible(param);
                return;
            case ID_STACK_TOGGLE:
                ToggleCollapse();
                return;
            case ID_ST_NOTIFMODE:
                td::g_set.notifMode = param;
                td::g_set.Save();
                break;
            case ID_ABOUT_ISSUES:
                ShellExecuteW(nullptr, L"open", WK_ISSUES_URL, nullptr, nullptr, SW_SHOWNORMAL);
                return;
            case ID_NOTE_ADD:
                NewNote();
                return;
            case ID_NOTE_SEARCH:
                ToggleNoteSearch();
                return;
            case ID_NOTE_EXPORT:
                if (Note *n = FindNote(curNote))
                    ExportNoteMd(*n);
                break;
            case ID_NOTE_OPEN:
                OpenNote(param);
                return;
            case ID_NOTE_DEL:
            { // two clicks: the first arms the button (red), the second deletes
                const ULONGLONG now = MonoMs();
                if (noteDelArmedId == param && now < noteDelArmedUntil)
                {
                    noteDelArmedId = 0;
                    noteDelArmedUntil = 0;
                    DeleteNote(param);
                    return;
                }
                noteDelArmedId = param;
                noteDelArmedUntil = now + 3000;
                break;
            }
            case ID_NOTE_BACK:
                if (noteView == 2)
                    LeaveEdit();
                else
                    BackToList();
                return;
            case ID_NOTE_EDIT:
                EnterEdit(curNote, E_NBODY);
                return;
            case ID_NOTE_ZOOM:
                SetNoteZoom(noteZoom + (param ? 10 : -10));
                break;
            case ID_NOTE_LINK:
                if (param >= 0 && param < (int)noteLinks.size())
                {
                    const std::wstring &u = noteLinks[param];
                    if (u.compare(0, 7, L"http://") == 0 || u.compare(0, 8, L"https://") == 0 || u.compare(0, 7, L"mailto:") == 0)
                        ShellExecuteW(nullptr, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                return;
            case ID_NOTE_COPY:
                if (Note *n = FindNote(curNote))
                {
                    if (htmlmd::Trim(n->body).empty())
                        SetStatus(L"Nothing to copy");
                    else if (htmlmd::SetClipboardText(hwnd, ToCrlf(n->body)))
                        SetStatus(L"Note text copied");
                    else
                        SetStatus(L"Could not access the clipboard");
                }
                break;
            case ID_ST_BELL:
                td::g_set.bellUnset = false; // an explicit choice: the first-run copy of the Windows bell must not overwrite it
                td::g_set.showBell = param;
                td::g_set.Save();
                tb::PostRefreshAll();
                break;
            case ID_ST_BELLSIDE:
                td::g_set.bellSide = param;
                td::g_set.Save();
                tb::PostRefreshAll();
                break;
            case ID_ST_WEEKS:
                td::g_set.showWeeks = !td::g_set.showWeeks.load();
                td::g_set.Save();
                break;
            case ID_ST_BACKUP:
                BackupExport();
                break;
            case ID_ST_RESTORE:
                BackupRestore();
                break;
            case ID_ST_NOTESDIR:
                if (param == 0)
                    ChooseNotesFolder();
                else
                    OpenNotesFolder();
                return;
            case ID_ST_SECS:
                td::g_set.showSeconds = !td::g_set.showSeconds.load();
                td::g_set.Save();
                break;
            case ID_ST_POSX:
                if (param < 2)
                {
                    td::g_set.panelX = std::max(0, std::min(PosMax(), td::g_set.panelX.load() + (param ? -1 : 1))); // + moves the panel right
                    td::g_set.Save();
                }
                break;
            case ID_ST_PREVIEW:
                td::g_set.showPreviews = !td::g_set.showPreviews.load();
                td::g_set.Save();
                tb::PostRefreshAll();
                break;
            case ID_ST_LAYOUT:
                td::g_set.stacked = param;
                td::g_set.Save();
                tb::PostRefreshAll();
                break;
            case ID_ST_FORMAT: // applies everywhere at once: alarms, alerts, timer end times
                td::g_set.hour24 = param;
                td::g_set.Save();
                break;
            case ID_ST_ACRYLIC:
                td::g_set.acrylic = param;
                td::g_set.Save();
                ApplyComposition();
                break;
            case ID_ST_LANG:
                i18n::CycleLanguage(param < 0 ? -1 : 1);
                td::g_set.Save();
                ApplyCueBanners();
                helpWrapH.clear(); // cached paragraph heights depend on the language
                helpFullH = -1.f;
                rich::Release(); // rich-text font/width caches depend on the locale
                docValid = false;
                LayoutTabs();
                InitTabAnim();
                tb::PostRefreshAll(); // taskbar previews use the same table
                break;
            case ID_ST_SYNC:
                if (StartTimeSync())
                {
                    syncBusy = true;
                    SetStatus(L"Syncing time\u2026");
                }
                break;
            }
            ResizePanelToContent();
            Invalidate();
        }

        void PrimaryAction()
        {
            if (CalSettingsEnter())
            {
            }
            else if (tab == 0 && evView == 2)
                SaveEventForm();
            else if (tab == 2)
            {
                StartTimerFromEdits();
                tb::PostRefreshAll();
            }
            else if (tab == 3 && alarmEditing)
                SaveAlarmFromEditor();
            else if (tab == 4 && noteView == 2)
                SetFocus(edits[E_NBODY]); // Enter in the title moves on to the body
            else if (tab == TAB_TODO)
                AddTodoFromInput();
            ResizePanelToContent();
            Invalidate();
        }

        LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) override
        {
            switch (msg)
            {
            case WM_TIMER:
                switch (wp)
                {
                case TIMER_PANEL_ANIM:
                    StepStackedFlyouts(*this); // a stacked card moves in the same tick, in the same frame
                    return 0;
                case TIMER_STACK_ANIM:
                    AdvanceStack();
                    return 0;
                case TIMER_TODO_ANIM:
                    TodoDrop(); // advances (and ends) the drop-down even when the Tasks page is not the one being painted
                    NoteSearchK();
                    if (nsStart)
                        StartFrames(hwnd, TIMER_TODO_ANIM);
                    if (IsWindowVisible(hwnd))
                        Invalidate();
                    else
                        StopFrames(hwnd, TIMER_TODO_ANIM);
                    return 0;
                case TIMER_SCROLL_ANIM:
                    AdvanceScrollAnimation();
                    return 0;
                case TIMER_NOTE_SAVE:
                    FlushNote();
                    return 0;
                case TIMER_SYNC_SPIN:
                    SyncSpinAngle();
                    if (!syncSpinning)
                        StopFrames(hwnd, TIMER_SYNC_SPIN);
                    else if (tab == 0 && evView == 0)
                        Invalidate();
                    return 0;
                case TIMER_ABOUT_ANIM:
                    if (!aboutA.Running(kAboutMs) && !helpA.Running(kAboutMs))
                    {
                        aboutA.Set(aboutA.to);
                        helpA.Set(helpA.to);
                        StopFrames(hwnd, TIMER_ABOUT_ANIM);
                        ResizePanelToContent();
                    }
                    Invalidate();
                    return 0;
                case TIMER_TAB_ANIM:
                    if (!tabScrollA.Running(kTabAnimMs) && !indXA.Running(kTabAnimMs) && !indWA.Running(kTabAnimMs))
                    {
                        tabScrollA.Set(tabScrollA.to);
                        indXA.Set(indXA.to);
                        indWA.Set(indWA.to);
                        StopFrames(hwnd, TIMER_TAB_ANIM);
                    }
                    Invalidate();
                    return 0;
                case TIMER_STATUS_ANIM:
                {
                    const ULONGLONG now = MonoMs();
                    if (statusMsg.empty() || now >= statusUntil)
                    {
                        statusMsg.clear();
                        statusStarted = 0;
                        statusTimerActive = false;
                        StopFrames(hwnd, TIMER_STATUS_ANIM);
                        ResizePanelToContent();
                    }
                    else if (now - statusStarted < 235 || statusUntil - now <= 280)
                    {
                        Invalidate();
                    }
                    else
                    {
                        statusTimerActive = false;
                        StopFrames(hwnd, TIMER_STATUS_ANIM);
                    }
                    return 0;
                }
                case TIMER_CONTENT_ANIM:
                    if (!contentTransitionStarted || MonoMs() - contentTransitionStarted >= 225)
                    {
                        contentTransitionStarted = 0;
                        StopFrames(hwnd, TIMER_CONTENT_ANIM);
                    }
                    Invalidate();
                    return 0;
                case TIMER_CAL_HOVER:
                    KillTimer(hwnd, TIMER_CAL_HOVER);
                    Invalidate();
                    return 0;
                case TIMER_CAL_REARM:
                    KillTimer(hwnd, TIMER_CAL_REARM);
                    Invalidate();
                    return 0;
                case TIMER_TICK:
                    OnTick();
                    return 0;
                case TIMER_DEACTIVATE_CHECK:
                    KillTimer(hwnd, TIMER_DEACTIVATE_CHECK);
                    // Focus-loss dismissal is deferred briefly so a clock click can deliver its
                    // pointer event and its explicit toggle message first.
                    if (IsWindowVisible(hwnd) && !noActMode && cal::g_modal.load() == 0) // a file dialog is not a reason to close
                    {
                        if (g_clockTogglePendingUntil.load() > MonoMs())
                        {
                            SetTimer(hwnd, TIMER_DEACTIVATE_CHECK, 180, nullptr);
                        }
                        else
                        {
                            g_clockTogglePendingUntil = 0;
                            HWND fg = GetForegroundWindow();
                            if (fg != hwnd && (!fg || !IsChild(hwnd, fg)) && !IsFlyoutHwnd(fg))
                                HidePanel();
                        }
                    }
                    return 0;
                }
                break;
            case WM_LBUTTONDOWN:
                if (tab == TAB_SETTINGS && settingsSub == 3)
                {
                    const float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
                    int id = 0, p = 0;
                    HitAt(x, y, id, p);
                    if (id == ID_ST_TAB && p != TAB_SETTINGS)
                    {
                        tabDragId = p;
                        tabDragDownX = x;
                        tabDragDownY = HitTestY(y);
                    }
                    else if (id == ID_ST_POSX && p == 2)
                    {
                        posDrag = true;
                        SetPosFromX(x);
                    }
                }
                break;
            case WM_MOUSEMOVE:
                if (!(wp & MK_LBUTTON) && (tabDragId >= 0 || posDrag))
                    CancelDrags(); // the button was released without us noticing
                if ((wp & MK_LBUTTON) && tab == TAB_SETTINGS && settingsSub == 3)
                {
                    const float x = GET_X_LPARAM(lp) * 96.f / dpi, y = HitTestY(GET_Y_LPARAM(lp) * 96.f / dpi);
                    if (posDrag)
                        SetPosFromX(x);
                    else if (tabDragId >= 0)
                    {
                        if (!tabDragging && (std::fabs(x - tabDragDownX) > 6.f || std::fabs(y - tabDragDownY) > 6.f))
                            tabDragging = true;
                        if (tabDragging)
                        {
                            tabDragX = x;
                            tabDragY = y;
                            tabDragSlot = TabSlotAt(x, y);
                            Invalidate();
                        }
                    }
                }
                break;
            case WM_KEYDOWN:
            { // shortcuts while the panel itself has the keyboard: Space / L on the Stopwatch, Ctrl+F on the note list
                const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (tab == TAB_SW && !ctrl && (wp == VK_SPACE || wp == 'L'))
                {
                    if (wp == VK_SPACE)
                        td::g_eng.SwToggle();
                    else
                        td::g_eng.SwLap();
                    tb::PostRefreshAll();
                    Invalidate();
                    return 0;
                }
                if (ctrl && wp == 'F' && tab == TAB_NOTES && noteView == 0)
                {
                    ToggleNoteSearch();
                    return 0;
                }
                break;
            }
            case WM_CAPTURECHANGED: // (a finished drag has already cleared its state before it lets go of the mouse)
            case WM_CANCELMODE:
                CancelDrags();
                break;
            case WM_LBUTTONUP:
                if (posDrag)
                {
                    posDrag = false;
                    td::g_set.Save();
                }
                if (tabDragId >= 0)
                {
                    const bool dragged = tabDragging;
                    if (dragged)
                        CommitTabDrag();
                    tabDragId = -1;
                    tabDragging = false;
                    if (dragged)
                    {
                        if (GetCapture() == hwnd)
                            ReleaseCapture();
                        downId = 0; // a drop is not a click: the tab keeps its visibility
                        Invalidate();
                        return 0;
                    }
                }
                break;
            case WM_UI_TOGGLE:
                g_clockTogglePendingUntil = 0;
                Toggle(wp != 0);
                return 0;
            case WM_UI_FRAME:
                fclk::Tick();
                return 0;
            case WM_UI_CALCHANGED:
                occVer = 0; // data changed elsewhere: rebuild the ring cache on the next paint
                if (evView == 1)
                    cal::QueryOccurrences(evDay, evDay + 1, dayOccs);
                if (IsWindowVisible(hwnd))
                    Invalidate();
                return 0;
            case MM_WOM_DONE: // a one-shot sound (a preview) has finished playing: release the audio device
                snd::OnWaveDone((HWAVEOUT)wp);
                return 0;
            case WM_UI_TOGGLE_NOTIF:
                g_clockTogglePendingUntil = 0;
                ToggleNotifications();
                return 0;
            case WM_UI_QUIT:
                PostQuitMessage(0);
                return 0;
            case WM_UI_SYNCDONE:
                syncBusy = false;
                SetStatus(wp == SYNC_OK          ? L"Time synced"
                          : wp == SYNC_CANCELLED ? L"Time sync was cancelled"
                                                 : L"Time sync failed");
                td::g_eng.RescheduleAfterTimeChange();
                Invalidate();
                return 0;
            case WM_MOUSEACTIVATE:
                noActMode = false;
                return MA_ACTIVATE;
            case WM_ACTIVATE:
                if (LOWORD(wp) != WA_INACTIVE)
                {
                    noActMode = false;
                    KillTimer(hwnd, TIMER_DEACTIVATE_CHECK);
                }
                else if (IsWindowVisible(hwnd) && !noActMode)
                {
                    // Hiding synchronously would race the clock-toggle message and reopen the panel.
                    SetTimer(hwnd, TIMER_DEACTIVATE_CHECK, 180, nullptr);
                }
                return 0;
            case WM_COMMAND:
                if (LOWORD(wp) == IDOK)
                {
                    PrimaryAction();
                    return 0;
                }
                if (LOWORD(wp) == IDCANCEL)
                {
                    if (tab == 0 && evView)
                    {
                        if (evView == 2 && evFromList)
                            EvClick(ID_EV_CANCEL, 0);
                        else
                            CloseEditor();
                    }
                    else if (tab == TAB_SETTINGS && settingsSub)
                        CloseCalSettings();
                    else if (tab == TAB_NOTES && noteView == 0 && noteSearchOpen)
                        ToggleNoteSearch();
                    else
                        HidePanel();
                    return 0;
                }
                if (HIWORD(wp) == EN_CHANGE && (LOWORD(wp) == 100 + E_NTITLE || LOWORD(wp) == 100 + E_NBODY))
                    OnNoteTextChanged();
                if (HIWORD(wp) == EN_CHANGE && LOWORD(wp) == 100 + E_NSEARCH)
                    Invalidate(); // the note list follows the search text
                if (HIWORD(wp) == EN_VSCROLL)
                    Invalidate(); // keeps the editor's thin scroll indicator in sync
                if (HIWORD(wp) == EN_KILLFOCUS && LOWORD(wp) >= 100 + E_EV_SD && LOWORD(wp) <= 100 + E_EV_ET && evView == 2)
                    NormalizeWhen((int)LOWORD(wp) - 100);
                if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)
                    Invalidate();
                return 0;
            case WM_CTLCOLORSTATIC: // read-only edit boxes ask here instead of WM_CTLCOLOREDIT
            case WM_CTLCOLOREDIT:
            {
                HDC hdc = (HDC)wp;
                SetTextColor(hdc, RGB((int)(pal.text.r * 255), (int)(pal.text.g * 255), (int)(pal.text.b * 255)));
                SetBkColor(hdc, RGB((int)(pal.field.r * 255), (int)(pal.field.g * 255), (int)(pal.field.b * 255)));
                return (LRESULT)editBrush;
            }
            case WM_TIMECHANGE:
                td::g_eng.RescheduleAfterTimeChange();
                return 0;
            case WM_SETTINGCHANGE: // theme, accent colour or the Transparency effects switch changed
                ApplyComposition();
                ResizePanelToContent();
                Invalidate();
                return 0;
            }
            return UiWindow::HandleMessage(msg, wp, lp);
        }
    };

} // namespace ui
