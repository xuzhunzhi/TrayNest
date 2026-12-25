#pragma once

#include "winklok.h"

#include "engine.h"
#include "ui_core.h"
#include "ui_window.h"
#include "ui_panel_common.h"
#include "flyout_window.h"
#include "panel_window.h"

namespace ui
{

    class NotifWindow : public FlyoutWindow
    {
    public:
        static constexpr float kHeaderH = 56.f, kMaxH = 560.f, kMinH = 220.f;
        float panelH = 520.f;
        bool stacked = false; // opened together with the TrayNest panel, above it

        std::vector<wpn::Item> items;
        bool loaded = false, available = false; // loaded: a first read has finished (the panel stays blank until then)
        bool rereadPending = false;             // a change was seen while a read was still running
        int readFailures = 0;
        unsigned long long sig = 0;

        struct Group
        {
            std::wstring aumid, name;
            std::vector<int> idx; // into items, newest first
            bool expanded = false;
        };
        std::vector<Group> groups;
        std::vector<std::wstring> expandedIds;
        struct Row
        {
            int kind; // 0 group header, 1 notification card, 2 "show more / less"
            int group, item;
            float y, h;
            int bodyLines;
        };
        std::vector<Row> rows;
        float contentH = 0.f;
        bool dndOn = false; // Windows' Do not disturb, as the system reports it
        // The Do not disturb icon: the notification bell crossed out by a diagonal stroke (same glyph and stroke weight as the other icons).
        void SilentBell(const D2D1_RECT_F &r, float size, const Col &c)
        {
            Text(L"\uEA8F", r, size, 400, c, 1, 1, true);
            const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, h = size * 0.5f;
            Line(cx - h, cy - h, cx + h, cy + h, c, 1.5f);
        }
        void RefreshDnd()
        {
            bool on = false;
            if (dnd::Get(on) && on != dndOn)
            {
                dndOn = on;
                BuildRows();
                Invalidate();
            }
        }
        // Notifications that are being dismissed: they slide out and fade, then the rows below close the gap.
        std::vector<int> leaving; // indices into `items`
        ULONGLONG leaveT0 = 0;
        static constexpr float kLeaveMs = 300.f;
        bool Leaving(int item) const { return std::find(leaving.begin(), leaving.end(), item) != leaving.end(); }
        void FinishLeave()
        {
            bool changed = false;
            for (int i : leaving)
                if (i >= 0 && i < (int)items.size())
                    changed |= wpn::HideNoSave(items[i]);
            if (changed)
                wpn::SaveHidden(); // one write for all of them
            leaving.clear();
            leaveT0 = 0;
            BuildRows();
            UpdateBadge();
            Invalidate();
        }
        void StartLeave(std::vector<int> idx)
        {
            if (!leaving.empty())
                FinishLeave(); // an earlier one is completed at once
            if (idx.empty())
                return;
            leaving = idx;
            leaveT0 = MonoMs();
            Kick();
        }

        Smooth sm; // scroll position in px
        ULONGLONG lastStep = 0;

        struct Icon
        {
            std::vector<BYTE> px; // premultiplied BGRA
            int w = 0, h = 0;
            ID2D1Bitmap *bmp = nullptr;
            bool tried = false;
            std::wstring name;
        };
        std::map<std::wstring, Icon> icons;

        ~NotifWindow() override { ReleaseBitmaps(); }
        void ReleaseBitmaps()
        {
            for (auto &kv : icons)
                if (kv.second.bmp)
                {
                    kv.second.bmp->Release();
                    kv.second.bmp = nullptr;
                }
        }
        void ReleaseTarget() override
        { // D2D bitmaps belong to one render target
            ReleaseBitmaps();
            UiWindow::ReleaseTarget();
        }

        bool Create()
        {
            CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, kUiClass, L"TrayNest notifications", WS_POPUP, 0, 0, 100, 100,
                            nullptr, nullptr, ModInst(), this);
            if (!hwnd)
                return false;
            dpi = GetDpiForWindow(hwnd);
            if (!dpi)
                dpi = 96;
            wpn::LoadHidden();
            ApplyComposition();
            return true;
        }

        HWND ZAnchor() override { return stacked ? g_panelWnd.load() : nullptr; } // a stacked card rises from behind the panel
        void OnHidden() override
        {
            KillTimer(hwnd, TIMER_NOTIF_REFRESH);
            StopFrames(hwnd, TIMER_SCROLL_ANIM);
            if (!IsWindowVisible(g_panelWnd.load()))
                RemoveWheelHook();
            if (g_touchpadCapableWindow == hwnd)
                ReleaseTouchpadCapability();
            stacked = false;
            syncFollower = false;
        }

        // ---- icons ------------------------------------------------------------------------------------------------
        Icon &IconFor(const std::wstring &id)
        {
            Icon &ic = icons[id];
            if (ic.tried)
                return ic;
            ic.tried = true;
            if (id.empty())
                return ic;
            const std::wstring parse = wpn::ParsingName(id);
            IShellItem *si = nullptr;
            if (FAILED(SHCreateItemFromParsingName(parse.c_str(), nullptr, __uuidof(IShellItem), (void **)&si)) || !si)
                return ic;
            LPWSTR nm = nullptr;
            if (SUCCEEDED(si->GetDisplayName(SIGDN_NORMALDISPLAY, &nm)) && nm)
            {
                ic.name = nm;
                CoTaskMemFree(nm);
            }
            HBITMAP hb = nullptr;
            IShellItemImageFactory *f = nullptr;
            if (SUCCEEDED(si->QueryInterface(__uuidof(IShellItemImageFactory), (void **)&f)) && f)
            {
                f->GetImage(SIZE{48, 48}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &hb);
                f->Release();
            }
            si->Release();
            if (!hb)
                return ic;
            BITMAP bm{};
            if (GetObjectW(hb, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0 && bm.bmWidth <= 256 && bm.bmHeight <= 256)
            {
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth = bm.bmWidth;
                bi.bmiHeader.biHeight = -bm.bmHeight; // top-down
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;
                std::vector<BYTE> px((size_t)bm.bmWidth * (size_t)bm.bmHeight * 4);
                HDC dc = GetDC(nullptr);
                if (dc && GetDIBits(dc, hb, 0, (UINT)bm.bmHeight, px.data(), &bi, DIB_RGB_COLORS) == bm.bmHeight)
                {
                    bool anyAlpha = false;
                    for (size_t i = 3; i < px.size() && !anyAlpha; i += 4)
                        anyAlpha = px[i] != 0;
                    if (!anyAlpha) // a legacy icon without an alpha channel: every coloured pixel is opaque
                        for (size_t i = 0; i + 3 < px.size(); i += 4)
                            if (px[i] | px[i + 1] | px[i + 2])
                                px[i + 3] = 255;
                    bool straight = false; // colour above alpha: not premultiplied yet
                    for (size_t i = 0; i + 3 < px.size() && !straight; i += 4)
                        straight = px[i] > px[i + 3] || px[i + 1] > px[i + 3] || px[i + 2] > px[i + 3];
                    if (straight)
                        for (size_t i = 0; i + 3 < px.size(); i += 4)
                            for (int c = 0; c < 3; ++c)
                                px[i + c] = (BYTE)((px[i + c] * px[i + 3] + 127) / 255);
                    ic.px = std::move(px);
                    ic.w = bm.bmWidth;
                    ic.h = bm.bmHeight;
                }
                if (dc)
                    ReleaseDC(nullptr, dc);
            }
            DeleteObject(hb);
            return ic;
        }
        ID2D1Bitmap *BitmapOf(Icon &ic)
        {
            if (ic.bmp || ic.px.empty() || !rt)
                return ic.bmp;
            D2D1_BITMAP_PROPERTIES bp{};
            bp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
            bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
            bp.dpiX = bp.dpiY = 96.f;
            if (FAILED(rt->CreateBitmap(D2D1_SIZE_U{(UINT32)ic.w, (UINT32)ic.h}, ic.px.data(), (UINT32)ic.w * 4, &bp, &ic.bmp)))
                ic.bmp = nullptr;
            return ic.bmp;
        }

        // ---- data ---------------------------------------------------------------------------------------------------
        // Asks for a fresh read when the database changed (or force). The read itself runs on a background thread: the
        // list is replaced in OnReadDone. Until then the panel keeps showing what it has.
        void Reload(bool force)
        {
            const unsigned long long s = wpn::Signature();
            if (!force && loaded && s == sig)
                return;
            if (!wpn::StartRead(hwnd, s) && wpn::Busy())
                rereadPending = true; // looked at again as soon as the running read is done
        }
        // Count of notifications still listed: drives the taskbar bell's "only when notified" mode.
        void UpdateBadge()
        {
            const long long now = td::WallMs();
            int n = 0;
            for (const wpn::Item &it : items)
                if (available && !wpn::IsHidden(it) && !(it.expiry > 0 && it.expiry < now))
                    ++n;
            if (n != td::g_nfCount.load())
            {
                td::g_nfCount = n;
                tb::PostRefreshAll();
            }
        }
        void OnReadDone()
        {
            wpn::ReadResult r;
            if (!wpn::TakeResult(r))
                return;
            if (!leaving.empty())
                FinishLeave(); // the list is about to be replaced: settle the dismissals first
            loaded = true;
            if (r.ok)
            {
                readFailures = 0;
                available = true;
                sig = r.sig;
                wpn::Prune(r.items);
                items = std::move(r.items);
            }
            else
            { // a failed read (for example the WAL grew during the copy) keeps the list that is already there
                ++readFailures;
                if (!available || readFailures >= 3)
                {
                    sig = r.sig; // do not retry the same state forever
                    if (!available)
                        items.clear();
                }
            }
            if (hwnd && IsWindowVisible(hwnd))
            { // (a hidden panel only needs the count; the rows are built when it opens)
                BuildRows();
                Invalidate();
            }
            UpdateBadge();
            if (rereadPending)
            {
                rereadPending = false;
                Reload(false);
            }
        }

        static bool Expanded(const std::vector<std::wstring> &ids, const std::wstring &id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

        static int WrapLines(const std::wstring &s, float size, float width)
        {
            if (s.empty())
                return 0;
            IDWriteTextFormat *f = GetFormat(size, 400, 0, 0, false, true);
            IDWriteTextLayout *tl = nullptr;
            if (!f || FAILED(g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, width, 1000.f, &tl)) || !tl)
                return 1;
            DWRITE_TEXT_METRICS m{};
            tl->GetMetrics(&m);
            tl->Release();
            return (int)std::max<UINT32>(1, m.lineCount);
        }

        float ViewH() const { return panelH - kHeaderH - 1.f; }
        float MaxScroll() const { return std::max(0.f, contentH - ViewH()); }

        // Groups the visible notifications by app and lays the rows out in content coordinates.
        void BuildRows()
        {
            groups.clear();
            rows.clear();
            const long long nowWall = td::WallMs();
            for (size_t i = 0; i < items.size(); ++i)
            {
                if (wpn::IsHidden(items[i]) || (items[i].expiry > 0 && items[i].expiry < nowWall))
                    continue;
                Group *g = nullptr;
                for (auto &x : groups)
                    if (x.aumid == items[i].aumid)
                    {
                        g = &x;
                        break;
                    }
                if (!g)
                {
                    groups.push_back(Group());
                    g = &groups.back();
                    g->aumid = items[i].aumid;
                    const Icon &ic = IconFor(g->aumid);
                    g->name = ic.name.empty() ? wpn::FallbackName(g->aumid) : ic.name;
                    g->expanded = Expanded(expandedIds, g->aumid);
                }
                g->idx.push_back((int)i);
            }
            float y = 8.f + (dndOn ? 52.f : 0.f); // (the Do not disturb note sits above the first app)
            for (size_t gi = 0; gi < groups.size(); ++gi)
            {
                const Group &g = groups[gi];
                rows.push_back({0, (int)gi, -1, y, 34.f, 0});
                y += 34.f;
                const size_t shown = g.expanded ? g.idx.size() : std::min<size_t>(3, g.idx.size());
                for (size_t k = 0; k < shown; ++k)
                {
                    const wpn::Item &it = items[g.idx[k]];
                    const int lines = std::min(3, WrapLines(it.body, 12.f, 340.f - 28.f));
                    const float h = 14.f + 20.f + (lines ? 2.f + 16.f * (float)lines : 0.f) + 12.f;
                    rows.push_back({1, (int)gi, g.idx[k], y, h, lines});
                    y += h + 6.f;
                }
                if (g.idx.size() > 3)
                {
                    rows.push_back({2, (int)gi, -1, y, 28.f, 0});
                    y += 28.f + 6.f;
                }
                y += 8.f;
            }
            contentH = y;
            sm.target = std::min(sm.target, MaxScroll());
            sm.pos = std::min(sm.pos, MaxScroll());
        }

        static std::wstring RelTime(long long arrival)
        {
            const long long diff = (td::WallMs() - arrival) / 1000;
            if (diff < 60)
                return L"Now";
            if (diff < 3600)
                return td::Fmt(L"%d min", (int)(diff / 60));
            if (diff < 86400)
                return td::Fmt(L"%d h", (int)(diff / 3600));
            if (diff < 172800)
                return i18n::Tr(L"Yesterday");
            return DateStr(td::WallToLocal(arrival), L"MMM d");
        }

        // ---- opening ----------------------------------------------------------------------------------------------------
        void Prepare(const MONITORINFO &mi)
        {
            if (!IsWindowVisible(hwnd))
                SetWindowPos(hwnd, nullptr, mi.rcWork.left + 20, mi.rcWork.top + 20, 50, 50, SWP_NOZORDER | SWP_NOACTIVATE);
            const UINT nd = GetDpiForWindow(hwnd);
            if (nd && nd != dpi)
            {
                dpi = nd;
                ReleaseTarget();
            }
            currentFade = 1.f;
            UpdateBadge();
            ApplyComposition();
            Reload(false); // only reads again when the database changed since the list was built
            sm.Jump(0.f);
            StopFling();
            hoverId = hoverParam = 0;
            hoverTracks.clear();
            InstallWheelHook();
            RefreshDnd();
            SetTimer(hwnd, TIMER_NOTIF_REFRESH, 3000, nullptr);
        }
        void ShowStandalone()
        {
            POINT cur{};
            GetCursorPos(&cur);
            HMONITOR mon = MonitorFromPoint(cur, MONITOR_DEFAULTTOPRIMARY);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (!mon || !GetMonitorInfoW(mon, &mi))
                return;
            stacked = false;
            syncFollower = false;
            slideHorizontal = false; // on its own it rises from the taskbar like the TrayNest panel
            slideUseClip = true;
            Prepare(mi);
            int topLine = 0;
            dockTop = TaskbarOnTop(mon, mi, topLine);
            panelWorkBottom = dockTop ? topLine : TaskbarBandTop(mon, mi, Scale());
            const float scale = Scale();
            panelH = std::min(kMaxH, std::max(kMinH, (float)(dockTop ? mi.rcWork.bottom - panelWorkBottom : panelWorkBottom - mi.rcWork.top) / scale - 24.f));
            BuildRows();
            const int w = (int)std::lround(kPanelW * scale), h = (int)std::lround(panelH * scale), margin = (int)std::lround(12.f * scale);
            const int x = FlyoutLeft(mi, w, margin);
            const int y = dockTop ? panelWorkBottom + margin : std::max(static_cast<int>(mi.rcWork.top), panelWorkBottom - h - margin);
            if (!(IsWindowVisible(hwnd) && panelAnimation == PanelAnimationState::Closing))
                FindSlideTaskbar(mon, mi);
            BeginOpenAnimation(x, y, w, h, false);
            RouteTouchpadTo(hwnd);
        }
        // Above the TrayNest panel (same left edge and width), with the usual gap between two cards.
        void ShowAbove(HMONITOR mon, const MONITORINFO &mi, int panelX, int panelY, int panelW, int bandTop, bool noAct, bool together = false)
        {
            stacked = true;
            syncFollower = false;
            Prepare(mi);
            panelWorkBottom = bandTop;
            const float scale = Scale();
            const int gap = (int)std::lround(8.f * scale), margin = (int)std::lround(12.f * scale);
            dockTop = g_panel && g_panel->dockTop; // top bar: the card hangs below the panel instead of above it
            const int below = panelY + (g_panel ? g_panel->panelAnimationHeight : 0) + gap;
            const float availDip = dockTop ? (float)(mi.rcWork.bottom - below - margin) / scale : (float)(panelY - gap - mi.rcWork.top - margin) / scale;
            panelH = std::min(StackMaxH(), std::max(120.f, availDip));
            BuildRows();
            const int h = (int)std::lround(panelH * scale);
            const int y = dockTop ? below : std::max(static_cast<int>(mi.rcWork.top), panelY - gap - h);
            slideHorizontal = td::g_set.panelX.load() == 0; // in the corner the stack slides in from the right with the panel, else it rises from the taskbar
            slideClipX = mi.rcMonitor.right;
            slideUseClip = !slideHorizontal || MonitorOnRight(mi);
            slideTaskbar = nullptr;
            slideUnder = false;
            slideClipY = bandTop;
            (void)mon;
            holdCloak = together; // opened together with the panel: stays invisible until NotifOpenStacked reveals both
            BeginOpenAnimation(panelX, y, panelW, h, noAct);
            holdCloak = false;
            RouteTouchpadTo(hwnd);
        }
        void Hide()
        {
            KillTimer(hwnd, TIMER_NOTIF_REFRESH);
            syncFollower = false;
            BeginCloseAnimation();
        }
        // Closes the whole stack (through the panel, so both slide away together) or just this card.
        void Dismiss()
        {
            if (stacked && g_panel && g_panel->IsOpen())
                g_panel->HidePanel();
            else
                Hide();
        }

        // Taller when the TrayNest panel below is folded into its strip: the card extends into the freed room.
        float StackMaxH() const { return g_panel && g_panel->collapsed ? kMaxH : 460.f; }
        // The panel below changed height (collapse / extend): keep the card sitting above it, resizing to fit.
        void FollowStack(int panelX, int panelY, int panelW)
        {
            if (!stacked || !IsWindowVisible(hwnd) || panelAnimation != PanelAnimationState::Idle)
                return;
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi))
                return;
            const float scale = Scale();
            const int gap = (int)std::lround(8.f * scale), margin = (int)std::lround(12.f * scale);
            const float k = g_panel ? g_panel->stackK : 0.f; // grow smoothly with the panel's animation
            RECT pr{};
            const bool top = g_panel && g_panel->dockTop && GetWindowRect(g_panel->hwnd, &pr); // top bar: below the panel
            const float avail = top ? (float)(mi.rcWork.bottom - (pr.bottom + gap) - margin) / scale : (float)(panelY - gap - mi.rcWork.top - margin) / scale;
            panelH = std::min(460.f + (kMaxH - 460.f) * k, std::max(120.f, avail));
            const int h = (int)std::lround(panelH * scale);
            const int y = top ? pr.bottom + gap : std::max(static_cast<int>(mi.rcWork.top), panelY - gap - h);
            SetWindowPos(hwnd, nullptr, panelX, y, panelW, h, SWP_NOZORDER | SWP_NOACTIVATE);
            BuildRows();
            Invalidate();
        }

        // ---- scrolling ------------------------------------------------------------------------------------------------
        void Kick()
        {
            if (hwnd)
                StartFrames(hwnd, TIMER_SCROLL_ANIM);
            Invalidate();
        }
        void ScrollBy(float d)
        {
            sm.target = std::min(MaxScroll(), std::max(0.f, sm.target + d));
            Kick();
        }
        void StepScroll()
        {
            const ULONGLONG now = MonoMs();
            const float dt = lastStep ? std::min(50.f, (float)(now - lastStep)) : fclk::PeriodMs();
            lastStep = now;
            bool any = AdvanceFling(dt);
            sm.target = std::min(MaxScroll(), std::max(0.f, sm.target));
            // fingers down: 1:1; after release a light glide; otherwise the usual glide (the same rules as the main panel)
            any |= sm.Step(dt, tpFlingActive ? 30.f : (now - lastTouchpadTick < kTouchpadDirectMs ? 1.f : kGlideMs));
            sm.pos = std::min(MaxScroll(), std::max(0.f, sm.pos));
            if (!any && leaving.empty())
            {
                lastStep = 0;
                if (hwnd)
                    StopFrames(hwnd, TIMER_SCROLL_ANIM);
            }
        }
        // Release velocity is integrated over real frame time and decays exponentially, exactly like the main panel's coasting.
        bool tpFlingActive = false;
        float tpFlingVelocity = 0.f; // DIP / ms
        ULONGLONG tpFlingStarted = 0, tpFlingLastTick = 0;
        void StopFling()
        {
            tpFlingActive = false;
            tpFlingVelocity = 0.f;
            tpFlingStarted = tpFlingLastTick = 0;
        }
        bool AdvanceFling(float frameDt)
        {
            if (!tpFlingActive)
                return false;
            const ULONGLONG now = MonoMs();
            const float dt = tpFlingLastTick ? std::min(32.f, std::max(1.f, (float)(now - tpFlingLastTick))) : std::min(32.f, std::max(1.f, frameDt));
            tpFlingLastTick = now;
            sm.target = std::min(MaxScroll(), std::max(0.f, sm.target - tpFlingVelocity * dt));
            tpFlingVelocity *= std::exp(-dt / 320.f);
            if (now - tpFlingStarted >= 2200 || std::fabs(tpFlingVelocity) < 0.012f)
                StopFling();
            return true;
        }
        void OnWheel(int delta, float, float y, bool horizontal) override
        {
            if (horizontal || delta == 0 || y < kHeaderH)
                return;
            StopFling();
            ScrollBy(-(float)delta * (kWheelPx / (float)WHEEL_DELTA));
        }
        void OnTouchpadScroll(float, float dy, float, float y) override
        {
            StopFling(); // a new finger movement takes control from the old coasting
            if (y >= kHeaderH)
                ScrollBy(-dy);
        }
        void OnTouchpadScrollEnd(float, float vy, float, float) override
        {
            StopFling();
            if (std::fabs(vy) < 0.03f) // a slow release just stops where the fingers left it
                return;
            tpFlingActive = true;
            tpFlingVelocity = std::min(1.6f, std::max(-1.6f, vy));
            tpFlingStarted = tpFlingLastTick = MonoMs();
            Kick();
        }
        int PointerPanAxisAt(float, float y) const override { return (y >= kHeaderH && MaxScroll() > 0.5f) ? 1 : 0; }
        void OnPointerPan(float, float dy, float, float) override
        {
            const ULONGLONG now = MonoMs();
            const float dtMs = panLastTick ? std::max(1.f, (float)(now - panLastTick)) : 16.f;
            panLastTick = now;
            panVelocity = 0.6f * panVelocity + 0.4f * (dy / dtMs);
            sm.Jump(std::min(MaxScroll(), std::max(0.f, sm.pos - dy)));
            Invalidate();
        }
        void OnPointerPanEnd() override
        {
            const bool fresh = panLastTick && MonoMs() - panLastTick < 90;
            const float fling = fresh ? -panVelocity * 260.f : 0.f;
            panLastTick = 0;
            panVelocity = 0.f;
            if (std::fabs(fling) >= 8.f)
                ScrollBy(fling);
        }
        float panVelocity = 0.f;
        ULONGLONG panLastTick = 0;

        // ---- painting -----------------------------------------------------------------------------------------------------
        // The part of r inside the scrolling viewport (so a card half under the header is not clickable there).
        bool Visible(D2D1_RECT_F &r) const
        {
            r.top = std::max(r.top, kHeaderH + 1.f);
            r.bottom = std::min(r.bottom, panelH);
            return r.bottom > r.top;
        }
        void DrawIcon(const std::wstring &id, const std::wstring &name, float x, float y, float size)
        {
            Icon &ic = IconFor(id);
            if (ID2D1Bitmap *b = BitmapOf(ic))
            {
                const D2D1_RECT_F dst = RF(x, y, size, size);
                rt->DrawBitmap(b, &dst, Clamp01(drawOpacity) * Clamp01(masterOpacity), D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                return;
            }
            Circle(x + size / 2, y + size / 2, size / 2, pal.accent);
            const std::wstring letter = name.empty() ? std::wstring(L"?") : std::wstring(1, (wchar_t)towupper(name[0]));
            TextRaw(letter, RF(x, y, size, size), size * 0.55f, 600, pal.onAccent, 1, 1);
        }

        void Paint() override
        {
            StepScroll();
            // header
            Text(L"Notifications", RF(16, 0, 180, kHeaderH), 15.5f, 600, pal.text, 0, 1);
            bool anyVisible = false;
            for (const Group &g : groups)
                anyVisible |= !g.idx.empty();
            // Settings gear on the right margin, "Clear all" beside it; both vertically centred in the header.
            const float by = (kHeaderH - 32.f) / 2;
            FlatIcon(RF(kPanelW - 16 - 32, by, 32, 32), ID_NF_SETTINGS, 0, L"\uE713", 15.f);
            { // Do not disturb: the real Windows switch, highlighted while it is on
                const D2D1_RECT_F db = RF(kPanelW - 16 - 32 - 34, by, 32, 32);
                const float dh = HoverAmount(ID_NF_DND, 0);
                if (dndOn)
                    RoundFill(db, 6.f, Fade(pal.accent, 0.22f));
                else if (dh > 0.001f)
                    RoundFill(db, 6.f, Fade(pal.cardHover, dh));
                SilentBell(db, 15.f, dndOn ? pal.accent : pal.text);
                AddHit(db, ID_NF_DND, 0);
            }
            if (anyVisible)
                Btn(RF(kPanelW - 16 - 32 - 34 - 6 - 84, by, 84, 32), ID_NF_CLEARALL, 0, L"Clear all", 2, 12.5f);
            Line(0, kHeaderH + 0.5f, kPanelW, kHeaderH + 0.5f, pal.border, 1.f);

            if (!loaded)
                return; // the first read is still running: header only
            if (!available || groups.empty())
            {
                const float cy = kHeaderH + (panelH - kHeaderH) / 2 - 20.f;
                Text(L"\uEA8F", RF(0, cy - 44, kPanelW, 48), 34.f, 400, pal.sub, 1, 1, true);
                if (!available)
                {
                    Text(L"Can\u2019t read Windows notifications", RF(16, cy + 10, kPanelW - 32, 24), 14.f, 600, pal.text, 1, 1);
                    Text(L"TrayNest couldn\u2019t open the notification list on this PC.", RF(24, cy + 34, kPanelW - 48, 36), 12.f, 400, pal.sub, 1, 0, false, true);
                    Btn(RF(kPanelW / 2 - 100, cy + 80, 200, 34), ID_NF_OPENWIN, 0, L"Open Windows notifications", 0, 12.5f);
                }
                else
                {
                    Text(L"No new notifications", RF(16, cy + 10, kPanelW - 32, 24), 14.f, 400, pal.sub, 1, 1);
                    if (dndOn)
                        Text(L"Do not disturb is on", RF(16, cy + 36, kPanelW - 32, 20), 12.f, 400, pal.accent, 1, 1);
                }
                return;
            }

            rt->PushAxisAlignedClip(RF(0, kHeaderH + 1.f, kPanelW, panelH - kHeaderH - 1.f), D2D1_ANTIALIAS_MODE_ALIASED);
            const float off = kHeaderH + 1.f - std::round(sm.pos * Scale()) / Scale();
            if (leaveT0 && MonoMs() - leaveT0 >= (ULONGLONG)kLeaveMs)
                FinishLeave(); // the slide-out is over: really hide them and rebuild the rows
            if (dndOn)
            { // like the Windows notification centre: a note that Do not disturb is on
                const D2D1_RECT_F bn = RF(16, off + 8.f, 340, 44);
                RoundFill(bn, 8.f, pal.card);
                RoundStroke(bn, 8.f, pal.border, 1.f);
                SilentBell(RF(24, off + 8.f, 32, 44), 16.f, pal.accent);
                Text(L"Do not disturb is on", RF(62, off + 11.f, 285, 20), 13.f, 600, pal.text, 0, 1);
                Text(L"Priority apps only; the rest arrive here silently", RF(62, off + 29.f, 285, 16), 11.f, 400, pal.sub, 0, 1);
            }
            const float leaveT = leaving.empty() ? 0.f : Clamp01((float)(MonoMs() - leaveT0) / kLeaveMs);
            const float slideP = Clamp01(leaveT / 0.55f), foldP = EaseInOutCubic(Clamp01((leaveT - 0.45f) / 0.55f));
            const float baseOpacity = drawOpacity;
            float folded = 0.f; // height already given back by the rows that are leaving above
            for (const Row &r : rows)
            {
                const Group &g = groups[r.group];
                bool lv = false; // this row is on its way out
                if (!leaving.empty())
                {
                    if (r.kind == 1)
                        lv = Leaving(r.item);
                    else
                    {
                        lv = true; // a header / "show more" row leaves with its last notification
                        for (int i : g.idx)
                            lv = lv && Leaving(i);
                    }
                }
                const float y = r.y + off - folded;
                if (lv)
                    folded += (r.h + (r.kind == 0 ? 8.f : 6.f)) * foldP;
                if (y + r.h < kHeaderH || y > panelH)
                    continue;
                D2D1_MATRIX_3X2_F m0{};
                if (lv)
                { // slide to the right while fading
                    rt->GetTransform(&m0);
                    D2D1_MATRIX_3X2_F m = m0;
                    const float dx = EaseInCubic(slideP) * kPanelW * 0.5f;
                    m._31 += dx * m0._11;
                    m._32 += dx * m0._12;
                    rt->SetTransform(&m);
                    drawOpacity = baseOpacity * (1.f - slideP);
                }
                if (r.kind == 0)
                {
                    DrawIcon(g.aumid, g.name, 20.f, y + 7.f, 20.f);
                    TextRaw(FitText(g.name, 12.5f, 600, 230.f), RF(48, y, 240, r.h), 12.5f, 600, pal.text, 0, 1);
                    D2D1_RECT_F b = RF(kPanelW - 16 - 30, y + 2, 30, 30);
                    const float hov = HoverAmount(ID_NF_GROUP_CLEAR, r.group);
                    if (hov > 0.001f)
                        RoundFill(b, 6.f, Fade(pal.cardHover, hov));
                    Text(L"\uE711", b, 11.f, 400, pal.sub, 1, 1, true);
                    if (!lv && Visible(b))
                        AddHit(b, ID_NF_GROUP_CLEAR, r.group);
                }
                else if (r.kind == 1)
                {
                    const wpn::Item &it = items[r.item];
                    D2D1_RECT_F card = RF(16, y, 340, r.h);
                    const float hov = HoverAmount(ID_NF_OPEN, r.item);
                    RoundFill(card, 8.f, Mix(pal.card, pal.cardHover, hov));
                    RoundStroke(card, 8.f, pal.border, 1.f);
                    D2D1_RECT_F hit = card;
                    if (!lv && Visible(hit))
                        AddHit(hit, ID_NF_OPEN, r.item);
                    TextRaw(FitText(it.title.empty() ? g.name : it.title, 13.5f, 600, 226.f), RF(30, y + 12, 236, 20), 13.5f, 600, pal.text, 0, 1);
                    Text(RelTime(it.arrival), RF(card.right - 40 - 62, y + 12, 62, 20), 11.f, 400, pal.sub, 2, 1);
                    if (r.bodyLines)
                        TextRaw(it.body, RF(30, y + 34, 312, 16.f * (float)r.bodyLines), 12.f, 400, pal.sub, 0, 0, false, true);
                    D2D1_RECT_F x = RF(card.right - 36, y + 8, 26, 26);
                    const float xh = HoverAmount(ID_NF_DISMISS, r.item);
                    if (xh > 0.001f)
                        RoundFill(x, 6.f, Fade(pal.cardHover, xh));
                    Text(L"\uE711", x, 10.5f, 400, pal.sub, 1, 1, true);
                    if (!lv && Visible(x))
                        AddHit(x, ID_NF_DISMISS, r.item);
                }
                else
                {
                    D2D1_RECT_F b = RF(16, y, 340, r.h);
                    const float hov = HoverAmount(ID_NF_GROUP_MORE, r.group);
                    if (hov > 0.001f)
                        RoundFill(b, 6.f, Fade(pal.cardHover, hov));
                    const size_t more = g.idx.size() - 3;
                    Text(g.expanded ? std::wstring(i18n::Tr(L"Show less"))
                                    : td::Fmt(more == 1 ? L"Show %d more notification" : L"Show %d more notifications", (int)more),
                         b, 12.f, 600, pal.accent, 1, 1);
                    if (!lv && Visible(b))
                        AddHit(b, ID_NF_GROUP_MORE, r.group);
                }
                if (lv)
                {
                    rt->SetTransform(&m0);
                    drawOpacity = baseOpacity;
                }
            }
            rt->PopAxisAlignedClip();
            if (MaxScroll() > 0.5f)
            { // quiet scroll thumb
                const float trackTop = kHeaderH + 8.f, trackH = panelH - trackTop - 8.f;
                const float thumbH = std::min(trackH, std::max(24.f, trackH * ViewH() / contentH));
                RoundFill(RF(kPanelW - 6.f, trackTop + (trackH - thumbH) * (sm.pos / MaxScroll()), 2.f, thumbH), 1.f, Fade(pal.sub, 0.8f));
            }
        }

        void OnClick(int id, int param, bool right) override
        {
            if (right)
                return;
            switch (id)
            {
            case ID_NF_CLEARALL:
            {
                std::vector<int> all;
                for (const Group &g : groups)
                    all.insert(all.end(), g.idx.begin(), g.idx.end());
                StartLeave(all); // they slide out, then they are hidden
                return;
            }
            case ID_NF_DND:
            { // flip the real Windows switch; the state shown is then the one Windows reports (re-read a moment later too)
                bool on = false;
                if (dnd::Get(on) && dnd::Set(!on))
                {
                    dndOn = !on; // (the next re-read shows what Windows really applies, e.g. when an automatic rule keeps it on)
                    BuildRows();
                }
                Invalidate();
                return;
            }
            case ID_NF_GROUP_CLEAR:
                if (param >= 0 && param < (int)groups.size())
                    StartLeave(groups[param].idx);
                return;
            case ID_NF_GROUP_MORE:
                if (param >= 0 && param < (int)groups.size())
                {
                    const std::wstring key = groups[param].aumid;
                    auto it = std::find(expandedIds.begin(), expandedIds.end(), key);
                    if (it == expandedIds.end())
                        expandedIds.push_back(key);
                    else
                        expandedIds.erase(it);
                }
                break;
            case ID_NF_DISMISS:
                if (param >= 0 && param < (int)items.size())
                    StartLeave({param});
                return;
            case ID_NF_OPEN:
                if (param >= 0 && param < (int)items.size())
                {
                    if (wpn::LaunchApp(items[param].aumid))
                    {
                        wpn::Hide(items[param]); // like Windows: opening a notification takes it off the list
                        BuildRows();
                        UpdateBadge();
                        Dismiss();
                        return;
                    }
                    // the app could not be started: the notification stays where it is
                }
                break;
            case ID_NF_SETTINGS:
                ShellExecuteW(nullptr, L"open", L"ms-settings:notifications", nullptr, nullptr, SW_SHOWNORMAL);
                Dismiss();
                return;
            case ID_NF_OPENWIN:
                Dismiss();
                tb::OpenWindowsNotifications();
                return;
            default:
                return;
            }
            BuildRows();
            UpdateBadge();
            Invalidate();
        }

        LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp) override
        {
            switch (msg)
            {
            case wpn::WM_NOTIF_READ:
                OnReadDone();
                return 0;
            case WM_TIMER:
                if (wp == TIMER_SCROLL_ANIM)
                {
                    if (IsWindowVisible(hwnd))
                        Invalidate();
                    else
                        StopFrames(hwnd, TIMER_SCROLL_ANIM);
                    return 0;
                }
                if (wp == TIMER_NOTIF_REFRESH)
                {
                    if (IsWindowVisible(hwnd) && panelAnimation != PanelAnimationState::Closing)
                    {
                        Reload(false);
                        RefreshDnd(); // it can also be switched from Windows itself
                        Invalidate(); // relative times
                    }
                    return 0;
                }
                if (wp == TIMER_DEACTIVATE_CHECK)
                {
                    KillTimer(hwnd, TIMER_DEACTIVATE_CHECK);
                    if (!IsOpen())
                        return 0;
                    if (g_clockTogglePendingUntil.load() > MonoMs())
                    {
                        SetTimer(hwnd, TIMER_DEACTIVATE_CHECK, 180, nullptr);
                        return 0;
                    }
                    g_clockTogglePendingUntil = 0;
                    HWND fg = GetForegroundWindow();
                    if (fg != hwnd && !IsFlyoutHwnd(fg))
                        Dismiss(); // the stack closes as a whole
                    return 0;
                }
                if (wp == TIMER_PANEL_ANIM)
                {
                    AdvancePanelAnimation();
                    return 0;
                }
                break;
            case WM_ACTIVATE:
                if (LOWORD(wp) != WA_INACTIVE)
                {
                    KillTimer(hwnd, TIMER_DEACTIVATE_CHECK);
                    if (stacked && IsWindowVisible(g_panelWnd.load())) // activation must not lift the card over the panel
                        SetWindowPos(hwnd, g_panelWnd.load(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
                else if (IsWindowVisible(hwnd))
                    SetTimer(hwnd, TIMER_DEACTIVATE_CHECK, 180, nullptr); // deferred, so the bell's toggle message wins
                return 0;
            case WM_MOUSEACTIVATE:
                return MA_ACTIVATE;
            case WM_COMMAND:
                if (LOWORD(wp) == IDCANCEL)
                {
                    Dismiss();
                    return 0;
                }
                break;
            case WM_SETTINGCHANGE: // theme, accent colour or the Transparency effects switch changed
                ApplyComposition();
                Invalidate();
                return 0;
            }
            return UiWindow::HandleMessage(msg, wp, lp);
        }
    };

    extern NotifWindow *g_notif;
} // namespace ui
