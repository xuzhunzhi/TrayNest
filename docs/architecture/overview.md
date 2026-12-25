# 架构总览

## 项目是什么

TrayNest 是 Windows 11 上的 Windhawk C++ 模组，注入 `explorer.exe`（x64）。它接管任务栏的日期/时间/通知区域，用纯 Win32 + Direct2D/DirectWrite 自绘一个包含日历、秒表、计时器、闹钟、笔记、任务、设置和通知面板的弹出界面。没有任何外部资源或浏览器引擎；铃声在运行时合成。

Windhawk 发布要求单个 `.wh.cpp` 文件，因此仓库结构是：

- `src/`：可分模块阅读和维护的多翻译单元源码（真正的 `.h` / `.cpp`）
- `tools/amalgamate.py`：把 `src/` 按固定顺序合并回根目录的 `WinKlok.wh.cpp`
- `WinKlok.wh.cpp`：生成物，Windhawk 加载/发布用；不要直接手改

## 模块地图

| 模块 | 文件 | 职责 |
| --- | --- | --- |
| 公共头 | `winklok.h`、`ui_api.h` | 系统/WinRT/STL include、产品宏、`ModInst()`、`WkActive()`、`g_shuttingDown`、跨模块 UI 消息和 `g_panelWnd` |
| 引擎 | `engine.h` / `engine.cpp` | 命名空间 `td`：设置、秒表、计时器、闹钟、预设、状态持久化与时间/格式助手 |
| 国际化 | `i18n.h` / `i18n.cpp` | 命名空间 `i18n`：英文字符串查表翻译（内置 zh-CN/zh-TW 表）、`.wklang` 外置语言包、语言切换与 locale/DWrite locale |
| 任务栏集成 | `taskbar.h` / `taskbar.cpp` | 命名空间 `tb`：挂接系统托盘时钟 XAML 对象、注入预览与铃铛、拦截点击、任务栏侧定时刷新 |
| UI 基础 | `ui_core.h` / `ui_core.cpp`、`ui_window.h` | 命名空间 `ui`：绘制资源、调色板、几何、文本、输入、触摸板/笔、合成、`fclk` 帧时钟、`UiWindow` |
| 声音 | `sound.h` / `sound.cpp` | 命名空间 `ui::snd`：9 种铃声运行时合成成内存 WAV，用 waveOut / PlaySound 播放 |
| 富文本 | `rich_text.h` / `rich_text.cpp` | 命名空间 `ui::rich`：Markdown 子集 + LaTeX 排版为绘制操作列表 |
| 用户 | `user.h` / `user.cpp` | 命名空间 `usr`：当前用户 SID 与仅本用户 ACL |
| 日历 | `calendar.h`、`calendar_internal.h`、`calendar_core.cpp`、`calendar_google.cpp`、`calendar_caldav.cpp`、`calendar_outlook.cpp` | 命名空间 `cal`：本地/云日历聚合、多账号、同步与事件 CRUD |
| 剪贴板 HTML | `html_markdown.h` / `html_markdown.cpp` | 命名空间 `ui::htmlmd`：HTML 转 Markdown（笔记粘贴） |
| 面板公共 | `ui_panel_common.h` | 面板 ID、编辑框槽位、布局常量、页签、跨模块前向声明 |
| 弹窗框架 | `flyout_window.h` | `FlyoutWindow`：滑入/滑出动画与材质（亚克力/简单透明） |
| 主面板 | `panel_window.h` / `panel.cpp` | `PanelWindow`：日历、秒表、计时器、闹钟、笔记、设置、任务各页面；日历设置/云账号管理；事件编辑 |
| 通知数据库 | `notifications_db.h` / `notifications_db.cpp` | 命名空间 `ui::wpn`：只读读取 Windows 通知数据库；`ui::dnd`：Do not disturb 开关 |
| 通知面板 | `notif_window.h` / `notifications.cpp` | `NotifWindow` 及打开/关闭/堆叠调度 |
| 告警弹窗 | `alerts.h` / `alerts.cpp` | `AlertWindow`：计时器/闹钟/错过项弹窗与布局 |
| 校时 | `time_sync.h` / `time_sync.cpp` | “Sync time now” 工作线程与 UAC 提升 |
| UI 线程 | `ui_thread.cpp` | `UiThreadProc`、`ui::Start()` / `Stop()`、面板/通知/告警生命周期、任务栏请求入口 |
| 入口 | `entry.cpp` | `Wh_ModInit` / `Wh_ModBeforeUninit` / `Wh_ModUninit` 与 `InitThreadProc` |

## 运行主线

### 1. 启动

1. Windhawk 把模组加载进 `explorer.exe`，调用 `Wh_ModInit()`（`src/entry.cpp`）。
2. `td::g_set.Load()` 读取设置；`tb::InstallHooks()` 安装任务栏对象钩子；随后启动 `InitThreadProc`。
3. `InitThreadProc` 等待 shell 窗口，确认当前进程是“拥有桌面的 explorer”（其他 explorer 进程如文件夹窗口保持静默），然后：
   - `td::g_eng.Load()` 加载计时器/闹钟状态（可能产生 missed 项）
   - `cal::Init()` 加载各日历 store、认证/队列，启动日历同步线程
   - `ui::Start()` 启动 UI 线程，创建 `PanelWindow` 和 `NotifWindow`，开始消息循环与 `TIMER_TICK`

### 2. 任务栏时钟接管

- 任务栏线程调用系统托盘的 `DateTimeIconContent::OnApplyTemplate` 时，`tb::OAT_Hook` 被触发并 `AdoptClock()`。
- 钩子优先在 `SystemTray.dll`、`Taskbar.View.dll`、`ExplorerExtensions.dll` 中查找符号；若任务栏模块尚未加载，则先挂 `LoadLibraryExW` 等待。
- `tb::Inject()` 向时钟 XAML 树注入 TrayNest 自己的秒表/计时器预览和通知铃铛，隐藏 Windows 原生铃铛，并用 `HookButton` / `HookRegion` 拦截点击：
  - 点击时钟 → `ui::RequestTogglePanel(noActivate)`
  - 点击铃铛 → `ui::RequestToggleNotifications()`
- 每个任务栏 UI 线程有自己的消息窗口；`tb::OnTick()` 按需轮询 `td::g_eng.Preview()` 并调整定时器间隔（100/250/1000 ms）。窗口类与清理都走该任务栏线程，避免跨线程操作 XAML。

### 3. 面板与引擎

- `PanelWindow` 继承 `FlyoutWindow` → `UiWindow`，由 Direct2D 每帧自绘；输入、命中区域、滚动和动画由 `UiWindow` 统一处理。
- 面板打开时 `TIMER_TICK` 约 100 ms，关闭时根据下一个计时器/闹钟时间休眠；`PanelWindow::OnTick()` 调 `td::g_eng.Tick()`，把到期计时器/闹钟变成 `AlertWindow`，并把错过项合并为一个弹窗。
- 用户操作调用 `td::g_eng.*`，引擎加锁后更新内存并写回存储。任务栏预览由任务栏侧线程通过 `td::g_eng.Preview()` 读取。
- 笔记/任务/本地日历等状态由面板直接读写对应存储或调用 `cal::` API。

### 4. 日历（当前重点）

详见 [features/calendar.md](../features/calendar.md)。当前结构：

- `g_providerMask`（存储键 `calProviders`，默认 `0x0F`）控制哪些来源参与聚合显示：Local / Google / CalDAV / Outlook。
- 四个独立 store：`g_local`、`g_google`、`g_caldav`、`g_outlook`，各自一个 `.dat` 文件；本地 `.dat` 与各云 store 互不影响。
- `QueryOccurrences()` 遍历所有已显示来源合并结果；`ListCalendars()` / `WritableCalendars()` 返回带 `provider` / `acct` 标签的合并列表。
- 每个服务商支持多账号：
  - Google：OAuth 2.0 + Calendar API v3（用户自备 Google Cloud Desktop OAuth 客户端）
  - CalDAV：通用多账号，支持 iCloud（默认服务器）、Nextcloud、Fastmail、Posteo、Yandex、Zoho、Synology、Radicale 等
  - Outlook：Microsoft Graph + OAuth 2.0 PKCE（用户自备 Entra public client 应用）
- 事件编辑/删除/新建都会带 `provider` 上下文，路由到对应 store 与服务商队列；平台和账号会显示在设置页日历行、悬停卡片、日期事件列表和事件编辑页的日历行。
- 同步线程统一调度所有已显示且已连接的服务商；各服务商内部按账号循环；保存/删除等本地变更进入各自 `*_ops.dat` 队列，由同步线程推送到远端。

### 5. 通知面板

- 通知来自当前用户的 `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db`。
- `wpn` 在后台线程把该数据库复制到模组私有临时目录（模组存储/SID 下），用系统的 `winsqlite3.dll` 只读查询并解析 toast XML，完成后 `PostMessage(WM_NOTIF_READ)` 回 UI 线程。
- TrayNest 里的“已忽略”记在 Windhawk 存储键 `nfHidden`；不会写回 Windows 原生通知中心。
- `dnd` 通过未公开的 QuietHours COM 接口切换 Windows 自带的 *Do not disturb*（Priority only 模式），不改优先级名单。
- `NotifWindow` 继承 `FlyoutWindow`，可独立打开（铃铛）或叠在 TrayNest 面板上方（`notifMode`）。

### 6. 卸载

- `Wh_ModBeforeUninit` 置 `g_shuttingDown = true` 并 `tb::CleanupAll()`（向各任务栏线程 `SendMessage(WM_TD_CLEANUP)` 释放 XAML 引用）。
- `Wh_ModUninit` 设置停止事件、无限期 join 初始化线程；`ui::Stop()` 停止 UI 线程并 join；`cal::Shutdown()` 中止 HTTP、join 日历 job/同步线程；各线程都以无超时 join 保证模组卸载后无残留线程。
