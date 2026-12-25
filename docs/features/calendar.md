# 日历子系统现状

## 1. 模型

`namespace cal` 公共模型在 `src/calendar.h`：

- `Event`：`id`、`cal`（所属日历 id）、`uid`、`rid`（重复事件 override 的原起点）、`title/desc/loc`、`tz`（`""` UTC、`"*"` 本机时区、或 IANA 名称）、`allDay`、`s/e`（定时为 UTC ms，全天为天序号）、`color`、`rrule`、`ex/rd`（排除/额外日期）、`etag`、`readOnly`、`edited`。
- `Calendar`：`id`、`name`、`color`、`visible`、`imported`、`srcKind/srcUrl/lastImport`；`acct`（账号/显示归属）、`gid`（远端日历 id 或 CalDAV href）、`role`（`owner`/`reader` 等）、`primary`、`repeatDefault`；内存字段 `provider`（聚合时标注来源）。
- `Store`：`cals`、`evs`、`nextId`、`lastCal`。
- `OccView`：查询结果投影，额外带 `provider`、`acct`、`calName`、颜色、只读/重复标志、`d0/d1` 等。
- `EventEdit`：新增/编辑表单，带 `provider`、`calId`、`evId`、重复/仅此次、`occOrig` 等。
- `AccountInfo`：`id`、`email`、`detail`（CalDAV 服务器 URL）。

来源常量：`kModeLocal = 0`、`kModeGoogle = 1`、`kModeCaldav = 2`、`kModeOutlook = 3`。

## 2. 多来源同时显示

- `g_providerMask`（Windhawk 键 `calProviders`，默认 `0x0F`）位图控制显示哪些来源。`ProviderShown(provider)`、`SetProviderShown(provider, on)`、`ProviderMask()` 为公共接口；Settings > Calendar settings 顶部 “Calendar sources” 四个 Chip 对应 Local/Google/CalDAV/Outlook。
- 四份独立 store：`g_local`、`g_google`、`g_caldav`、`g_outlook`；`ListCalendars()`、`WritableCalendars()`、`QueryOccurrences()` 会遍历**已显示**来源并合并结果。
  - `ListCalendars()` 返回副本并填 `provider`；
  - `QueryOccurrences()` 填 `OccView.provider` 与 `acct`；
  - `WritableCalendars()` 只返回可写日历（本地非 imported；云端 `!ReadOnly() && !gid.empty()`）。
- 事件 CRUD 按 `provider` / `EventEdit.provider` / `OccView.provider` 路由到对应 store 与服务商 API；`GetEvent(..., provider)`、`DeleteEventById(..., provider)` 带 provider 参数。
- 设置页：
  - 合并日历列表，每行右侧标签显示 `平台 · 账号/服务器 · 状态`（过长截断）；
  - 本地日历才提供新建/重命名/导出/刷新/删除/清空/默认重复设置；
  - 云端日历仅显示显示开关和颜色/详情；Google 拥有者可删除/清空，CalDAV/Outlook 仅本地保存颜色；
  - 新增本地日历会自动打开展示 Local 来源；连接云账号会自动打开展示对应来源并触发同步。
- 事件页：
  - 月视图悬停卡片显示平台标签；
  - 当天事件列表显示 `时间 · 日历名 · 平台 · 账号`；
  - 新建/编辑事件的日历行显示 `日历名 · 平台 · 账号`，可在所有可写日历中选择；
  - `EvLocal()` 取决于当前事件的 `evProvider`，只有本地事件显示完整的重复规则编辑。

## 3. 各服务商现状

### Local

- `local.dat`（`WKCAL`）保存本地 store；默认日历 `default`（TrayNest (default)）受保护。
- 支持新建/重命名/删除/清空日历、颜色、可见性、默认年重复；导入 `.zip`（Google Takeout）/`.ics`/https iCalendar 链接（一次性下载 + 手动 Refresh），导出 `.ics`。
- 重复事件完整支持：RRULE、按次例外 `ex`、被修改的 occurrence 作为 override `rid`，以及 “This event / All events” 编辑语义。
- 备份/恢复本地日历；不包含云数据。

### Google Calendar（`calendar_google.cpp`）

- 认证：用户自备 Google Cloud OAuth Desktop 客户端（Client ID + Client Secret），OAuth 2.0 + PKCE + 本机回环回调；scope 为完整 `https://www.googleapis.com/auth/calendar`。
- 多账号：`std::vector<Account>`，按 primary calendar id（即邮箱）识别；支持 Add account / 逐账号 Disconnect；刷新令牌加密保存。
- 同步：
  - 日历列表 `calendarList` 拉取（名称、颜色、accessRole、primary、visible）；
  - 事件窗口：以本地日为单位的 `g_winLo/g_winHi`（初始 today-200 ~ today+400，可随请求窗口扩展，上限 3650 天），`/events?singleEvents=true` 展开重复；
  - 推送队列 `google_ops.dat`：`i` 新建、`u` 更新、`d` 删除、`c` 颜色、`x` 删除日历、`k` 清空日历；新建使用客户端生成的事件 id（Google API 接受），操作具有幂等处理（409 视为已存在，404/410 删除视为完成）；
  - 通过 `If-Match`/etag **没有** 实现乐观锁；拉取时若有待推送 op 会保留本地事件，不被远端覆盖。
- 限制/注意：
  - 应用保持 Testing 状态时 Google 可能每 7 天要求重新授权；
  - OAuth 回环监听依赖 `ws2_32.dll` 动态加载；
  - 云端重复事件的编辑遵循 Google 模式：隐藏逐次编辑，重复字段编辑被禁用（保持原有 Google 语义）；
  - 删除日历/清空需拥有者角色，primary 日历只能清空不能删除。

### CalDAV（`calendar_caldav.cpp`）

- 通用 CalDAV，多账号。适用 iCloud（默认服务器 `https://caldav.icloud.com/`）、Nextcloud/ownCloud、Fastmail、mailbox.org、Posteo、Yandex、Zoho、Synology、Radicale、Baïkal、SOGo、Zimbra 等。
- 认证：HTTP Basic（用户名/Apple ID + 密码/应用专用密码），仅限 `https://`；每个账号独立保存 server/email/加密密码；`caldav_auth.dat` 为 `WKCALDAV 2` 格式（含草稿 `DRAFT_*` 与多 `ACC` 行）；兼容读取旧单账号格式。
- 多账号模型：
  - 草稿区 `g_caldavDraft`：设置页填写服务器 URL、用户名、密码；点 Save credentials 只保存草稿，点 Connect account 用草稿做发现并添加/更新账号；
  - 账号 `CaldavAccount { server, email, password, connected, home }`，账号 id 为 `server|email`；`ListAccounts()` 返回全部账号（含需重连的），Disconnect 传账号 id；
  - 日历 id 为 `server|email|href`；每账号的日历/事件/ops 通过该前缀隔离；`Calendar.acct` 显示为 `email · host`；
  - 旧版 v1 单账号 auth 文件可迁移为一个账号。
- 发现与同步：
  - 发现：对服务器 URL 或 `/.well-known/caldav` 做 `PROPFIND Depth:0` 找 `current-user-principal`，再 PROPFIND principal 找 `calendar-home-set`；手动跟随 301/302/303/307/308（`Http` 会返回 `Location`）；
  - 日历列表：`PROPFIND Depth:1` 解析 `resourcetype(calendar)`、`displayname`、`calendar-color`、`current-user-privilege-set`、`supported-calendar-component-set`（需包含 VEVENT）；
  - 拉取：对可见日历 `REPORT calendar-query`（time-range 覆盖窗口，Depth:1）取 `getetag` + `calendar-data`，经 `ParseIcs` 解析为 `Event`；保留有待推送 op 的本地事件；
  - 推送：`PUT` 整段 `.ics`（`WriteIcs`）或 `DELETE`（URL 来自事件 id；event id 对新事件为 `calendar-url/winklok-<hex>.ics`，对拉取事件为 href 绝对 URL）；ops 队列 `caldav_ops.dat`；
  - 401/403 会把对应账号标记 `connected=false` 并清空 home，需重新输入密码连接；5xx/429/0 保持队列重试；
  - 同步范围 `g_caldavWinLo/Hi` 为所有 CalDAV 账号共享（初始 today-200 ~ today+400，按请求扩展，上限 3650 天）。
- 限制：
  - 云端日历颜色仅本地保存（`CaldavSetCalColor` 空实现）；不支持重命名/删除远端日历；
  - `DELETE` 订阅地址以事件 id 去除 `#fragment` 后得到；同一资源含多个 VEVENT 时后续 id 带 `#k`，删除/更新可能作用到整个资源（iCalendar 多组件资源的边缘情况）；
  - 仅 Basic auth/app password，没有 CalDAV OAuth；
  - `PUT` 不带 `If-Match`，会覆盖远端并发修改；
  - 依赖 XML 标签局部名解析（前缀无关），对极端命名空间/非标准服务器可能需要调试；
  - 旧单账号数据的日历 id 格式已变化（新增 server 前缀），升级时旧缓存可能需要重新同步。

### Outlook Calendar（`calendar_outlook.cpp`）

- 认证：用户自备 Microsoft Entra 应用（public client），OAuth 2.0 Authorization Code + PKCE + 本机回环监听（redirect 带到端口）；scope `offline_access Calendars.ReadWrite User.Read`；不需要 client secret；需在 Entra 开启 *Allow public client flows*，注册 `http://localhost` 为 Mobile & desktop redirect URI，并授予 Graph 委派权限 `Calendars.ReadWrite`、`User.Read`。
- 多账号：`std::vector<Account>`（email 来自 Graph `/me` 的 mail 或 userPrincipalName）；刷新令牌加密保存；Client ID 变更会把现有账号标记 `needsReauth`；多账号各自同步。
- API：
  - 列出日历：`GET /me/calendars?$select=id,name,color,hexColor,canEdit,canShare,isDefaultCalendar&$top=100`，分页 `@odata.nextLink`；
  - 拉取：`GET /me/calendars/{id}/calendarView?startDateTime=...&endDateTime=...&$select=...,&$top=200`，带 `Prefer: outlook.timezone="UTC", outlook.body-content-type="text"`，分页；跳过 `isCancelled`；跳过 `type == "seriesMaster"`（`calendarView` 已展开 occurrence）；
  - 推送：`POST /me/calendars/{gid}/events`、`PATCH /me/events/{id}`、`DELETE /me/events/{id}`，JSON 由 `OutlookEventJson` 生成；新建成功后用 Graph 返回 id 回填本地事件和同事件的其他队列项，并把新事件后续 op 从 `i` 改为 `u`；
  - 队列 `outlook_ops.dat`（`WKOUTLOOKOPS 1`），与 Google 同样的幂等/瞬时错误分类；401 刷新 token 失败为 fatal，标记 `needsReauth`；
  - 事件 id：新事件本地临时 id 为 `local-<hex>`，推送成功后换成 Graph id；`OutlookDeleteEvent` 对未推送的新事件直接本地删除不排队。
- 限制：
  - 不映射 Graph `recurrence`：重复事件靠 `calendarView` 展开为 occurrence 拉取，不显示/创建复杂重复规则；`seriesMaster` 被跳过；
  - 全天事件以 UTC 午夜时间字符串提交/解析，极端时区下可能和 Outlook 网页显示有日期边界差异；
  - 日历颜色仅本地举例（`OutlookSetCalColor` 空实现）；不支持重命名/删除远端日历；
  - 无 ETag/If-Match 冲突检测，最后写入者胜出；
  - 应用注册门槛：必须用户自己创建 Entra 应用；帮助页内有步骤链接；
  - OAuth 回环监听同样动态加载 `ws2_32.dll`，redirect 用 `http://localhost:<port>`。

## 4. 同步调度

`calendar_core.cpp` 的 `SyncThread` 单线程调度所有服务商：

- `g_providerMask` 决定可同步来源；`HasAccountsForMode(p)` 判断该服务商是否有已连接账号。
- 周期默认每 5 分钟；`ProviderWake(provider)` 设置 `g_wakeProviders` 位并触发 `g_wake` 事件，立即同步对应已启用且有账号的服务商；`SyncNow(-1)` 唤醒所有已显示的云服务商；`SyncNow(provider)` 只唤醒指定服务商。
- `g_forcePull` 可触发一次对所有目标的立即同步（连接账号时使用）。
- 失败时整体退避：30s 起、翻倍、上限 5 分钟；某个服务商失败不会阻止其他服务商（同轮中继续循环剩余目标）。
- 服务商内部再按账号循环：
  - Google `GoogleSyncOnce` / Outlook `OutlookSyncOnce` 循环各自 `Account` 列表；
  - CalDAV `CaldavSyncOnce` 循环 `CaldavAccount` 列表，逐账号发现（缓存 home 为空时）、push、pull 日历与可见事件；
- 全局 `g_syncing` 驱动 UI 的同步旋转图标；`SetGMsg` 是跨服务商共享的最近状态文本（不是按服务商隔离）。
- 窗口范围：`RequestRange(lo, hi)` 会分别通知 Google/CalDAV/Outlook 扩展缓存窗口；各 provider 内部维护自己的窗口变量。

## 5. 已知待办（日历）

- 真实服务商联调（Google/CalDAV/Outlook）与自动化测试；
- CalDAV/Outlook 远端日历重命名/删除/颜色、ETag/If-Match、CalDAV OAuth；
- Outlook 重复事件写回（recurrence 对象）；
- 按服务商隔离状态消息；
- 冲突处理与用户可见错误提示；
- 多 CalDAV/Cloud 账号同步窗口可按账号独立调节。
