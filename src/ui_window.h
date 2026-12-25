#pragma once

#include "ui_core.h"

namespace ui
{

    // ---- base window ---------------------------------------------------------------------------
    struct Hit
    {
        D2D1_RECT_F r;
        int id;
        int param;
    };

    class UiWindow
    {
    public:
        HWND hwnd = nullptr;
        ID2D1HwndRenderTarget *rt = nullptr;
        ID2D1SolidColorBrush *br = nullptr;
        UINT dpi = 96;
        Palette pal = LoadPalette();
        std::vector<Hit> hits;
        int hoverId = 0, hoverParam = 0, downId = 0, downParam = 0;
        bool tracking = false;
        bool ownedByWindow = false;
        // touchpad gesture state
        struct TpContact
        {
            POINT himetric{};
            ULONGLONG tick = 0;
        };
        std::map<UINT32, TpContact> tpContacts;
        bool tpHaveCentroid = false, tpScrolling = false;
        float tpCx = 0.f, tpCy = 0.f, tpVelX = 0.f, tpVelY = 0.f, tpLastX = 0.f, tpLastY = 0.f;
        // Recent centroid movements (DIP), kept for ~120 ms: the release velocity is measured over them.
        struct TpSample
        {
            ULONGLONG t;
            float dx, dy;
        };
        std::vector<TpSample> tpSamples;
        ULONGLONG tpLastMove = 0;
        ULONGLONG lastTouchpadTick = 0; // wheel messages that duplicate a tracked gesture are ignored for a moment
        bool alphaTarget = false;       // per-pixel alpha render target (acrylic panel)
        // Grayscale text anti-aliasing for every translucent surface. ClearType writes colour fringes and
        // invalid premultiplied pixels into the alpha channel; DWM then shows them as black / white
        // "static" that shimmers while the content moves.
        bool grayText = false;
        float masterOpacity = 1.f; // fades everything drawn (used when alphaTarget is on)
        // Touch/pen contacts are handled here so a tap stays a normal click while a drag becomes
        // a native-feeling pan (axis 1 = vertical, 2 = horizontal; chosen by the derived window).
        UINT32 activePointerId = 0;
        bool pointerContact = false, pointerPanning = false, pointerRightDown = false;
        int pointerPanAxis = 0;
        float pointerDownX = 0.f, pointerDownY = 0.f, pointerLastX = 0.f, pointerLastY = 0.f;
        int pointerDownHitId = 0, pointerDownHitParam = 0;
        float drawOpacity = 1.f;
        struct HoverTrack
        {
            float from = 0.f, to = 0.f;
            ULONGLONG started = 0;
        };
        std::map<std::pair<int, int>, HoverTrack> hoverTracks;
        struct ToggleTrack
        {
            float from = 0.f, to = 0.f;
            ULONGLONG started = 0;
            bool initialized = false;
        };
        std::map<std::pair<int, int>, ToggleTrack> toggleTracks;

        virtual ~UiWindow() { ReleaseTarget(); }
        virtual void Paint() = 0;
        virtual void OnClick(int id, int param, bool right) = 0;
        // delta follows WM_MOUSEWHEEL (positive = wheel up / right); works for wheel, touchpad and pen.
        virtual void OnWheel(int /*delta*/, float /*x*/, float /*y*/, bool /*horizontal*/) {}
        virtual int PointerPanAxisAt(float /*x*/, float /*y*/) const { return 0; }
        // dx/dy are finger movement since the last event, in DIPs.
        virtual void OnPointerPan(float /*dx*/, float /*dy*/, float /*x*/, float /*y*/) {}
        virtual void OnPointerPanEnd() {} // finger / pen lifted after a pan (used for momentum)
        // Two-finger precision-touchpad scrolling, tracked from the raw touchpad pointers (see HandleTouchpadPointer).
        virtual void OnTouchpadScroll(float /*dxDip*/, float /*dyDip*/, float /*x*/, float /*y*/) {}
        virtual void OnTouchpadScrollEnd(float /*vxDipPerMs*/, float /*vyDipPerMs*/, float /*x*/, float /*y*/) {}
        virtual void OnDpiChanged() {}
        virtual bool DeferDpiChange() const { return false; } // true: ignore WM_DPICHANGED for now (a flyout sliding across monitors)
        // Maps pointer coordinates into a translated/scrolling content surface before hit-testing.
        virtual float HitTestY(float y) const { return y; }

        float Scale() const { return dpi / 96.f; }

        // Velocity (DIP/ms) of the last ~100 ms of finger movement: the displacement after the oldest sample divided by
        // the time since it. A finger that slowed down or rested before lifting therefore yields little or no momentum,
        // and one noisy report cannot throw the estimate.
        void EstimateTouchpadVelocity(float &vx, float &vy) const
        {
            vx = vy = 0.f;
            if (tpSamples.size() < 2)
                return;
            const ULONGLONG tEnd = tpSamples.back().t;
            size_t first = tpSamples.size() - 1;
            while (first > 0 && tEnd - tpSamples[first - 1].t <= 100)
                --first;
            const float span = (float)(tEnd - tpSamples[first].t);
            if (first + 1 >= tpSamples.size() || span < 12.f)
                return;
            float sx = 0.f, sy = 0.f;
            for (size_t i = first + 1; i < tpSamples.size(); ++i)
            {
                sx += tpSamples[i].dx;
                sy += tpSamples[i].dy;
            }
            vx = sx / span;
            vy = sy / span;
        }

        void EndTouchpadGesture()
        {
            if (tpScrolling)
            {
                const bool fresh = MonoMs() - tpLastMove < 90; // a rested finger carries no momentum
                if (fresh)
                    EstimateTouchpadVelocity(tpVelX, tpVelY);
                else
                    tpVelX = tpVelY = 0.f;
                OnTouchpadScrollEnd(tpVelX, tpVelY, tpLastX, tpLastY);
            }
            tpSamples.clear();
            tpScrolling = false;
            tpHaveCentroid = false;
            tpVelX = tpVelY = 0.f;
            tpLastMove = 0; // do not let a previous gesture's timestamp skew the next velocity sample
        }

        // Windows delivers a precision touchpad to applications as PT_TOUCHPAD pointers with no wheel messages
        // and no usable gesture API on some systems. Each contact is tracked by pointer id from its HIMETRIC
        // position; the movement of the centroid of two or more fingers becomes scroll deltas.
        // Returns true if the pointer was a touchpad pointer (the caller still lets Windows process it so the
        // cursor and clicks keep working).
        bool HandleTouchpadPointer(UINT msg, WPARAM wp)
        {
            const UINT32 id = GET_POINTERID_WPARAM(wp);
            POINTER_INPUT_TYPE type{};
            if (!GetPointerType(id, &type) || (int)type != 5 /*PT_TOUCHPAD*/)
                return false;
            POINTER_INFO info{};
            if (!GetPointerInfo(id, &info))
                return true;
            const ULONGLONG now = MonoMs();
            for (auto it = tpContacts.begin(); it != tpContacts.end();) // forget contacts whose UP was lost
                if (now - it->second.tick > 600)
                    it = tpContacts.erase(it);
                else
                    ++it;

            const bool down = msg != WM_POINTERUP && (info.pointerFlags & POINTER_FLAG_INCONTACT);
            if (!down)
            {
                tpContacts.erase(id);
                if (tpContacts.size() < 2)
                    EndTouchpadGesture();
                else
                    tpHaveCentroid = false;
                return true;
            }
            const bool isNew = tpContacts.find(id) == tpContacts.end();
            tpContacts[id] = TpContact{info.ptHimetricLocation, now};
            if (isNew)
                tpHaveCentroid = false; // the finger count changed: restart from the new centroid
            if (tpContacts.size() < 2)
            {
                EndTouchpadGesture();
                return true;
            }
            float cx = 0.f, cy = 0.f;
            for (auto &c : tpContacts)
            {
                cx += (float)c.second.himetric.x;
                cy += (float)c.second.himetric.y;
            }
            cx /= (float)tpContacts.size();
            cy /= (float)tpContacts.size();
            if (tpHaveCentroid)
            {
                // 2540 HIMETRIC = 1 inch = 96 DIP. The content follows the fingers 1:1 (kTouchpadGain = 1).
                const float k = 96.f / 2540.f * kTouchpadGain;
                const float dx = (cx - tpCx) * k, dy = (cy - tpCy) * k;
                if (dx != 0.f || dy != 0.f)
                {
                    tpSamples.push_back(TpSample{now, dx, dy});
                    while (tpSamples.size() > 1 && now - tpSamples.front().t > 120)
                        tpSamples.erase(tpSamples.begin());
                    tpLastMove = now;
                    lastTouchpadTick = now;
                    ClientDip(info.ptPixelLocation, tpLastX, tpLastY);
                    tpScrolling = true;
                    OnTouchpadScroll(dx, dy, tpLastX, tpLastY);
                }
            }
            tpCx = cx;
            tpCy = cy;
            tpHaveCentroid = true;
            return true;
        }

        virtual void ReleaseTarget()
        {
            if (br)
            {
                br->Release();
                br = nullptr;
            }
            if (rt)
            {
                rt->Release();
                rt = nullptr;
            }
        }

        bool EnsureTarget()
        {
            if (rt)
                return true;
            if (!g_d2d || !hwnd)
                return false;
            RECT rc;
            GetClientRect(hwnd, &rc);
            D2D1_HWND_RENDER_TARGET_PROPERTIES hp{};
            hp.hwnd = hwnd;
            hp.pixelSize.width = (UINT32)std::max<LONG>(1, rc.right - rc.left);
            hp.pixelSize.height = (UINT32)std::max<LONG>(1, rc.bottom - rc.top);
            hp.presentOptions = D2D1_PRESENT_OPTIONS_IMMEDIATELY; // never wait for v-sync inside EndDraw: the frame clock paces us
            for (int attempt = 0; attempt < 2 && !rt; ++attempt)
            {
                D2D1_RENDER_TARGET_PROPERTIES rtp{};
                rtp.type = D2D1_RENDER_TARGET_TYPE_DEFAULT;
                const bool premul = alphaTarget && attempt == 0;
                rtp.pixelFormat.format = premul ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_UNKNOWN;
                rtp.pixelFormat.alphaMode = premul ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_UNKNOWN;
                rtp.usage = D2D1_RENDER_TARGET_USAGE_NONE;
                rtp.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;
                if (FAILED(g_d2d->CreateHwndRenderTarget(&rtp, &hp, &rt)))
                    rt = nullptr;
                if (!premul)
                    break;
            }
            if (!rt)
                return false;
            rt->SetDpi((float)dpi, (float)dpi);
            rt->SetTextAntialiasMode(grayText || alphaTarget ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_DEFAULT);
            Col c = pal.text;
            if (FAILED(rt->CreateSolidColorBrush(&c, nullptr, &br)) || !br)
            {
                ReleaseTarget();
                return false;
            }
            return true;
        }

        void Render()
        {
            if (!EnsureTarget())
                return;
            hits.clear();
            rt->BeginDraw();
            Col clear = alphaTarget ? C(0, 0, 0, 0) : pal.bg;
            rt->Clear(&clear);
            if (alphaTarget)
            { // translucent surface painted with straight alpha over the acrylic backdrop
                drawOpacity = 1.f;
                const D2D1_SIZE_F sz = rt->GetSize(); // exactly the surface, no oversized geometry
                Fill(RF(0, 0, sz.width, sz.height), pal.bg);
            }
            Paint();
            if (rt->EndDraw() == D2DERR_RECREATE_TARGET)
                ReleaseTarget();
        }

        void Invalidate()
        {
            if (hwnd)
                InvalidateRect(hwnd, nullptr, FALSE);
        }

        float TrackValue(const HoverTrack &t) const
        {
            float v = EaseInOutCubic((float)(MonoMsD() - (double)t.started) / 115.f);
            return t.from + (t.to - t.from) * v;
        }

        void SetHoverTarget(int id, int param)
        {
            if (id == hoverId && param == hoverParam)
                return;
            const ULONGLONG now = MonoMs();
            auto retarget = [&](int i, int p, float to, float defFrom)
            {
                const auto key = std::make_pair(i, p);
                auto it = hoverTracks.find(key);
                float from = it != hoverTracks.end() ? TrackValue(it->second) : defFrom;
                hoverTracks[key] = HoverTrack{from, to, now};
            };
            if (hoverId != 0)
                retarget(hoverId, hoverParam, 0.f, 1.f);
            if (id != 0)
                retarget(id, param, 1.f, 0.f);
            hoverId = id;
            hoverParam = param;
            // No Invalidate here: the frame clock steps the hover animation and repaints on its next tick. An extra WM_PAINT would render and
            // present a second, unpaced frame inside the same refresh (the mouse message arrives at an arbitrary moment), and that
            // un-synchronised present is what the immediate-present target can show half-composed.
            if (hwnd)
                StartFrames(hwnd, TIMER_INTERACTION_ANIM);
            else
                Invalidate();
        }

        float HoverAmount(int id, int param = 0) const
        {
            if (id == 0)
                return 0.f;
            auto it = hoverTracks.find(std::make_pair(id, param));
            if (it == hoverTracks.end())
                return (id == hoverId && param == hoverParam) ? 1.f : 0.f;
            return TrackValue(it->second);
        }

        void AdvanceHoverAnimation()
        {
            const ULONGLONG now = MonoMs();
            bool running = false;
            for (auto it = hoverTracks.begin(); it != hoverTracks.end();)
            {
                if (now - it->second.started < 115)
                {
                    running = true;
                    ++it;
                }
                else
                    it = hoverTracks.erase(it);
            }
            for (auto &item : toggleTracks)
            {
                ToggleTrack &track = item.second;
                if (!track.started)
                    continue;
                if (now - track.started < 180)
                    running = true;
                else
                {
                    track.from = track.to;
                    track.started = 0;
                }
            }
            if (!running && hwnd)
                StopFrames(hwnd, TIMER_INTERACTION_ANIM);
            Invalidate();
        }

        // ---- drawing helpers (all in DIPs) ----
        void Color(Col c)
        {
            c.a *= Clamp01(drawOpacity) * Clamp01(masterOpacity);
            br->SetColor(&c);
        }
        void Fill(D2D1_RECT_F r, Col c)
        {
            Color(c);
            rt->FillRectangle(&r, br);
        }
        void RoundFill(D2D1_RECT_F r, float rad, Col c)
        {
            Color(c);
            D2D1_ROUNDED_RECT rr{r, rad, rad};
            rt->FillRoundedRectangle(&rr, br);
        }
        void RoundStroke(D2D1_RECT_F r, float rad, Col c, float w = 1.f)
        {
            Color(c);
            D2D1_ROUNDED_RECT rr{D2D1_RECT_F{r.left + w / 2, r.top + w / 2, r.right - w / 2, r.bottom - w / 2}, rad, rad};
            rt->DrawRoundedRectangle(&rr, br, w, nullptr);
        }
        void Circle(float cx, float cy, float rad, Col c)
        {
            Color(c);
            D2D1_ELLIPSE e{D2D1_POINT_2F{cx, cy}, rad, rad};
            rt->FillEllipse(&e, br);
        }
        void CircleStroke(float cx, float cy, float rad, Col c, float w)
        {
            Color(c);
            D2D1_ELLIPSE e{D2D1_POINT_2F{cx, cy}, rad, rad};
            rt->DrawEllipse(&e, br, w, nullptr);
        }
        void Line(float x1, float y1, float x2, float y2, Col c, float w = 1.f)
        {
            Color(c);
            rt->DrawLine(D2D1_POINT_2F{x1, y1}, D2D1_POINT_2F{x2, y2}, br, w, nullptr);
        }
        void Text(const std::wstring &s, D2D1_RECT_F r, float size, int weight, Col c, int halign = 0, int valign = 1,
                  bool icon = false, bool wrap = false, bool translate = true)
        {
            if (s.empty())
                return;
            // UI labels are funnelled through here (including Btn/Chip/SettingRow), so the panel
            // follows the selected language. User data must use TextRaw so it is never looked up.
            const wchar_t *shown = translate ? i18n::Tr(s.c_str()) : s.c_str();
            if (!shown || !*shown)
                return;
            IDWriteTextFormat *f = GetFormat(size, weight, halign, valign, icon, wrap);
            if (!f)
                return;
            Color(c);
            rt->DrawText(shown, (UINT32)wcslen(shown), f, &r, br, D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL);
        }
        void TextRaw(const std::wstring &s, D2D1_RECT_F r, float size, int weight, Col c, int halign = 0, int valign = 1,
                     bool icon = false, bool wrap = false)
        {
            Text(s, r, size, weight, c, halign, valign, icon, wrap, false);
        }
        void AddHit(D2D1_RECT_F r, int id, int param = 0) { hits.push_back({r, id, param}); }
        bool IsHover(int id, int param = 0) const { return hoverId == id && hoverParam == param; }

        // style: 0 card, 1 accent, 2 flat, 3 danger
        void Btn(D2D1_RECT_F r, int id, int param, const std::wstring &label, int style, float size = 14.f)
        {
            const float hov = HoverAmount(id, param);
            Col fill, fg = pal.text;
            if (style == 1)
            {
                fill = Mix(pal.accent, pal.accentHover, hov);
                fg = pal.onAccent;
            }
            else if (style == 3)
            {
                fill = Mix(pal.danger, pal.dangerHover, hov);
                fg = Hex(0xFFFFFF);
            }
            else if (style == 0)
                fill = Mix(pal.card, pal.cardHover, hov);
            else
                fill = Fade(pal.cardHover, hov);
            RoundFill(r, 6.f, fill);
            if (style == 0)
                RoundStroke(r, 6.f, pal.border, 1.f);
            Text(label, r, size, 600, fg, 1, 1);
            AddHit(r, id, param);
        }
        void Chip(D2D1_RECT_F r, int id, int param, const std::wstring &label, bool selected, bool translate = true)
        {
            const float hov = HoverAmount(id, param);
            RoundFill(r, RH(r) / 2, selected ? Mix(pal.accent, pal.accentHover, hov) : Mix(pal.card, pal.cardHover, hov));
            if (!selected)
                RoundStroke(r, RH(r) / 2, pal.border, 1.f);
            Text(label, r, 12.f, selected ? 600 : 400, selected ? pal.onAccent : pal.text, 1, 1, false, false, translate);
            AddHit(r, id, param);
        }
        void IconBtn(float cx, float cy, float diam, int id, int param, const wchar_t *glyph, int style, float glyphSize = 16.f)
        {
            D2D1_RECT_F r = RF(cx - diam / 2, cy - diam / 2, diam, diam);
            const float hov = HoverAmount(id, param);
            Col fill, fg = pal.text;
            if (style == 1)
            {
                fill = Mix(pal.accent, pal.accentHover, hov);
                fg = pal.onAccent;
            }
            else if (style == 3)
            {
                fill = Mix(pal.danger, pal.dangerHover, hov);
                fg = Hex(0xFFFFFF);
            }
            else
                fill = Mix(pal.card, pal.cardHover, hov);
            Circle(cx, cy, diam / 2, fill);
            if (style == 0)
                CircleStroke(cx, cy, diam / 2 - 0.5f, pal.border, 1.f);
            Text(glyph, r, glyphSize, 400, fg, 1, 1, true);
            AddHit(r, id, param);
        }
        void FlatIcon(D2D1_RECT_F r, int id, int param, const wchar_t *glyph, float glyphSize = 14.f)
        {
            const float hov = HoverAmount(id, param);
            if (hov > 0.001f)
                RoundFill(r, 6.f, Fade(pal.cardHover, hov));
            Text(glyph, r, glyphSize, 400, pal.text, 1, 1, true);
            AddHit(r, id, param);
        }
        void Toggle(float x, float y, int id, bool on, int param = 0)
        {
            D2D1_RECT_F r = RF(x, y, 40.f, 20.f);
            const auto key = std::make_pair(id, param);
            const float target = on ? 1.f : 0.f;
            ToggleTrack &track = toggleTracks[key];
            auto sample = [&]()
            {
                if (!track.started)
                    return track.to;
                return track.from + (track.to - track.from) * EaseOutCubic((float)(MonoMs() - track.started) / 180.f);
            };
            if (!track.initialized)
            {
                track.from = track.to = target;
                track.started = 0;
                track.initialized = true;
            }
            else if (std::fabs(track.to - target) > 0.001f)
            {
                track.from = sample();
                track.to = target;
                track.started = MonoMs();
                if (hwnd)
                    StartFrames(hwnd, TIMER_INTERACTION_ANIM);
            }
            float position = sample();
            if (track.started && MonoMs() - track.started >= 180)
            {
                track.from = track.to;
                track.started = 0;
                position = track.to;
            }
            const float hov = HoverAmount(id, param);
            Col trackFill = Mix(Fade(pal.accent, 0.f), pal.accent, position);
            trackFill = Mix(trackFill, pal.accentHover, hov * position);
            RoundFill(r, 10.f, trackFill);
            RoundStroke(r, 10.f, Mix(pal.sub, pal.accent, position), 1.2f);
            Circle(x + 10.f + 20.f * position, y + 10.f, 5.6f + 0.8f * hov, Mix(pal.sub, pal.onAccent, position));
            AddHit(D2D1_RECT_F{x - 6, y - 6, x + 46, y + 26}, id, param);
        }
        void Progress(D2D1_RECT_F r, float frac)
        {
            RoundFill(r, RH(r) / 2, pal.track);
            frac = Clamp01(frac);
            if (frac > 0.f)
            {
                D2D1_RECT_F f = r;
                f.right = r.left + std::max(RH(r), RW(r) * frac);
                RoundFill(f, RH(r) / 2, pal.accent);
            }
        }

        // ---- input ----
        bool HitAt(float x, float y, int &id, int &param) const
        {
            y = HitTestY(y);
            for (size_t i = hits.size(); i-- > 0;)
            {
                const Hit &h = hits[i];
                if (x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom)
                {
                    id = h.id;
                    param = h.param;
                    return true;
                }
            }
            return false;
        }

        // Screen-space pointer position (physical px) -> client DIPs.
        void ClientDip(POINT pt, float &x, float &y) const
        {
            ScreenToClient(hwnd, &pt);
            x = pt.x * 96.f / dpi;
            y = pt.y * 96.f / dpi;
        }

        virtual LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp)
        {
            switch (msg)
            {
            case WM_ERASEBKGND:
                return 1;
            case WM_TIMER:
                if (wp == TIMER_INTERACTION_ANIM)
                {
                    AdvanceHoverAnimation();
                    return 0;
                }
                break;
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                Render();
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_SIZE:
                if (rt)
                {
                    RECT rc;
                    GetClientRect(hwnd, &rc);
                    D2D1_SIZE_U sz{(UINT32)std::max<LONG>(1, rc.right), (UINT32)std::max<LONG>(1, rc.bottom)};
                    rt->Resize(&sz);
                    InvalidateRect(hwnd, nullptr, FALSE); // a resized target comes back empty: always repaint it
                }
                return 0;
            case WM_DPICHANGED:
                if (DeferDpiChange() && (UINT)HIWORD(wp) != dpi)
                    return 0; // the window only passes over the neighbouring monitor on its way in; it ends on its own one
                dpi = HIWORD(wp);
                ReleaseTarget();
                OnDpiChanged();
                Invalidate();
                return 0;
            case WM_MOUSEMOVE:
            {
                if (IsFlyoutHwnd(hwnd))
                    RouteTouchpadTo(hwnd); // the cursor is over the panel surface itself, not a child edit
                if (!tracking)
                {
                    TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd, 0};
                    TrackMouseEvent(&t);
                    tracking = true;
                }
                float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
                int id = 0, p = 0;
                HitAt(x, y, id, p);
                if (id != hoverId || p != hoverParam)
                    SetHoverTarget(id, p);
                return 0;
            }
            case WM_MOUSELEAVE:
                tracking = false;
                if (hoverId)
                    SetHoverTarget(0, 0);
                return 0;
            // Wheel input from a mouse, a precision touchpad (many small deltas) or a pen. Both the
            // legacy and the pointer flavours are handled so no input device is ever dropped.
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL:
            case WM_POINTERWHEEL:
            case WM_POINTERHWHEEL:
            case WM_UI_WHEEL:
            case WM_UI_HWHEEL:
            {
                const bool horizontal = msg == WM_MOUSEHWHEEL || msg == WM_POINTERHWHEEL || msg == WM_UI_HWHEEL;
                const bool viaHook = msg == WM_UI_WHEEL || msg == WM_UI_HWHEEL;
                const int delta = viaHook ? (int)(INT_PTR)wp : (int)GET_WHEEL_DELTA_WPARAM(wp);
                if (!viaHook && MonoMs() - lastTouchpadTick < 350)
                    return 0; // suppress only a possible OS-generated duplicate, never the physical-mouse hook route
                static int logged = 0;
                if (logged < 12)
                {
                    ++logged;
                    Wh_Log(L"wheel delta=%d via %s", delta, viaHook ? L"mouse hook" : L"window message");
                }
                float x, y;
                ClientDip(POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, x, y);
                OnWheel(delta, x, y, horizontal);
                return 0;
            }
            case WM_POINTERDOWN:
            {
                if (HandleTouchpadPointer(msg, wp))
                    break;
                const UINT32 pointerId = GET_POINTERID_WPARAM(wp);
                POINTER_INPUT_TYPE pointerType{};
                POINTER_INFO info{};
                if (!GetPointerType(pointerId, &pointerType) || (pointerType != PT_TOUCH && pointerType != PT_PEN) ||
                    !GetPointerInfo(pointerId, &info))
                    break;
                float x, y;
                ClientDip(info.ptPixelLocation, x, y);
                activePointerId = pointerId;
                pointerContact = true;
                pointerPanning = false;
                pointerRightDown = (info.pointerFlags & POINTER_FLAG_SECONDBUTTON) != 0;
                pointerDownX = pointerLastX = x;
                pointerDownY = pointerLastY = y;
                pointerDownHitId = pointerDownHitParam = 0;
                HitAt(x, y, pointerDownHitId, pointerDownHitParam);
                pointerPanAxis = PointerPanAxisAt(x, y);
                if (pointerPanAxis)
                {
                    SetCapture(hwnd);
                    return 0;
                }
                // Non-scrollable areas keep Windows' normal pen/touch mouse-compatibility behaviour.
                pointerContact = false;
                activePointerId = 0;
                break;
            }
            case WM_POINTERUPDATE:
            {
                if (HandleTouchpadPointer(msg, wp))
                    break;
                const UINT32 pointerId = GET_POINTERID_WPARAM(wp);
                if (!pointerContact || pointerId != activePointerId)
                    break;
                POINTER_INFO info{};
                if (!GetPointerInfo(pointerId, &info) || !(info.pointerFlags & POINTER_FLAG_INCONTACT))
                    return 0;
                float x, y;
                ClientDip(info.ptPixelLocation, x, y);
                const float dx = x - pointerDownX, dy = y - pointerDownY;
                if (!pointerPanning)
                {
                    const bool vert = pointerPanAxis == 1 && std::fabs(dy) >= 7.f && std::fabs(dy) >= std::fabs(dx) * 0.8f;
                    const bool horz = pointerPanAxis == 2 && std::fabs(dx) >= 7.f && std::fabs(dx) >= std::fabs(dy) * 0.8f;
                    if (vert || horz)
                    {
                        pointerPanning = true;
                        pointerDownHitId = pointerDownHitParam = 0;
                    }
                }
                if (pointerPanning)
                    OnPointerPan(x - pointerLastX, y - pointerLastY, x, y);
                pointerLastX = x;
                pointerLastY = y;
                return 0;
            }
            case WM_POINTERUP:
            {
                if (HandleTouchpadPointer(msg, wp))
                    break;
                const UINT32 pointerId = GET_POINTERID_WPARAM(wp);
                if (!pointerContact || pointerId != activePointerId)
                    break;
                // lParam carries the screen position too: a reliable tap location if the pointer info expired.
                POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                POINTER_INFO info{};
                if (GetPointerInfo(pointerId, &info))
                    pt = info.ptPixelLocation;
                if (GetCapture() == hwnd)
                    ReleaseCapture();
                if (pointerPanning)
                    OnPointerPanEnd();
                if (!pointerPanning)
                {
                    float x, y;
                    ClientDip(pt, x, y);
                    int id = 0, param = 0;
                    HitAt(x, y, id, param);
                    if (id != 0 && id == pointerDownHitId && param == pointerDownHitParam)
                        OnClick(id, param, pointerRightDown);
                }
                pointerContact = pointerPanning = pointerRightDown = false;
                activePointerId = 0;
                pointerDownHitId = pointerDownHitParam = 0;
                return 0;
            }
            case WM_POINTERCAPTURECHANGED:
                pointerContact = pointerPanning = pointerRightDown = false;
                activePointerId = 0;
                pointerDownHitId = pointerDownHitParam = 0;
                return 0;
            case WM_CAPTURECHANGED:
                if (lp && (HWND)lp != hwnd) // another window took the mouse in the middle of a press: nothing is held any more
                    downId = downParam = 0;
                return 0;
            case WM_CANCELMODE:
                downId = downParam = 0;
                break;
            case WM_LBUTTONDOWN:
            {
                SetCapture(hwnd);
                float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
                downId = 0;
                downParam = 0;
                HitAt(x, y, downId, downParam);
                return 0;
            }
            case WM_LBUTTONUP:
            case WM_RBUTTONUP:
            {
                if (msg == WM_LBUTTONUP && GetCapture() == hwnd)
                    ReleaseCapture();
                float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
                int id = 0, p = 0;
                HitAt(x, y, id, p);
                bool right = msg == WM_RBUTTONUP;
                bool ok = id != 0 && (right || (id == downId && p == downParam));
                downId = 0;
                downParam = 0;
                if (ok)
                    OnClick(id, p, right);
                return 0;
            }
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    };

} // namespace ui
