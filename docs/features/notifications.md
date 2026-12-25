# 通知面板与 Do not disturb

源码：`notifications_db.h/.cpp`（`ui::wpn`、`ui::dnd`）、`notif_window.h`、`notifications.cpp`、`notif_window` 在 `ui_thread.cpp` 中创建销毁。

## 通知来源（`ui::wpn`）

- 读取当前用户的 Windows 通知数据库：`%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db`。
- 只读：先复制到模组私有存储目录（`<mod storage>\<SID>\wpndatabase.db` 或 `wpndatabase-<SID>.db` 临时副本），用动态加载的 `winsqlite3.dll` 打开并查询；查询完成后立即删除副本。`CleanupLeftovers()` 在 UI 线程启动时清理崩溃遗留副本。
- 后台读取：`StartRead(HWND wnd, unsigned long long sig)` 启动短生命周期 `ReadThreadProc`，结果放入全局 `ReadResult`（带 `sig`），完成后向 `wnd` 发送 `WM_NOTIF_READ`；UI 线程用 `TakeResult(out)` 取走。`Shutdown()` 取消并 join 读取线程；`Release()` 释放 winsqlite 库句柄。
- `Signature()` 通过数据库文件元信息/大小等低成本签名判断变化，`NotifPoll()` 在铃铛“仅通知时显示”模式下按需刷新；`g_nfCount` 保存当前未清除通知数量供任务栏铃铛显示。
- `Item`：`id`、`arrival`（wall ms）、`expiry`、`aumid`、`title`、`body`；`ParseToast` 从通知 XML 的 `<text>` 提取标题/正文，跳过 attribution 和 actions 之后的交互控件。
- 隐藏（“Dismiss/忽略”）：列表持久化在 Windhawk 存储键 `nfHidden`（`wpn::LoadHidden/SaveHidden/Hide/Prune`）；`HideNoSave` 供内部批量使用。隐藏只影响 TrayNest 的列表，**不会**操作 Windows 通知中心或数据库。
- 应用信息：`FallbackName` / `ParsingName` / `LaunchApp` 把 AUMID 转成包名/显示名并用 `ShellExecuteW` 打开应用；`Signature` 用于通知面板刷新判断。
- 失败回退：数据库不可读/复制失败时通知面板显示说明并提供打开 Windows 原生通知中心的按钮（`tb::OpenWindowsNotifications`）。

## `ui::dnd`（Do not disturb）

- 通过未公开的 QuietHours COM 服务（`IQuietHoursSettings`，CLSID `{F53321FA-34F8-4B7F-B9A3-361877CB94CF}`，IID `{6BFF4732-81EC-4FFB-AE67-B6C1BC29631F}`）读取/设置 `UserSelectedProfile` 和 `ActiveProfile`。
- 与 Windows 一致的 *Priority only* 模式：`Microsoft.QuietHoursProfile.PriorityOnly`（开）/`Microsoft.QuietHoursProfile.Unrestricted`（关）；不改动优先级名单。
- `Get(&on)` 同时读取用户选择与当前生效 profile，取更严格的结果（以覆盖自动规则/专注会话期间用户选择仍为 Unrestricted 的情况）；`Set(on)` 写用户选择。接口不存在时只是调用失败，按钮无效。
- 重要语义：这是修改真实的 Windows 设置，不是 TrayNest 私有状态；禁用/更新/卸载模组不会自动关闭已开启的 Do not disturb（见 README）。

## 通知面板窗口

- `NotifWindow : FlyoutWindow`（`notif_window.h`）：显示分组后的通知（`BuildRows`/`Reload`）、相对时间、图标 (`BitmapOf`/`DrawIcon`)、滑出关闭、滚动惯性、Do not disturb 按钮、清空全部/清空分组、忽略单条、点击打开应用；`expiry` 过期项会被过滤。
- 两种显示模式（`Settings > Notification settings` / `notifMode`）：
  - `notifMode == 0`：独立面板，任务栏铃铛打开 `NotifWindow::ShowStandalone()`；
  - `notifMode == 1`：`NotifWindow` 叠在 `PanelWindow` 上方（stacked），点击时钟同时打开主面板和通知，二者共用动画时钟；`stackCollapsed` 记住主面板折叠为窄条的状态；`NotifWindow::ShowAbove` / `ShowStandalone` / `FollowStack` 等。
- `NotifPoll()` / `NotifSyncWithPanel()` / `StepStackedFlyouts()` / `NotifOpenStacked()` / `NotifFollowStack()` / `NotifCloseStacked()` / `NotifCloseStandalone()` / `ToggleNotifications()` 在 `notifications.cpp` 中，负责轮询、堆叠与任务栏铃铛/面板同步。
- 通知图标（`Settings > Notification settings` 或 `td::Settings`）：`showBell`（0 关，1 开，2 仅当前有通知时显示）、`bellSide`（0 左，1 右）；任务栏集成层按这些设置注入/隐藏自己的铃铛。
- 通知数据库读取失败时 `NotifWindow` 会提示并允许打开 Windows 原生通知面板（`tb::OpenWindowsNotifications`）。
