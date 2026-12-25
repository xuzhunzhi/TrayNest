# TrayNest 文档索引

本目录记录 TrayNest 当前实现状态，按主题分类。源码以 `src/` 为准，根目录 `WinKlok.wh.cpp` 是 `tools/amalgamate.py` 生成的 Windhawk 单文件发布物。

## 1. 架构

| 文档 | 内容 |
| --- | --- |
| [architecture/overview.md](architecture/overview.md) | 项目定位、模块地图、主要数据流 |
| [architecture/threading-and-lifecycle.md](architecture/threading-and-lifecycle.md) | 线程模型、跨线程消息、启动与卸载顺序 |
| [architecture/persistence.md](architecture/persistence.md) | Windhawk 存储键、日历文件、认证文件、加密方式 |

## 2. 功能模块

| 文档 | 内容 |
| --- | --- |
| [features/calendar.md](features/calendar.md) | 日历核心、多来源聚合、多账号、Google / CalDAV / Outlook 现状与限制 |
| [features/taskbar-integration.md](features/taskbar-integration.md) | 任务栏 XAML 注入、时钟/铃铛接管、预览 |
| [features/ui-panel.md](features/ui-panel.md) | Direct2D 自绘框架、窗口类、页签与设置页、事件编辑 |
| [features/notifications.md](features/notifications.md) | 通知数据库读取、通知面板、Do not disturb |
| [features/engine-and-tools.md](features/engine-and-tools.md) | 秒表/计时器/闹钟引擎、笔记/任务、富文本与 LaTeX、声音合成、校时 |

## 3. 开发与构建

| 文档 | 内容 |
| --- | --- |
| [development/building.md](development/building.md) | 多文件源码如何构建，单文件合并与编译验证方式 |
| [development/conventions.md](development/conventions.md) | 代码约定、跨翻译单元注意事项、常见坑 |
| [development/adding-a-calendar-provider.md](development/adding-a-calendar-provider.md) | 新增日历服务商的接入清单 |

## 4. 现状与后续

| 文档 | 内容 |
| --- | --- |
| [status/current-state.md](status/current-state.md) | 当前项目身份/仓库与 Windhawk 状态、已完成功能（i18n、Markdown 笔记、多来源日历等）、验证范围、已知限制与待办 |
| [status/roadmap.md](status/roadmap.md) | 建议的下一步与备选方向（v1 路线图） |

## 5. 设计文档（v2 目标架构，待实施）

| 文档 | 内容 |
| --- | --- |
| [design/architecture-v2.md](design/architecture-v2.md) | v2 总纲：可移植同步内核、统一数据/存储/outbox/调度、本地 Markdown Vault + WebDAV 双向笔记同步、CalDAV VTODO 任务、通知中心 Toast 桥，以及已定决策与非目标 |
| [design/milestones.md](design/milestones.md) | v2 阶段计划（M0–M7）与逐项验收清单 |

## 快速定位

- 入口：`src/entry.cpp` 的 `Wh_ModInit` / `Wh_ModUninit`
- 引擎：`src/engine.h` / `src/engine.cpp`（命名空间 `td`）
- 任务栏：`src/taskbar.h` / `src/taskbar.cpp`（命名空间 `tb`）
- 日历入口：`src/calendar.h`；内部接口：`src/calendar_internal.h`
- 日历核心：`src/calendar_core.cpp`
- 日历服务商：`src/calendar_google.cpp`、`src/calendar_caldav.cpp`、`src/calendar_outlook.cpp`
- 面板：`src/panel_window.h`（`PanelWindow`）、`src/flyout_window.h`（`FlyoutWindow`）
- 通知：`src/notifications_db.cpp`（`wpn` / `dnd`）、`src/notif_window.h`
- 单文件发布：`WinKlok.wh.cpp`（自动生成，勿直接编辑）
