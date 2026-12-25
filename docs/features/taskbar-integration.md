# 任务栏集成

源码：`src/taskbar.h` / `src/taskbar.cpp`（命名空间 `tb`），以及 `ui::NotifyTaskbarClockPress` / `RequestToggle*`（`ui_api.h`、`ui_thread.cpp`）。

## 挂接方式

Windows 11 新任务栏中，时钟是 XAML 类型 `SystemTray.DateTimeIconContent`，在不同 Windows 版本分别位于：

- `SystemTray.dll`（较新版本；`Taskbar.View.dll` major ≥ 2604 时 Windows 把 SystemTray 类型移到了这里）
- `Taskbar.View.dll`
- `ExplorerExtensions.dll`

`tb::InstallHooks()`：

1. 若候选模块已加载，立刻尝试 `TryHookModule()`；
2. 否则挂 `kernelbase!LoadLibraryExW`，在候选 DLL 加载返回后调用 `TryHookModule()` 并 `Wh_ApplyHookOperations()`。

`TryHookModule()` 使用 `WindhawkUtils::HookSymbols` 挂：

- **必须**：`SystemTray::implementation::DateTimeIconContent` 的 `IFrameworkElementOverrides::OnApplyTemplate` 实现（`OAT_Hook`）
- **可选**：`BadgeIconContent::get_ViewModel`（`GVM_Hook`，用于采纳模组启用前已存在的时钟；没有此符号时靠 Explorer 重启/新时钟出现）

> 这些符号使用 MSVC/Clang 的修饰名匹配，属于特定 Windows 版本相关的内部 ABI；浏览量大的 Windows 更新可能改掉符号名，找不到时记录日志并放弃该模块。

## 接管流程

1. 任一钩子触发后调用 `AdoptClock(fe, retemplated)`：
   - 首次为该时钟创建 `Entry`（记录线程 id、时钟 FrameworkElement、ContainerGrid、注入元素列表、revoker、原始布局偏移/隐藏状态等）；
   - 为该任务栏 UI 线程创建 `WinklokTaskbarMsgWnd` 消息窗口和定时器；
   - 记录 `en->tid`，此后所有 XAML 操作都在该时钟所属任务栏线程上执行。
2. `Inject(Entry&)`：
   - 在时钟元素树中插入 XAML 片段 `kHostXaml` / `kOverlayXaml`（秒表/计时器预览、TrayNest 自己的通知铃铛按钮 `kBellRXaml`）；
   - 通过 `HookButton` / `HookRegion` 挂指针事件；点击预览按钮直接调用 `td::g_eng.TimerToggle` / `TimerCancel` 等；
   - 点击时钟区域：`ui::NotifyTaskbarClockPress()` + `ui::RequestTogglePanel(noActivate)`（具体判定左键、松开时机等见 `IsLeft`）；
   - 点击铃铛：`ui::RequestToggleNotifications()`；
   - 隐藏 Windows 原生通知铃铛并调整时钟布局（`ApplyBell`、`ShiftNative`、`Remeasure`）。
3. `OnTick()`（任务栏线程的自有 `WM_TIMER`）：
   - 取该线程的 entries；若时钟已离开视觉树 >3 秒则 `Restore()` 并丢弃；
   - 读取 `td::g_eng.Preview()` 更新秒表/计时器文本、按钮显隐；
   - 清理时钟原生 tooltip；
   - 根据状态调整 tick：无 entry 1s；预览运行中秒表 100ms、计时器 250ms；注入/隐藏铃铛重试 100/250ms；否则 1s。
4. `Restore(Entry&)`：移除 TrayNest 注入子元素、恢复原生铃铛/布局/事件；`WM_TD_CLEANUP` 在卸载时对每个任务栏线程执行 Restore 和 DropEntries。
5. 自动隐藏任务栏的焦点问题：点击 TrayNest 任务栏控件会让任务栏成为前台窗口而不自动隐藏；`ReleaseTaskbarFocus()` 在指针离开任务栏后把前台交还给之前的窗口。

## 数据来源

- 预览：`td::PreviewSnap`（`swOn/swRun/swText`、`tmOn/tmRun/tmName/tmText`），每任务栏 tick 通过 `td::g_eng.Preview()` 读取；不跑独立引擎线程。
- 铃铛计数：`td::g_nfCount`（由通知读取/刷新更新）；`showBell` 模式 2 时由通知轮询刷新计数。
- 时钟点击：由面板 `ui::RequestTogglePanel(noActivate)` 处理，实际切换逻辑在 `PanelWindow::Toggle`。
- 面板/通知的 DPI、位置、任务栏所在边（顶部/底部）由 UI 核心的 `TaskbarBandTop` / `TaskbarOnTop` 等计算，任务栏集成层只负责时钟区域本身。
