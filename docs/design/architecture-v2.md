# TrayNest v2 总纲：标准协议同步内核 + Windows 通知中心前端

> **远期愿景，不按本文件排期执行。** 本文记录的是方向性构想（可移植内核、统一 outbox、协议套件同步、通知中心 Toast 桥等），步子过大，暂不按里程碑推进；当前只做小切片，参见 [milestones.md](milestones.md) 顶部说明。实现以当前代码与批准的小切片为准。

状态：**远期愿景（暂缓实施）**。本文描述目标架构与迁移策略，不代表这些模块已经存在；当前实现现状见 [../status/current-state.md](../status/current-state.md)。

## 1. 目标与已定决策

**目标定位**：TrayNest 从“本地工具 + 各自为政的云日历插件”演进为 **集成在 Windows 任务栏/通知中心的跨平台服务集成前端**：日历、笔记、任务共享同一套可移植同步内核；通知中心桥既能读取/控制 Windows 现有通知，也能主动把日程/任务/同步状态发成系统 Toast。

用户确认的四项决策：

| 编号 | 决策 | 含义 |
| --- | --- | --- |
| D1 | **标准协议套件** | 后端不绑定单一厂商、不自建服务端：日历与任务走 **CalDAV**（VEVENT / VTODO），笔记为本地 Markdown 文件并通过 **WebDAV** 双向同步（Nextcloud / ownCloud / Synology / 坚果云等文件服务器）。 |
| D2 | **Windhawk 模组 + 可移植内核** | 继续以 Windhawk 模组为 Windows 形态；同步内核放到不依赖 Windhawk / Win32 的 `src/core/`，由平台适配层注入文件、HTTP、DPAPI、日志、Toast。先不拆独立后台服务，未来可把同一内核编译成独立库/伴侣进程。 |
| D3 | **本地 Markdown 文件 + WebDAV 双向同步 + CalDAV VTODO** | 笔记正文就是本地文件夹里的 `.md` 文件（默认用户文档目录，可指向已有 Markdown/Obsidian 文件夹），方便本地编辑器直接读写；WebDAV 同步是本地文件与远端目录的双向同步。任务作为 CalDAV VTODO 同步，复用已有 CalDAV 账号与发现机制。 |
| D4 | **通知中心两种能力都要** | 保留并增强现有 `wpndatabase.db` 只读展示 + DND 控制；新增主动发送系统 Toast（日程提醒、任务到期、同步失败等）。 |

### 非目标（v2 明确不做）

- 不自建云端服务/账号系统；不做端到端加密同步协议。
- 不把自绘 UI 嵌入 Windows 通知中心内部（系统不支持第三方接管；正规路径仍是任务栏注入 + 系统 Toast + 读取通知数据库）。
- 不接 Notion / 飞书 / 钉钉 / 企业微信 / Exchange EWS 等非标准协议（现有 Google/Outlook 日历保留为兼容 provider，不扩充）。
- 不把笔记正文迁入专有数据库：本地 `.md` 文件是笔记正文的唯一真相（只有同步基线等元数据另存）。
- 笔记 v1 不同步附件/二进制文件、不解析 front-matter 为独立字段；任务 v1 不建模重复规则/优先级/标签 UI；笔记编辑器和日历 UI 交互大改不在范围内。

## 2. 总体架构

```text
┌──────────────────────── Windows 前端（Windhawk 模组，src/ 现有模块） ────────────────────────┐
│  任务栏注入(tb) │ PanelWindow（日历/秒表/计时器/闹钟/笔记/任务/设置） │ NotifWindow │ AlertWindow │
│  通知中心桥：wpn 读取/展示/DND（现有） + Toast 发送 + 提醒调度 + 设置开关                      │
└───────────────▲───────────────────────────────────────▲──────────────────────────────────────┘
                │ 域 API / 快照 + revision                │ 提醒事件 + Toast 回调
┌───────────────┴───────────────────────────────────────┴──────────────────────────────────────┐
│                     可移植核心 core（src/core/，不 include windows.h / windhawk_api.h）        │
│  model（UTF-8 文本） │ 域 Store │ AccountStore │ 统一 Outbox │ SyncScheduler │ Provider 接口   │
│  providers: CalDAV(VEVENT+VTODO) │ WebDAV(Notes) │ Legacy 日历适配(Local/Google/CalDAV/Outlook) │
└───────────────────────────────▲──────────────────────────────────────────────────────────────┘
                                │ Platform 接口：Storage、Http、Crypto、Log、Toast、通知回调
┌───────────────────────────────┴──────────────────────────────────────────────────────────────┐
│  Windows 适配层（src/win_*.cpp）：WinHTTP、DPAPI、OwnerOnly ACL、DataDir、WinRT Toast、Win32 线程桥  │
└──────────────────────────────────────────────────────────────────────────────────────────────┘
```

分层职责：

1. **core / platform 接口**：纯 C++（`src/core/`），文本统一 UTF-8 `std::string`；只依赖标准库 + 平台接口。禁止 include `windows.h`、`winklok.h`、`windhawk_api.h`。
2. **core / store**：按域持久化 + 快照 + revision 计数；宿主（Windows 适配层）给出数据根目录和平台安全能力。
3. **core / account / outbox / scheduler**：统一账号列表、待推送队列、周期同步/退避/唤醒；所有 provider 共用一条调度主线（替代今天 Google/CalDAV/Outlook 各自 `*SyncOnce` + `*_ops.dat` 的结构，见第 6 节迁移）。
4. **core / providers**：协议适配器。CalDAV 同时实现日历与任务能力；WebDAV 实现笔记；现有 Google/Outlook 日历先以 legacy 适配器包住，保持行为不变。
5. **Windows 适配**：实现 Platform 接口；复用现有 `cal::Http` / `SealHex` / `DataDir()` / `WriteFileAtomic` 等实现作为第一批平台能力，后续逐步把日历内的通用工具下沉到 core/win 边界。
6. **UI 与通知桥**：面板只通过域 API/快照读写，不再直接操作 Windhawk 键值存业务数据；通知中心桥负责 Toast 与提醒。

**兼容原则**：任何阶段都保持现有功能可用；旧存储键/文件保留，迁移只做“读取 → 新存储 → 标记”，可回滚。

## 3. 统一数据模型（`src/core/model.h`，目标）

### 3.1 通用对象元数据

每个可同步对象都带：

| 字段 | 说明 |
| --- | --- |
| `localId` | 本地稳定 id（沿用 `e<n>` / `n<n>` / `t<n>` 风格） |
| `provider` | 来源标识：`local` / `google` / `caldav` / `outlook` / `webdav`（位图兼容现有 `kMode*`） |
| `acct` | 账号 id（Google/Outlook 为邮箱；CalDAV 为 `server|email`；WebDAV 为 `baseUrl|username`） |
| `remoteId` / `remotePath` | 远端标识（CalDAV href / Google/Outlook 事件 id / WebDAV 文件路径） |
| `etag` | 最近一次远端版本标识；用于 `If-Match` / 变更检测 |
| `rev` | 本地修订号（用于 UI 快照失效与冲突判断） |
| `created` / `updated` | 毫秒时间戳（UTC epoch） |
| `deleted` | 本地逻辑删除/墓碑，待 outbox 推送后清除 |

### 3.2 域模型

- **Event / Calendar**（日历，兼容现有 `cal::Event` / `cal::Calendar`）
  - 现有字段全部保留：`id/cal/uid/rid/title/desc/loc/tz/allDay/s/e/color/rrule/ex/rd/etag/readOnly/edited`、`Calendar` 的 `acct/gid/role/primary/repeatDefault/srcKind/srcUrl/lastImport`。
  - 目标形态补上统一元数据中的 `provider`（`Calendar` 当前已有 `provider`；`Event` 由所属 store/账号明确归属）。
  - 日历存储文件（`local.dat` / `google.dat` / `caldav.dat` / `outlook.dat`）在迁移期内格式不变，由 legacy 适配器包装。
- **Note**（笔记，视图模型；正文以本地 Markdown 文件为准）
  - 本地笔记文件夹（Vault）下的每个 `.md` 文件就是一篇笔记：`path`（相对 vault 路径，统一 `/` 分隔，作为身份/`id`）、`title`（文件名去掉 `.md`）、`body`（文件内容，UTF-8）、`modified`（文件 mtime）、`size`。
  - **不保存第二份正文**到 Windhawk 键值或 `notes.dat`；TrayNest 的保存直接原子写回 `.md` 文件。
  - 允许 vault 下子目录；递归扫描 `.md`，忽略以 `.` 开头的目录/文件与常见编辑器临时文件；非 `.md` 文件不读、不改、不删。
  - `provider/acct` 仅表示该 vault 是否绑定 WebDAV 账号；双向同步的基线（远端 etag、本地内容 hash、上次同步时间）单独记录在 `notes_sync.dat`（见第 6 节）。
  - 现有 `Note { id, title, body, modified }` 在 M2 中改为从文件系统构建的视图；旧 `note<id>` 数据迁移为 `.md` 文件（`created` 可用文件 mtime/迁移时间近似，不单独强求）。
- **Todo**（任务，新域）
  - `localId`（`t<id>`）、`text`（=VTODO `SUMMARY`）、`description`（VTODO `DESCRIPTION`，v1 保留不编辑）、`done`、`created`、`completedAt`、`updated`、`due`（UTC ms，可空；读取远端 `DUE` 并保存，可选在 UI 展示/编辑）、`listId`（VTODO collection）、`uid`、`etag`、`rev`、`deleted`。
  - 现有 `Todo { id, done, created, text }` 迁移时补齐本地字段（`provider=local`，无 uid/etag）。
  - 加载旧键时的 200 字符 `ClampName` 截断不再用于新存储；迁移读取沿用旧形式，展示宽度由 UI 控制。
- **Reminder**（本地提醒记录，不同步）
  - `id`、`sourceType`（`event` / `todo`）、`sourceRef`（对象 id + 账号/日历）、`fireAt`（UTC ms）、`title`、`body`、`state`（`pending` / `fired` / `dismissed` / `snoozed`）、`dedupKey`、`snoozeUntil`。
  - 持久化到 `reminders.dat`（`WKREM 1`，目标文件名），用于防重复、移动事件后重排、重启恢复。
- **Account**
  - 统一视图：`id`、`provider`、`email`/`label`、`detail`（服务器 URL 等）、`connected`、`needsReauth`、`lastSync`、`lastError`。现有 `cal::AccountInfo {id,email,detail}` 是它的子集。
- **Container**
  - 日历/任务列表/笔记目录的统一描述：`id`、`provider`、`acct`、`name`、`color`、`visible`、`readOnly`、`remoteRef`。
  - 日历现有 `Calendar` 即日历容器；VTODO collection 是任务列表容器；笔记容器即本地 Vault 文件夹（可绑定 WebDAV 账号）。

## 4. 存储与迁移（目标）

数据根目录沿用 `<Wh_GetModStoragePath>\<SID>\`（`usr::OwnerOnly` ACL），文件仍用“写 `.tmp` + flush + 保留 `.bak` 后原子替换”，解析失败保留 `.corrupt-<tick>` 不静默覆盖。

### 4.1 新增文件（计划）

| 文件 | 内容 | 魔数（计划） |
| --- | --- | --- |
| `notes_sync.dat` | 笔记 Vault 与 WebDAV 的同步基线（相对路径、远端 etag、本地内容 hash、上次同步时间）；**不保存笔记正文** | `WKNOTESSYNC 1` |
| `todos.dat` | 任务域全部对象的本地副本与元数据（含本地任务） | `WKTODO 1` |
| `outbox.dat` | 对象式同步（日历/任务）及未来统一 outbox 队列；笔记文件同步不使用它 | `WKOUTBOX 1` |
| `webdav_auth.dat` | WebDAV 账号（base URL、用户名、密封密码、远端目录 `notesRoot`、绑定的本地文件夹 `localRoot`、connected 状态） | `WKWEBDAV 1` |
| `reminders.dat` | 提醒调度状态（防重复/贪睡） | `WKREM 1` |

本地笔记 Vault 默认是 `%USERPROFILE%\Documents\WinKlok Notes`（通过 Documents KnownFolder 获取，兼容被 OneDrive 重定向的文档目录），`.md` 文件本身不在模组存储目录；设置项 `notesDir`（计划键）可指向任意本地文件夹（包括已有 Markdown/Obsidian vault）。

现有 `local.dat` / `google.dat` / `caldav.dat` / `outlook.dat`、`*_auth.dat`、`*_ops.dat` 在迁移期保持原格式与原路径；`caldav_auth.dat` 的账号同时供 CalDAV 任务使用，不重复保存密码。

### 4.2 从 Windhawk 键值迁移笔记/任务

按域分别迁移，完成标记为 `migratedNotesV2=1` 与 `migratedTodosV2=1`（笔记与任务可以按里程碑先后独立上线）：

- **笔记**：读取旧 `noteIds`/`note<id>`，把每篇笔记写成 Vault 下的 `.md` 文件（文件名 = 清理后的标题 + `.md`，重名追加 ` (2)` 等；正文原样写入，UTF-8；`noteZoom` 等 UI 设置继续保留），逐篇校验可读后写入 `migratedNotesV2=1`。不创建 `notes.dat` 正文库；旧键保留不删除。
- **任务**：读取旧 `todos`/`todoNext`，转换并原子写入 `todos.dat`（`WKTODO 1`），校验读取回一致后写入 `migratedTodosV2=1`；旧键保留不删除。

迁移必须幂等：标记只在校验成功后写；若中途失败下次重试（笔记若已存在同名 `.md` 文件不重复创建，按冲突规则加后缀或跳过已有相同内容）；UI 在该域迁移完成前不得写新存储。

## 5. 同步内核设计（`src/core/`，目标）

### 5.1 账号与凭证

- `AccountStore` 聚合同一 provider 的账号列表，不改变各 provider 的凭证存储（现有 Google/CalDAV/Outlook `*_auth.dat` 保留；WebDAV 新增 `webdav_auth.dat`）。
- 所有密码/refresh token 仍用平台 `ICrypto::Seal/Unseal`（Windows 实现为 DPAPI `Protect`/`Unprotect`，即现有 `SealHex`/`UnsealHex`）。
- `Disconnect(provider, accountId)`：清除该账号的凭证、容器、缓存对象与 outbox 中该账号的待推送项；不假设 `accountId == email`（CalDAV 为 `server|email`）。
- 账号状态：`connected`、`needsReauth`（401/403 或 token 失效）、`lastSync`、`lastError`。

### 5.2 Outbox 操作队列

统一队列项：

```text
domain(calendar|tasks) | provider | acct | objectId | kind(upsert|delete) |
seq | baseEtag | attempts | nextAttemptAt
```

> 笔记不使用 outbox：笔记正文以 Vault 文件为真相，采用第 6.3 节的双向文件 diff + `notes_sync.dat` 基线。远端操作成功后才更新基线，失败时基线不变、下一轮自然重算并重试，避免“文件 + 队列”双真相。

规则（沿用现有日历队列经验并统一）：

- 同一对象重复修改合并为最新项并递增 `seq`（防在途推送吞掉新修改，参考现有 `Op.seq`）。
- 推送前先处理待推送队列，再拉取远端；有待推送项的本地对象不被拉取结果覆盖（沿用现有日历做法）。
- 结果分类：
  - 2xx / 404 / 410（删除已不存在）：移除队列项，更新本地 etag/remoteId。
  - 瞬时错误（网络失败、429、5xx）：保留队列项，按 `Retry-After` 或指数退避重试；账号级退避由调度器统一管理。
  - 认证失败（401/403）：标记账号 `needsReauth`，保留队列，停止该账号后续同步；重新连接后恢复。
  - 412 冲突：进入冲突处理，见 5.5。
  - 其他永久 4xx：移除该项并向 UI 报告可读错误（新建失败时清理本地 ghost 或标记本地失败）。
- **幂等**：新建对象尽量用客户端生成的稳定标识（如 CalDAV VTODO UID），重试不产生重复对象。

迁移策略：M1–M3 期间现有三个日历 provider 的 `*_ops.dat` 继续工作（由 legacy 适配器驱动）；任务从 M5 起使用统一 `outbox.dat`；笔记使用第 6 节的双向文件 diff + `notes_sync.dat` 基线。日历 provider 真正并入统一 outbox 放到“日历收敛”后续里程碑，不阻塞笔记/任务。

### 5.3 调度器

- core 内**单同步调度线程**：周期（默认 5 分钟，与现存一致）+ `Wake(provider/acct/domain)` 立即触发 + 失败退避（30s 起、翻倍、上限 5 分钟）。
- 按 provider → 账号顺序串行；一个 provider/账号失败不阻塞其他账号；同一账号同一时刻只跑一个同步任务。
- 写入保存事件/任务时：更新本地 store → 写 outbox → `Wake`；笔记保存时原子写 `.md` 文件并 `Wake`（同步线程按基线 diff 处理）；UI 不等待网络。
- `RequestRange` 仅日历需要（缓存窗口），由日历 provider 各自维护（现有逻辑继续）。
- core 自身使用 `std::thread` / `std::mutex` / `std::condition_variable`；HTTP 通过 `IHttpClient`，平台实现必须支持 `AbortAll()` 以在卸载时中断阻塞请求。

### 5.4 Provider 接口与组织

Provider 按能力实现，一个 provider 可同时具备多个域能力（如 CalDAV 同时支持 Calendar + Tasks）：

```cpp
namespace wk {
enum class Domain { Calendar, Notes, Tasks };

struct SyncResult { bool ok = true; bool authFailed = false; std::string message; };

struct ProviderInfo { std::string id; std::string displayName; std::vector<Domain> domains; };

class Provider {
public:
    virtual ~Provider() = default;
    virtual ProviderInfo Info() const = 0;
    virtual void Load() = 0;                                  // 读取凭证/队列/缓存状态
    virtual std::vector<Account> Accounts() const = 0;
    virtual bool HasAccounts() const = 0;
    virtual ConnectionStep Connect(...) = 0;                  // 在 job 线程执行（OAuth/发现/验证）
    virtual void SaveCredentials(...) = 0;
    virtual void Disconnect(const std::string &accountId) = 0;
    virtual SyncResult Sync(const std::string &accountId) = 0; // 先 push 再 pull
    virtual void Abort() = 0;                                 // 取消在途请求
};
}
```

- 文件组织（计划）：`src/core/` 放 core 与 `providers/`；Windows 实现放 `src/win_*.cpp`。新 core 文件加入 `tools/amalgamate.py` 的 `HEADERS` / `SOURCES`。
- 单文件合并约束继续生效：core 内所有文件作用域符号/类型/常量使用统一前缀（建议 `Wk` 或模块前缀 `Outbox*`、`CoreSync*`、`Webdav*`、`CalDav*`），或用匿名命名空间（合并单文件时需确认同一 TU 内匿名命名空间重名风险，仍以唯一前缀为准）。
- 现有日历模块的 legacy 适配：M1 先以门面方式把 `cal::` 公共 API 包成日历能力实现（内部不改 Google/CalDAV/Outlook 代码）；后续里程碑再逐步把纯逻辑（ICS/occurrence/JSON/存储序列化）下沉 core。

### 5.5 冲突策略

- 有 ETag 的协议（WebDAV、CalDAV）推送写操作必须带条件头：更新 `If-Match: <etag>`，新建 `If-None-Match: *`（服务器不支持时可降级为无头但记录风险，优先选择支持的服务器）。
- 收到 412：
  1. 拉取远端当前版本；
  2. 原对象采用远端版本（更新 etag/内容）；
  3. 本地版本另存为一个新的本地对象（标题带 `(conflict YYYY-MM-DD HHMM)`），并作为新对象入队推送；不丢任何一方数据。
- 冲突副本策略用于任务；笔记文件冲突按 6.3 的规则处理（保留本地原名与远端内容冲突副本，双方都保留）；日历 provider 在统一 outbox 前维持现有行为（下一轮再统一）。
- 服务端不提供条件请求时：保持现有“待推送本地不被覆盖、先推后拉”的基线，并记录为已知限制。

### 5.6 UI 交互与线程

- UI 线程只调用域 API（加锁读取内存快照/副本）；域 `revision` 原子计数变化时沿用现有 `WM_UI_*` / 定时器刷新模式。
- 网络、磁盘大文件、OAuth 回环等一律在 job/同步线程执行；卸载时 `Stop` → `AbortAllHttp` → join（无超时放弃）。
- 状态消息按 provider/账号隔离（改进现有共享 `SetGMsg` 的局限）；设置卡片显示各账号上次同步/错误。

## 6. 笔记域：本地 Markdown 文件 + WebDAV 双向同步（D3）

**已确认原则**：笔记就是 Markdown 文档，本地编辑器（Obsidian、VS Code、Typora 等）可以直接读写；TrayNest 不以专有格式另存正文。

### 6.1 本地 Vault（Markdown 文件夹）

- 位置与配置：
  - 默认 `%USERPROFILE%\Documents\WinKlok Notes`（通过 Documents 已知文件夹获取，兼容 OneDrive 等重定向后的文档目录）；首次使用自动创建。
  - 设置项 `notesDir`（计划键）可改为任意本地文件夹，包括已有的 Obsidian vault / Markdown 项目文件夹；界面提供显示路径、Change folder、Open folder。
  - 模组存储目录与 Windhawk 键值只记录路径和设置，正文始终保存在用户文件夹里。
- 文件与视图映射：
  - 一篇笔记 = vault 下一个 `.md` 文件；`path`（相对 vault 路径，统一用 `/` 分隔）是笔记身份/`id`；`title` = 文件名去掉 `.md`；`body` = 文件内容；`modified` = 文件 mtime。
  - 递归扫描 vault：支持子目录（同步/新建笔记默认放根目录）；忽略以 `.` 开头的目录/文件（如 `.obsidian`、`.git`、`.trash`、`.winklok-trash`）和常见编辑器临时文件（`*.tmp`、`*~`、`*.swp` 等）；非 `.md` 文件不读、不改、不删（附件暂不同步）。
  - 不跟随符号链接/junction，避免目录环与同步到 vault 外。
  - 文本按 UTF-8 处理；读取时发现非 UTF-8/无法解码的文件只展示提示、不写回、不覆盖；写回保持 UTF-8、默认 LF（检测到原文件为 CRLF 时可按原风格写回）。文件开头的 YAML front-matter 原样保留为正文的一部分，不解析为独立字段。
  - 建议单文件上限 2 MiB：超限文件可查看但跳过自动保存/同步并在状态中说明，不静默截断。
- TrayNest 内操作：
  - 保存（沿用 600ms 防抖 + 离开编辑器/关闭面板 Flush）：把正文原子写回对应 `.md`（同目录临时文件 + 替换；目标被编辑器短暂占用/锁定则退避重试，仍失败时保留编辑内容并在界面提示，不丢编辑）。
  - 新建笔记：在 vault 根目录创建 `Untitled.md`（重名追加 ` (2)`…）；修改标题 = 重命名文件（清理非法字符 `\ / : * ? " < > |` 与控制字符，检查 Windows 保留名/首尾空格与点）；删除 = 删除 `.md` 文件（沿用两步确认）。
  - 外部修改感知：面板打开/定时器轻量扫描 vault（文件列表 + mtime + size，必要时对当前笔记比对内容 hash），发现外部编辑器新增/修改/删除后刷新列表、预览与当前笔记。若当前编辑器有未保存修改又检测到外部改动：不静默覆盖，保留双方（可把一方写成 `标题 (conflict YYYY-MM-DD HHMM).md`）并在界面提示。
  - 外部重命名：因身份为相对路径，表现为旧文件删除 + 新文件新增；内容 hash 相同的情况下可在同步/刷新时识别为同一内容并优化为 `MOVE`（可选优化，不作 v1 必需）。
- 旧笔记迁移：
  - 旧 `noteIds`/`noteNext`/`note<id>` 首次迁移：每篇写成 vault 下 `.md` 文件（标题清理 + 重名后缀），校验后写 `migratedNotesV2=1`，旧键保留可回退。
  - 备份/恢复：Settings > General 的本地备份若原包含笔记，M2 改为打包/恢复 `notesDir` 下 `.md` 文件（不含非 `.md` 文件与隐藏目录），并在界面/文档说明范围。

### 6.2 WebDAV 账号与本地/远端绑定

- 适用服务器：需要提供 WebDAV 文件访问——Nextcloud / ownCloud / Synology / 坚果云 / Apache/nginx WebDAV 等。**仅支持 CalDAV 的服务器（如 Radicale、Baïkal）不能用于笔记**；UI 帮助中注明。
- 认证：HTTP Basic（应用专用密码），仅允许 `https://`；密码用 DPAPI 密封保存到 `webdav_auth.dat`（`WKWEBDAV 1`）。Digest 认证、自签证书 v1 不支持（记入限制，遇到再补）。
- 账号字段：`id = baseUrl|username`（规范化 baseUrl 去掉末尾 `/`）、`baseUrl`、`username`、密封密码、`connected`、`lastSync`、`lastError`。
- 绑定关系：
  - 每个 WebDAV 账号配置一个**本地文件夹** `localRoot`（可以是用户已有的本地 vault，如 Obsidian 文件夹）与一个**远端目录** `notesRoot`（默认 `/TrayNest/Notes`，可指向已有远端文件夹）；本地文件夹 ↔ 远端目录双向同步。
  - 一个本地文件夹同一时间只绑定一个 WebDAV 账号；纯本地笔记不需要账号。未绑定账号的本地 vault 照常读写。
  - 远端目录不存在时在首次同步用 `MKCOL` 创建（逐级创建缺失的父目录）。
  - Disconnect 只解除绑定、清除凭证/同步基线与该账号配置，**不删除本地 `.md` 文件**，也不删除远端文件（UI 说明）。

### 6.3 双向文件同步算法

- 基线：`notes_sync.dat`（`WKNOTESSYNC 1`，位于 `DataDir()`）按账号记录每个相对路径的 `remoteEtag`、`baseHash`（上次成功同步时的本地内容 hash）、`lastSync`；**不保存正文**。同步只读写 vault 文件与这份基线。
- 每轮同步（由统一调度线程执行；失败不更新基线，下轮自然重试）：
  1. 扫描本地 vault：`.md` 文件相对路径 → `(mtime, size, sha256)`，过滤规则同 6.1。
  2. 列远端目录：对 `notesRoot` 递归 `PROPFIND Depth:1`（不使用服务器常禁用的 Depth:infinity），取相对路径、`getetag`、`getlastmodified`、`getcontentlength`，只保留 `.md` 文件与所需目录。
  3. 按相对路径与基线比较，分别判断本地变更（新增/修改/删除）与远端变更（新增/修改/删除，etag 变化或出现/消失）。
  4. 处理规则：
     - 仅本地新增 → `PUT <notesRoot>/<path>`，`If-None-Match: *`（路径冲突 409/412 时按冲突规则改本地副本名）；
     - 仅本地修改 → `PUT`，`If-Match: <记录的远端 etag>`（无 etag 时退化为无条件请求并记录限制）；
     - 仅本地删除 → `DELETE`（可带 `If-Match`），404/410 视为成功；
     - 仅远端新增/修改 → `GET`，原子写入本地对应路径（必要时创建子目录），更新基线；
     - 仅远端删除 → 把本地对应文件移入 `<vault>/.winklok-trash/<时间戳>/<path>`（不直接永久删除，保留可恢复），移除基线；
     - 双方都改：内容 hash 相同 → 只更新基线；不同 → 冲突（见下）；
     - 本地删除 + 远端修改 → 保留远端数据：重新下载远端文件到本地（本地删除让位于远端修改），更新基线并在状态提示；
     - 本地修改 + 远端删除 → 保留本地数据：作为新文件重新 `PUT`（`If-None-Match: *`），更新基线；
     - 双方都删除 → 清基线。
  5. 本地重命名：v1 一般表现为“旧路径删除 + 新路径新增”（远端 DELETE + PUT）；若旧路径仅本地删除且新路径内容 hash 相同，可优化为 `MOVE`（`Overwrite: F`，不支持 405/501 时降级 PUT 新路径 + DELETE 旧路径）。
- 冲突（双方都修改且内容不同）：
  - 把远端版本下载为本地冲突副本 `<原名> (conflict YYYY-MM-DD HHMM).md`（同目录），本地原名文件保持不动；
  - 原名文件用 `PUT` + `If-Match` 原 etag 覆盖远端为本地版本；冲突副本作为新文件 `PUT`（`If-None-Match: *`）推送到远端；
  - 成功后基线按两个路径更新；最终本地与远端都保留两个版本，不丢任何一方。
- 条件请求冲突（412，例如列表后远端又被改）：重新拉取该文件对比 hash；一致则只更新基线，否则按冲突规则生成副本。
- 认证与错误：
  - 401/403：账号标记 `needsReauth`，停止该账号同步并保留本地文件；重新输入正确凭证后继续（基线未更新，自然恢复）；
  - 网络失败/超时/429/5xx：基线不动，下轮重试；`AbortAllHttp` 可中断；
  - 其他 4xx：记录该路径状态与消息，跳过该文件继续其他文件/账号，不阻塞其他账号。
- 多账号与显示：每个绑定账号的本地 vault 文件即笔记；面板笔记列表显示来源标签：未绑定账号显示 `Local`，绑定账号显示 `WebDAV · 账号`（沿用 `平台 · 账号` 风格）。搜索/排序/预览均基于本地文件，打开面板不依赖网络。

### 6.4 UI 设置

- `Settings` 中新增/扩展账号与同步区域（建议把 `Calendar settings` 演进为 `Accounts & sync` 或并列增加 `Notes & sync` 卡片；实施时确定布局）：
  - **Notes folder**：显示当前 vault 路径（默认 `Documents\WinKlok Notes`），Change folder / Open folder；说明本地编辑器可直接打开编辑。
  - **WebDAV** 卡片：Server URL（可复用 `E_CS_URL` 或新增槽位）、Username、Password（应用专用密码）、Remote folder（默认 `/TrayNest/Notes`）、Local folder（默认当前 vault 或账号子目录，可选已有文件夹）、Save credentials / Connect；账号列表逐项显示 `user · host`、绑定本地路径与同步状态，Disconnect、Sync now；状态消息按账号隔离。
  - 笔记列表每项/头部显示来源标签（Local / WebDAV · 账号）；导出 `.md`、复制正文、Markdown+LaTeX 预览、搜索、缩放保持现有行为，另可提供“打开所在文件夹”。
  - 帮助文字说明支持的文件型 WebDAV 服务器与“仅支持 CalDAV 的服务器不能同步笔记”。

## 7. 任务域：CalDAV VTODO（D3）

### 7.1 复用与拆分

- 复用现有 CalDAV 账号（`caldav_auth.dat` 的 `server|email|密码|connected|home`）与 discovery（`current-user-principal` → `calendar-home-set`）。
- 需要把 `calendar_caldav.cpp` 里的通用能力抽成共享模块（建议 `src/caldav_common.*` 或 core 内 `CalDavAuth/CalDavHttp/CalDavDiscovery`，保持前缀）：认证头、手动重定向、`PROPFIND` 解析、错误分类、中断检查、账号/ops 存储。
- 任务列表识别：遍历 `calendar-home-set` 下 collections，解析 `supported-calendar-component-set`，包含 `VTODO` 的作为任务列表（同时包含 VEVENT 的集合两者都可使用）；持久化“启用的任务列表”与所属账号。

### 7.2 字段映射

| 本地 Todo | VTODO 属性 | 说明 |
| --- | --- | --- |
| `uid` | `UID` | 本地首次发布时生成（随机 hex/`wink-...`），后续不变；本地任务无 UID |
| `text` | `SUMMARY` | 完整保存，不截断；UI 显示溢出用省略/换行 |
| `description` | `DESCRIPTION` | v1 只读保留，可由其他客户端写入 |
| `done` | `STATUS` + `COMPLETED` | 完成：`STATUS:COMPLETED` + `COMPLETED:<utc>`（+ `PERCENT-COMPLETE:100` 便于兼容）；未完成：`STATUS:NEEDS-ACTION`，移除 `COMPLETED` |
| `created` | `CREATED` | UTC |
| `completedAt` | `COMPLETED` | 完成时间（UTC ms） |
| `updated` | `LAST-MODIFIED` | UTC |
| `due` | `DUE` | 可空；解析 date/date-time（用户时区语义见限制） |
| 本地元数据 | `X-WINKLOK-*` 可选 | 非必需；映射主要靠本地记录 + UID |

- VTODO 资源使用独立 VCALENDAR（`PRODID`/`VERSION:2.0` + 单个 VTODO）；不支持/不写 `RRULE`/`VALARM`/`PRIORITY`/`CATEGORIES`（保留为后续）。
- 警告：因为整资源 `PUT`，远端由其他客户端写入的不支持属性会在 TrayNest 编辑后被丢弃（与现有日历 CalDAV 行为一致）；后续可做“读回合并未知属性”。

### 7.3 同步算法

- **Pull**：对启用任务列表 `PROPFIND Depth:1`（`getetag`）识别资源，变化项下载或 `REPORT calendar-query` 请求 VTODO（`getetag` + `calendar-data`），解析为 `Todo`；比对 etag/UID：
  - 新模式解析单个 VCALENDAR 内多个 VTODO 时按 UID 拆分；
  - 远端删除（资源消失）且本地无待推送 → 删除本地缓存；
  - 待推送本地项不被覆盖。
- **Push**：
  - 新任务 `PUT <list>/<uid>.ics`，`If-None-Match: *`；
  - 更新 `PUT`，`If-Match: <etag>`；
  - 删除 `DELETE`，`If-Match: <etag>`，404/410 视为完成；
  - 完成/取消完成是更新操作；`lists` 可见性只影响本地显示，不影响同步（可选仅同步启用列表）。
- 冲突 412：采纳远端版本，原本地修改保存为新的本地任务副本 `text + " (conflict YYYY-MM-DD HHMM)"` 并入队推送。
- 账号 401/403：标记账号重连（与现有 CalDAV 逻辑一致，共用账号状态）。

### 7.4 UI

- 任务页筛选（All/Active/Done）保留；每条任务显示来源标签（Local / CalDAV · 账号 · 列表）；
- 任务编辑文字/完成/删除沿用现有交互；`due` 若远端有值，在条目上展示到期时间（本地编辑 due 可在后续补齐，用于任务提醒）；
- `Accounts & sync` 设置中显示 CalDAV 账号的任务列表发现结果，可逐列表勾选显示/隐藏；无需重复输入 CalDAV 凭证。

## 8. 通知中心桥（D4）

### 8.1 现有能力保留与增强

- 保留 `ui::wpn`（`wpndatabase.db` 临时副本只读查询、忽略列表 `nfHidden`、`NotifWindow` 展示/分组/清空/打开应用）与 `ui::dnd`（QuietHours COM）。
- 增强项（不改变数据来源和只读原则）：
  - 铃铛/任务栏行为继续遵循 `showBell`/`bellSide`/`notifMode`；
  - 通知读取失败的回退入口保留；
  - 可选：为提醒设置增加“免打扰时静默”联动（见 8.3）。

### 8.2 主动 Toast 发送

- Windows 实现：通过 WinRT `Windows.UI.Notifications.ToastNotificationManager` + `ToastNotification`（XML：标题/正文/可选参数）发送系统 Toast，消息进入 Windows 通知中心（Action Center）。
- 应用身份（AUMID）：非打包 Win32 应用发 Toast 需要一个携带 `System.AppUserModel.ID` 的当前用户开始菜单快捷方式（如 `%APPDATA%\Microsoft\Windows\Start Menu\Programs\TrayNest.lnk`）。由 Windows 适配层负责注册/检查；AUMID 形如 `TrayNest.Windhawk`。
- 点击激活：
  - M6 先做“可显示 + 进通知中心”的最小闭环（无激活或仅带 `launch` 参数）；
  - 点击回落到面板/对应事件需要 COM `INotificationActivationCallback` 激活器或协议处理器（通常需要一个独立小 exe）。按 D2 暂不拆独立进程，所以点击激活列为 spike：验证可行再决定是否加轻量伴侣 exe/协议 stub；不阻塞提醒显示。
- 平台接口：`IToast::Show(title, body, launchArg)`；失败写日志并回退（不影响已有计时器/闹钟 `AlertWindow`）。

### 8.3 提醒调度（`Reminder`）

- 提醒计算与存储放在 core/win 桥（便携逻辑在 core，本地调度线程/定时器由平台提供）：
  - **日程提醒**：使用现有 `cal::QueryOccurrences`（或未来 core 日历快照）扫描已显示日历未来窗口（建议未来 24–48h），对非全天事件在 `start - leadMin` 触发；全天事件默认当天 09:00（可关闭/调整）；重复事件按 occurrence 起点去重；事件修改/删除/取消后重排/移除 pending 提醒。
  - **任务提醒**：VTODO 带 `DUE` 且未完成时在到期时刻（或提前量）提醒；date-only 到期默认 09:00 本地时间；本地任务无 due 暂不提醒。
  - **同步故障**：账号 `needsReauth`/连续失败达到阈值时发一次 Toast（同一账号同一错误在恢复前不重复刷屏；成功后清零）。
- 去重与防重启重复：`reminders.dat` 存 `dedupKey = sourceType|provider|acct|objectId|occurrenceStart|fireAt`；已触发记录保留一段时间并清理过期项。
- 与 DND 的关系：若 `ui::dnd::Get` 为开启状态，跳过本次 Toast（避免在专注时打扰；Windows 自身 Focus Assist 也会抑制）；提醒是否延迟到 DND 结束由用户设置（v1 默认不延迟，只记录日志）。
- 提供设置项（计划新 Windhawk 键，最终以实现为准）：
  - `toastEvents`（0/1）、`toastLeadMin`（默认 10）、`toastAllDay`（默认开，09:00）、`toastTasks`、`toastSync`；
  - 新键在 [../architecture/persistence.md](../architecture/persistence.md) 实施时同步补充。

### 8.4 与通知列表的关系

- 主动 Toast 进入 Windows 通知中心后，可通过现有 `wpndatabase.db` 读取回显在 TrayNest 通知面板（取决于系统数据库是否收录该 AUMID 的 toast）；这属于自然结果，不作为强依赖。
- TrayNest 自身提醒状态（pending/fired）与 `wpn` 读取的 Windows 通知是两套数据：`Reminder` 负责“发不发”，`wpn` 负责“读系统通知”，互不覆盖。

## 9. 线程、生命周期与兼容约束

- 启动顺序（目标）：core 初始化（加载 accounts/store/outbox → 执行必要迁移）→ 启动同步调度线程 → UI 线程创建窗口并读取快照。卸载：core `Stop`（置停止标志、AbortAllHttp、唤醒调度线程）→ join 同步线程与 job 线程 → 通知桥停止 → UI 清理（沿用现有卸载时序约束，全部无超时 join）。
- 现有 Windhawk 约束继续有效：单文件合并 + 多 TU 独立编译；新增 core 文件加入 `tools/amalgamate.py`；`WinKlok.wh.cpp` 由脚本生成，不直接编辑。
- 新键/新文件不改变已有键含义；`calMode` 等废弃键继续保持不再使用。
- 迁移期内 `cal::` API 保持不变，`PanelWindow` 日历代码先不动；笔记页从 `PanelWindow` 内部的 `notes` 向量与 Windhawk 键值改为读写本地 Markdown Vault（原子文件写 + 扫描检测外部修改），任务页从 `todos` 向量与键值切换到域 API（M2/M4 逐步完成）。

## 10. 待验证 spike（实施前/实施中先做小验证）

1. **Windhawk 注入进程内发 WinRT Toast**：`ToastNotificationManager` 在 Explorer 注入 DLL 中是否可用、AUMID 快捷方式注册方式、是否需要激活器 exe；产出验证记录后再定 M6 实现细节。
2. **WebDAV 服务器兼容性矩阵**：Nextcloud（Basic/app password、ETag、MOVE、递归 PROPFIND）、坚果云（应用密码、ETag/MOVE 支持度）、Synology/通用 WebDAV；确认 Digest 认证与自签证书是否需要纳入。
3. **CalDAV VTODO**：Nextcloud Tasks、Radicale、Apple Reminders 的 VTODO collection 发现、If-Match 支持度、`calendar-query` 返回格式与多 VTODO 资源拆分。
4. **提醒与重复事件**：跨时区/DST、全天边界、override/exception 的提醒触发与去重；长时间睡眠/关机后 missed 提醒处理策略（不补发大量过期提醒）。
5. **数据迁移**：旧笔记导出为 `.md`（文件名清理/冲突、`migratedNotesV2`）与 `todos.dat` 迁移幂等、旧键回滚路径；迁移后旧键不再被写；Documents 目录被 OneDrive 重定向时的默认 vault 路径。
6. **单文件合并**：core 新文件命名冲突检查；确认 core 文件在多 TU 独立编译时不依赖 Windows 头。
7. **本地 Vault 与外部编辑器**：Obsidian/VS Code/Typora 读写同一文件夹时的行为——UTF-8 编码、CRLF/LF、front-matter 保留、编辑器临时文件、文件被占用/锁定时的原子写回与重试、mtime+size 检测外部修改的盲区（同尺寸同时间修改需内容 hash 兜底）。

## 11. 与现有文档的关系

- 当前实现： [../status/current-state.md](../status/current-state.md)、[../features/calendar.md](../features/calendar.md)、[../architecture/persistence.md](../architecture/persistence.md)
- 阶段与验收： [milestones.md](milestones.md)
- 旧路线图中的 P0 联调/测试基线仍然有效；与本文冲突处以本文和 milestones 为准。
