# 面板与自绘 UI

源码：`ui_core.*`、`ui_window.h`、`ui_panel_common.h`、`flyout_window.h`、`panel_window.h`、`panel.cpp`、`ui_thread.cpp`、`alerts.*`、`notif_window.h`。

## 渲染基础

- 严格无外部资源：`Direct2D` + `DirectWrite` + 纯 Win32；工厂在 UI 线程 `InitFactories()` 创建（`g_d2d` single-threaded、`g_dw` shared）。
- 字体：优先 Segoe UI Variable Text / Cascadia Mono / Cambria Math / Segoe Fluent Icons，存在性检测失败则回退到 Segoe UI / Consolas / Segoe UI Symbol / Segoe MDL2 Assets（`FontExists`）。
- 时间：UI 动画/滚动一律使用 QPC 性能计数器 `ui::MonoMsD()` / `MonoMs()`；引擎挂钟使用 `td::MonoMs()`（`GetTickCount64`）和 `td::WallMs()`，两者不要混用。
- 帧推进：`ui::fclk` 小线程等待合成器节拍，向面板投递 `WM_UI_FRAME`；所有动画计时器 `TIMER_*` 由 `StartFrames` / `StopFrames` 订阅，无动画时帧时钟休眠。`ui_core.cpp` 还包含滚动缓动 `Smooth` / `Anim`、色调/调色板、`fclk`、触摸板与笔输入跟踪、亚克力/简单透明合成（`ConfigureComposition`）、`RegisterUiClass`。
- 视觉：`Palette` 从 Windows 主题（浅色/深色、系统强调色）读取，亚克力/透明遵循系统透明设置与 `acrylic` 设置。

## 窗口基类

### `UiWindow`（`ui_window.h`）

- 持有 `HWND`、`ID2D1HwndRenderTarget*`、`br`、DPI、`Palette`、命中区域 `std::vector<Hit>`（`r/id/param`）。
- 渲染入口 `Render()` → `EnsureTarget()` → `Paint()`（纯虚）→ 清空 `hits` 后由派生类绘制并 `AddHit()`；`OnClick(id, param, right)` 纯虚。
- 输入：鼠标/指针/触摸/笔、`WM_POINTER` 触摸板跟踪（`HandleTouchpadPointer`）、惯性滚动、滚轮、悬停/开关动画轨道、DPI 变更、`HitAt` 命中测试、`Invalidate()`。
- 所有 UI 线程访问；`ownedByWindow` 区分栈对象/由 `WndProc` 创建的对象。

### `FlyoutWindow : UiWindow`（`flyout_window.h`）

- 面板与通知面板共享的浮窗行为：`compMode`（0 不透明、1 简单透明、2 亚克力）、调色/材质、阴影与定位（`DwmStyle`、`ConfigureComposition`）。
- 从任务栏后方滑入/滑出（z-order 在主面板后方/前方、裁剪区域/任务栏所在边判断、`SetPanelFade`、`BeginOpenAnimation` / `FinishAnimation` / `AdvancePanelAnimation`、`ReleaseCloak`、`StepStackedFlyouts` 等）。
- 支持任务栏在顶部（`dockTop`）和 stacked 模式：通知面板在主面板上方，两个窗口共用动画时钟；`slideHorizontal` 从屏幕右侧滑入；`panelWorkBottom` / `slideTaskbar` 用于避开任务栏。

## 主面板 `PanelWindow`（`panel_window.h`）

- 继承 `FlyoutWindow`；面板尺寸 `kPanelW = 372` DIP，`kPanelH` 固定高度（日历页布局 `CalLay()` 自适应填充）。
- 顶部标签栏：7 个页签 id 固定（`TAB_CAL`, `TAB_SW`, `TAB_TIMER`, `TAB_ALARM`, `TAB_NOTES`, `TAB_SETTINGS`, `TAB_TODO`）；显示顺序 `kTabOrder` 持久化到 `tabOrder`；可隐藏/拖动排序（Settings）；滚动/点击/滚动条缩略。
- 页面（均在 `PanelWindow` 类内实现 `Paint*`/`Click`）：
  - **Calendar**：月/年/十年视图、平滑滚动、周数、事件环、悬停卡片、当天事件列表、事件编辑表单、日期行时钟/同步按钮/新建按钮。数据全部来自 `cal::` API；详见 [calendar.md](calendar.md)。
  - **Stopwatch**：秒表 + 圈数列表（最多 200 条，新圈在上），显示预览。
  - **Timer**：时/分/秒步进、可选名称、保存/删除预设、多个计时器、最多 50 个。
  - **Alarm**：开关、时间、星期重复、标签、贪睡分钟、9 种铃声试听；最多 40 个。
  - **Notes**：读写本地 Markdown 笔记文件夹（默认 `Documents\WinKlok Notes`，Settings > General 可更换/打开）；列表/预览/编辑，Markdown + LaTeX 预览（`rich::Doc` / `rich::DrawOps`），HTML 粘贴（`htmlmd::ClipboardMarkdown`），搜索、缩放、导出 `.md`；外部编辑器改动通过定时扫描刷新。
  - **Settings**：General（面板位置、显示页签/顺序、时钟秒、亚克力、默认声音、同步时间、备份/恢复、About）、Notification（铃铛模式/位置/面板模式）、Calendar settings（见下）。
  - **Tasks**：All / Active / Done 筛选、新增/编辑/完成/删除、清理已完成；最多 `kMaxTodos = 300`。
- 文本输入：`PanelWindow::Create()` 创建一组 `EDIT` 子控件（`EditSlot` 枚举，如 `E_EV_TITLE`, `E_NBODY`, `E_CS_*`），通过 `UseEdit(slot, rect, ...)` 在每帧布局中定位；`ApplyEdits()` 负责显示/隐藏与位置/字体/颜色；`BodyEditProc` 子类化处理富文本粘贴、滚轮、方向键、触摸板。`CalSettingsEnter()` 处理各设置框回车。
- 日历设置页（`PaintCalSettings` / `CsClick`）：
  - `Calendar sources` 四 Chip（Local/Google/CalDAV/Outlook）控制 `cal::SetProviderShown`，实现多来源同时显示；
  - `Calendars` 合并列表：平台/账号标签、折叠详情、显示开关、颜色、本地专属操作、Google owner 删除/清空；`+ New calendar` 始终创建本地日历；
  - 本地 `Import and export` 区始终可用；
  - `Cloud accounts` 区三个 provider 子标签（Google/CalDAV/Outlook），每张卡片独立：
    - Google：Client ID / Client Secret + Save credentials / Connect/Add account + 账号列表 + Sync now；
    - CalDAV：Server URL（`E_CS_SERVER`）/ Username / Password + 同按钮；多账号列表每项 `email · host`，Disconnect 使用账号 id；
    - Outlook：Application (client) ID + 同按钮；账号列表；不需要 client secret；
    - 卡片下方显示共享最近消息 `GetGMsg()` / `GetBusy()`；
  - Help 卡片：导入导出、Google OAuth 设置、CalDAV/iCloud 设置、Outlook/Entra 设置与链接；
  - 本地日历详情：重复默认（无/每年）、Rename、Export .ics、Refresh（URL 导入日历）、Clear/Delete；
  - 云端日历详情：颜色圆点、显示开关、来源/只读提示；Google owner 可 Delete/Clear，CalDAV/Outlook 颜色仅本地保存。
- 设置页 `csProvider` 记录当前展开配对的云账号卡片（Google/CalDAV/Outlook），切换标签会清空编辑框并刷新 cue。

## 通知面板与告警

- `NotifWindow : FlyoutWindow`（`notif_window.h`）：通知列表按应用分组、相对时间、单条忽略/打开应用、清空全部/清空分组、Do not disturb 按钮、按需读取通知数据库（`wpn::StartRead` → `WM_NOTIF_READ` → `TakeResult`）；可作为独立面板打开或叠在 `PanelWindow` 上方（`stacked`/`ShowAbove`/`ShowStandalone`/`Dismiss`）；stacked 时与主面板共用折叠条与动画。
- `AlertWindow : UiWindow`（`alerts.h/.cpp`）：独立置顶分层窗口，显示计时器/闹钟弹窗（Dismiss、Snooze N min、+1 min/+5 min 快捷按钮）或“错过的项目”汇总列表；右上角堆叠、任务栏在顶部时避让、动画通过 `TIMER_ALERT_ANIM`；`SoundUpdate()` 统一启停当前响铃；`PanelWindow::OnTick` 调 `AddAlertFor` / `AddMissedAlert` / `KeepAlertsPlaced`。
- 注意：`PanelWindow` 类仍集中在 `panel_window.h`（约 5,500 行），尚未像 `calendar` 那样按页拆成多个 `.cpp`；`Calendar`/通知等复杂页面逻辑仍在类内内联。见 [roadmap.md](../status/roadmap.md)。

## UI 线程生命周期（`ui_thread.cpp`）

- `UiThreadProc`：`CoInitializeEx` → `wpn::CleanupLeftovers()` → `InitFactories()` → `RegisterUiClass()` → 创建 `PanelWindow` + `NotifWindow` → `SetTimer(TIMER_TICK, 100)` → 消息循环（含 `IsDialogMessageW` 处理面板内子控件 Tab/快捷键，Ctrl+A 支持 EDIT）。
- 退出时：`wpn::Shutdown()`、保存笔记、移除滚轮钩子、销毁 alerts、`snd::Stop()`、销毁 `NotifWindow`、`wpn::Release()`、`fclk::Shutdown()`、销毁 `PanelWindow`、`rich::Release()`、释放格式/几何/D2D/DWrite 工厂。
- 对外入口（`ui_api.h`）：`Start()` / `Stop()`、`RequestTogglePanel(noActivate)`、`NotifyTaskbarClockPress()`、`RequestToggleNotifications()`；通过向 `g_panelWnd` 投递 `WM_UI_*` 消息跨线程通知。
