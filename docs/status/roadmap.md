# 下一步与路线图

> 说明：本文件是日历多来源/多账号拆分完成后的 v1 路线图。TrayNest 已确定转向 v2 目标（标准协议同步内核 + 笔记/任务同步 + Windows 通知中心 Toast 桥），其总纲与里程碑见 [../design/architecture-v2.md](../design/architecture-v2.md) 和 [../design/milestones.md](../design/milestones.md)；两处冲突时以设计文档为准。本文件中的真实环境联调、测试基线与日历健壮性条目仍然有效。
>
> 现状快照见 [current-state.md](current-state.md)：显示名已改为 TrayNest（内部 ID/路径暂未改），i18n 与 Markdown 笔记已合入并提交到 `xuzhunzhi/TrayNest` 的 `i18n-zh` 分支；**Windhawk 上架暂缓**（未提交 PR）。

## P0：真实环境联调与测试基线

- 用真实账号逐项手工验证并修 bug：
  - Google：OAuth Desktop 客户端连接 / 多账号 / 日历列表 / 事件增删改 / 颜色/删除日历队列 / token 过期重连；
  - CalDAV：iCloud、Nextcloud、Fastmail、Yandex、Zoho、Synology 等至少各一个账号；重点验证 discovery（`/.well-known/caldav`、重定向、不同服务器路径）、app password、多账号并发、PUT/DELETE、重复事件 ICS 解析、DELETE 多组件资源；
  - Outlook：Entra 应用注册（public client flow、`http://localhost` redirect）、个人与工作/学校账号、多账号、calendarView 分页、事件增删改、all-day 时区边界、Graph 错误处理。
- 增加最低限度测试设施：
  - 日历纯逻辑（ICS 解析/写出、RRULE/occurrence、Store 序列化、CalDAV XML 解析、URL 解析）做独立测试；
  - 可选的 mock HTTP 回放测试 provider 请求/响应；
  - 编译检查脚本化（固定 `tools/` 脚本 + 版本检查），避免依赖手工命令。

## P1：日历健壮性与功能补齐

- CalDAV：
  - 远端日历颜色/重命名/删除（PROPPATCH/DELETE collection、权限判断）；
  - 每账号独立同步窗口；
  - ETag/If-Match 冲突检测；
  - 优化多 VEVENT 资源（override）删除/更新；
  - 考虑显然的“同账号多服务器/多 URL”迁移清理旧缓存策略。
- Outlook：
  - 映射 recurrence 到本地 `rrule`，支持新建/编辑重复事件（不再只靠 calendarView 展开）；
  - 改进 all-day 时间处理（按用户时区正确取日期）；
  - 支持日历颜色/删除/重命名（如 Graph 允许）；
  - 更完整的 Graph 错误与限流/重试（Retry-After）。
- 通用：
  - `GetGMsg` 按 provider/账号隔离状态消息，UI 在对应卡片显示；
  - 冲突/失败时给用户可理解的状态与恢复入口（重试/放弃本地队列）；
  - 云端备份/恢复或明确导出所有 provider 的 `.ics`；
  - ICS/WebCal 订阅自动刷新（本地 URL 导入目前为一次性手动 Refresh）。

## P2：更多日历服务商

- **Exchange 本地部署**：EWS/SOAP（或 Exchange REST）provider；仅在需要 on-prem Exchange 时做。
- **国内协同套件**：飞书/Lark Calendar v4、钉钉日历、企业微信日程等私有开放平台 API；各自独立的 OAuth/应用凭证与权限模型，适合按用户群单独排优先级。
- 公共节假日/只读日历：可直接复用本地 URL 导入；如需自动更新，加定时拉取即可。
- Proton/Tuta：没有公开 CalDAV/双向 API，暂不投入（只可做只读 ICS 订阅，且 Proton 需用户自行创建共享链接）。

## 暂缓：Windhawk 正式发行

- 当前不发 PR、不上架 Windhawk。若恢复发行，需要：决定永久 `@id`（推荐 `traynest`）并做旧存储/设置迁移评估；准备面向用户的 README（功能、用法、限制、网络访问主机披露，去掉开发历史/实现细节）；准备截图/GIF；在 Windhawk 稳定版上验证进程启动加载、启用/禁用/卸载与默认设置；向 `ramensoftware/windhawk-mods` 提交单文件 `mods/<id>.wh.cpp` PR（需用户确认后操作，并先看 Overlap with existing mods 政策）。

## P3：工程/UI 重构

- 拆小 `PanelWindow`：类声明保留在 `panel_window.h`，各页面/设置页的 `Paint*`/`Click` 逻辑按页迁到 `panel_*.cpp`（`Calendar`、`Timer`、`Alarm`、`Notes`、`Settings`、`Tasks` 等），`PanelWindow` 负责状态与共享辅助。
- 拆小 `calendar_core.cpp`：纯逻辑（ICS/重复/JSON/ZIP/Store 序列化）与 Windows 层/API 分文件。
- 日历 provider 从显式 switch 分发逐步抽象为 provider 表/接口（便于新增 provider 与统一账号/ops/认证 UI）；同时保留单文件合并能力。
- UI 细节：悬停卡片也展示账号（空间允许时）；设置页长列表分组折叠；云账号卡片显示上次同步时间/错误。
- 版本号：fork/i18n 集成后已为 `1.4.0`；后续按功能稳定情况递增（正式上架 Windhawk 前需确定 `@id` 与发布版本）。
