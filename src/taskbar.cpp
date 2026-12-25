#include "taskbar.h"

#include "engine.h"
#include "ui_api.h"

namespace tb
{

// ============================================================================
//  TASKBAR SIDE: finds each taskbar clock, injects preview + click interception
// ============================================================================

    namespace wf = winrt::Windows::Foundation;
    namespace wux = winrt::Windows::UI::Xaml;
    namespace wuxc = winrt::Windows::UI::Xaml::Controls;
    namespace wuxm = winrt::Windows::UI::Xaml::Media;
    namespace wuxi = winrt::Windows::UI::Xaml::Input;

    enum : UINT
    {
        WM_TD_CLEANUP = WM_APP + 1,
        WM_TD_REFRESH = WM_APP + 2
    };
    static const wchar_t kMsgClass[] = L"WinklokTaskbarMsgWnd";

    // With an auto-hidden taskbar, the bar stays on screen for as long as it is the foreground window. A click on one of
    // TrayNest's taskbar controls (the preview buttons, the bell, the clock) activates the taskbar like any click on it,
    // and nothing gives the foreground back, so the bar would never slide away again. After such a click, once the pointer
    // has left the bar, the foreground is handed to the window that was in front before (OnTick -> ReleaseTaskbarFocus).
    static std::atomic<ULONGLONG> g_tbInteractAt{0}; // GetTickCount64() of the last click on a TrayNest taskbar control

    struct Entry
    {
        DWORD tid = 0;
        wux::FrameworkElement clock{nullptr}; // SystemTray.DateTimeIconContent
        wuxc::Panel grid{nullptr};            // its ContainerGrid
        wux::FrameworkElement overlay{nullptr};
        wuxc::StackPanel host{nullptr}, previewStack{nullptr};
        wuxc::Viewbox scale{nullptr}; // scales the whole preview to the native clock height
        wuxc::Grid swBlock{nullptr}, tmBlock{nullptr}, swCompact{nullptr}, tmCompact{nullptr};
        wuxc::Border bell{nullptr};
        wux::FrameworkElement bellR{nullptr}; // the bell when it sits right of the date and time (its own element)
        wuxc::TextBlock bellRGlyph{nullptr};
        wuxc::TextBlock swLabel{nullptr}, swTime{nullptr}, swGlyph{nullptr}, tmLabel{nullptr}, tmTime{nullptr}, tmGlyph{nullptr};
        wuxc::TextBlock swCTime{nullptr}, swCGlyph{nullptr}, tmCTime{nullptr}, tmCGlyph{nullptr};
        wuxc::TextBlock swTag{nullptr}, tmTag{nullptr}; // compact "SW :" / "TI :" labels
        std::vector<wuxc::TextBlock> allText;
        std::vector<std::function<void()>> revokers;
        std::vector<std::pair<wux::FrameworkElement, wux::Thickness>> shifted;
        std::vector<std::pair<wux::FrameworkElement, wux::Visibility>> bells;
        wux::FrameworkElement bellLeaf{nullptr};
        ULONGLONG bellNextSearchMs = 0, bellDeepMs = 0, bellBackoffMs = 250;
        // Every tooltip attached to the native clock (and its ancestors) is removed and remembered here.
        std::vector<std::pair<wux::DependencyObject, wf::IInspectable>> tooltips;
        bool injected = false, bellHidden = false, seenLoaded = false;
        int injectFailures = 0, layoutKey = -1, badgeShown = -1;
        // Time stamps (ms, GetTickCount64) so the periodic jobs keep their cadence whatever the tick interval is.
        ULONGLONG unloadedSinceMs = 0, lastTipMs = 0, lastMeasureMs = 0, lastBrushMs = 0;
        double shift = 0, nativeH = 0, nativeDy = 0;

        void ClearUi()
        {
            overlay = nullptr;
            host = nullptr;
            previewStack = nullptr;
            scale = nullptr;
            swBlock = nullptr;
            tmBlock = nullptr;
            swCompact = nullptr;
            tmCompact = nullptr;
            bell = nullptr;
            bellR = nullptr;
            bellRGlyph = nullptr;
            swLabel = nullptr;
            swTime = nullptr;
            swGlyph = nullptr;
            tmLabel = nullptr;
            tmTime = nullptr;
            tmGlyph = nullptr;
            swCTime = nullptr;
            swCGlyph = nullptr;
            tmCTime = nullptr;
            tmCGlyph = nullptr;
            swTag = nullptr;
            tmTag = nullptr;
            allText.clear();
            grid = nullptr;
            injected = false;
            layoutKey = -1;
            badgeShown = -1;
            nativeH = nativeDy = 0;
        }
    };

    // XAML objects must never be destroyed off the UI thread / at process exit.
    [[clang::no_destroy]] static std::optional<
        std::vector<std::shared_ptr<Entry>>> g_entries{std::in_place};
    static std::mutex g_entMtx;
    static std::map<DWORD, HWND> g_msgWnds;
    static std::map<DWORD, UINT> g_msgTickMs; // current timer interval of each message window
    static std::mutex g_msgMtx;
    static bool g_msgClassRegistered = false;

    // ---- helpers ---------------------------------------------------------------
    static bool StartsWith(const winrt::hstring &s, const wchar_t *p)
    {
        size_t n = wcslen(p);
        return s.size() >= n && wcsncmp(s.c_str(), p, n) == 0;
    }

    bool ContainsNoCase(const wchar_t *hay, const wchar_t *needle)
    {
        if (!hay || !needle)
            return false;
        std::wstring h(hay), n(needle);
        std::transform(h.begin(), h.end(), h.begin(), ::towlower);
        std::transform(n.begin(), n.end(), n.begin(), ::towlower);
        return h.find(n) != std::wstring::npos;
    }

    template <class F>
    static bool WalkVisual(wux::DependencyObject const &root, F &&fn, int depth = 0, int maxDepth = 40)
    {
        if (!root || depth > maxDepth)
            return false;
        if (fn(root, depth))
            return true;
        int n = wuxm::VisualTreeHelper::GetChildrenCount(root);
        for (int i = 0; i < n; ++i)
            if (WalkVisual(wuxm::VisualTreeHelper::GetChild(root, i), fn, depth + 1, maxDepth))
                return true;
        return false;
    }

    // Find the native taskbar content element by its stable XAML class name.
    static wux::FrameworkElement FindVisualByClass(wux::DependencyObject const &root, const wchar_t *className, int maxDepth = 32)
    {
        wux::FrameworkElement found{nullptr};
        WalkVisual(root, [&](wux::DependencyObject const &o, int)
                   {
            auto fe = o.try_as<wux::FrameworkElement>();
            if (!fe)
                return false;
            try
            {
                if (winrt::get_class_name(fe) == className)
                {
                    found = fe;
                    return true;
                }
            }
            catch (...)
            {
            }
            return false; }, 0, maxDepth);
        return found;
    }

    // Find a named/classed element in the native taskbar XAML tree. These stable
    // identifiers are more reliable than localized accessibility labels.
    static wux::FrameworkElement FindVisualByName(wux::DependencyObject const &root, const wchar_t *name, int maxDepth = 32)
    {
        wux::FrameworkElement found{nullptr};
        WalkVisual(root, [&](wux::DependencyObject const &o, int)
                   {
            auto fe = o.try_as<wux::FrameworkElement>();
            if (fe && _wcsicmp(fe.Name().c_str(), name) == 0)
            {
                found = fe;
                return true;
            }
            return false; }, 0, maxDepth);
        return found;
    }

    static wuxm::SolidColorBrush MakeBrush(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
    {
        wuxm::SolidColorBrush br;
        br.Color(winrt::Windows::UI::Color{a, r, g, b});
        return br;
    }

    // ---- tooltips (the hover card) ---------------------------------------------------------
    // Windows re-attaches a tooltip every time the clock text refreshes, so the removal is
    // repeated on every pointer-enter and on a short timer. Originals are kept for restore.
    static void ClearClockTooltips(Entry &en)
    {
        if (!en.clock)
            return;
        auto clear = [&](wux::DependencyObject const &o)
        {
            try
            {
                auto cur = wuxc::ToolTipService::GetToolTip(o);
                if (!cur)
                    return;
                bool known = false;
                for (auto &t : en.tooltips)
                    if (t.first == o)
                    {
                        known = true;
                        break;
                    }
                if (!known)
                    en.tooltips.emplace_back(o, cur);
                if (auto tt = cur.try_as<wuxc::ToolTip>())
                    tt.IsOpen(false);
                wuxc::ToolTipService::SetToolTip(o, nullptr);
            }
            catch (...)
            {
            }
        };
        wux::DependencyObject a = en.clock;
        for (int i = 0; i < 5 && a; ++i)
        {
            clear(a);
            a = wuxm::VisualTreeHelper::GetParent(a);
        }
        WalkVisual(en.clock, [&](wux::DependencyObject const &o, int)
                   { clear(o); return false; }, 0, 32);
    }

    static void RestoreClockTooltips(Entry &en)
    {
        for (auto &tip : en.tooltips)
        {
            try
            {
                wuxc::ToolTipService::SetToolTip(tip.first, tip.second);
            }
            catch (...)
            {
            }
        }
        en.tooltips.clear();
    }

    // ---- brush / layout ----------------------------------------------------------
    static wuxm::Brush NativeForeground(Entry &en)
    {
        wuxm::Brush result{nullptr};
        if (!en.grid)
            return result;
        WalkVisual(en.grid, [&](wux::DependencyObject const &o, int)
                   {
        if (auto t = o.try_as<wuxc::TextBlock>()) {
            if (!StartsWith(t.Name(), L"Winklok") && t.Text().size() > 0) { result = t.Foreground(); return true; }
        }
        return false; }, 0, 12);
        return result;
    }

    static void ApplyBrushes(Entry &en)
    {
        auto fg = NativeForeground(en);
        if (!fg)
            fg = MakeBrush(255, 255, 255, 255);
        for (auto const &t : en.allText)
            if (t)
                t.Foreground(fg);
    }

    static void ShiftNative(Entry &en, double w, double r = 0)
    {
        if (!en.grid)
            return;
        if (w <= 0.5 && r <= 0.5)
        {
            for (auto &p : en.shifted)
            {
                try
                {
                    p.first.Margin(p.second);
                }
                catch (...)
                {
                }
            }
            en.shifted.clear();
            en.shift = 0;
            return;
        }
        auto kids = en.grid.Children();
        for (uint32_t i = 0; i < kids.Size(); ++i)
        {
            auto fe = kids.GetAt(i).try_as<wux::FrameworkElement>();
            if (!fe || StartsWith(fe.Name(), L"Winklok"))
                continue;
            wux::Thickness orig = fe.Margin();
            bool known = false;
            for (auto &p : en.shifted)
                if (p.first == fe)
                {
                    orig = p.second;
                    known = true;
                    break;
                }
            if (!known)
                en.shifted.emplace_back(fe, orig);
            fe.Margin(wux::Thickness{orig.Left + w, orig.Top, orig.Right + r, orig.Bottom});
        }
        en.shift = w;
    }

    // Vertical extent (height + centre offset inside the grid) of the native date/time text.
    static void Remeasure(Entry &en)
    {
        double top = 1e9, bot = -1e9, h = 0, dy = 0, gridH = 0;
        try
        {
            gridH = en.grid.ActualHeight();
            WalkVisual(en.grid, [&](wux::DependencyObject const &o, int)
                       {
            if (auto t = o.try_as<wuxc::TextBlock>()) {
                if (!StartsWith(t.Name(), L"Winklok") && t.Text().size() > 0 && t.ActualHeight() > 0 &&
                    t.Visibility() == wux::Visibility::Visible) {
                    auto pt = t.TransformToVisual(en.grid).TransformPoint(wf::Point{0.f, 0.f});
                    top = std::min(top, (double)pt.Y);
                    bot = std::max(bot, (double)pt.Y + t.ActualHeight());
                }
            }
            return false; }, 0, 12);
        }
        catch (...)
        {
            top = 1e9;
            bot = -1e9;
        }
        if (bot > top)
        {
            h = bot - top;
            if (gridH > 8)
                dy = (top + bot) / 2 - gridH / 2;
        }
        else
        {
            h = 32.0;
        }
        if (gridH > 8)
            h = std::min(h, gridH - 4);
        h = std::max(18.0, h);
        if (std::fabs(dy) > 8)
            dy = 0;
        if (std::fabs(h - en.nativeH) > 0.5 || std::fabs(dy - en.nativeDy) > 0.5)
        {
            en.nativeH = h;
            en.nativeDy = dy;
            en.layoutKey = -1;
        }
    }

    // Find and hide only the native notification glyph, never its parent button.
    static wux::FrameworkElement FindNativeBell(Entry &en, bool deep)
    {
        constexpr const wchar_t *kLeaf = L"SystemTray.TextIconContent";
        try
        {
            wux::DependencyObject cur = en.clock; // the clock lives inside NotificationCenterButton
            for (int i = 0; i < 16 && cur; ++i)
            {
                cur = wuxm::VisualTreeHelper::GetParent(cur);
                if (!cur)
                    break;
                auto fe = cur.try_as<wux::FrameworkElement>();
                if (fe && fe.Name() == L"NotificationCenterButton")
                    return FindVisualByClass(fe, kLeaf, 16);
            }
            if (deep) // rare full search, at most every 30 s
                if (auto xr = en.clock.XamlRoot())
                    if (auto btn = FindVisualByName(xr.Content(), L"NotificationCenterButton", 64))
                        return FindVisualByClass(btn, kLeaf, 64);
        }
        catch (...)
        {
        }
        return nullptr;
    }

    static void ApplyBell(Entry &en)
    {
        if (!WkActive())
            return;
        const ULONGLONG now = GetTickCount64();
        bool attached = false;
        if (en.bellLeaf)
            try
            {
                attached = (bool)wuxm::VisualTreeHelper::GetParent(en.bellLeaf);
            }
            catch (...)
            {
            }
        if (!attached)
        {
            if (en.bellLeaf)
            {
                en.bellLeaf = nullptr;
                en.bellBackoffMs = 250;
                en.bellNextSearchMs = 0;
            } // taskbar rebuilt: look again at once
            en.bellHidden = false;
            if (now < en.bellNextSearchMs)
                return;
            const bool deep = now >= en.bellDeepMs;
            if (deep)
                en.bellDeepMs = now + 30000;
            en.bellLeaf = FindNativeBell(en, deep);
            if (!en.bellLeaf)
            {
                en.bellNextSearchMs = now + en.bellBackoffMs;
                en.bellBackoffMs = std::min<ULONGLONG>(en.bellBackoffMs * 2, 2000);
                return;
            }
            const auto orig = en.bellLeaf.Visibility();
            if (en.bells.empty() || orig != wux::Visibility::Collapsed)
            {
                en.bells.clear();
                en.bells.emplace_back(en.bellLeaf, orig);
                if (td::g_set.bellUnset.load())
                {
                    td::g_set.bellUnset = false;
                    td::g_set.showBell = orig == wux::Visibility::Visible ? 1 : 0;
                    td::g_set.Save();
                }
            }
        }
        try
        {
            if (en.bellLeaf.Visibility() != wux::Visibility::Collapsed)
                en.bellLeaf.Visibility(wux::Visibility::Collapsed);
            en.bellHidden = true;
        }
        catch (...)
        {
            en.bellLeaf = nullptr;
            en.bellHidden = false;
        }
    }

    // ---- click handling ------------------------------------------------------------------
    static bool IsLeft(wf::IInspectable const &sender, wuxi::PointerRoutedEventArgs const &e, bool release)
    {
        try
        {
            auto src = sender.try_as<wux::UIElement>();
            if (!src)
                return false;
            auto props = e.GetCurrentPoint(src).Properties();
            if (release)
                return props.PointerUpdateKind() == winrt::Windows::UI::Input::PointerUpdateKind::LeftButtonReleased;
            return props.IsLeftButtonPressed();
        }
        catch (...)
        {
            return false;
        }
    }

    void PostRefreshAll();

    static void HookRegion(Entry &en, wux::UIElement const &el)
    {
        Entry *pe = &en; // entries are heap-allocated and outlive their (revoked) handlers
        auto t1 = el.PointerPressed([](wf::IInspectable const &s, wuxi::PointerRoutedEventArgs const &e)
                                    {
        if (!WkActive() || !IsLeft(s, e, false)) return;
        g_tbInteractAt = GetTickCount64();
        // Notify the panel before Windows deactivates it, so the focus-loss handler
        // cannot hide it before the clock-toggle message arrives.
        ui::NotifyTaskbarClockPress();
        e.Handled(true); });
        auto t2 = el.PointerReleased([](wf::IInspectable const &s, wuxi::PointerRoutedEventArgs const &e)
                                     {
                                         if (!WkActive() || !IsLeft(s, e, true))
                                             return;
                                         e.Handled(true);
                                         ui::RequestTogglePanel(false); // the single activation path
                                     });
        // The native flyout opens from the routed Tapped event: swallow it, but never toggle here.
        auto t3 = el.Tapped([](wf::IInspectable const &, wuxi::TappedRoutedEventArgs const &e)
                            {
        if (WkActive()) e.Handled(true); });
        auto t4 = el.PointerEntered([pe](wf::IInspectable const &, wuxi::PointerRoutedEventArgs const &)
                                    {
                                        if (WkActive())
                                            ClearClockTooltips(*pe); // kill the hover card before it can show
                                    });
        en.revokers.push_back([el, t1, t2, t3, t4]()
                              {
        try { el.PointerPressed(t1); el.PointerReleased(t2); el.Tapped(t3); el.PointerEntered(t4); } catch (...) {} });
    }

    static void HookButton(Entry &en, wux::UIElement const &el, std::function<void()> action, std::function<void()> onPress = nullptr)
    {
        auto t1 = el.PointerPressed([onPress](wf::IInspectable const &, wuxi::PointerRoutedEventArgs const &e)
                                    {
        e.Handled(true);
        g_tbInteractAt = GetTickCount64();
        if (onPress && WkActive()) onPress(); });
        auto t2 = el.PointerReleased([action](wf::IInspectable const &, wuxi::PointerRoutedEventArgs const &e)
                                     {
        e.Handled(true);
        if (!WkActive()) return;
        action();
        PostRefreshAll(); });
        auto t3 = el.Tapped([](wf::IInspectable const &, wuxi::TappedRoutedEventArgs const &e)
                            { e.Handled(true); });
        auto t4 = el.PointerEntered([](wf::IInspectable const &s, wuxi::PointerRoutedEventArgs const &)
                                    {
        if (auto b = s.try_as<wuxc::Border>()) b.Background(MakeBrush(40, 160, 160, 160)); });
        auto t5 = el.PointerExited([](wf::IInspectable const &s, wuxi::PointerRoutedEventArgs const &)
                                   {
        if (auto b = s.try_as<wuxc::Border>()) b.Background(MakeBrush(0, 0, 0, 0)); });
        en.revokers.push_back([el, t1, t2, t3, t4, t5]()
                              {
        try { el.PointerPressed(t1); el.PointerReleased(t2); el.Tapped(t3); el.PointerEntered(t4); el.PointerExited(t5); } catch (...) {} });
    }

    // ---- injection -----------------------------------------------------------------------
    // The preview is authored at a fixed 36-unit height and a Viewbox scales it to the exact
    // height of the native date/time text, so every element stays proportional at any taskbar height.
    static const wchar_t kHostXaml[] = LR"XAML(
<StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
            xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
            x:Name="WinklokHost" Grid.RowSpan="99" Grid.ColumnSpan="99"
            Orientation="Horizontal" HorizontalAlignment="Left" VerticalAlignment="Center"
            Background="Transparent" Margin="4,0,2,0" Visibility="Collapsed">
  <Viewbox x:Name="WinklokScale" Stretch="Uniform" VerticalAlignment="Center" Height="32">
    <StackPanel Orientation="Horizontal" Height="36" VerticalAlignment="Center">
      <StackPanel x:Name="WinklokPreviewStack" Orientation="Horizontal" VerticalAlignment="Center" Margin="0,0,6,0">
        <Grid x:Name="WinklokSwBlock" Width="88" Height="36" Visibility="Collapsed">
          <Grid.ColumnDefinitions><ColumnDefinition Width="*"/><ColumnDefinition Width="20"/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="*"/><RowDefinition Height="*"/></Grid.RowDefinitions>
          <TextBlock x:Name="WinklokSwLabel" Grid.Row="0" Text="Stopwatch" FontSize="10" Opacity="0.75"
                     HorizontalAlignment="Center" VerticalAlignment="Center" TextTrimming="CharacterEllipsis"/>
          <TextBlock x:Name="WinklokSwTime" Grid.Row="1" Text="00:00.0" FontSize="15" FontWeight="SemiBold"
                     TextAlignment="Center" HorizontalAlignment="Stretch" VerticalAlignment="Center"/>
          <StackPanel Grid.Column="1" Grid.RowSpan="2" Orientation="Vertical" HorizontalAlignment="Right" VerticalAlignment="Center">
            <Border x:Name="WinklokSwToggle" Width="20" Height="18" CornerRadius="4" Background="Transparent">
              <TextBlock x:Name="WinklokSwGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                         Text="&#xE768;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <Border x:Name="WinklokSwReset" Width="20" Height="18" CornerRadius="4" Background="Transparent">
              <TextBlock x:Name="WinklokSwResetGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                         Text="&#xE777;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
          </StackPanel>
        </Grid>
        <Grid x:Name="WinklokTmBlock" Width="88" Height="36" Visibility="Collapsed">
          <Grid.ColumnDefinitions><ColumnDefinition Width="*"/><ColumnDefinition Width="20"/></Grid.ColumnDefinitions>
          <Grid.RowDefinitions><RowDefinition Height="*"/><RowDefinition Height="*"/></Grid.RowDefinitions>
          <TextBlock x:Name="WinklokTmLabel" Grid.Row="0" Text="Timer" FontSize="10" Opacity="0.75"
                     HorizontalAlignment="Center" VerticalAlignment="Center" TextTrimming="CharacterEllipsis" MaxWidth="66"/>
          <TextBlock x:Name="WinklokTmTime" Grid.Row="1" Text="00:00" FontSize="15" FontWeight="SemiBold"
                     TextAlignment="Center" HorizontalAlignment="Stretch" VerticalAlignment="Center"/>
          <StackPanel Grid.Column="1" Grid.RowSpan="2" Orientation="Vertical" HorizontalAlignment="Right" VerticalAlignment="Center">
            <Border x:Name="WinklokTmToggle" Width="20" Height="18" CornerRadius="4" Background="Transparent">
              <TextBlock x:Name="WinklokTmGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                         Text="&#xE769;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
            <Border x:Name="WinklokTmCancel" Width="20" Height="18" CornerRadius="4" Background="Transparent">
              <TextBlock x:Name="WinklokTmCancelGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                         Text="&#xE711;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
            </Border>
          </StackPanel>
        </Grid>
        <Grid x:Name="WinklokSwCompactBlock" Width="124" Height="18" Visibility="Collapsed">
          <Grid.ColumnDefinitions>
            <ColumnDefinition Width="28"/><ColumnDefinition Width="*"/><ColumnDefinition Width="18"/><ColumnDefinition Width="18"/>
          </Grid.ColumnDefinitions>
          <TextBlock x:Name="WinklokSwTag" Grid.Column="0" Text="SW :" FontSize="10" Opacity="0.8" VerticalAlignment="Center"/>
          <TextBlock x:Name="WinklokSwCompactTime" Grid.Column="1" Text="00:00.0" FontSize="13" FontWeight="SemiBold"
                     TextAlignment="Center" HorizontalAlignment="Stretch" VerticalAlignment="Center"/>
          <Border x:Name="WinklokSwCompactToggle" Grid.Column="2" Width="18" Height="18" CornerRadius="4" Background="Transparent">
            <TextBlock x:Name="WinklokSwCompactGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                       Text="&#xE768;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
          </Border>
          <Border x:Name="WinklokSwCompactReset" Grid.Column="3" Width="18" Height="18" CornerRadius="4" Background="Transparent">
            <TextBlock x:Name="WinklokSwCompactResetGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                       Text="&#xE777;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
          </Border>
        </Grid>
        <Grid x:Name="WinklokTmCompactBlock" Width="124" Height="18" Visibility="Collapsed">
          <Grid.ColumnDefinitions>
            <ColumnDefinition Width="28"/><ColumnDefinition Width="*"/><ColumnDefinition Width="18"/><ColumnDefinition Width="18"/>
          </Grid.ColumnDefinitions>
          <TextBlock x:Name="WinklokTmTag" Grid.Column="0" Text="TI :" FontSize="10" Opacity="0.8" VerticalAlignment="Center"/>
          <TextBlock x:Name="WinklokTmCompactTime" Grid.Column="1" Text="00:00" FontSize="13" FontWeight="SemiBold"
                     TextAlignment="Center" HorizontalAlignment="Stretch" VerticalAlignment="Center"/>
          <Border x:Name="WinklokTmCompactToggle" Grid.Column="2" Width="18" Height="18" CornerRadius="4" Background="Transparent">
            <TextBlock x:Name="WinklokTmCompactGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                       Text="&#xE769;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
          </Border>
          <Border x:Name="WinklokTmCompactCancel" Grid.Column="3" Width="18" Height="18" CornerRadius="4" Background="Transparent">
            <TextBlock x:Name="WinklokTmCompactCancelGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="9"
                       Text="&#xE711;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
          </Border>
        </Grid>
      </StackPanel>
      <Border x:Name="WinklokBell" Width="26" Height="36" CornerRadius="5" Background="Transparent"
              VerticalAlignment="Center" Visibility="Collapsed">
        <Grid>
          <TextBlock x:Name="WinklokBellGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="15"
                     Text="&#xEA8F;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
          <TextBlock x:Name="WinklokBellBadge" FontSize="9" FontWeight="Bold" Foreground="#FFFF6B6B" Visibility="Collapsed"
                     HorizontalAlignment="Right" VerticalAlignment="Top" Margin="0,4,0,0"/>
        </Grid>
      </Border>
    </StackPanel>
  </Viewbox>
</StackPanel>
)XAML";

    static const wchar_t kOverlayXaml[] = LR"XAML(
<Border xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        x:Name="WinklokOverlay" Grid.RowSpan="99" Grid.ColumnSpan="99"
        Background="Transparent" HorizontalAlignment="Stretch" VerticalAlignment="Stretch"/>
)XAML";

    // The bell when it is placed right of the date and time: its own element in the clock grid (right aligned).
    static const wchar_t kBellRXaml[] = LR"XAML(
<Viewbox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
         xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
         x:Name="WinklokBellRScale" Grid.RowSpan="99" Grid.ColumnSpan="99" Stretch="Uniform" Height="32"
         HorizontalAlignment="Right" VerticalAlignment="Center" Visibility="Collapsed">
  <Border x:Name="WinklokBellRBtn" Width="26" Height="36" CornerRadius="5" Background="Transparent">
    <Grid>
      <TextBlock x:Name="WinklokBellRGlyph" FontFamily="Segoe Fluent Icons, Segoe MDL2 Assets" FontSize="15"
                 Text="&#xEA8F;" HorizontalAlignment="Center" VerticalAlignment="Center"/>
      <TextBlock x:Name="WinklokBellBadge" FontSize="9" FontWeight="Bold" Foreground="#FFFF6B6B" Visibility="Collapsed"
                 HorizontalAlignment="Right" VerticalAlignment="Top" Margin="0,4,0,0"/>
    </Grid>
  </Border>
</Viewbox>
)XAML";

    template <class T>
    static T Named(wux::FrameworkElement const &root, const wchar_t *name)
    {
        return root.FindName(name).as<T>();
    }

    static void RemoveOurChildren(Entry &en)
    {
        if (!en.grid)
            return;
        auto kids = en.grid.Children();
        for (int i = (int)kids.Size() - 1; i >= 0; --i)
        {
            auto fe = kids.GetAt((uint32_t)i).try_as<wux::FrameworkElement>();
            if (fe && StartsWith(fe.Name(), L"Winklok"))
                kids.RemoveAt((uint32_t)i);
        }
    }

    void OpenWindowsNotifications()
    {
        // The Notification Center protocol opens it without synthesising keystrokes (which other apps' keyboard hooks see,
        // which mix with modifier keys the user is holding and which do nothing when the Win key is disabled or remapped).
        if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"ms-actioncenter:", nullptr, nullptr, SW_SHOWNORMAL) > 32)
            return;
        // Fallback: Windows 11's Win+N shortcut opens Notification Center.
        INPUT keys[4]{};
        keys[0].type = INPUT_KEYBOARD;
        keys[0].ki.wVk = VK_LWIN;
        keys[1].type = INPUT_KEYBOARD;
        keys[1].ki.wVk = L'N';
        keys[2].type = INPUT_KEYBOARD;
        keys[2].ki.wVk = L'N';
        keys[2].ki.dwFlags = KEYEVENTF_KEYUP;
        keys[3].type = INPUT_KEYBOARD;
        keys[3].ki.wVk = VK_LWIN;
        keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(ARRAYSIZE(keys), keys, sizeof(INPUT));
    }

    static bool Inject(Entry &en)
    {
        if (en.injected || !en.clock)
            return en.injected;
        try
        {
            wux::FrameworkElement gridEl{nullptr};
            WalkVisual(en.clock, [&](wux::DependencyObject const &o, int)
                       {
            if (auto fe = o.try_as<wux::FrameworkElement>())
                if (fe.Name() == L"ContainerGrid" && fe.try_as<wuxc::Panel>()) { gridEl = fe; return true; }
            return false; });
            if (!gridEl)
            { // fallback: first Grid below the clock
                WalkVisual(en.clock, [&](wux::DependencyObject const &o, int)
                           {
                if (auto g = o.try_as<wuxc::Grid>()) { gridEl = g; return true; }
                return false; });
                if (gridEl)
                    Wh_Log(L"ContainerGrid not found, using first Grid '%s'", gridEl.Name().c_str());
            }
            if (!gridEl)
            {
                en.injectFailures++;
                return false;
            }
            en.grid = gridEl.as<wuxc::Panel>();
            RemoveOurChildren(en); // leftovers from a previous injection into this same grid

            en.host = wux::Markup::XamlReader::Load(kHostXaml).as<wuxc::StackPanel>();
            en.overlay = wux::Markup::XamlReader::Load(kOverlayXaml).as<wux::FrameworkElement>();

            auto tb = [&](const wchar_t *n)
            { return Named<wuxc::TextBlock>(en.host, n); };
            en.scale = Named<wuxc::Viewbox>(en.host, L"WinklokScale");
            en.previewStack = Named<wuxc::StackPanel>(en.host, L"WinklokPreviewStack");
            en.swBlock = Named<wuxc::Grid>(en.host, L"WinklokSwBlock");
            en.tmBlock = Named<wuxc::Grid>(en.host, L"WinklokTmBlock");
            en.swCompact = Named<wuxc::Grid>(en.host, L"WinklokSwCompactBlock");
            en.tmCompact = Named<wuxc::Grid>(en.host, L"WinklokTmCompactBlock");
            en.bell = Named<wuxc::Border>(en.host, L"WinklokBell");
            en.bellR = wux::Markup::XamlReader::Load(kBellRXaml).as<wux::FrameworkElement>();
            en.bellRGlyph = Named<wuxc::TextBlock>(en.bellR, L"WinklokBellRGlyph");
            en.swLabel = tb(L"WinklokSwLabel");
            en.swTime = tb(L"WinklokSwTime");
            en.swGlyph = tb(L"WinklokSwGlyph");
            en.tmLabel = tb(L"WinklokTmLabel");
            en.tmTime = tb(L"WinklokTmTime");
            en.tmGlyph = tb(L"WinklokTmGlyph");
            en.swCTime = tb(L"WinklokSwCompactTime");
            en.swCGlyph = tb(L"WinklokSwCompactGlyph");
            en.tmCTime = tb(L"WinklokTmCompactTime");
            en.tmCGlyph = tb(L"WinklokTmCompactGlyph");
            en.swTag = tb(L"WinklokSwTag");
            en.tmTag = tb(L"WinklokTmTag");
            en.swLabel.Text(i18n::Tr(L"Stopwatch"));
            en.tmLabel.Text(i18n::Tr(L"Timer"));
            en.allText.clear();
            for (const wchar_t *n : {L"WinklokSwLabel", L"WinklokSwTime", L"WinklokSwGlyph", L"WinklokSwResetGlyph",
                                     L"WinklokTmLabel", L"WinklokTmTime", L"WinklokTmGlyph", L"WinklokTmCancelGlyph",
                                     L"WinklokSwTag", L"WinklokSwCompactTime", L"WinklokSwCompactGlyph",
                                     L"WinklokSwCompactResetGlyph", L"WinklokTmTag", L"WinklokTmCompactTime",
                                     L"WinklokTmCompactGlyph", L"WinklokTmCompactCancelGlyph", L"WinklokBellGlyph"})
                en.allText.push_back(tb(n));

            en.allText.push_back(en.bellRGlyph);
            en.grid.Children().Append(en.overlay);
            en.grid.Children().Append(en.host);
            en.grid.Children().Append(en.bellR);

            HookRegion(en, en.overlay);
            HookRegion(en, en.host);
            HookRegion(en, en.clock); // fallback in case a clock child lies outside the overlay's hit area

            auto swToggle = []()
            { td::g_eng.SwToggle(); };
            auto swReset = []()
            { td::g_eng.SwReset(); };
            auto tmToggle = []()
            { if (int id = td::g_eng.PreviewTimerId()) td::g_eng.TimerToggle(id); };
            auto tmCancel = []()
            { if (int id = td::g_eng.PreviewTimerId()) td::g_eng.TimerCancel(id); };
            struct BtnDef
            {
                const wchar_t *name;
                std::function<void()> fn;
            };
            BtnDef defs[] = {
                {L"WinklokSwToggle", swToggle},
                {L"WinklokSwReset", swReset},
                {L"WinklokSwCompactToggle", swToggle},
                {L"WinklokSwCompactReset", swReset},
                {L"WinklokTmToggle", tmToggle},
                {L"WinklokTmCancel", tmCancel},
                {L"WinklokTmCompactToggle", tmToggle},
                {L"WinklokTmCompactCancel", tmCancel},
                {L"WinklokBell", []()
                 { ui::RequestToggleNotifications(); }},
            };
            for (auto &d : defs)
            { // the bell announces its press like the clock does, so the panels' focus-loss handling waits for the toggle
                const bool isBell = wcscmp(d.name, L"WinklokBell") == 0;
                HookButton(en, Named<wux::UIElement>(en.host, d.name), d.fn,
                           isBell ? std::function<void()>([]()
                                                          { ui::NotifyTaskbarClockPress(); })
                                  : nullptr);
            }

            HookButton(en, Named<wux::UIElement>(en.bellR, L"WinklokBellRBtn"), []()
                       { ui::RequestToggleNotifications(); }, []()
                       { ui::NotifyTaskbarClockPress(); });
            en.layoutKey = -1;
            en.lastBrushMs = GetTickCount64();
            ClearClockTooltips(en);
            en.injected = true;
            en.injectFailures = 0;
            Wh_Log(L"injected into a taskbar clock");
            return true;
        }
        catch (winrt::hresult_error const &ex)
        {
            Wh_Log(L"inject failed: 0x%08X %s", (unsigned)ex.code().value, ex.message().c_str());
        }
        catch (...)
        {
            Wh_Log(L"inject failed (unknown exception)");
        }
        en.injectFailures++;
        return false;
    }

    static void Restore(Entry &en)
    {
        try
        {
            for (auto &r : en.revokers)
                r();
            en.revokers.clear();
            ShiftNative(en, 0);
            for (auto &b : en.bells)
            {
                try
                {
                    b.first.Visibility(b.second);
                }
                catch (...)
                {
                }
            }
            en.bells.clear();
            en.bellLeaf = nullptr;
            en.bellHidden = false;
            RestoreClockTooltips(en);
            RemoveOurChildren(en);
        }
        catch (...)
        {
            Wh_Log(L"exception while restoring clock");
        }
        en.ClearUi();
    }

    static void ApplyPreview(Entry &en, const td::PreviewSnap &p)
    {
        if (!en.injected)
            return;
        try
        {
            auto &S = td::g_set;
            const ULONGLONG nowMs = GetTickCount64();
            if (en.layoutKey < 0 || nowMs - en.lastMeasureMs >= 500)
            {
                en.lastMeasureMs = nowMs;
                Remeasure(en);
            }

            const bool showAny = S.showPreviews.load() && (p.swOn || p.tmOn);
            const bool compact = showAny && p.swOn && p.tmOn && S.stacked.load() != 0; // two one-line rows
            const int bellMode = S.showBell.load();
            const bool bell = bellMode == 1 || (bellMode == 2 && td::g_nfCount.load() > 0);
            const bool bellRight = S.bellSide.load() != 0;
            const int key = (showAny ? 1 : 0) | (p.swOn ? 2 : 0) | (p.tmOn ? 4 : 0) | (compact ? 8 : 0) | (bell ? 16 : 0) | (bellRight ? 32 : 0);

            if (showAny)
            {
                auto setT = [](wuxc::TextBlock const &t, std::wstring const &s)
                { t.Text(winrt::hstring(s)); };
                setT(en.swTime, p.swText);
                setT(en.swCTime, p.swText);
                setT(en.tmTime, p.tmText);
                setT(en.tmCTime, p.tmText);
                setT(en.swLabel, std::wstring(i18n::Tr(L"Stopwatch")));
                setT(en.tmLabel, p.tmName.empty() ? std::wstring(i18n::Tr(L"Timer")) : p.tmName);
                setT(en.swTag, std::wstring(i18n::Tr(L"SW :")));
                setT(en.tmTag, std::wstring(i18n::Tr(L"TI :")));
                const wchar_t *swG = p.swRun ? L"\uE769" : L"\uE768";
                const wchar_t *tmG = p.tmRun ? L"\uE769" : L"\uE768";
                en.swGlyph.Text(swG);
                en.swCGlyph.Text(swG);
                en.tmGlyph.Text(tmG);
                en.tmCGlyph.Text(tmG);
            }

            const int nfc = std::min(99, td::g_nfCount.load()); // number of waiting notifications on the bell
            if (nfc != en.badgeShown || key != en.layoutKey)
            {
                en.badgeShown = nfc;
                const wux::FrameworkElement roots[2] = {en.bell, en.bellR};
                for (const wux::FrameworkElement &root : roots)
                    if (root)
                    {
                        const auto badge = root.FindName(L"WinklokBellBadge").as<wuxc::TextBlock>();
                        badge.Text(nfc > 0 ? winrt::hstring(std::to_wstring(nfc)) : winrt::hstring());
                        badge.Visibility(nfc > 0 ? wux::Visibility::Visible : wux::Visibility::Collapsed);
                    }
            }
            if (key != en.layoutKey)
            {
                en.layoutKey = key;
                const auto vis = [](bool v)
                { return v ? wux::Visibility::Visible : wux::Visibility::Collapsed; };
                const bool bellL = bell && !bellRight, bellRt = bell && bellRight;
                en.host.Visibility(vis(showAny || bellL));
                en.previewStack.Visibility(vis(showAny));
                en.bell.Visibility(vis(bellL));
                en.bellR.Visibility(vis(bellRt));
                en.swBlock.Visibility(vis(showAny && p.swOn && !compact));
                en.tmBlock.Visibility(vis(showAny && p.tmOn && !compact));
                en.swCompact.Visibility(vis(compact));
                en.tmCompact.Visibility(vis(compact));
                en.previewStack.Orientation(compact ? wuxc::Orientation::Vertical : wuxc::Orientation::Horizontal);
                en.previewStack.Margin(wux::Thickness{0, 0, bellL ? 6.0 : 0.0, 0});
                en.swBlock.Margin(wux::Thickness{0, 0, (p.tmOn && !compact) ? 6.0 : 0.0, 0});
                en.tmBlock.Margin(wux::Thickness{0, 0, 0, 0});

                en.scale.Height(en.nativeH); // preview + buttons are exactly as tall as the native date/time
                en.bellR.as<wuxc::Viewbox>().Height(en.nativeH);
                double dy = en.nativeDy; // keep the preview centred on the native text
                en.host.Margin(wux::Thickness{4, dy > 0 ? 2 * dy : 0.0, 2, dy < 0 ? -2 * dy : 0.0});
                en.bellR.Margin(wux::Thickness{2, dy > 0 ? 2 * dy : 0.0, 4, dy < 0 ? -2 * dy : 0.0}); // mirrors the left bell: 2 next to the clock, 4 outside
                ApplyBrushes(en);
                en.host.Measure(wf::Size{1e6f, 1e6f});
                en.bellR.Measure(wf::Size{1e6f, 1e6f});
                ShiftNative(en, (showAny || bellL) ? en.host.DesiredSize().Width : 0, bellRt ? en.bellR.DesiredSize().Width : 0);
            }
            else if (showAny && nowMs - en.lastBrushMs >= 5000)
            {
                en.lastBrushMs = nowMs;
                ApplyBrushes(en); // follows light/dark changes
            }
        }
        catch (winrt::hresult_error const &)
        {
            // transient XAML state: the next tick tries again
        }
        catch (...)
        {
        }
    }

    // ---- per-thread message window: ticking + marshalling ----------------------------------------
    static std::vector<std::shared_ptr<Entry>> EntriesForThisThread()
    {
        std::vector<std::shared_ptr<Entry>> r;
        std::lock_guard<std::mutex> g(g_entMtx);
        DWORD tid = GetCurrentThreadId();
        if (g_entries)
            for (auto &e : *g_entries)
                if (e->tid == tid)
                    r.push_back(e);
        return r;
    }

    static void DropEntries(bool all)
    {
        std::lock_guard<std::mutex> g(g_entMtx);
        if (!g_entries)
            return;
        DWORD tid = GetCurrentThreadId();
        auto &entries = *g_entries;
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [&](const std::shared_ptr<Entry> &e)
                                     { return e->tid == tid && (all || !e->clock); }),
                      entries.end());
    }

    // Sets the interval of this thread's message-window timer (only when it changes).
    static void SetTickMs(UINT ms)
    {
        const DWORD tid = GetCurrentThreadId();
        std::lock_guard<std::mutex> g(g_msgMtx);
        auto it = g_msgWnds.find(tid);
        if (it == g_msgWnds.end())
            return;
        UINT &cur = g_msgTickMs[tid];
        if (cur == ms)
            return;
        cur = ms;
        SetTimer(it->second, 1, ms, nullptr);
    }

    bool IsTaskbarWindow(HWND w)
    {
        wchar_t cls[64] = {};
        return w && GetClassNameW(w, cls, 64) > 0 && (wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0);
    }
    // The window that was in front before the taskbar was clicked: the first normal, visible, uncloaked top-level window
    // below the taskbar in z-order (not the desktop, not tool windows, not our own flyouts).
    static HWND PreviousForegroundWindow()
    {
        for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT))
        {
            if (!IsWindowVisible(w) || IsIconic(w) || GetWindow(w, GW_OWNER))
                continue;
            if (GetWindowLongPtrW(w, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST))
                continue;
            wchar_t cls[64] = {};
            if (!GetClassNameW(w, cls, 64) || IsTaskbarWindow(w) || wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0)
                continue;
            wchar_t title[2];
            if (InternalGetWindowText(w, title, ARRAYSIZE(title)) <= 0)
                continue;
            DWORD cloaked = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(w, 14 /*DWMWA_CLOAKED*/, &cloaked, sizeof(cloaked))) && cloaked)
                continue;
            return w;
        }
        return nullptr;
    }
    static bool IsTrayNestWindow(HWND w)
    {
        wchar_t cls[64] = {};
        return w && GetClassNameW(w, cls, ARRAYSIZE(cls)) > 0 && wcscmp(cls, L"WinklokUiWindow") == 0;
    }

    static void ReleaseTaskbarFocus(ULONGLONG nowMs)
    {
        static ULONGLONG outsideSince = 0;
        const ULONGLONG at = g_tbInteractAt.load();
        if (!at)
        {
            outsideSince = 0;
            return;
        }
        HWND fg = GetForegroundWindow();
        HWND root = fg ? GetAncestor(fg, GA_ROOT) : nullptr;
        if (root && IsTrayNestWindow(root))
        { // keep the click marker while TrayNest owns focus; it is needed when the panel closes
            outsideSince = 0;
            return;
        }
        if (!root || !IsTaskbarWindow(root))
        { // another app now owns focus: there is no taskbar focus left to release
            outsideSince = 0;
            if (fg)
                g_tbInteractAt = 0;
            return;
        }
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        if (!(SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE))
        {
            g_tbInteractAt = 0;
            return;
        }
        RECT r{};
        POINT cp{};
        if (!GetWindowRect(root, &r) || !GetCursorPos(&cp))
            return;
        InflateRect(&r, 6, 6);
        if (PtInRect(&r, cp))
        { // still on the bar: it stays visible anyway
            outsideSince = 0;
            return;
        }
        if (!outsideSince)
        {
            outsideSince = nowMs;
            return;
        }
        if (nowMs - outsideSince < 300)
            return;
        outsideSince = 0;
        g_tbInteractAt = 0;
        if (HWND prev = PreviousForegroundWindow())
            SetForegroundWindow(prev);
        else if (HWND desk = FindWindowW(L"Progman", nullptr))
            SetForegroundWindow(desk);
    }

    // The tick only runs as fast as what is on screen needs: 100 ms for a running stopwatch preview (tenths),
    // 250 ms for a running timer preview or while the bell is still being set up, 100 ms until the first
    // injection has succeeded, and 1 s otherwise. Engine and settings changes do not wait for the next tick:
    // they post a refresh (PostRefreshAll).
    static void OnTick()
    {
        auto list = EntriesForThisThread();
        if (list.empty())
        {
            SetTickMs(1000);
            return;
        }
        const ULONGLONG nowMs = GetTickCount64();
        const bool active = WkActive();
        if (active)
            ReleaseTaskbarFocus(nowMs);
        td::PreviewSnap snap;
        if (active)
            snap = td::g_eng.Preview();
        for (auto &en : list)
        {
            try
            {
                bool loaded = true;
                try
                {
                    loaded = (bool)wuxm::VisualTreeHelper::GetParent(en->clock);
                }
                catch (...)
                {
                }
                if (loaded)
                {
                    en->seenLoaded = true;
                    en->unloadedSinceMs = 0;
                }
                else if (en->seenLoaded)
                {
                    if (!en->unloadedSinceMs)
                        en->unloadedSinceMs = nowMs;
                    else if (nowMs - en->unloadedSinceMs > 3000)
                    { // element left the tree (taskbar rebuilt)
                        Restore(*en);
                        en->clock = nullptr;
                        continue;
                    }
                }
                if (!active)
                {
                    if (en->injected)
                        Restore(*en);
                    continue;
                }
                // Hide the Windows notification control independently of whether the
                // TrayNest clock/preview overlay has finished injecting successfully.
                ApplyBell(*en);
                if (!en->injected)
                {
                    if (en->injectFailures < 25)
                        Inject(*en);
                    if (!en->injected)
                        continue;
                }
                ApplyPreview(*en, snap);
                if (nowMs - en->lastTipMs >= 300)
                {
                    en->lastTipMs = nowMs;
                    ClearClockTooltips(*en);
                }
            }
            catch (...)
            {
                // transient XAML state: the next tick tries again
            }
        }
        DropEntries(false); // drop dead entries

        UINT want = 1000;
        if (active)
        {
            const bool previews = td::g_set.showPreviews.load() != 0;
            if (previews && snap.swOn && snap.swRun)
                want = 100;
            else if (previews && snap.tmOn && snap.tmRun)
                want = 250;
            for (auto &en : list)
            {
                if (!en->clock)
                    continue;
                if (!en->injected && en->injectFailures < 25)
                    want = std::min(want, 100u); // retry the first injection quickly
                else if (!en->bellHidden && en->bellBackoffMs <= 1000)
                    want = std::min(want, 250u);
            }
        }
        SetTickMs(want);
    }

    static LRESULT CALLBACK MsgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_TIMER:
            if (wp == 1)
            {
                OnTick();
                return 0;
            }
            break;
        case WM_TD_REFRESH:
            OnTick();
            return 0;
        case WM_TD_CLEANUP:
            for (auto &en : EntriesForThisThread())
            {
                Restore(*en);
                en->clock = nullptr;
            }
            DropEntries(true);
            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
            return 0;
        case WM_NCDESTROY:
        {
            std::lock_guard<std::mutex> g(g_msgMtx);
            g_msgTickMs.erase(GetCurrentThreadId());
            for (auto it = g_msgWnds.begin(); it != g_msgWnds.end(); ++it)
                if (it->second == hwnd)
                {
                    g_msgWnds.erase(it);
                    break;
                }
            break;
        }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static bool EnsureMsgWindow()
    {
        DWORD tid = GetCurrentThreadId();
        std::lock_guard<std::mutex> g(g_msgMtx);
        // Do not create a new taskbar message window once unload cleanup has begun.
        if (g_shuttingDown.load())
            return false;
        if (g_msgWnds.count(tid))
            return true;
        if (!g_msgClassRegistered)
        {
            WNDCLASSW wc{};
            wc.lpfnWndProc = MsgProc;
            wc.hInstance = ModInst();
            wc.lpszClassName = kMsgClass;
            if (!RegisterClassW(&wc))
            {
                Wh_Log(L"could not register the message window class (%u)", GetLastError());
                return false;
            }
            g_msgClassRegistered = true;
        }
        HWND h = CreateWindowExW(0, kMsgClass, L"WinklokMsg", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                 ModInst(), nullptr);
        if (!h)
        {
            Wh_Log(L"could not create message window (%u)", GetLastError());
            return false;
        }
        SetTimer(h, 1, 100, nullptr);
        g_msgTickMs[tid] = 100;
        g_msgWnds[tid] = h;
        return true;
    }

    void PostRefreshAll()
    {
        std::lock_guard<std::mutex> g(g_msgMtx);
        for (auto &kv : g_msgWnds)
            PostMessageW(kv.second, WM_TD_REFRESH, 0, 0);
    }

    // ---- adoption of clock elements -----------------------------------------------------------------
    static std::shared_ptr<Entry> FindEntry(wux::FrameworkElement const &fe)
    {
        std::lock_guard<std::mutex> g(g_entMtx);
        if (!g_entries)
            return nullptr;
        for (auto &e : *g_entries)
            if (e->clock && e->clock == fe)
                return e;
        return nullptr;
    }

    static void AdoptClock(wux::FrameworkElement const &fe, bool retemplated)
    {
        if (g_shuttingDown.load())
            return;
        auto en = FindEntry(fe);
        if (en)
        {
            if (retemplated)
            { // new template instance: the old ContainerGrid is gone
                Restore(*en);
                en->injectFailures = 0;
            }
            return;
        }
        if (!EnsureMsgWindow())
            return; // this clock could never be cleaned up, so don't touch it
        en = std::make_shared<Entry>();
        en->tid = GetCurrentThreadId();
        en->clock = fe;
        {
            std::lock_guard<std::mutex> g(g_entMtx);
            // Cleanup may have started while this hook was finding the clock.
            if (g_shuttingDown.load() || !g_entries)
                return;
            g_entries->push_back(en);
        }
        Wh_Log(L"adopted clock element (tid %u)", en->tid);
        SetTickMs(100); // a new clock: start with the fast tick until it is set up
        if (WkActive())
            Inject(*en);
    }

    // ---- clock hooks --------------------------------------------------------------------------------
    using OnApplyTemplate_t = int(WINAPI *)(void *); // produce<> ABI thunk: HRESULT OnApplyTemplate()
    static OnApplyTemplate_t g_origOAT = nullptr;
    using GetViewModel_t = int(WINAPI *)(void *, void **); // produce<> ABI thunk: HRESULT get_ViewModel(void **)
    static GetViewModel_t g_origGVM = nullptr;
    static std::atomic<bool> g_hooksReady{false};

    // Hooked on the produce<> ABI thunk, so pThis is always an IUnknown* of the DateTimeIconContent object.
    static int WINAPI OAT_Hook(void *pThis)
    {
        const int hr = g_origOAT ? g_origOAT(pThis) : (int)E_FAIL;
        if (g_shuttingDown.load() || !pThis)
            return hr;
        try
        {
            wux::FrameworkElement fe{nullptr};
            ((IUnknown *)pThis)->QueryInterface(winrt::guid_of<wux::FrameworkElement>(), winrt::put_abi(fe));
            if (fe)
                AdoptClock(fe, true);
            else
                Wh_Log(L"OnApplyTemplate: no FrameworkElement from this=%p", pThis);
        }
        catch (...)
        {
            Wh_Log(L"OnApplyTemplate exception");
        }
        return hr;
    }

    static std::unordered_map<void *, bool> g_seenThis;
    static std::mutex g_seenMtx;

    // Hooked on the produce<> ABI thunk, so pThis is always an IUnknown* of the runtime object.
    static int WINAPI GVM_Hook(void *pThis, void **ppViewModel)
    {
        const int hr = g_origGVM ? g_origGVM(pThis, ppViewModel) : (int)E_FAIL;
        if (g_shuttingDown.load() || !pThis)
            return hr;
        try
        {
            static std::atomic<bool> logged{false};
            if (!logged.exchange(true))
                Wh_Log(L"BadgeIconContent::get_ViewModel hook is active");
            {
                std::lock_guard<std::mutex> g(g_seenMtx);
                auto it = g_seenThis.find(pThis);
                if (it != g_seenThis.end() && !it->second)
                    return hr; // known non-clock
                if (g_seenThis.size() > 512)
                    g_seenThis.clear();
            }
            wux::FrameworkElement fe{nullptr};
            ((IUnknown *)pThis)->QueryInterface(winrt::guid_of<wux::FrameworkElement>(), winrt::put_abi(fe));
            bool isClock = false;
            if (fe)
            {
                try
                {
                    isClock = winrt::get_class_name(fe) == L"SystemTray.DateTimeIconContent";
                }
                catch (...)
                {
                }
            }
            {
                std::lock_guard<std::mutex> g(g_seenMtx);
                g_seenThis[pThis] = isClock;
            }
            if (isClock)
                AdoptClock(fe, false);
        }
        catch (...)
        {
        }
        return hr;
    }

    // Modules where the symbol lookup already failed: each candidate DLL is looked up at most once.
    static std::vector<HMODULE> g_failedModules;
    static std::mutex g_failedMtx;
    // Two threads can return from LoadLibraryExW for the same candidate DLL at once; one lookup at a time
    // (recursive: HookSymbols may load modules itself, which comes back through the LoadLibraryExW hook).
    static std::recursive_mutex g_hookMtx;

    static bool ModuleAlreadyFailed(HMODULE h)
    {
        std::lock_guard<std::mutex> g(g_failedMtx);
        return std::find(g_failedModules.begin(), g_failedModules.end(), h) != g_failedModules.end();
    }

    static void RememberFailedModule(HMODULE h)
    {
        std::lock_guard<std::mutex> g(g_failedMtx);
        g_failedModules.push_back(h);
    }

    // Major part of a module's file version (the first number of a version like 2604.8002.200.6000), read from its
    // version resource. Returns 0 when it cannot be read.
    static WORD ModuleVersionMajor(HMODULE h)
    {
        HRSRC res = FindResourceW(h, MAKEINTRESOURCEW(VS_VERSION_INFO), RT_VERSION);
        if (!res)
            return 0;
        HGLOBAL mem = LoadResource(h, res);
        const BYTE *data = mem ? (const BYTE *)LockResource(mem) : nullptr;
        const DWORD size = SizeofResource(h, res);
        // VS_VERSIONINFO: WORD length, WORD valueLength, WORD type, the key "VS_VERSION_INFO", padding to 4 bytes,
        // then the VS_FIXEDFILEINFO value.
        const size_t fixedOffset = (6 + sizeof(L"VS_VERSION_INFO") + 3) & ~(size_t)3;
        if (!data || size < fixedOffset + sizeof(VS_FIXEDFILEINFO))
            return 0;
        const VS_FIXEDFILEINFO *fi = (const VS_FIXEDFILEINFO *)(data + fixedOffset);
        if (fi->dwSignature != 0xFEEF04BD)
            return 0;
        return HIWORD(fi->dwFileVersionMS);
    }

    static bool IsTaskbarViewModule(HMODULE h)
    {
        wchar_t path[MAX_PATH] = {};
        if (!GetModuleFileNameW(h, path, MAX_PATH))
            return false;
        const wchar_t *name = wcsrchr(path, L'\\');
        return name && _wcsicmp(name + 1, L"Taskbar.View.dll") == 0;
    }

    static bool TryHookModule(HMODULE h)
    {
        std::lock_guard<std::recursive_mutex> hookLock(g_hookMtx);
        if (!h || g_hooksReady.load())
            return g_hooksReady.load();
        if (ModuleAlreadyFailed(h))
            return false;
        // Starting with Taskbar.View.dll 2604.8002.200.6000 the SystemTray types live in SystemTray.dll, so there is
        // nothing to look up in Taskbar.View.dll from that version on. (An unreadable version is still tried.)
        if (IsTaskbarViewModule(h))
        {
            const WORD major = ModuleVersionMajor(h);
            if (major >= 2604)
            {
                RememberFailedModule(h);
                Wh_Log(L"Skipping Taskbar.View.dll version %d", (int)major);
                return false;
            }
        }
        // SystemTray.dll, Taskbar.View.dll, ExplorerExtensions.dll
        WindhawkUtils::SYMBOL_HOOK systemTrayHooks[] = {
            {
                {LR"(public: virtual int __cdecl winrt::impl::produce<struct winrt::SystemTray::implementation::DateTimeIconContent,struct winrt::Windows::UI::Xaml::IFrameworkElementOverrides>::OnApplyTemplate(void))"},
                &g_origOAT,
                OAT_Hook,
            },
            {
                // Optional: lets TrayNest adopt a clock that already exists when the mod is enabled.
                // If this build has no such symbol, existing clocks are picked up after an Explorer restart.
                {LR"(public: virtual int __cdecl winrt::impl::produce<struct winrt::SystemTray::implementation::BadgeIconContent,struct winrt::SystemTray::IBadgeIconContent>::get_ViewModel(void * *))"},
                &g_origGVM,
                GVM_Hook,
                true,
            },
        };
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(h, path, MAX_PATH);
        if (!WindhawkUtils::HookSymbols(h, systemTrayHooks, ARRAYSIZE(systemTrayHooks)))
        {
            RememberFailedModule(h);
            Wh_Log(L"DateTimeIconContent::OnApplyTemplate not found in %s", path);
            return false;
        }
        g_hooksReady = true;
        Wh_Log(L"DateTimeIconContent::OnApplyTemplate hooked in %s", path);
        return true;
    }

    // Where the SystemTray types live depends on the Windows build: SystemTray.dll in recent builds,
    // Taskbar.View.dll or ExplorerExtensions.dll in older ones. The first one that has them is used.
    static const wchar_t *const kCandidateModules[] = {L"SystemTray.dll", L"Taskbar.View.dll", L"ExplorerExtensions.dll"};

    static bool TryHookAnyLoadedModule()
    {
        bool clockHookReady = false;
        for (auto name : kCandidateModules)
        {
            HMODULE h = GetModuleHandleW(name);
            if (!h)
                continue;
            if (!g_hooksReady.load())
                TryHookModule(h);
            if (g_hooksReady.load())
                clockHookReady = true;
        }
        return clockHookReady;
    }

    using LoadLibraryExW_t = decltype(&LoadLibraryExW);
    static LoadLibraryExW_t g_origLoadLibraryExW = nullptr;

    static HMODULE WINAPI LoadLibraryExW_Hook(LPCWSTR name, HANDLE file, DWORD flags)
    {
        HMODULE m = g_origLoadLibraryExW(name, file, flags);
        // A data-file or image-resource load returns a tagged handle (low bits set) that is not a module to hook.
        const bool dataLoad = (flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) != 0 ||
                              ((ULONG_PTR)m & 3) != 0;
        if (m && name && !dataLoad && !g_shuttingDown.load())
        {
            const wchar_t *base = wcsrchr(name, L'\\');
            base = base ? base + 1 : name;
            for (auto cand : kCandidateModules)
            {
                if (_wcsicmp(base, cand) != 0)
                    continue;
                bool changed = false;
                if (!g_hooksReady.load() && TryHookModule(m))
                    changed = true;
                if (changed)
                    Wh_ApplyHookOperations();
                break;
            }
        }
        return m;
    }

    bool InstallHooks()
    {
        if (TryHookAnyLoadedModule())
            return true;
        Wh_Log(L"taskbar modules not loaded yet; waiting for them");
        HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
        void *target = kb ? (void *)GetProcAddress(kb, "LoadLibraryExW") : nullptr;
        if (!target)
            return false;
        return WindhawkUtils::SetFunctionHook((LoadLibraryExW_t)target, LoadLibraryExW_Hook, &g_origLoadLibraryExW) != 0;
    }

    void CleanupAll()
    {
        std::vector<HWND> wnds;
        {
            std::lock_guard<std::mutex> g(g_msgMtx);
            for (auto &kv : g_msgWnds)
                wnds.push_back(kv.second);
        }
        for (HWND h : wnds)
        {
            // A plain SendMessage: the taskbar thread never waits on the Windhawk thread, so this cannot deadlock,
            // and the unload must not continue while that thread could still run code from this module.
            SendMessageW(h, WM_TD_CLEANUP, 0, 0);
        }
        {
            // Each taskbar thread has now released its own XAML references. Reset only when
            // no entries remain, so their thread-affine objects can never be destroyed here.
            std::lock_guard<std::mutex> g(g_entMtx);
            if (g_entries && g_entries->empty())
                g_entries.reset(); // also releases the vector's retained allocation
        }
        if (g_msgClassRegistered)
        {
            UnregisterClassW(kMsgClass, ModInst());
            g_msgClassRegistered = false;
        }
    }

} // namespace tb