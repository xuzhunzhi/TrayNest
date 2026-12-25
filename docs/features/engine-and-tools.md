# 引擎与其他工具模块

## 引擎 `td`（`src/engine.h` / `src/engine.cpp`）

### 数据与持久化

- `Settings` 保存 UI 影响项，每项是 `std::atomic`，`Load()` / `Save()` 读写 Windhawk 键（键名见 [persistence.md](../architecture/persistence.md)）。
- `Engine` 保存：
  - 秒表：`swRunning`、`swStart`（mono ms）、`swAccum`、`laps`（`std::vector<long long>`，上限 200，新圈 push 到末尾）。
  - 计时器 `TimerItem`：`id`、`name`、`totalMs`、`running`、`endMono`、`remainMs`、`seq`（最近操作序号，任务栏预览取最大 seq 的计时器）；上限 50 个，最短 1 秒、最长 99h59m59s。
  - 闹钟 `AlarmItem`：`id`、`hh/mm`、`days` 位图（bit0 周日..bit6 周六，0 表示一次）、`enabled`、`label`、`snoozeMin`、`sound`（0..8）、`nextFire`（wall ms）、`ringing`；上限 40。
  - 计时器预设 `PresetItem`（name, secs），上限 40；首次加载默认 1/5/10/25 分钟。
  - 错过项 `MissedItem`：关机/睡眠期间错过的计时器/闹钟在 `Load()` 或 `Tick()` 中收集，由 UI 用弹窗一次展示。
- `SaveL()` 把引擎状态序列化为 `v1` 行文本写入 `state`；`Load()` 解析并根据保存时间差、`alive` 心跳判断期间错过的闹钟/计时器；`Tick()` 检测到期，超过 90 秒的迟到视为 missed 而不响铃。
- `alive`：有运行中计时器或启用闹钟时，`Tick()` 每 60 秒写当前 wall ms，供下次启动计算错过多轮闹钟次数（最多统计 400 次）。
- `BackupLines()` / `RestoreLines()` 只处理闹钟与计时器预设；完整备份由面板把本地日历、笔记、任务等一起写入一个备份文件。

### 线程与调用约定

- 所有 public 方法自己加 `std::lock_guard<std::mutex> g(m)`；UI 线程和任务栏线程都直接调用 `g_eng`（读取 `Preview()`、`Snapshot()`、`PreviewTimerId()` 等）。
- 时间双轨：mono 计时使用 `td::MonoMs()`（`GetTickCount64`），闹钟/日志/日历用 `td::WallMs()`（UTC epoch ms）与 `WallToLocal` / `LocalToWall`。
- 日历/面板也复用 `td::Split`、`Esc`、`FmtTimeOfDay`、`DaysFromCivil` 等纯函数；`td` 不依赖 UI。

## 富文本 + LaTeX（`ui::rich`，`rich_text.h/.cpp`）

- 完全自包含：不依赖浏览器、网络或外部文件。把 Markdown 子集（标题、粗体/斜体/删除线、列表、引用、代码、表格、链接）与 TeX 数学（`$...$`、`$$...$$`、`\(...\)`、`\[...\]`、align/matrix/cases 等环境）解析并排版成扁平的绘制操作 `std::vector<Op>`（文本/矩形/线条 + 字体样式/颜色/链接 url）。
- `BuildDoc(src, width, baseSize)` → `Doc { ops, height }`；`DrawOps(UiWindow&, ops, ox, oy, vTop, vBot)` 用 Direct2D/DirectWrite 绘制可见区；`Release()` 释放字体缓存；`g_monoFont` / `g_mathFont` 在 UI 启动时按可用字体选择。
- 每次编辑后按版式重新构建文档（`docValid/docVersion` 缓存）；支持链接命中区域（`op.url`）和滚动。

## 笔记与任务（`PanelWindow` 内）

- 笔记（本地 Markdown Vault）：每篇笔记是 `notesDir` 文件夹（默认 `Documents\WinKlok Notes`）里的一个 `.md` 文件，文件名（去 `.md`）即标题、文件内容即正文，UTF-8 读写，方便 Obsidian/VS Code 等本地编辑器直接读写。递归扫描 `.md`（支持子目录；忽略 `.` 开头的目录/文件和 `~$` 临时文件；非 `.md` 不动、不跟随重解析点）；单文件上限 2 MiB，无法解码的 UTF-8 只跳过不改写。自动保存由 `TIMER_NOTE_SAVE` 600ms 防抖、失去焦点/离开编辑器/关闭面板时 `FlushNote()` 原子写回（写临时文件后替换）；写标题即重命名文件（清理非法字符/保留名，重名自动加后缀）；新建笔记在根目录创建 `Untitled.md`；外部编辑器的新增/修改/删除/改名由笔记页约每秒一次的 `RefreshNotesFromDisk()` 扫描 mtime+size 感知并刷新；若保存前发现磁盘内容与上次读写不一致，先把磁盘版本改名为 `原名 (conflict YYYY-MM-DD HHMM).md` 保留再写当前版本，不静默覆盖。旧 `noteIds`/`note<id>` 笔记首次启动一次性导出为 `.md`（`migratedNotesV2=1`，旧键保留）。设置页 General 的 Notes folder 可显示/Change/Open 文件夹。列表/预览/编辑三种视图、Ctrl+F 搜索、缩放、导出 `.md`、复制正文、Markdown/LaTeX 预览、HTML 粘贴转 Markdown 保持原有行为。
- 任务：`todos`（`td::PutBig` 存 `v1` 行格式），`todoNext` 保存下一个 id；最多 300 条；支持 All/Active/Done 过滤、编辑、删除（两步确认）、清空已完成；记录创建时间戳。
- HTML→Markdown（`ui::htmlmd`）：解析剪贴板 `HTML Format`，处理常见标签（p/br/h1-h6/strong/em/ul/ol/li/table/blockquote/pre/code/a 等），转成 `ui::rich` 能理解的 Markdown；`ClipboardMarkdown(owner, md)` / `SetClipboardText(owner, text)` / `Trim`。

## 声音合成（`ui::snd`，`sound.h/.cpp`）

- 9 种内置提示音编号 0..8：0 = Windows Alarm（系统文件），1..8 为程序内合成（Crystal Bells、Soft Chimes、Marimba Morning、Golden Harp、Sunrise、Digital Pulse、Music Box、Zen Gong）。
- 合成：`Timbre` + 音符序列 `Def` → 采样率 16-bit PCM 渲染成内存 WAV（`g_waves` 按需缓存），循环播放无缝。
- 播放：优先 waveOut（每个模组独立输出流，避免与 Explorer 系统音效抢占），`CALLBACK_WINDOW` 把完成消息发回 UI 窗口；waveOut 不可用时回退 `PlaySound`（`g_usedPlaySound`）。
- API：`Play(sound, loop)`、`Stop()`、`OnWaveDone(HWAVEOUT)`；`g_ringing` 由告警逻辑（`SoundUpdate`）维护，面板/通知预览也用 `Play` + `Stop`。
- 状态都为 UI 线程所有（`g_waves` UI thread only）。

## 用户与权限（`usr`，`user.h/.cpp`）

- `UserSid()`：一次获取当前进程 token 的 SID 字符串。
- `OwnerOnly`：根据 SID 构造仅当前用户完全访问的 SDDL `D:P(A;;FA;;;<SID>)`（可带 `OICI` 继承），用于模组数据目录 `<storage>\<SID>` 及通知临时副本；创建失败则 `Get()` 返回空，日历存储拒绝写入。

## 校时（`time_sync.h/.cpp`）

- `StartTimeSync()` 启动工作线程：先静默执行 `w32tm.exe /resync /force`；失败且未取消则用 `ShellExecuteExW` 以 `runas` 提权执行（UAC 一次）；若 `w32time` 服务未运行，提权步骤中先 `net start w32time` 再 resync。
- 结果枚举 `SyncResult { SYNC_OK, SYNC_CANCELLED, SYNC_FAILED }`；通过 `WM_UI_SYNCDONE` 发回主面板设置页显示；`g_syncStop` 事件让等待可被 `ui::Stop()` 中断并 join 线程。
- 该功能仅 Windows 系统时间更改权限；不修改其他系统设置。
