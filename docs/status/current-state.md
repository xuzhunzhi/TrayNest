# 当前实现状态

> 本文记录当前已实现代码；下一步的 v2 目标架构（标准协议同步内核、笔记/任务同步、通知中心 Toast 桥）见 [../design/architecture-v2.md](../design/architecture-v2.md)，实施阶段见 [../design/milestones.md](../design/milestones.md)。

更新基准：代码已拆成 `src/` 多翻译单元，并完成日历多来源聚合与多账号支持。`WinKlok.wh.cpp` 由 `tools/amalgamate.py` 生成（当前约 29,000 行）；`src/` 中约 38 个文件 + `tools/amalgamate.py`。

- 2026-12-25 追加：从 `WinKlok Multilingual` fork 合并 i18n（`src/i18n.h/.cpp`、内置 zh-CN/zh-TW 翻译表、`.wklang` 外置语言包、`Settings > General > Language`、`language` 设置键），显示名改为 **TrayNest**（内部 `@id`/存储路径暂未改，仍是 `winklok-multilingual`）。新增 UI/帮助/状态消息已补简繁翻译。笔记正文改为本地 Markdown 文件（默认 `Documents\WinKlok Notes`，`notesDir` 可改；旧笔记键一次性导出保留；`notes.dat` 不再存在），设置页新增 Notes folder 与 Language 行。

## 已完成

### 工程结构
- 从单文件 23k 行拆为 `src/` 多文件（真正的 `.h/.cpp` 多翻译单元），保留 `WinKlok.wh.cpp` 单文件生成流程。
- 共用头 `winklok.h`、`ui_api.h`、`calendar_internal.h` 等，状态/函数跨 TU 正确链接；`g_shuttingDown` 改为 inline 共享。
- 文档分类到 `docs/`（本目录）。

### 日历
- `calendar` 拆为：
  - `calendar_core.cpp`（纯逻辑/存储/本地导入导出/共享 Windows 层/多来源分发/同步线程/生命周期）
  - `calendar_google.cpp`（多账号 Google，OAuth + Calendar API v3 + ops 队列）
  - `calendar_caldav.cpp`（通用多账号 CalDAV；iCloud/Nextcloud/Fastmail/…）
  - `calendar_outlook.cpp`（多账号 Outlook，Graph + OAuth PKCE + ops 队列）
- 多来源同时显示：`g_providerMask`/`calProviders` 控制 Local/Google/CalDAV/Outlook 四来源；查询合并、设置页合并列表、事件按 provider 路由。
- 多账号：
  - Google/Outlook 多账号已支持；
  - CalDAV 重写为多账号列表（草稿 + `ACC` 持久化，`server|email` 账号 id，`server|email|href` 日历 id，`WKCALDAV 2` auth 格式，兼容旧 v1 读取）；
  - 统一 `AccountInfo` / `ListAccounts(provider)` / `Disconnect(provider, id)`。
- UI：
  - Settings > Calendar settings 的 `Calendar sources`（Local/Google/CalDAV/Outlook）与 `Cloud accounts` 子标签（Google/CalDAV/Outlook）；每 provider 独立凭证、账号列表、Sync now；
  - 日历列表行/悬停卡片/当天事件列表/事件编辑页日历行显示 `平台 · 账号` 标签；
  - 本地导入导出与新建本地日历始终可用；连接云账号自动启用对应来源并同步。
- 修复：CalDAV 删除事件时先前因找不到本地事件会丢弃 DELETE 队列项的问题（现在用事件 id 直接 DELETE）。

### 其他模块
- 原单文件引擎/任务栏/UI/通知/富文本/声音/校时等模块保持行为，拆分为独立文件并共享公共头。

## 验证状态

- 所有 `src/*.cpp` 用 Windhawk clang 20.1.3（C++23，x86_64-w64-mingw32）单独编译成功，并链接成 DLL 成功（`link exit=0`）。
- `WinKlok.wh.cpp` 单文件语法/对象编译成功；`tools/amalgamate.py --check` 通过。
- 没有任何自动化测试/真实云账号联调记录；以下均需实机 + 真账号验证：
  - Google OAuth 连接、CalDAV 多服务器（iCloud/Nextcloud/Fastmail 等）发现与读写、Outlook Entra 应用连接；
  - 多账号并发同步、重连、冲突、长时间运行；
  - Windhawk 启动/卸载与任务栏接管在不同 Windows 版本上的实际表现；
  - 面板 UI 新设置页布局/滚动在真实 DPI/字体下的显示。

## 已知限制 / 风险

### 架构/工程
- `panel_window.h` 仍是约 5,500 行的 `PanelWindow` 类内联实现（各页面绘制/点击/设置页都集中在一个类），是当前最大的源码文件；`calendar_core.cpp` 约 3,900 行也偏大。
- 文档描述的编译命令依赖 Windhawk 自带 clang 的默认安装路径；仓库没有独立构建脚本/CI/测试目录。
- 合并单文件后所有文件在同一翻译单元，新增非前缀 `static` 名字可能和既有名字冲突（见 `conventions.md`）。

### 日历
- 云端日历支持程度不完整：
  - Google：功能最全（日历 color/delete/clear 队列、多账号、OAuth 桌面客户端）。
  - CalDAV：多账号、事件双向同步、颜色本地保存；不支持远程日历删除/重命名/颜色修改、CalDAV OAuth；所有 CalDAV 账号共享一个同步时间窗口；旧单账号缓存 id 格式变更（server 前缀）不自动迁移。
  - Outlook：多账号、单次事件双向同步、全天事件 UTC 近似；不建模 recurrence（calendarView 展开、跳过 seriesMaster）、不支持远程日历删除/重命名/颜色。
  - 所有云 provider：ops 队列无 ETag/If-Match 冲突检测（远端并发修改可能被覆盖），无日历邀请/参与者/忙闲/提醒支持；同步错误只保留最近一条共享消息 `GetGMsg()`。
  - 云日历颜色：CalDAV/Outlook 仅本地；Google 有 `c` 队列。
- 本地/云数据分离，备份/恢复（Settings > General）只包含本地日历；云账号凭证不进入备份。
- CalDAV/Outlook 首次连接需要用户自备：CalDAV 服务器 URL + 密码/应用专用密码；Outlook 需 Entra 应用（public client flow、`http://localhost` redirect、Graph 委派权限 `Calendars.ReadWrite` + `User.Read`）；Google 需 Google Cloud Desktop OAuth 客户端（Client ID/Secret）并启用 Calendar API / `calendar` scope。
- 未实现其他服务商（Exchange 本地 EWS、飞书、钉钉、企业微信、Proton/Tuta 等）；Proton/Tuta 无 CalDAV/双向公开 API，无法直接接入。

### 其他
- 通知：读取的是 `wpndatabase.db` 的临时副本，依赖 `winsqlite3.dll`；如果 Windows 更改数据库格式可能解析失败。DND 走未公开 QuietHours COM。
- 任务栏钩子依赖特定 Windows 版本内部修饰符号（`DateTimeIconContent` / `BadgeIconContent`），Windows 更新后可能失效。
- 通知/面板/引擎几乎所有逻辑都在 UI 线程（除已列出的线程）；面板渲染依赖 `fclk` 合成器时钟，极弱 GPU/无 DWM 环境下面板动画降级。
- 大字符串限制：`state` 等直接写入键未分片；任务列表使用 `PutBig` 分片（30k/块）；笔记正文已改为本地 Markdown 文件（默认 `Documents\WinKlok Notes`，键 `notesDir` 可改；旧笔记一次性导出迁移，旧键保留）。
- 当前保存的 `readme`/元数据版本仍为 `1.3.0`（拆分/多来源/多账号改动未提升版本号）。
