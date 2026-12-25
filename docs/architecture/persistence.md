# 持久化与数据位置

TrayNest 的数据分三类：Windhawk 键值存储、模组存储目录下的文件、以及只读外部数据（Windows 通知数据库）。

## 1. Windhawk 键值存储

通过 `Wh_GetIntValue` / `Wh_SetIntValue` / `Wh_GetStringValue` / `Wh_SetStringValue` 读写（由 Windhawk 保存在模组配置中）。

### 通用 / 引擎 / UI

| 键 | 含义 |
| --- | --- |
| `state` | `td::Engine` 的完整状态：秒表、圈数、计时器、预设、闹钟（`v1` 行格式，`;` 分隔） |
| `alive` | 闹钟/计时器处于武装状态时每分钟写入的心跳（wall ms），用于判断关机/睡眠期间错过的闹钟 |
| `showPreviews` | 任务栏显示秒表/计时器预览 |
| `stacked` | 预览布局：0 左右并排，1 秒表在上/计时器在下 |
| `showBell` | 任务栏通知铃铛：0 关，1 开，2 仅有通知时显示 |
| `bellSide` | 铃铛位置：0 日期时间左侧，1 右侧 |
| `panelX` | 面板距屏幕右侧的像素偏移（0 默认角落） |
| `showWeeks` | 日历显示周数列 |
| `showSeconds` | 日历页顶部显示带秒时钟 |
| `hour24` | -1 跟随 Windows，0 用 12 小时，1 用 24 小时 |
| `acrylic` | 1 使用亚克力模糊（系统透明开启时），0 使用简单透明 |
| `timerSound` / `alarmSound` | 默认计时器/闹钟铃声编号（0–8） |
| `alarmSnooze` | 新闹钟默认贪睡分钟数（1–60） |
| `notifMode` | 0 独立通知面板，1 通知叠在主面板上方 |
| `tabMask` | 位图：各页签是否显示（Settings 位强制为 1） |
| `tabOrder` | 页签顺序（每 3 bit 一个位置，Settings 固定最后） |
| `stackCollapsed` | 通知叠在面板上方时，面板是否折叠为窄条 |
| `calProviders` | 位图：参与聚合显示的日历来源（bit0 Local，bit1 Google，bit2 CalDAV，bit3 Outlook；默认 `0x0F`） |
| `nfHidden` | TrayNest 里已忽略通知的键列表（不写回 Windows） |
| `language` | 界面语言：空/未设置 = 跟随 Windows；`en`、`zh-CN`、`zh-TW` 或外置 `.wklang` 的 `code`（由 `td::Settings::Load/Save` 读写，经 `i18n::SetLanguageCode` / `CurrentCode`） |

> 旧版 `calMode`（单模式）已不再使用，改由 `calProviders` 控制多来源显示。

### 笔记与任务

笔记正文**不再存 Windhawk 键值**，而是本地文件夹中的 Markdown 文件（见下）。相关设置与迁移标记：

| 键 | 含义 |
| --- | --- |
| `notesDir` | 可选：笔记文件夹绝对路径；为空/未设置时默认 `%USERPROFILE%\Documents\WinKlok Notes`（通过 `SHGetFolderPathW(CSIDL_PERSONAL)` 获取 Documents，兼容重定向） |
| `migratedNotesV2` | 1 = 旧键值笔记已导出为 `.md` 文件（首次迁移成功校验后写入；旧键保留不删） |
| `noteZoom` | 笔记/预览缩放百分比（60–250） |
| `noteIds` / `noteNext` / `note<id>` | **旧版遗留键**（`note<id>` = `modified\|title\|body`，经 `Esc` 转义，大值 `PutBig` 分片）；仅用于一次性导出迁移，不再写入；保留可回退 |
| `todos` | 任务列表（`v1` 行格式，`;` 分隔），通过 `td::PutBig` 分片 |
| `todoNext` | 下一个任务 id |

**本地笔记文件夹**：默认为 `Documents\WinKlok Notes`，可在 Settings > General 的 Notes folder 行修改/打开（`Wh_SetStringValue` 写 `notesDir`）。每个笔记 = 一个 `.md` 文件（UTF-8；文件名去 `.md` 即标题；正文即文件内容；支持子目录；递归扫描时忽略以 `.` 开头的目录/文件与 `~$` 临时文件，忽略非 `.md` 文件、符号链接/junction）。面板会定时（约 1 秒，仅在笔记页非编辑状态）扫描 mtime+size 感知外部编辑器改动；保存时用同目录临时文件 + 替换原子写回，若检测到外部改动未同步则把外部版本改名为 `原名 (conflict YYYY-MM-DD HHMM).md` 保留；文字按 UTF-8 解码（去除 BOM），无法解码/超过 2 MiB 的文件跳过不重写。旧笔记迁移时逐篇写入 `.md` 并尝试保留原 `modified` 为 mtime。备份/恢复文件中的 `NOTE` 行改为恢复为笔记文件夹里的 `.md` 文件。

### 大值分片约定

Windhawk 单个字符串值有 32,767 字符上限。`td::PutBig(key, value)` 把值切成 30,000 字符块，写入 `key_n`、`key_0`…`key_{n-1}`；`td::GetBig(key)` 按同样规则拼回。用于任务列表（笔记不再使用）；直接写 `Wh_SetStringValue` 的短值（如 `state`、`notesDir`、`nfHidden`）有长度假设。

## 2. 模组存储目录

`cal::DataDir()` 等于 `Wh_GetModStoragePath()` 下按当前用户 SID 命名的子目录（`<storage>\<SID>`），并设置仅当前用户可访问的 ACL（`usr::OwnerOnly`）。权限创建失败时函数返回空路径，依赖它的日历数据不会写入。

外置语言包：`<storage>\<SID>\translations\*.wklang`（UTF-8 文本，`translations/README.md` 说明格式）；`i18n::Init()` 启动时创建该目录（owner-only ACL）并加载，内置 `zh-CN`/`zh-TW` 优先，不随语言切换重新扫描文件。

### 日历文件

| 文件 | 内容 | 头魔数 / 格式 |
| --- | --- | --- |
| `local.dat` | 本地日历 store | `WKCAL 1`；另有 `.bak`；写入方式为临时文件 + flush + MoveFileEx |
| `google.dat` | Google store | `WKGCAL 1` |
| `caldav.dat` | CalDAV store | `WKCALD 1` |
| `outlook.dat` | Outlook store | `WKOUTL 1` |
| `google_auth.dat` | Google 客户端凭证与账号刷新令牌 | `WKAUTH 1`；Client ID 明文（转义），Client Secret 经 `SealHex`，refresh token 经 `SealHex` |
| `google_ops.dat` | Google 待推送操作队列 | `WKOPS 1`；行文本（`Esc8` 转义） |
| `caldav_auth.dat` | CalDAV 草稿 + 多账号列表 | `WKCALDAV 2`；`DRAFT_URL/DRAFT_USER/DRAFT_PASS` 和 `ACC\t<server>\t<email>\t<sealed password>\t<connected>` |
| `caldav_ops.dat` | CalDAV 待推送操作队列 | `WKCALDAVOPS 1`；`OP\t<type>\t<calId>\t<evId>\t<seq>` |
| `outlook_auth.dat` | Outlook Client ID 与账号刷新令牌 | `WKOUTLOOK 1`；`CID` + `ACC\t<email>\t<sealed refresh>\t<needsReauth>` |
| `outlook_ops.dat` | Outlook 待推送操作队列 | `WKOUTLOOKOPS 1`；`OP\t<type>\t<calId>\t<evId>\t<seq>` |

加密：`SealHex` / `UnsealHex` 基于当前 Windows 用户的 DPAPI（`Protect` / `Unprotect`）；`Protect` 还对随机字节等用 CryptProtectData 封装。密码/令牌仅当前 Windows 用户可解密。

Store 文件：`Store` 含 `Calendar` 列表、`Event` 列表、`nextId`、`lastCal`；序列化为每行一条的文本（`M` / `C` / `E` 记录，tab 分隔，字段转义）。读取失败时尝试 `.bak`；仍失败则把原文件改名为 `.corrupt-<tick>` 保留，不静默覆盖。`WriteFileAtomic` 写 `<path>.tmp`、`FlushFileBuffers`、保留旧文件为 `.bak` 后替换。

### 通知数据库临时副本

`wpn` 将 `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db` 复制到模组存储目录下（`wpndatabase-<SID>.db` 或 `<storage>/<SID>/wpndatabase.db` 相关临时名，具体见 `notifications_db.cpp`），只读查询后删除；`CleanupLeftovers()` 负责清理崩溃遗留副本。不会修改原始数据库。

## 3. 外部只读数据

- Windows 通知数据库：见上。
- Windows 时区：`cal` 通过动态加载 Windows 自带 ICU（`icu.dll`）解析 IANA 时区；本机时区通过 Win32；`ZoneShutdown()` 在卸载时释放。
- Windows 辅助时钟：从注册表 `HKCU\Control Panel\TimeDate\AdditionalClocks\<1|2>` 读取，只读。
- 主题/强调色：从 `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` 等注册表读。

## 4. 备份与恢复范围

- Settings > General 的备份/恢复仅包含：本地日历（`cal::BackupLocal` / `RestoreLocal`，`WKCAL` 文本）、笔记、任务、闹钟、计时器预设等本地数据。
- **不包含** Google / CalDAV / Outlook 的账号凭证、ops 队列或远端日历缓存；Google 数据明确从不进入本地备份。
- 云端账号独立保存在各自 `*_auth.dat` 与 `*_ops.dat`；卸载/删除模组存储目录会一并丢失，需要时提前导出 `.ics` 或重新连接。
