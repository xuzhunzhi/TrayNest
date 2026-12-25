# 当前实现状态

> 最后更新：2026-12-26。本文记录 TrayNest 当前真实实现、验证范围与限制。
> 下一步产品定位（标准协议同步内核、更多域同步、通知中心 Toast 桥等）仍是**远期愿景**，见 [../design/architecture-v2.md](../design/architecture-v2.md) 与 [../design/milestones.md](../design/milestones.md)，不按其中 M 里程碑排期。

## 0. 项目身份与当前发布状态

- **显示名**：`TrayNest`（无中文显示名）；定位是基于 WinKlok 的多语言分支（English / 简体中文 / 繁體中文 + `.wklang` 外置语言包），保留多来源日历、本地 Markdown 笔记等扩展。
- **GitHub 仓库**：`https://github.com/xuzhunzhi/TrayNest`（仓库名已从 `WinKlok` 改为 `TrayNest`）。
- **默认分支**：`i18n-zh`；远端 `main` 仍指向上游 v1.3.0（`87a834e`，未动）。当前 `i18n-zh` 最新提交：
  - `50aaf68 rebrand: rename display name from WinKlok to TrayNest`
  - `9ee8db3 docs: update README for the i18n-zh fork state`
  - `9b6dfdf feat: modular sources, multi-source calendars, Markdown notes and multilingual UI`
  - 父提交 `96b1f80 feat(i18n): add Simplified and Traditional Chinese support`
- **Windhawk 发行**：**尚未上架 Windhawk，也未向 `ramensoftware/windhawk-mods` 提交 PR**（按用户决定“先不上 windhawk”）。当前仅在本机 Windhawk 验证。
- **本机 Windhawk 状态**：
  - 原 fork 实例 `external@winklok-multilingual` 已用当前仓库源码原位重编并启用（最新本地 DLL 名 `external@winklok-multilingual_1.4.0_826300.dll`，已注入 `explorer.exe`）；元数据 `@name` 已显示为 TrayNest；
  - 之前试装产生的 `local@winklok` 与 `local@winklok-multilingual` 已禁用（未删除）；
  - `external@winklok-multilingual` 沿用原存储目录，原设置/语言/数据保留。
- **品牌改名范围（当前仅显示名）**：
  - 已改：窗口标题、面板 About、通知/告警/错误与帮助文案、翻译表、README、内嵌 README、`docs/`、`@name`、`WK_NAME`、版本号 `1.4.0`；
  - **暂未改（有意保持，后续全量重命名时处理）**：Windhawk `@id` 仍为 `winklok-multilingual`、Windhawk 存储键与配置目录、默认笔记文件夹 `Documents\WinKlok Notes`、备份格式/扩展名 `wkbak` 与魔数 `WKBACKUP1`、单文件产物名 `WinKlok.wh.cpp`、公共头 `src/winklok.h`、Google 凭据熵 `WinKlok.Google.v1`、Google OAuth 已授权/client 配置（凭据熵改名会导致旧凭据无法解密）、事件 UID 后缀 `@winklok`、CalDAV 文件名前缀 `winklok-`、任务栏 XAML/窗口类内部名 `Winklok*`。

## 1. 已完成功能

### 1.1 工程结构

- 从单文件拆为 `src/` 多翻译单元（约 40 个文件），根目录 `WinKlok.wh.cpp` 由 `tools/amalgamate.py` 合并生成（当前约 2.9 万行）；`python tools/amalgamate.py --check` 校验生成物是否最新。
- 共用头 `winklok.h`、`ui_api.h`、`calendar_internal.h`、`i18n.h`；`g_shuttingDown` 为 inline 共享；多 TU 独立编译/链接与单文件合并两条路径均保持可用。
- 文档分类到 `docs/`：架构、功能模块、开发构建、现状与路线图、远期设计；根 `README.md` 与内嵌 README 指向 `docs/`。
- 新增 `translations/README.md`，说明内置翻译表与 `.wklang` 外置语言包。

### 1.2 国际化（i18n，已从 WinKlok Multilingual fork 移植进 `src/`）

- 新增 `src/i18n.h` / `src/i18n.cpp`：
  - 内置 `zh-CN`（简体）与 `zh-TW`（繁体）翻译表，各 **482 条**（含原有 fork 文案与本次新增的日历来源/云账号/笔记文件夹/帮助/错误等），无重复键，printf 占位符校验通过；
  - 英文字符串作为查表 key，`i18n::Tr` 返回当前语言译文，缺失回退英文；
  - 提供 `i18n::FmtS` / `i18n::FmtSI`；`td::Fmt` 会先翻译模板再格式化；
  - `i18n::LocaleName()` / `i18n::DWriteLocale()`：日期格式、时间格式、DirectWrite 字体跟随语言 locale；
  - `.wklang` 外置语言包：`<mod storage>\<SID>\translations\*.wklang`（owner-only ACL），启动时加载；内置语言优先；格式支持 `Tab` / ` => ` / `=` 分隔。
- 接入点：
  - `entry.cpp`：`Wh_ModInit()` 最先调用 `i18n::Init()`，随后 `td::g_set.Load()`；
  - `engine.cpp`：`Settings` 读写 Windhawk 键 `language`；计时/闹钟默认名、提示弹窗文案、预设名（空名按语言显示时长）接入翻译；
  - `ui_core.cpp` / `ui_window.h`：`DateStr` 翻译日期格式并使用界面 locale；`Text()` 默认查表翻译并新增 `TextRaw()`；`Chip()` 支持 `translate` 参数；`GetFormat` 缓存键包含 locale；
  - `rich_text.cpp`：DirectWrite locale 使用 `i18n::DWriteLocale()`；
  - `panel_window.h`：Settings > General 新增 **Language** 行（`ID_ST_LANG`，左右循环切换），即时生效并刷新 `ApplyCueBanners()`、帮助缓存（`helpWrapH/helpFullH`）、`rich::Release()`、`docValid`、页签布局、任务栏预览；
  - 任务栏/告警/通知/通知数据库/日历（Google、CalDAV、Outlook 与本地导入导出、文件对话框过滤器）均已接入翻译与 `TextRaw`/`FmtS` 等；用户数据（事件标题、日历名、账号、笔记标题与正文、待办文本、通知内容等）使用 `TextRaw` 或拼接前翻译静态片段，避免被查表误译。
- 内置/外部语言说明与路径已写入根 README、`src/00_windhawk_meta.inc`、`translations/README.md` 与 `docs/development/conventions.md`。

### 1.3 日历（Local / Google / CalDAV / Outlook 多来源 + 多账号）

- 拆为 `calendar_core.cpp`（纯逻辑/存储/本地导入导出/多来源分发/同步线程/生命周期）、`calendar_google.cpp`、`calendar_caldav.cpp`、`calendar_outlook.cpp`。
- 多来源同时显示：`g_providerMask`/`calProviders` 控制四来源；`ListCalendars()`/`WritableCalendars()`/`QueryOccurrences()` 合并已显示来源，并按 `provider`/`acct` 路由事件 CRUD。
- 多账号：
  - Google/Outlook 各自 `std::vector<Account>`；
  - CalDAV 为多账号列表（草稿 + `ACC` 持久化，`server|email` 账号 id、`server|email|href` 日历 id，`WKCALDAV 2` 认证格式，兼容旧 v1 读取）；
  - 统一 `AccountInfo` / `ListAccounts(provider)` / `Disconnect(provider, id)`。
- UI：Settings > Calendar settings 的 `Calendar sources` 四来源芯片与 `Cloud accounts`（Google / CalDAV / Outlook）子标签；每 provider 独立凭证/账号列表/Sync now；列表行、悬停卡片、当天事件列表、事件表单显示 `平台 · 账号` 标签；连接云账号自动打开来源并同步。
- 本地日历支持新建/重命名/删除/清空、颜色、可见性、默认重复、导入 Google Takeout ZIP / `.ics` / https iCalendar 链接（一次性，可手动 Refresh）、导出 `.ics`、本地备份/恢复。
- 已修复 CalDAV 删除事件时找不到本地事件会丢弃 DELETE 队列项的问题（改为用事件 id 直接 DELETE）。

### 1.4 笔记（本地 Markdown Vault）

- 笔记正文直接存为本地 `.md` 文件，不再写 Windhawk 键值（旧 `noteIds`/`noteNext`/`note<id>` 仅按需读取迁移）。
- 默认目录 `Documents\WinKlok Notes`（通过 `SHGetFolderPathW(CSIDL_PERSONAL)` 获取 Documents，兼容重定向），设置键 `notesDir` 可改；Settings > General 有 **Notes folder** 行（Change… / Open folder）。
- 文件约定：文件名（去 `.md`）即标题、正文即文件内容，UTF-8 读写；递归扫描子目录；忽略以 `.` 开头的目录/文件、`~$` 临时文件、非 `.md` 文件与 reparse point；单文件上限 2 MiB；支持 LF/CRLF 风格保持。
- 编辑保存 600ms 防抖后原子写回；改标题重命名文件（清理非法字符/保留名/重名后缀）；新建 `Untitled.md`；删除文件；外部编辑器改动通过约每秒扫描 mtime+size 感知并刷新（仅笔记页非编辑状态）；外部修改与本地保存冲突时先保留外部版本为 `原名 (conflict YYYY-MM-DD HHMM).md` 再写当前版本。
- 旧笔记首次启动迁移为 `.md` 文件（`migratedNotesV2=1`，旧键保留可回退）；备份/恢复的 `NOTE` 行改为写入/读取笔记文件夹中的 `.md` 文件。

### 1.5 其他模块（保持既有行为）

- **引擎 `td`**：秒表/计时器/闹钟/预设持久化到 `state`（`v1` 行格式）、`alive` 心跳与错过后标记；铃声 9 种（0 为 Windows Alarm，其余运行时合成）。
- **任务栏 `tb`**：`DateTimeIconContent` / `BadgeIconContent` 钩子、XAML 预览（秒表/计时器/紧凑标签）与通知铃铛注入、点击接管、自动隐藏任务栏焦点释放。
- **UI**：Direct2D/DirectWrite 自绘面板（Calendar/Stopwatch/Timer/Alarm/Notes/Settings/Tasks 页签）、`FlyoutWindow` 滑入与堆叠模式、通知面板 `NotifWindow`、告警弹窗 `AlertWindow`。
- **通知**：只读复制 `wpndatabase.db` 并用 `winsqlite3.dll` 查询；`NotifWindow` 分组展示/忽略/清空/打开应用；Do not disturb 通过未公开 QuietHours COM 读写真实 Windows 设置。
- **富文本/LaTeX**：`ui::rich` Markdown 子集 + TeX 排版与预览；剪贴板 HTML→Markdown。
- **校时**：`w32tm /resync /force` 工作线程，必要时 UAC 提权。
- **备份**：Settings > General 备份导出/恢复包含本地笔记（Markdown 文件）、任务、闹钟、计时器预设、本地日历；不包含云端缓存、同步队列与凭据。

## 2. 验证状态

### 已通过的自动/命令检查

- 全部 `src/*.cpp` 使用 Windhawk 自带 clang 20.1.3（`-std=c++23 -target x86_64-w64-mingw32`）分别编译成对象并链接为 DLL（link exit=0）。
- `WinKlok.wh.cpp` 单文件语法检查通过（exit=0），`python tools/amalgamate.py --check` 通过。
- 翻译表检查：zh-CN/zh-TW 各 482 条，无重复 key，无 printf 占位符不匹配。
- 文档相对链接检查全部通过。
- 通过 Windhawk CLI 在本机完成了源码编译与安装：`external@winklok-multilingual_1.4.0_826300.dll` 已加载进 `explorer.exe`。

### 未验证 / 仍需手工测试

- **没有任何自动化测试目录/CI**；编辑器交互、语言切换、笔记外部编辑、各设置页只做过有限人工验证。
- 真实云账号端到端联调未系统记录：Google OAuth/多账号/队列、CalDAV 多服务器（iCloud/Nextcloud/Fastmail 等）、Outlook Entra 应用（public client、`http://localhost` redirect、Graph）。
- 多账号并发同步、断网重试、冲突、长时间运行未验证。
- **Windhawk 稳定版**（本机安装的是 2.0.0-beta.1）进程启动时加载、禁用/启用/卸载、纯默认配置、多显示器与 125%/150% 缩放下的表现未系统验证。
- Windhawk 上架审核相关项（用户版 README、网络访问披露、截图/GIF 等）尚未准备。

## 3. 已知限制 / 风险

### 工程与发行

- 显示名已改为 TrayNest，但内部标识/路径仍是 WinKlok 时代的值（见第 0 节）；暂不影响现有数据。若未来全量重命名或上架 Windhawk（`@id` 永久），需要单独做迁移方案（Windhawk 新模组 ID 会被视为不同模组，旧设置/存储需迁移）。
- `panel_window.h` 仍约 6,400 行、`calendar_core.cpp` 约 4,000 行，是最大源码文件；尚未按页拆分。
- 编译/验证命令依赖 Windhawk 安装路径，仓库无独立构建脚本/CI/`tests/`；`WinKlok.wh.cpp` 是生成物，不能直接手改。
- 单文件合并后所有文件在同一翻译单元，新增非前缀 `static` 符号可能与既有名字冲突；新 UI 文案必须同步补 `src/i18n.cpp` 两张语言表。
- Windhawk 上架规则风险：`@id` 永久、Readme 需面向用户、网络访问需审稿披露、需在稳定版 Windhawk 测试、与现有 WinKlok 存在功能重叠需说明；目前**未提交 PR**。

### i18n / 笔记

- 外置 `.wklang` 仅在启动（`i18n::Init`）加载，新增/修改后需重启 Explorer 或重载模组。
- 未翻译的字符串回退英文；翻译表新增键需同时提供 zh-CN/zh-TW，占位符不一致的行会被丢弃；远程服务返回的原始英文错误详情仍可能是英文。
- 笔记仅读取 UTF-8、≤2 MiB 的 `.md`；无法解码或超限文件跳过不重写；忽略以 `.` 开头的目录/文件、`~$` 临时文件、符号链接/junction；非 `.md` 文件不读不改不删。
- 默认笔记文件夹仍是 `Documents\WinKlok Notes`；外部重命名表现为旧去新来（options 中未做 MOVE 优化）；无 WebDAV 同步、无附件同步；语言切换后旧帮助缓存需重算（已接入）。

### 日历

- 所有云 provider：ops 队列无 ETag/If-Match 冲突检测，远端并发修改可能被覆盖；无邀请/参与者/忙闲/提醒支持；同步错误只保留最近一条共享消息 `GetGMsg()`。
- Google：功能最全（日历 color/delete/clear 队列、多账号、OAuth Desktop 客户端）；Testing 状态应用可能需每 7 天重授权。
- CalDAV：多账号、事件双向同步、颜色仅本地；不支持远端日历删除/重命名/颜色、CalDAV OAuth；所有 CalDAV 账号共享同步窗口；旧单账号缓存 id 格式不自动迁移；多 VEVENT 资源删除/更新边缘情况。
- Outlook：多账号、单次事件双向同步、全天事件 UTC 近似；不建模 recurrence（calendarView 展开、跳过 seriesMaster）；不支持远端日历删除/重命名/颜色；无 ETag 冲突检测。
- 首次连接均需用户自备：Google Cloud Desktop OAuth 客户端、CalDAV 服务器 + 应用专用密码、Outlook 需自建 Entra 应用（public client flow、`http://localhost` redirect、Graph `Calendars.ReadWrite` + `User.Read`）。
- 未实现 Exchange on-prem EWS、飞书、钉钉、企业微信、Proton/Tuta 等；Proton/Tuta 无公开 CalDAV/双向 API。

### 其他模块

- 通知读取依赖只读临时副本 `wpndatabase.db` 与 `winsqlite3.dll`；Windows 改库结构可能解析失败；DND 依赖未公开 QuietHours COM；DND 修改的是真实 Windows 设置，禁用/卸载模组不会自动关闭。
- 任务栏钩子依赖特定 Windows 版本的内部修饰符号（`DateTimeIconContent` / `BadgeIconContent`），Windows 更新后可能失效。
- `state` 等直接写入键未分片（笔记/任务已不用键值存正文）；面板渲染依赖 `fclk` 合成器时钟，极弱 GPU/无 DWM 环境动画降级；`AlertWindow`/通知面板等 UI 逻辑主要集中在 UI 线程。
- 当前元数据/`WK_VERSION` 为 `1.4.0`。

## 4. 当前待办（优先级简表）

1. 把 TrayNest 当前构建在本机做一次完整人工回归（语言切换、笔记外部编辑/冲突、云账号设置页、备份恢复、启动/禁用启用）。
2. Windhawk 发行：暂缓；恢复时需先决定是否将 `@id` 改为 `traynest`、整理用户版 README/网络访问披露/截图、在稳定版 Windhawk 回归后向 `ramensoftware/windhawk-mods` 提 PR（需用户确认）。
3. 真实云账号联调与测试基线（见 [roadmap.md](roadmap.md) P0）。
4. 远期设计（[architecture-v2.md](../design/architecture-v2.md)）中的笔记/任务 WebDAV/CalDAV 同步、Toast 桥等仍暂缓，不按里程碑排期。
