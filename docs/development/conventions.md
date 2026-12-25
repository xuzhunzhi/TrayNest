# 代码约定与注意事项

## 1. 多翻译单元 + 单文件合并的双重约束

源码既要以多个 `.cpp` 独立编译/链接，又会被 `amalgamate.py` 拼接成单个翻译单元，因此：

- **头文件中不要定义带外部语义的 `static` 全局/函数**（每个 TU 会各有一份，导致状态不共享）；共享函数用 `inline`，共享变量用 `extern` 声明 + 单个 `.cpp` 定义，或 `inline` 变量（如 `g_shuttingDown`）。
- **合并后同一命名空间内不能有重名的 `static` 文件作用域符号**。各 provider 的内部函数/类型/全局使用前缀：
  - Google：既有 `Google*` 及原 core 共享名，新增用 `Google` 前缀；
  - CalDAV：`Caldav*`；
  - Outlook：`Outlook*`；
  - 核心：共享函数不加前缀，但同一模块内不要与其它模块重名。
  新增 provider 的内部 helper 一律带自己前缀（类型/struct/常量也一样）。
- 头文件中声明的函数，**默认参数只写在声明处**，`.cpp` 定义处不要再重复默认值（合并单文件时会报重定义默认参数）。
- 文件内 include 顺序：`#include "xxx.h"`（自己头）→ 其它本地头（`calendar_internal.h`、`engine.h` 等）→ 系统头。合并器会去掉本地 include，所以任何在头文件中使用的类型/函数都必须在该头文件自己包含或前置声明（单文件编译时靠 header 顺序，多 TU 时靠 include）。

## 2. 命名空间与模块

- `td`：引擎/设置/时间与格式化助手（不依赖 UI；`ui_core` 等反过来用 `td::g_set`/`td::Fmt...`）。
- `tb`：任务栏 XAML 集成，只通过 `ui_api.h` 的 `ui::Request*` 与 UI 通信。
- `ui`：UI 基础、声音 `ui::snd`、富文本 `ui::rich`、HTML→MD `ui::htmlmd`、通知 `ui::wpn` / `ui::dnd`；`namespace ui` 在多个文件中重新打开。
- `usr`：SID/ACL。
- `cal`：日历全部逻辑，`calendar_internal.h` 是 core 与 provider 共享的内部接口；对外只用 `calendar.h`。
- 跨模块共享的 UI 契约（消息号、`g_panelWnd`、开关面板/通知函数）集中在 `ui_api.h`。

## 3. 日历模块约定（当前多来源/多账号架构）

- `provider` 常量：`kModeLocal=0`、`kModeGoogle=1`、`kModeCaldav=2`、`kModeOutlook=3`。
- `g_providerMask`（bit/来源）控制显示；新增操作时注意：
  - `QueryOccurrences()` / `ListCalendars()` / `WritableCalendars()` 自动遍历 `ProviderShown()` 的 store；日历副本必须补 `provider`（和已有 `acct`）；
  - `EventEdit.provider`、`OccView.provider`、`View.acct` 随 UI 表单/列表传递；新建/编辑/删除事件传入对应 provider；
  - 日历管理 API（`CalSetColor/Visible/Repeat/Delete/Clear`）使用显式 `provider` 参数，不用全局当前模式。
- 多账号：
  - Google/Outlook 用各自 `std::vector<Account>`（刷新令牌/令牌密封）；CalDAV 用 `std::vector<CaldavAccount>`（每账号 server/email/password/home/connected + 草稿 `CaldavDraft`）。
  - 账号展示统一走 `std::vector<AccountInfo> cal::ListAccounts(provider)`（`id/email/detail`）；`Disconnect(provider, id)`，不要假设 `id == email`（CalDAV 的 id 是 `server|email`）。
  - provider 内部网络调用要能中断：循环检查 `g_stop.load()`，网络统一走 `Http()`（已登记句柄，`AbortAllHttp()` 可中断）；GET/PROPFIND 等手动跟随 301/302/303/307/308 时用 `HttpResp.location`。
  - 失败分类：瞬时（0/429/5xx）保留 ops 队列并返回 false 重试；认证失败（401/403）对 CalDAV/Outlook 标记账号需要重连，对 Google 标 `needsReauth`；其余业务错误返回消息并丢弃对应 op（新建事件失败时清理本地 ghost）。
- 状态修改加锁：`g_mu` 为递归锁；`ProviderWake(provider)` 只置 `g_wakeProviders` 位并触发时钟；不要直接操作 `g_syncThread`。
- 事件更新/删除：
  - 本地：直接改 `g_local` 并 `SaveLocal()`，`++g_version`；
  - 云：调用 provider `*SaveEvent` / `*DeleteEvent` 更新对应 store、写 `*_ops.dat`、`ProviderWake`；核心 `SaveEventEdit` / `DeleteEventById` 已完成协议路由。
- 新 provider 的 helper 全部用唯一前缀（如 `Foo`）避免合并单文件重名。

## 4. 线程与生命周期

- 新线程必须可中断、在卸载时能 join，不能有超时放弃；卸载时不能有线程仍可能执行模块代码。
- 线程间通信优先 `PostMessage`（面板 `g_panelWnd`、任务栏线程自有 `WM_TD_*` 消息窗口），需要同步清理时用 `SendMessage(WM_TD_CLEANUP)`（注意锁顺序，避免任务栏线程反向等待模组线程造成死锁）。
- XAML/WinRT UI 对象只能在所属任务栏线程操作；窗口类用 `ModInst()` 注册到模组模块，不用 Explorer 的实例句柄。
- 异步 UI 结果投递要带状态/令牌（如 `wpn::ReadResult` 带 `sig`），过期结果直接丢弃。

## 5. 存储与数据安全

- 优先使用 `td::PutBig` / `td::GetBig` 存可能超过 32k 的字符串（如任务列表）；笔记正文已改为本地 Markdown 文件，不经 Windhawk 键值；直接写 `Wh_SetStringValue` 的值要短。
- 文件用 `WriteFileAtomic`（`.tmp` + flush + `.bak`）；密码/token 用 `SealHex`/`UnsealHex`（DPAPI）。
- 用户数据目录 `<mod storage>\<SID>` 使用 `usr::OwnerOnly` ACL；无权限时不写明文。
- 不要修改系统设置：通知的 Do not disturb 是唯一例外（用户明确点击时改 Windows 真实设置），其他如任务栏高度/时区只读不改。

## 6. UI 面板编辑约定

- 新增可输入字段：在 `ui_panel_common.h` 的 `EditSlot` 枚举添加槽位 → `PanelWindow::Create()` 里设置长度/样式/cue banner → 在对应 `Paint*` 中 `UseEdit(slot, rect, padX, padY)` 布局 → `OnClick`/`CalSettingsEnter` 中响应。未 `UseEdit` 的槽位会被 `ApplyEdits()` 自动隐藏。
- 新增点击命中：在 `Ids` 枚举加 id → 绘制时 `AddHit(rect, id, param)` → `OnClick` 处理；如果属于 CalendarSettings 子页，还需加入 `HandleMessage` 中路由到 `CsClick` 的 case 列表。
- 多来源/多账号设置页状态：`csList`（每帧 `cal::ListCalendars()` 刷新）、`csOpen + csOpenProvider`（展开项）、`csProvider`（当前云账号卡片）；`PaintCalSettings` 中所有编辑控件需按当前 provider 分支显示。
- 事件编辑状态：`evProvider` / `evAccount` 随打开表单/切换日历一起更新；保存/删除将 `ed.provider` / `evProvider` 传给 `cal::`。
- 所有绘制通过 `UiWindow` 的 `Paint()`/`Render()`；坐标使用 DIP（`Scale()` 换算 DPI），Don't block UI 线程做网络或磁盘长操作。
- 标题/标签宽度有限，长文本用 `FitText`；颜色来源优先系统强调色/主题（`Palette`）。

## 7. 国际化（i18n）

- UI 以英文文案为查表 key。`UiWindow::Text()`（连同 `Btn`/`Chip`/`SettingRow` 等绘制辅助）默认走 `i18n::Tr`；**用户数据必须用 `TextRaw()`**（事件标题/日历名、笔记标题与正文、账号/邮箱、通知标题与正文、文件夹路径等），避免恰好与 UI key 同名时被误翻译。
- 新增/修改界面文案：在 `src/i18n.cpp` 的 `kLangZhCN` 与 `kLangZhTW` 两张表里各加 `{L"English", L"译文"}`；占位符（`%s`/`%d`/`%%`）必须与英文 key 完全一致，否则加载/排序时该行被丢弃回退英文。动态消息优先用 `i18n::FmtS(en, value)` / `i18n::FmtSI(en, value, n)`；`td::Fmt(fmt, ...)` 会先翻译模板再格式化。
- 用户数据与已翻译片段拼接时，静态片段用 `i18n::Tr`，如 `std::wstring(i18n::Tr(L"Connected")) + ...` 或 `i18n::FmtS(L"... %s ...", x)`；不要把整段用户数据交给 `Text()`。
- 日期格式：`DateStr()` 的格式串也查翻译表（如 `MMMM yyyy` → `yyyy年M月`），`td::FmtTimeOfDay/FmtTimeSec` 与 `ui_core` 时间格式使用 `i18n::LocaleName()`；DirectWrite 字体格式用 `i18n::DWriteLocale()`。
- 切换语言（Settings > General > Language，ID `ID_ST_LANG`）后需刷新：`ApplyCueBanners()`（原生 EDIT 占位文本不会自动重绘）、`helpWrapH/helpFullH`、`rich::Release()`、`docValid=false`、`LayoutTabs()/InitTabAnim()`、`tb::PostRefreshAll()`。
- 表驱动：文件对话框过滤器/标题经 `cal::TranslateFilter` 与 `i18n::Tr` 翻译，新增过滤器描述也要加表项。外置语言包放在每用户存储 `<storage>\<SID>\translations\*.wklang`，仅 `i18n::Init()`（`Wh_ModInit` 最前）加载；格式见根目录 `translations/README.md`。`Settings::Load/Save` 读写 `language` 键。
- 端口约定：改动 UI 文案/状态消息后跑一遍 `src/i18n.cpp` 两张表的 key 覆盖检查；`Tr()` 返回 `const wchar_t*`，表项在字典重建后由 `g_alive` 保证存活，不要保存指针跨语言切换。
