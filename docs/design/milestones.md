# TrayNest v2 阶段计划与验收清单

> **远期愿景，不按 M 里程碑执行。** 本文件中的 M1–M7 是为大总纲配套的长远拆分，步子过大，当前不按此排期；实际推进只做经过用户确认的小切片，每步单独立项、单独验收。配套总纲见 [architecture-v2.md](architecture-v2.md)。

配套总纲：[architecture-v2.md](architecture-v2.md)。以下内容仅作远期参考：每个里程碑独立可交付、可回滚；当前一个里程碑验收通过后再进入下一个。每步完成都必须保留现有功能并通过构建验证。

## 通用完成标准（每个里程碑都要满足）

- `python tools/amalgamate.py` 重新生成且 `python tools/amalgamate.py --check` 通过。
- 所有 `src/*.cpp`（含新文件）独立编译成对象并链接成 DLL 成功；`WinKlok.wh.cpp` 单文件语法检查通过（命令见 [../development/building.md](../development/building.md)）。
- 不破坏已有功能：日历现有 Local/Google/CalDAV/Outlook 行为、任务栏注入、通知面板、笔记/任务/秒表/计时器/闹钟/设置均回归检查。
- 新代码写进 `src/`，不直接编辑 `WinKlok.wh.cpp`；新增文件加入 `tools/amalgamate.py` 并遵守 [../development/conventions.md](../development/conventions.md) 的命名/跨 TU 约定。
- 涉及存储格式/键/文件的改动，同步更新 [../architecture/persistence.md](../architecture/persistence.md) 与相关功能文档。
- 有纯逻辑新增（解析/序列化/映射/队列）时补最小可复现验证手段（独立测试程序或脚本，后续可纳入仓库测试目录）。

---

## M0 设计定稿（本次）

**交付**

- [architecture-v2.md](architecture-v2.md)：目标架构、数据模型、存储迁移、同步策略、笔记/任务/通知设计、spike 清单。
- 本文件：里程碑与验收清单。
- `docs/README.md` 文档索引加入设计文档入口。

**验收**

- [ ] 用户确认总纲；后续范围变更先改设计文档再动代码。
- [ ] 未修改任何功能代码、未改动现有数据格式。

---

## M1 可移植核心骨架 + Windows 平台适配

**目标**：建立 `src/core/` 可移植层与平台边界，但不改变现有功能行为。

**范围**

- 新建 `src/core/`（不 include `windows.h` / `winklok.h` / `windhawk_api.h`）：
  - `wkcore.h`：公共类型（`Domain`、`ProviderInfo`、`SyncResult`、`Account`、`Container`、对象通用元数据、`revision`）；
  - `platform.h`：`IPlatform`（数据根路径、文件读/原子写/删除/改名、默认 Vault 所在用户文档目录查询、`ICrypto` 密封/解封、`IHttpClient` 支持 `AbortAll`、日志、Toast、提醒/UI 回调）；
  - `model.h`：Event/Note/Todo/Reminder 目标数据结构（Note 为基于本地 `.md` 路径的视图模型）；
  - `store.h/.cpp`：文件存储骨架（魔数、原子写、`.bak`、损坏保留），先支持空/默认 store；
  - `outbox.h/.cpp`：统一操作队列数据结构与序列化（`WKOUTBOX 1`），暂不接业务；
  - `provider.h`、`sync.h/.cpp`：Provider 接口与同步调度器骨架（可启动/停止/唤醒、退避、中断）。
- Windows 适配 `src/win_platform.cpp`（或 `core_win.cpp`）：实现平台接口，复用现有 `cal::` 的 HTTP/加密封装/`DataDir()`/`WriteFileAtomic` 或抽取等价实现；不修改现有行为。
- 新文件加入 `tools/amalgamate.py` 的 `HEADERS` / `SOURCES`。
- 构建验证脚本化：把 building.md 的手工编译/链接/检查步骤固化为 `tools/build.ps1`（或等价脚本），并在其中加入“core 文件不得引用 windows.h/winklok.h/windhawk_api.h”的检查（简单文本扫描即可）。

**验收**

- [ ] core 文件用 `clang++ -fsyntax-only` 单独（不带 Windows include 路径）可通过，或至少确认无 Windows 依赖头；平台适配层仅在 `src/win_platform.cpp`。
- [ ] `amalgamate.py --check`、多 TU 编译链接、单文件语法检查全部通过。
- [ ] 程序启动/卸载、现有面板与同步功能与 M0 完全一致（无用户可见变化）。
- [ ] core 符号全部有前缀/命名空间，未与既有 static/全局重名。

**明确不做**：不迁移日历代码、不接笔记/任务、不改 UI、不发 Toast。

---

## M2 本地 Markdown Vault 笔记（本地行为升级，暂不联网）

**目标**：笔记正文改为本地文件夹中的 `.md` 文件，让 Obsidian/VS Code/Typora 等本地编辑器可以直接读取改写；TrayNest 的笔记列表/编辑/预览直接读写这些文件，不再把正文存在 Windhawk 键值里（暂不接 WebDAV）。

**范围**

- Vault 管理（建议 `src/core/notes.h/.cpp` + Windows 桥/文件操作）：
  - 默认目录 `%USERPROFILE%\Documents\WinKlok Notes`（Documents 已知文件夹），首次使用自动创建；设置键 `notesDir` 可改到任意本地文件夹（已有 Markdown/Obsidian vault）；设置界面显示路径、Change folder、Open folder。
  - 递归扫描 `.md`：`path`（相对路径，`/` 分隔）作为身份，`title` = 文件名去 `.md`，`body` = 文件内容（UTF-8），`modified` = mtime；忽略以 `.` 开头的目录/文件与编辑器临时文件；非 `.md` 文件不读不删；不跟随符号链接/junction。
  - 文件操作：保存走 600ms 防抖后原子写回（同目录临时文件 + 替换，被占用/锁定则退避重试并提示，不丢编辑内容）；新建笔记 = 创建 `Untitled.md`（重名加序号）；改标题 = 重命名文件（非法字符/保留名清理）；删除 = 删除文件（保留现有两步确认）。
  - 外部修改检测：面板打开/定时器轻量扫描 vault（mtime+size，必要时内容 hash）刷新列表/预览/当前笔记；当前编辑器有未保存修改且外部也有改动时不静默覆盖，保留双方（生成 `标题 (conflict YYYY-MM-DD HHMM).md` 副本并提示）。
  - 非 UTF-8/无法解码文件不改写；超过 2 MiB 的文件提示并跳过自动保存；front-matter 原样作为正文保留。
- 首次启动迁移：旧 `noteIds`/`noteNext`/`note<id>` 每篇导出为 vault 下 `.md` 文件（标题清理 + 重名后缀），校验后写 `migratedNotesV2=1`，旧键保留可回退；不创建 `notes.dat` 正文库。
- `PanelWindow` 的笔记加载/自动保存/切换/搜索/排序/缩放/删除/导出 `.md`/Markdown+LaTeX 预览/HTML 粘贴改为读写本地文件后保持原交互（离编辑器/关闭面板的 Flush 语义保留）。
- 备份/恢复：Settings > General 的本地备份若原包含笔记，改为打包/恢复 vault 中 `.md` 文件（不含非 `.md` 与隐藏目录）并更新说明；导入/导出笔记逻辑相应调整。
- 更新 persistence/功能文档（新增 `notesDir`、文件索引/无 `notes.dat`、文件规则）。

**验收**

- [ ] 旧版已有笔记首次启动全部导出为 `.md` 且只迁移一次；用 Obsidian/记事本打开可读；旧键仍在，旧版回退仍能读到。
- [ ] TrayNest 新建/编辑/自动保存/改标题/删除后，外部编辑器立即能看到对应的新增/改名/删除；TrayNest 重启后数据保持。
- [ ] 外部编辑器修改/新增/删除/改名 `.md` 后，TrayNest 列表与预览刷新正确；外部改名表现为旧去新来（不丢内容）。
- [ ] 同时修改场景：TrayNest 编辑器有未保存内容时外部也改同一文件，不出现静默覆盖，双方内容都能找到。
- [ ] 隐藏目录（如 `.obsidian`）、非 `.md` 文件、符号链接/junction 不被读取、改写或删除。
- [ ] 搜索/排序/缩放/导出 `.md`/Markdown+LaTeX 预览/HTML 粘贴回归通过。
- [ ] 构建/合并检查通过，无同步网络依赖（M3 才接入）。

**spike 说明**：实现前按总纲 spike 7 验证一次 Obsidian/VS Code 同文件夹读写、编码/换行/临时文件/占用锁定行为，结论记入实现说明。

---

## M3 WebDAV 笔记双向同步

**目标**：把本地 Markdown Vault 与 WebDAV 远端目录双向同步；本地编辑器与 TrayNest 的改动都能合并，冲突不丢数据。

**范围**

- `webdav_auth.dat`（`WKWEBDAV 1`）：保存 base URL、用户名、密封密码、远端目录 `notesRoot`、绑定的本地文件夹 `localRoot`、connected 状态；账号 id `baseUrl|username`。
- `WebDavProvider`：递归 `PROPFIND Depth:1`（逐目录）、`GET`、`PUT`、`DELETE`、`MOVE`、`MKCOL`、Basic over HTTPS、手动跟随重定向、401/403 认证失败分类；超时/中断走 `IHttpClient::AbortAll`。
- 双向文件同步（按总纲 6.3）：
  - `notes_sync.dat`（`WKNOTESSYNC 1`）记录每个相对路径的 `remoteEtag`/`baseHash`/`lastSync`；不存笔记正文；仅操作成功后更新基线，失败下轮自然重试。
  - 本地变更 push（新建 `If-None-Match: *`，修改 `If-Match`，删除 `DELETE`；本地重命名表现为 DELETE+PUT，可选优化为 `MOVE`）；远端变更 pull（`GET` 原子写入本地，远端删除把本地文件移入 `<vault>/.winklok-trash/<时间戳>/`）。
  - 双方修改冲突：远端版本保存为本地 `原名 (conflict YYYY-MM-DD HHMM).md`，原名本地版本用 `If-Match` 覆盖远端并把冲突副本推送为新文件——两边都保留两份；412 时重新拉取比对后同样处理。
  - 本地删除 + 远端修改 → 重新下载远端文件；本地修改 + 远端删除 → 重新作为新文件推送；双方删除 → 清基线。
  - 认证失败 401/403 → 标记 `needsReauth` 停止该账号，本地文件仍可编辑；瞬时错误/429/5xx 退避重试；其他 4xx 记录并跳过该文件。
- 多账号与绑定：一个本地文件夹同一时间只绑定一个 WebDAV 账号；Disconnect 只解除绑定并清除凭证/基线，不删本地与远端 `.md` 文件；面板笔记列表显示来源标签（Local / WebDAV · 账号）。
- 设置 UI：Notes folder 路径管理；WebDAV 账号卡片（URL/用户名/密码/远端目录/本地文件夹、Save credentials/Connect、账号列表、Disconnect、Sync now、状态消息）；帮助文字注明需要文件型 WebDAV、仅 CalDAV 的服务器不可用。
- 接入统一调度器：定时/唤醒/网络恢复后重试；UI 通过 revision 刷新，不阻塞面板打开。

**验收**

- [ ] 至少一个真实 WebDAV 服务器（Nextcloud 或坚果云/Synology 之一）完成：连接测试 → 本地文件夹（含本地编辑器新建/修改 `.md`）→ 远端出现/更新对应文件 → 远端新建/编辑 `.md` → 本地出现/更新文件 → 本地/远端改文件名 → 本地/远端删除同步（远端删除→本地进 `.winklok-trash/`；本地删除→远端删除）。
- [ ] 本地编辑器修改后立刻断网：本地文件保留，恢复网络后自动推送成功；服务器关闭/超时/5xx 不丢基线、不阻塞其他账号。
- [ ] 密码错误/权限不足：账号标记需要重连，本地笔记仍可读写；重新输入正确密码后恢复同步。
- [ ] 双端同时修改同一文件：不出现单方静默覆盖，本地与远端均保留两个版本（原路径 + conflict 副本）。
- [ ] 远端删除本地已修改文件、或本地删除远端已修改文件时，两处数据都不丢（按总纲 6.3 规则）。
- [ ] 切换/重启/禁用启用模组后账号、绑定、基线状态保持；卸载时同步线程可立即中断并 join，无残留。
- [ ] 未绑定 WebDAV 的纯本地笔记读写、搜索、预览、导出回归通过；未绑定账号的 vault 不受影响。

**spike 前置**：先确认目标服务器（Nextcloud/坚果云）的 ETag、MOVE、If-Match、递归 PROPFIND 行为符合预期，记录在实现说明中。

---

## M4 任务域化（本地行为不变）

**目标**：把任务从 `todos` 键值搬进域模型/新存储，现有任务 UI 不变（暂不联网）。

**范围**

- 任务域 API + `todos.dat`（`WKTODO 1`）：字段 `localId/text/description/done/created/completedAt/updated/due/listId/uid/etag/provider/acct/rev`。
- 首次启动迁移：`todos`/`todoNext` → `todos.dat`，成功后写 `migratedTodosV2=1`，旧键保留；与笔记的 `migratedNotesV2` 独立（见总纲 4.2）。
- `PanelWindow` 的 `LoadTodos`/`SaveTodos`/筛选/新增/编辑/完成/删除/清理已完成改为域 API；上限与过滤行为不变（上限可在实现时明确是否放宽并更新文档）。
- 更新 persistence 文档。

**验收**

- [ ] 旧任务全部迁移一次；重启数据保持；旧键保留可回退。
- [ ] 任务页所有交互（All/Active/Done、编辑、完成、两步删除、清空已完成）与迁移前一致。
- [ ] 构建/合并检查通过；同步尚未接入。

---

## M5 CalDAV VTODO 任务同步

**目标**：复用 CalDAV 账号同步 VTODO 任务列表。

**范围**

- 抽取共享 CalDAV 能力（认证头、重定向、`PROPFIND` XML 解析、错误分类、中断、账号存储），`calendar_caldav.cpp` 改为调用共享实现，日历行为不变。
- 任务列表发现：`calendar-home-set` 下 `supported-calendar-component-set` 含 `VTODO` 的 collection；设置里勾选启用/隐藏，持久化列表选择。
- VTODO 解析/写出（复用现有 ICS 日期/文本解析与 JSON 能力）：字段映射见总纲 7.2；多 VTODO 资源按 UID 拆分；只解析需要的属性。
- 同步：先 push 后 pull；`PUT`（条件头）、`DELETE`、完成状态更新、冲突副本；401/403 与日历共用账号需重连状态；瞬时错误保留队列。
- UI：任务条目显示来源 `平台 · 账号 · 列表`；CalDAV 设置中显示任务列表发现结果；不要求重复输入 CalDAV 凭证。

**验收**

- [ ] 在支持 VTODO 的服务器（Nextcloud Tasks / Radicale / Apple Reminders 至少其一）完成：发现任务列表 → 拉取为任务 → 新建任务推送到远端 → 完成/取消完成同步 → 编辑文字同步 → 删除同步。
- [ ] 远端其他客户端修改/删除任务后拉取正确更新；本地有待推送修改时不被覆盖。
- [ ] 412 冲突产生本地冲突副本且远端不变；401/403 标记账号重连且不丢本地任务。
- [ ] 现有日历 CalDAV 拉取/推送/多账号回归通过（共享抽取未引入行为变化）。
- [ ] 网络中断/服务器 5xx/重启/卸载 join 行为符合通用标准。

**spike 前置**：验证目标服务器的 VTODO collection 发现与 If-Match 支持；记录不兼容服务器作为已知限制。

---

## M6 通知中心桥：系统 Toast 与提醒调度

**目标**：把日程/任务/同步状态变为系统 Toast 提醒，同时保留现有通知读取/DND 能力。

**范围**

- **spike 先行**（产出 `docs/design/toast-spike.md`）：在 Windhawk 注入进程中验证 WinRT `ToastNotificationManager` 可用性、AUMID 注册（开始菜单快捷方式）方式、点击激活是否需要独立激活器；据此确定最终实现与是否需要轻量伴侣组件。
- Toast 平台能力：Windows 适配实现 `IToast::Show` + AUMID 注册/检查；发送失败记录日志并回退，不抛出到 UI 线程。
- `Reminder` 调度：`reminders.dat`（`WKREM 1`）持久化 pending/fired/去重/贪睡；核心调度可按时间触发；启动/睡眠恢复/修改数据后重算。
  - 日程提醒：扫描已显示日历非全天事件（默认提前 10 分钟，可配置 0/5/10/15/30）；全天事件默认当天 09:00（可关闭）；重复/override/例外按 occurrence 去重；事件移动/删除同步更新提醒。
  - 任务提醒：有 `DUE` 且未完成的任务到期提醒；date-only 默认 09:00；本地无 due 任务不提醒。
  - 同步故障：账号认证失败/连续失败阈值触发一次 Toast，不重复刷屏。
- 设置：`toastEvents`、`toastLeadMin`、`toastAllDay`、`toastTasks`、`toastSync` 开关；更新 persistence 文档键表。
- 与 DND：`ui::dnd::Get` 开启时跳过快照（记录日志）；不修改 DND 状态本身。
- 现有通知读取/展示/DND 相关路径回归；确保 TrayNest 自己发出的 Toast 不会导致通知列表/铃铛异常（通过 `wpn` 读取自然回显时正常显示）。

**验收**

- [ ] spike 文档记录结论：Toast 可显示并进入 Windows 通知中心（或记录受阻原因及替代方案）。
- [ ] 非全天事件到提前量触发一次提醒；重复事件每个 occurrence 各一次；事件改期后原提醒取消、新提醒触发；事件删除后不再提醒。
- [ ] 全天事件/任务到期/同步失败提醒按设置触发或关闭；DND 开启时不弹。
- [ ] 重启/睡眠唤醒后不重复提醒、不补发过期提醒、不批量刷屏。
- [ ] 点击回调行为按 spike 结论实现或明确为“无点击动作”的已知限制。
- [ ] 现有通知面板/铃铛/DND/计时器与闹钟弹窗回归通过；卸载时提醒线程可中断并 join。

---

## M7 日历收敛与跨平台验证（后续，不阻塞 M0–M6）

**目标**：把现有日历 provider 真正并入统一核心接口与 outbox，验证跨平台内核边界。

**范围（候选）**

- 纯逻辑迁移到 core：ICS/VTODO 解析写出、重复 occurrence 展开、JSON、Store 序列化、时间/时区工具；Windows 层留壳。
- 日历 provider（Google/CalDAV/Outlook）适配统一 `Provider` 接口与统一 outbox（替换各自 `*_ops.dat` 或提供迁移导入）；统一多账号/状态视图。
- 删除 `cal::` 与旧 `*_ops.dat` 的重复实现（先做兼容读取迁移，再清理）。
- 可选：core 独立静态库构建 + 独立编译测试目标；评估把 `IHttpClient`/存储层抽象为可移植实现（如 libcurl/跨平台 crypto）以运行在非 Windows 平台。
- 可选：若 M6 确认需要轻量 Toast 激活器 exe，纳入独立小工具构建与安装流程。

**验收**

- [ ] 现有三类云日历全量回归通过；旧数据/队列平滑迁移。
- [ ] core 可脱离 Win32/Windhawk 编译并运行最小自检（解析/队列/存储）。
- [ ] 文档记录剩余平台差异与后续跨平台前端入口。

---

## 建议的执行顺序与检查点

1. 先完成 M1 并请用户确认内核接口/文件组织；期间不改变任何现有行为。
2. M2 → M3 一次只动笔记域；M3 真实 WebDAV 验证通过后再动 M5 任务同步。
3. M4 可在 M2/M3 之间并行做本地迁移，但同一时间只保持一个数据迁移开关在改动。
4. M6 的 spike 可与 M4/M5 并行准备（只写验证代码/记录，不先改正式通知路径）。
5. 每个里程碑结束时汇报：改动摘要、构建结果、验收逐项结果、遗留风险与下一步。
