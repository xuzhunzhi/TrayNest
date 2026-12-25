# 新增日历服务商接入清单

当前日历 provider 是**显式 switch 分发**（不是虚函数接口）。新增服务商（例如 Exchange EWS、飞书、钉钉、企业微信等）可按以下步骤接入。

## 1. 模式与数据入口

1. 在 `src/calendar.h` 增加 `kModeFoo = 4`（更新 `kModeOutlook` 上限检查处：`ProviderShown`、`StoreForProvider`、`ProviderName`、`Init` 循环等所有 `<= kModeOutlook` 的地方建议改为 `kModeLast` 常量）。
2. 在 `calendar_core.cpp`：
   - 定义 `Store g_foo;` 并在 `calendar.h` 声明（如 UI 需要）。
   - `StoreForProvider()` / `ProviderName()` / `ProviderShown()` / `SetProviderShown()` 分支。
   - 持久化：`FooPath()`、`kFooMagic`、`SaveStoreForMode()`、`LoadAll()`、`LoadAll` 中清理无效日历、`SaveActive` 已改按 provider 保存。
3. 同步/账号分发：
   - `HasAccountsForMode()`、`SyncOnceForMode()`、`RequestRangeForMode()`；
   - `ConnectAsync`、`SaveCredentials`、`Disconnect`、`ListAccounts`、`HasClientId`、`HasSecret`、`SyncNow`（默认 `-1` 遍历 provider）。
   - `google/caaldav/outlook` 的 `LoadAuth/LoadOps` 在 `Init()` 各调用一次，同样为 Foo 添加。
4. `calendar_internal.h` 声明 Foo 的内部 API（`FooLoadAuth`, `FooListAccounts`, `FooConnectAsync`, `FooSyncOnce`, `FooSaveEvent`, ...）。

## 2. Provider 实现文件（`src/calendar_foo.cpp`）

内部 helper/类型/全局全部加 `Foo` 前缀（例如 `FooAccount`, `FooSend`, `FooSafeXxx`），避免合并单文件时与 Google/CalDAV/Outlook/core 的 static 名称冲突。

最小功能集：

- 认证与账号持久化：
  - 账号结构体（email/id/token/refresh/connected/needsReauth 等）；需要多账号时用 `std::vector<FooAccount>` + 草稿区（如 CalDAV 的 `CaldavDraft`），认证文件放 `DataDir()` 下，密码/token 用 `SealHex`/`UnsealHex`，写文件用 `WriteFileAtomic`。
  - `FooLoadAuth()` / `FooLoadOps()`；`FooSaveAuth()` / `FooSaveOps()` 内部实现。
- `FooListAccounts()` 返回 `AccountInfo{ id, email, detail }`；`FooDisconnect(id)` 清账号数据、日历/事件/op、保存并 `++g_version`、`Changed()`。
- `FooHasAccounts()`：是否有可同步账号；`FooHasClientId/FooHasSecret` 用于设置卡片 cue。
- `FooSaveCredentials` / `FooConnectAsync`：OAuth 或应用密码连接，连接成功修改账号列表并调用 `ProviderWake(kModeFoo)`；连接逻辑用 `StartJob` 在 job 线程运行（参考 Google/Outlook 的回环监听 + PKCE，或 CalDAV 发现）。
- 同步：
  - `FooSyncOnce(bool pull)`：遍历已连接账号；先 push 待推送队列，再 pull 日历/可见窗口事件；保存 store 并 `++g_version`；返回 false 表示整体失败（触发同步线程退避）；瞬时错误保留队列，认证失败标记账号重连。
  - 事件保存/删除：`FooSaveEvent(Event &ev, bool isNew)` / `FooDeleteEvent(calId, evId)`，更新 store + 写 ops + `FooWake()`。
  - 日历颜色/重命名/删除：`FooSetCalColor` / `FooRemoveCalendar`（无法支持时可返回本地保存/提示）。
  - 时间窗口：`FooRequestRange(lo, hi)` 扩展窗口并按需 `ProviderWake`。
  - 新事件 id：`NewFooEventId(...)` 若服务端不接受客户端 id（如 Graph），推送成功后需回填本地 id 并更新 ops 中旧 id（参考 Outlook 的 remap）。
- 网络中断：循环里检查 `g_stop.load()`；用 `Http()`（已登记句柄）或 CalDAV 那种 `CaldavSendCreds` 手动跟随重定向；`Close`/“取消”后返回失败但保留队列。

## 3. 构建与入口

- 把 `calendar_foo.cpp` 加入 `tools/amalgamate.py` 的 `SOURCES`（按依赖顺序；目前 calendar 排在 `calendar_core.cpp` 之后）。
- 若新增 header 同步加入 `HEADERS`。
- 运行 `python tools/amalgamate.py && python tools/amalgamate.py --check`。
- 用 `docs/development/building.md` 的 clang 参数编译所有 TU、链接 DLL、语法检查 `WinKlok.wh.cpp`。

## 4. UI 设置页

- `ui_panel_common.h` 的 `Ids` 如需要新按钮 id；`PanelWindow` 中的：
  - `PaintCalSettings()`：来源 Chip（`ID_CS_MODE` 参数）、`csList` 行（根据 `c.provider` 展示平台/账号 tag、云规则）、`Cloud accounts` 子标签（`ID_CS_PROV` 参数，当前为 Google/CalDAV/Outlook 三枚）与卡片字段（`E_CS_*` 槽位，可复用 `E_CS_URL`/`E_CS_SERVER`/`E_CS_CID`/`E_CS_SEC` 或新增 EditSlot）；`h` 高度计算；`connectLabel`；账号列表循环 `cal::ListAccounts(csProvider)`；Disconnect 按钮传 `AccountInfo.id`。
  - `CsClick`：模式切换/`ID_CS_PROV`、`ID_CS_SAVECRED/CONNECT`、`ID_CS_DISC`、`ID_CS_SYNC` 走对应 provider 参数；`ID_CS_MODE` 仅切换来源显隐。
  - `UpdateCredCues()` 按 `csProvider` 给输入框设置 cue。
  - `HelpBody()` 增加该服务商配置步骤与链接。
- 事件相关已通用：`OccView.provider/acct`、`EventEdit.provider`、`evProvider/evAccount`、`GetEvent`/`DeleteEventById`/`SaveEventEdit` 会自动路由，只要 provider 分支正确。
- 平台标签：`cal::ProviderName(provider)` 与 `Calendar.acct` / `OccView.acct` 已自动显示在设置行（`平台 · 账号 · 状态`）、悬停卡片、当天事件列表和事件编辑页日历行。

## 5. 测试清单

- [ ] 单文件/多 TU 编译与链接通过
- [ ] `amalgamate.py --check` 通过
- [ ] 全新连接 → 账号出现在 ListAccounts，日历进入合并列表，来源自动打开
- [ ] 多账号：连续添加两个账号、分别 Disconnect、重启后账号仍在
- [ ] 新建/编辑/删除事件 → 同步后在远端可见；失败时队列保留/重试
- [ ] 401/token 过期 → 标记重连；重新连接后恢复
- [ ] 外部改动 → 拉取后本地合并；有待推送 op 时不被覆盖
- [ ] 关闭/重开面板、重启 Explorer、禁用/启用模组无残留线程或崩溃
- [ ] 平台/账号标签显示正确、长文本不溢出
