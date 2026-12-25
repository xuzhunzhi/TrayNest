# 线程模型与生命周期

## 线程一览

| 线程 | 创建位置 | 主要职责 | 结束方式 |
| --- | --- | --- | --- |
| Init 线程 | `entry.cpp` `Wh_ModInit` → `InitThreadProc` | 等待桌面 shell 窗口；加载引擎/日历；启动 UI 线程 | `Wh_ModUninit` 置 `g_initStop` 并 join |
| UI 线程 | `ui_thread.cpp` `ui::Start()` → `UiThreadProc` | 创建 `PanelWindow`/`NotifWindow`，消息循环、`TIMER_TICK`、弹窗与通知调度 | `PostMessage(WM_UI_QUIT)` / `PostThreadMessage(WM_QUIT)` 后 join |
| 帧时钟线程 | `ui_core.cpp` `fclk` 命名空间 `ThreadProc` | 等待合成器节拍，向面板投递 `WM_UI_FRAME` 驱动动画；无动画时休眠 | `fclk::Shutdown()` join，由 UI 线程析构清理 |
| 任务栏 UI 线程（Explorer 原有线程） | 系统创建；TrayNest 在各线程上通过 `OAT_Hook` / `GVM_Hook` 介入 | 该线程的时钟 XAML 树注入、预览更新、点击回调；每个线程一个 `WinklokTaskbarMsgWnd` 消息窗口和自适应 `WM_TIMER` | `Wh_ModBeforeUninit` → `tb::CleanupAll()` 向每个消息窗口 `SendMessage(WM_TD_CLEANUP)`，释放该线程的 XAML 引用 |
| 日历同步线程 | `calendar_core.cpp` `cal::Init()` → `SyncThread` | 轮询所有已启用且有账号的日历服务商；每服务商内部循环账号执行 push/pull；统一 `g_syncing` 指示 | `cal::Shutdown()` 置 `g_stop`、唤醒事件后 join |
| 日历 job 线程 | `calendar_core.cpp` `StartJob()` → `JobThunk` | 单任务线程：连接账号（Google/Outlook OAuth 回环、CalDAV 发现）、断开后的 token revoke、导入/导出/刷新 URL 等 | `cal::Shutdown()` 中 `JoinJob()` |
| 通知读取线程 | `notifications_db.cpp` `wpn::StartRead()` → `ReadThreadProc` | 复制并只读查询通知数据库，结果经 `WM_NOTIF_READ` 回 UI 线程 | `wpn::Shutdown()` 取消并 join（无超时） |
| 校时工作线程 | `time_sync.cpp` `StartTimeSync()` → `SyncThreadProc` | 运行 `w32tm /resync /force`，必要时 UAC 提升；完成后 `PostMessage(WM_UI_SYNCDONE)` | `ui::Stop()` 置 `g_syncStop` 后 join |
| waveOut 回调 | `sound.cpp` | 用 `CALLBACK_WINDOW` 把播放完成消息发到 UI 窗口（不新建自有线程） | `snd::Stop()` / 窗口销毁 |

> 卸载约定：`Wh_ModUninit` 返回时，模组创建的所有线程都必须已经 join。所有线程等待都用可中断事件（`g_stop` / `g_syncStop` / `g_initStop` / `g_shuttingDown`），不要用超时放弃 join。

## 跨线程通信

- 主面板窗口 `g_panelWnd` 是 UI 线程的同步汇聚点：
  - `WM_UI_TOGGLE`：任务栏点击时钟切换面板
  - `WM_UI_TOGGLE_NOTIF`：任务栏铃铛切换通知面板
  - `WM_UI_FRAME`：帧时钟驱动动画帧
  - `WM_UI_WHEEL` / `WM_UI_HWHEEL`：低级鼠标钩子把滚轮事件转给面板
  - `WM_UI_SYNCDONE`：校时结果
  - `WM_UI_CLOSEALERT`：告警窗口关闭自身
  - `WM_UI_QUIT`：停止消息循环
  - `WM_UI_CALCHANGED`：日历数据在后台线程变化，通知面板重绘
- 通知读取完成使用 `wpn::WM_NOTIF_READ`（`WM_APP + 40`）投递到 `NotifWindow`。
- 任务栏侧：任务栏线程通过 `WM_TD_REFRESH` 通知自己的消息窗口立即执行一次 `OnTick`；清理用 `WM_TD_CLEANUP`。
- 日历同步通过 `g_wake` 事件 + `g_wakeProviders` 位图唤醒；`ProviderWake(provider)` 仅设置对应位，不直接操作 UI。
- 任何跨线程共享状态由 `g_mu`（日历，递归互斥）、`g_mu`/各 provider 自身互斥或原子变量保护；UI 只在 UI 线程访问 XAML/窗口。

## 启动与卸载时序

```
Windhawk load
  └─ Wh_ModInit
       ├─ td::g_set.Load()
       ├─ tb::InstallHooks()            (挂 OnApplyTemplate / get_ViewModel 或 LoadLibraryExW)
       └─ CreateThread(InitThreadProc)
            ├─ 等待 GetShellWindow() 且 PID == 当前进程
            ├─ td::g_eng.Load()
            ├─ cal::Init()             (LoadAll + LoadAuth/LoadOps + 同步线程)
            └─ ui::Start()             (UI 线程: PanelWindow + NotifWindow + 消息循环)

Windhawk unload
  ├─ Wh_ModBeforeUninit: g_shuttingDown = true; tb::CleanupAll()
  └─ Wh_ModUninit
       ├─ set g_initStop; join InitThread
       ├─ ui::Stop()               (停校时 worker、Post WM_UI_QUIT、join UI 线程)
       │    └─ UI 线程析构: wpn::Shutdown, 保存笔记, alerts/notif/panel 销毁, snd::Stop, fclk::Shutdown, 释放 D2D/DWrite
       └─ cal::Shutdown()          (g_stop, AbortAllHttp, join job, join 同步线程, 释放 ICU/crypt32)
```

## 共享状态与关闭标志

- `g_shuttingDown`（`winklok.h`，inline 原子）：跨翻译单元共享，入口与各模块判断是否继续工作。
- `g_stop`（日历）：停止同步/网络；`AbortAllHttp()` 会关闭所有已登记的 WinHTTP 句柄，使阻塞请求尽快返回。
- `g_syncStop`（UI/校时）：`Stop()` 设置后唤醒并结束校时等待。
- `g_shuttingDown()` / `WkActive()` 用于任务栏钩子回调，避免卸载期间再碰 XAML。
