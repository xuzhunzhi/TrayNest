#include "i18n.h"

#include "winklok.h"
#include "user.h"

// ============================================================================
//  TRANSLATIONS (i18n)
//  ---------------------------------------------------------------------------
//  The whole UI is drawn with English source strings. Every string that reaches
//  the screen is passed through i18n::Tr(), which looks the English text up in
//  the active language table and falls back to English when a row is missing.
//
//  Adding a language (no code changes):
//    * Put a UTF-8 file named <code>.wklang in the translations subfolder of
//      the mod's per-user Windhawk storage folder
//      (<mod storage>\<user SID>\translations\).
//      Format (tab between the English text and the translation):
//          code=fr-FR
//          name=Français
//          Settings<TAB>Paramètres
//          Calendar<TAB>Calendrier
//      Lines starting with # are comments, "code"/"name" use = or :.
//      Placeholders must match the English key: the printf specs (%s, %d, ...)
//      have to be identical, and a literal percent sign is written %%.
//      Packs are loaded only at start-up: restart Explorer or reload the mod
//      after adding a file. The language then appears in Settings > General > Language.
//    * Or copy one of the tables below and add it to i18n::Init(). A missing
//      row simply keeps English, so translations can be filled in gradually.
//
//  Adding a new string: add the English literal to the UI as usual, then add
//  one row to each language table. No other code changes are required.
//  The file is UTF-8; keep it that way so the tables stay readable.
// ============================================================================
struct WkLangEntry
{
    const wchar_t *en;
    const wchar_t *text;
};

// ---- 简体中文 -----------------------------------------------------------------
static const WkLangEntry kLangZhCN[] = {
    // Tabs and shared labels
    {L"Calendar", L"日历"},
    {L"Clock", L"时钟"},
    {L"Stopwatch", L"秒表"},
    {L"Timer", L"计时器"},
    {L"Alarm", L"闹钟"},
    {L"Alarms", L"闹钟"},
    {L"Notes", L"笔记"},
    {L"Settings", L"设置"},
    {L"Tasks", L"任务"},
    {L"All", L"全部"},
    {L"Active", L"进行中"},
    {L"Done", L"已完成"},
    {L"Delete", L"删除"},
    {L"View", L"查看"},
    {L"Laps", L"圈数"},
    {L"Help", L"帮助"},
    {L"Colour", L"颜色"},
    {L"Off", L"关闭"},
    {L"On", L"开启"},
    {L"Wk", L"周"},
    {L"Repeat", L"重复"},
    {L"Start", L"开始"},
    {L"End", L"结束"},
    {L"Description", L"描述"},
    {L"Read-only", L"只读"},
    {L"Imported", L"已导入"},
    {L"Yes", L"是"},
    {L"No", L"否"},
    {L"Save", L"保存"},
    {L"Cancel", L"取消"},
    {L"Close", L"关闭"},
    {L"Add", L"添加"},
    {L"Confirm", L"确认"},
    {L"Disconnect", L"断开"},
    {L"Local", L"本地"},
    {L"Refresh", L"刷新"},
    {L"Rename", L"重命名"},
    {L"AM", L"上午"},
    {L"PM", L"下午"},
    {L"hours", L"小时"},
    {L"min", L"分钟"},
    {L"sec", L"秒"},
    {L"Once", L"一次"},
    {L"Every day", L"每天"},
    {L"Sound", L"声音"},
    {L"Snooze", L"稍后提醒"},
    {L"Dismiss", L"关闭"},
    {L"Today", L"今天"},
    {L"Tomorrow", L"明天"},
    {L"Yesterday", L"昨天"},
    {L"Now", L"刚刚"},
    {L"Untitled", L"无标题"},
    {L"Empty note", L"空白笔记"},
    {L"Add a task", L"添加任务"},
    {L"Title", L"标题"},
    {L"Event", L"事件"},
    {L"%d event", L"%d 个事件"},
    {L"%d events", L"%d 个事件"},

    // Alarm sounds
    {L"Windows Alarm", L"Windows 闹钟"},
    {L"Crystal Bells", L"水晶铃音"},
    {L"Soft Chimes", L"柔和风铃"},
    {L"Marimba Morning", L"马林巴晨曲"},
    {L"Golden Harp", L"金色竖琴"},
    {L"Sunrise", L"日出"},
    {L"Digital Pulse", L"数字脉冲"},
    {L"Music Box", L"八音盒"},
    {L"Zen Gong", L"禅意锣声"},

    // Calendar
    {L"All day", L"全天"},
    {L"All events", L"所有事件"},
    {L"This event", L"此事件"},
    {L"New event", L"新建事件"},
    {L"Edit event", L"编辑事件"},
    {L"(No title)", L"（无标题）"},
    {L"No events on this day.", L"这一天没有事件。"},
    {L"No events on this day. Press + to add one.", L"这一天没有事件。按 + 添加一个。"},
    {L"Repeats \u00B7 edits change the whole series", L"重复 \u00B7 编辑将更改整个系列"},
    {L"None", L"无"},
    {L"Daily", L"每天"},
    {L"Weekly", L"每周"},
    {L"Monthly", L"每月"},
    {L"Yearly", L"每年"},
    {L"Custom", L"自定义"},
    {L"Confirm?", L"确认？"},
    {L"Delete all", L"全部删除"},
    {L"No calendar can receive new events.", L"没有可接收新事件的日历。"},
    {L"That event no longer exists.", L"该事件已不存在。"},
    {L"The event no longer exists.", L"该事件已不存在。"},
    {L"Check the start date and time.", L"请检查开始日期和时间。"},
    {L"Check the end date and time.", L"请检查结束日期和时间。"},
    {L"The end must not be before the start.", L"结束时间不能早于开始时间。"},

    // Calendar settings
    {L"Calendar settings", L"日历设置"},
    {L"Calendar mode", L"日历模式"},
    {L"Local and Google data stay separate and untouched.", L"本地和 Google 数据保持独立且互不影响。"},
    {L"Google Calendar", L"Google 日历"},
    {L"Week numbers", L"周数"},
    {L"Show the week column in the calendar", L"在日历中显示周列"},
    {L"Google calendars", L"Google 日历"},
    {L"Local calendars", L"本地日历"},
    {L"Show all", L"全部显示"},
    {L"Hide all", L"全部隐藏"},
    {L"No Google calendars yet. They appear after the first sync.", L"尚无 Google 日历。首次同步后会显示。"},
    {L"No calendars.", L"没有日历。"},
    {L"Repeat new events", L"新事件重复"},
    {L"Weekly and monthly repeats are set on each event.", L"每周和每月的重复在每个事件上设置。"},
    {L"Export .ics", L"导出 .ics"},
    {L"Confirm clear", L"确认清除"},
    {L"Clear events", L"清除事件"},
    {L"Read-only calendar. Colour changes are sent to Google Calendar.", L"只读日历。颜色更改会发送到 Google 日历。"},
    {L"Colour changes are sent to Google Calendar.", L"颜色更改会发送到 Google 日历。"},
    {L"Delete calendar", L"删除日历"},
    {L"+  New calendar", L"+  新建日历"},
    {L"Import and export", L"导入和导出"},
    {L"Google Takeout ZIP, .ics files or an iCalendar link.", L"Google Takeout ZIP、.ics 文件或 iCalendar 链接。"},
    {L"Import file (.zip or .ics)\u2026", L"导入文件（.zip 或 .ics）\u2026"},
    {L"Import link", L"导入链接"},
    {L"A link is downloaded once. Use Refresh on that calendar to fetch it again. Export is on each calendar.", L"链接只会下载一次。使用该日历上的“刷新”可再次获取。每个日历上都有导出。"},
    {L"Switch to Local mode to import or export calendars.", L"切换到本地模式以导入或导出日历。"},
    {L"Google Calendar Sync (Advanced)", L"Google 日历同步（高级）"},
    {L"Use your own Google Cloud OAuth client (Desktop app).", L"使用你自己的 Google Cloud OAuth 客户端（桌面应用）。"},
    {L"Save credentials", L"保存凭据"},
    {L"Connect account", L"连接账户"},
    {L"Add account", L"添加账户"},
    {L"Sync now", L"立即同步"},
    {L"Importing calendars and Google sync setup", L"导入日历和 Google 同步设置"},
    {L"Import and export Google Calendar data", L"导入和导出 Google 日历数据"},
    {L"Open Google Takeout", L"打开 Google Takeout"},
    {L"Open Google Calendar settings", L"打开 Google 日历设置"},
    {L"Google Calendar Help Center", L"Google 日历帮助中心"},
    {L"Set up Google Calendar Sync", L"设置 Google 日历同步"},
    {L"Create a Google Cloud project", L"创建 Google Cloud 项目"},
    {L"Create a project in the Google Cloud Console (any name).", L"在 Google Cloud Console 中创建一个项目（名称任意）。"},
    {L"Turn on the Google Calendar API for that project.", L"为该项目启用 Google Calendar API。"},
    {L"Enable the Google Calendar API", L"启用 Google Calendar API"},
    {L"Open the OAuth consent screen", L"打开 OAuth 同意屏幕"},
    {L"Open Credentials", L"打开凭据"},
    {L"TrayNest contains no credentials of its own. Yours are stored encrypted for your Windows account and are only sent to Google.", L"TrayNest 本身不包含任何凭据。你的凭据会为你的 Windows 账户加密存储，并且只会发送给 Google。"},

    // Calendar help (long paragraphs)
    {L"All calendars at once: open Google Takeout, press \u201CDeselect all\u201D, tick Calendar, then Create export. Download the ZIP and choose it under Import file. Every calendar inside is added separately.", L"一次导入所有日历：打开 Google Takeout，点击“取消全选”，勾选“日历”，然后创建导出。下载 ZIP 并在“导入文件”下选择它。其中的每个日历都会单独添加。"},
    {L"One calendar as a link: in Google Calendar open Settings, choose the calendar, then Integrate calendar. Copy the \u201CPublic address in iCal format\u201D or the \u201CSecret address in iCal format\u201D and paste it next to Import link. The link is downloaded once; press Refresh on the calendar to update it. Keep secret addresses private.", L"以链接导入单个日历：在 Google 日历中打开“设置”，选择该日历，然后选择“整合日历”。复制“iCal 格式的公开地址”或“iCal 格式的私密地址”，并粘贴到“导入链接”旁。链接只会下载一次；在该日历上按“刷新”即可更新。请妥善保管私密地址。"},
    {L"Re-importing the same file or link never creates duplicates, and events you edited here are kept. To get a file out of TrayNest, open a calendar and press Export .ics.", L"重新导入同一文件或链接不会产生重复项，你在此编辑过的事件会被保留。要将文件从 TrayNest 导出，请打开一个日历并按“导出 .ics”。"},
    {L"Configure the OAuth consent screen: choose External, enter an app name and your e-mail, and add your own Google account under Test users. While the app stays in Testing, Google asks you to sign in again every 7 days.", L"配置 OAuth 同意屏幕：选择“外部”，输入应用名称和你的电子邮件，并在“测试用户”下添加你自己的 Google 账户。当应用处于“测试”状态时，Google 会每 7 天要求你重新登录。"},
    {L"On the consent screen open Data access, choose Add or remove scopes and tick: .../auth/calendar (See, edit, share and permanently delete all calendars). This one scope covers events, the calendar list and deleting calendars.", L"在同意屏幕上打开“数据访问”，选择“添加或移除范围”，然后勾选：.../auth/calendar（查看、编辑、共享和永久删除所有日历）。这一个范围涵盖事件、日历列表和删除日历。"},
    {L"Open Credentials, choose Create credentials > OAuth client ID, set the application type to Desktop app and create it. Copy the Client ID and the Client secret.", L"打开“凭据”，选择“创建凭据”>“OAuth 客户端 ID”，将应用类型设为“桌面应用”并创建。复制客户端 ID 和客户端密钥。"},
    {L"Paste both above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Google Calendar.", L"将两者粘贴到上方，按“保存凭据”，然后按“连接账户”并在浏览器中批准访问。接着将日历模式切换为 Google 日历。"},

    // Status and errors
    {L"Connect a Google account first.", L"请先连接 Google 账户。"},
    {L"Click Confirm to delete this calendar and its events", L"点击“确认”删除此日历及其事件"},
    {L"Calendar deleted. Updating Google\u2026", L"日历已删除。正在更新 Google\u2026"},
    {L"Click Confirm to remove every event", L"点击“确认”移除所有事件"},
    {L"Events removed. Updating Google\u2026", L"事件已移除。正在更新 Google\u2026"},
    {L"Removed %d event", L"已移除 %d 个事件"},
    {L"Removed %d events", L"已移除 %d 个事件"},
    {L"Credentials saved", L"凭据已保存"},
    {L"Enter a Client ID and Secret first", L"请先输入客户端 ID 和密钥"},
    {L"Disconnected", L"已断开"},
    {L"Another task is still running. Try again in a moment.", L"另一个任务仍在运行。请稍后再试。"},
    {L"The task failed.", L"任务失败。"},
    {L"Syncing\u2026", L"正在同步\u2026"},
    {L"Enter a name for the calendar.", L"请输入日历名称。"},
    {L"That name is reserved for the default calendar.", L"该名称是默认日历的保留名称。"},
    {L"A calendar with that name already exists.", L"已存在同名日历。"},
    {L"Calendar not found.", L"找不到日历。"},
    {L"The default calendar cannot be renamed.", L"无法重命名默认日历。"},
    {L"The default calendar cannot be deleted.", L"无法删除默认日历。"},
    {L"The calendar no longer exists.", L"日历已不存在。"},
    {L"The text is too long.", L"文本过长。"},
    {L"This event is read-only.", L"此事件为只读。"},
    {L"Switch to Local mode to manage local calendars.", L"切换到本地模式以管理本地日历。"},
    {L"Google calendars are renamed in Google Calendar.", L"Google 日历需在 Google 日历中重命名。"},
    {L"This ZIP file could not be read (it may be damaged).", L"无法读取此 ZIP 文件（可能已损坏）。"},
    {L"No calendar data was found. The file is not a valid iCalendar (.ics) or Google Takeout file.", L"未找到日历数据。该文件不是有效的 iCalendar (.ics) 或 Google Takeout 文件。"},
    {L"No .ics calendar was found in this file.", L"此文件中未找到 .ics 日历。"},
    {L"New calendar \u201C%s\u201D: %d new", L"新建日历“%s”：%d 个新增"},
    {L"Updated \u201C%s\u201D: %d new", L"已更新“%s”：%d 个新增"},
    {L", %d updated", L"，%d 个已更新"},
    {L", %d unchanged", L"，%d 个未变"},
    {L", %d edited here (kept)", L"，%d 个在此编辑（已保留）"},
    {L", %d removed (deleted at the source)", L"，%d 个已移除（源已删除）"},
    {L", %d skipped (unreadable)", L"，%d 个已跳过（无法读取）"},
    {L"Nothing was removed because the source was incomplete or empty.", L"未移除任何内容，因为源不完整或为空。"},
    {L"%d event with an unknown time zone uses local time.", L"%d 个事件使用未知时区，已按本地时间处理。"},
    {L"%d events with an unknown time zone use local time.", L"%d 个事件使用未知时区，已按本地时间处理。"},
    {L"Import cancelled.", L"导入已取消。"},
    {L"Importing\u2026", L"正在导入\u2026"},
    {L"Downloading\u2026", L"正在下载\u2026"},
    {L"Refreshing\u2026", L"正在刷新\u2026"},
    {L"Connecting\u2026", L"正在连接\u2026"},
    {L"Disconnecting\u2026", L"正在断开\u2026"},
    {L"The file could not be opened or is too large.", L"无法打开文件，或文件过大。"},
    {L"Enter a full link that starts with https:// (or webcal://).", L"请输入以 https://（或 webcal://）开头的完整链接。"},
    {L"This calendar was not imported from a link.", L"此日历不是通过链接导入的。"},
    {L"Last synced at %s.", L"上次同步：%s。"},
    {L"No account connected.", L"未连接账户。"},
    {L"Waiting for you to approve access in your browser\u2026", L"正在等待你在浏览器中批准访问\u2026"},
    {L"You can close this tab and return to TrayNest.", L"你可以关闭此标签页并返回 TrayNest。"},
    {L"Access was not granted.", L"未授予访问权限。"},
    {L"Google returned an error: ", L"Google 返回错误："},
    {L"\nWarning: the changes could not be saved to disk.", L"\n警告：更改无法保存到磁盘。"},
    {L"Applies immediately", L"立即生效"},
    {L"Only https:// links are supported. Nothing was changed.", L"仅支持 https:// 链接。未做任何更改。"},
    {L"The address could not be reached", L"无法访问该地址"},
    {L"Nothing was changed.", L"未做任何更改。"},
    {L"The server answered with an error (HTTP", L"服务器返回错误 (HTTP"},
    {L"Check that the link is correct and public.", L"请检查链接是否正确且公开。"},
    {L"The file could not be written. Choose another location.", L"无法写入文件。请选择其他位置。"},
    {L"Exported %d event.", L"已导出 %d 个事件。"},
    {L"Exported %d events.", L"已导出 %d 个事件。"},
    {L"Enter your Client ID and Client Secret, then connect again.", L"请输入客户端 ID 和密钥，然后重新连接。"},
    {L"Offline: could not reach Google. TrayNest will retry.", L"离线：无法连接 Google。TrayNest 将重试。"},
    {L"Offline: could not reach Google.", L"离线：无法连接 Google。"},
    {L"Offline: changes are saved here and will sync when Google is reachable.", L"离线：更改已保存在此处，待 Google 可连接时会同步。"},
    {L"Google is busy (HTTP %d). Will retry.", L"Google 繁忙 (HTTP %d)。将重试。"},
    {L"Could not read the calendar list (HTTP %d).", L"无法读取日历列表 (HTTP %d)。"},
    {L"Could not read events of", L"无法读取"},
    {L"Google is temporarily unavailable", L"Google 暂时不可用"},
    {L"Google is temporarily unavailable (HTTP %d).", L"Google 暂时不可用 (HTTP %d)。"},
    {L"Google refused a change", L"Google 拒绝了更改"},
    {L"Google refused. Press Connect account again to grant the Calendar permission.", L"Google 拒绝。请再次按“连接账户”以授予日历权限。"},
    {L"Google sign-in expired or was revoked. Connect the account again.", L"Google 登录已过期或被撤销。请重新连接账户。"},
    {L"Google rejected the credentials", L"Google 拒绝了这些凭据"},
    {L"Check the Client ID and Secret.", L"请检查客户端 ID 和密钥。"},
    {L"Time's up  (%s)", L"时间到  （%s）"},
    {L"%d file in the archive could not be read and was skipped.", L"压缩包中有 %d 个文件无法读取，已跳过。"},
    {L"%d files in the archive could not be read and were skipped.", L"压缩包中有 %d 个文件无法读取，已跳过。"},
    {L"Only calendars you own can be changed here.", L"只能在此更改你拥有的日历。"},
    {L"The primary calendar cannot be deleted.", L"无法删除主日历。"},
    {L"Enter and save your Client ID and Client Secret first.", L"请先输入并保存客户端 ID 和密钥。"},
    {L"Network support is not available.", L"网络支持不可用。"},
    {L"Network support could not be started.", L"无法启动网络支持。"},
    {L"Could not open a local port for the sign-in.", L"无法为登录打开本地端口。"},
    {L"Could not listen on a local port for the sign-in.", L"无法监听用于登录的本地端口。"},
    {L"Could not read the local port.", L"无法读取本地端口。"},
    {L"Cancelled.", L"已取消。"},
    {L"The sign-in timed out. Try connecting again.", L"登录超时。请重新连接。"},
    {L"No answer was received from the browser.", L"未收到浏览器的响应。"},
    {L"Could not reach Google to finish the sign-in.", L"无法连接 Google 以完成登录。"},
    {L"Google did not accept the credentials", L"Google 不接受这些凭据"},
    {L"Check the Client ID, the Client Secret and that the OAuth client type is \u201CDesktop app\u201D.", L"请检查客户端 ID、客户端密钥，以及 OAuth 客户端类型是否为“桌面应用”。"},
    {L"Google Calendar API is not enabled for your Cloud project. Enable it, then connect again (see Help).", L"你的 Cloud 项目未启用 Google Calendar API。请启用后重新连接（见帮助）。"},
    {L"Connected %s. Switch to Google Calendar mode to see its events.", L"已连接 %s。切换到 Google 日历模式以查看事件。"},
    {L"Connected, but the account could not be identified (HTTP", L"已连接，但无法识别账户 (HTTP"},

    // Stopwatch and timer
    {L"Start the stopwatch, then press the flag to record laps.", L"启动秒表，然后按旗标记录圈数。"},
    {L"Lap %d", L"第 %d 圈"},
    {L"+ Save", L"+ 保存"},
    {L"Right-click a preset to show its remove button", L"右键点击预设可显示其删除按钮"},
    {L"Running timers", L"运行中的计时器"},
    {L"Set a time first", L"请先设置时间"},
    {L"Preset saved", L"预设已保存"},
    {L"paused", L"已暂停"},
    {L"ends", L"结束于"},

    // Alarms
    {L"No alarms yet. Press + to add one.", L"还没有闹钟。按 + 添加一个。"},
    {L"Edit alarm", L"编辑闹钟"},
    {L"New alarm", L"新建闹钟"},
    {L"No days selected: rings once", L"未选择日期：响一次"},
    {L"%d min", L"%d 分钟"},
    {L"%d min ", L"%d 分钟 "},
    {L"%d h", L"%d 小时"},
    {L"%d h ", L"%d 小时 "},
    {L"%d s", L"%d 秒"},

    // Notes
    {L"No notes yet. Press + to add one.", L"还没有笔记。按 + 添加一个。"},
    {L"No matching notes", L"没有匹配的笔记"},
    {L"Empty note. Tap the pencil to write or paste something.", L"空白笔记。点击铅笔即可书写或粘贴内容。"},
    {L"%d character", L"%d 个字符"},
    {L"%d characters", L"%d 个字符"},
    {L"%d character  \u00B7  saved automatically", L"%d 个字符  \u00B7  自动保存"},
    {L"%d characters  \u00B7  saved automatically", L"%d 个字符  \u00B7  自动保存"},
    {L"Created", L"创建于"},
    {L"Nothing to copy", L"没有可复制的内容"},
    {L"Note text copied", L"笔记正文已复制"},
    {L"Could not access the clipboard", L"无法访问剪贴板"},
    {L"Note exported", L"笔记已导出"},
    {L"Export note", L"导出笔记"},
    {L"Import calendar", L"导入日历"},
    {L"Export calendar", L"导出日历"},
    {L"Calendar files (*.zip;*.ics)", L"日历文件 (*.zip;*.ics)"},
    {L"iCalendar (*.ics)", L"iCalendar (*.ics)"},
    {L"Markdown (*.md)", L"Markdown (*.md)"},
    {L"TrayNest backup (*.wkbak)", L"TrayNest 备份 (*.wkbak)"},

    // Tasks
    {L"The task list is full", L"任务列表已满"},
    {L"Click again to delete all tasks", L"再次点击以删除所有任务"},
    {L"Completed tasks", L"已完成任务"},
    {L"No tasks yet. Tap + to add one.", L"还没有任务。点击 + 添加一个。"},
    {L"No completed tasks.", L"没有已完成的任务。"},
    {L"No active tasks.", L"没有进行中的任务。"},

    // Settings
    {L"General settings", L"常规设置"},
    {L"Notification settings", L"通知设置"},
    {L"Tabs, time format, horizontal position and look", L"标签页、时间格式、水平位置和外观"},
    {L"Notification icon and panel", L"通知图标和面板"},
    {L"Events, calendars, import and Google sync", L"事件、日历、导入和 Google 同步"},
    {L"Sync time now", L"立即同步时间"},
    {L"Syncing time\u2026", L"正在同步时间\u2026"},
    {L"About TrayNest", L"关于 TrayNest"},
    {L"Version", L"版本"},
    {L"Developer", L"开发者"},
    {L"License", L"许可证"},
    {L"Windhawk Page", L"Windhawk 页面"},
    {L"GitHub Repo", L"GitHub 仓库"},
    {L"Report a bug or suggest a feature", L"报告错误或建议功能"},
    {L"A calmer, smarter clock mod for Windows 11 taskbar.", L"更从容、更智能的 Windows 11 任务栏时钟模组。"},

    // Notification settings
    {L"Notification panel", L"通知面板"},
    {L"Notification icon", L"通知图标"},
    {L"Off, always shown, or only with notifications", L"关闭、始终显示或仅在收到通知时显示"},
    {L"When notified", L"收到通知时"},
    {L"Icon position", L"图标位置"},
    {L"Left of the clock", L"时钟左侧"},
    {L"Right of the clock", L"时钟右侧"},
    {L"Separate panel", L"独立面板"},
    {L"Above TrayNest", L"显示在 TrayNest 上方"},

    // General settings
    {L"Taskbar previews", L"任务栏预览"},
    {L"Stopwatch / timer next to the clock", L"时钟旁的秒表/计时器"},
    {L"Visible tabs", L"可见标签页"},
    {L"Click to show or hide, drag to reorder", L"点击显示或隐藏，拖动重新排序"},
    {L"Time format", L"时间格式"},
    {L"12-hour", L"12 小时制"},
    {L"24-hour", L"24 小时制"},
    {L"Clock with seconds", L"带秒的时钟"},
    {L"At the top of the Calendar page", L"在日历页面顶部"},
    {L"Panel material", L"面板材质"},
    {L"Acrylic blur", L"亚克力模糊"},
    {L"Simple", L"简约"},
    {L"Panel horizontal position", L"面板水平位置"},
    {L"Slide along the screen. Right is the default.", L"沿屏幕滑动。默认为右侧。"},
    {L"Right edge", L"右边缘"},
    {L"Left edge", L"左边缘"},
    {L"%d px from right", L"距右侧 %d 像素"},
    {L"Preview layout", L"预览布局"},
    {L"Side by side", L"并排"},
    {L"Stacked (compact)", L"堆叠（紧凑）"},
    {L"Default timer sound", L"默认计时器声音"},
    {L"Default alarm sound", L"默认闹钟声音"},
    {L"Backup", L"备份"},
    {L"Notes, tasks, alarms, presets, local calendars", L"笔记、任务、闹钟、预设、本地日历"},
    {L"Export\u2026", L"导出\u2026"},
    {L"Restore\u2026", L"恢复\u2026"},
    {L"Language", L"语言"},
    {L"Follow Windows", L"跟随系统"},

    // Backup and restore
    {L"Backup saved", L"备份已保存"},
    {L"Could not write the file", L"无法写入文件"},
    {L"Export TrayNest data", L"导出 TrayNest 数据"},
    {L"Restore TrayNest data", L"恢复 TrayNest 数据"},
    {L"This is not a TrayNest backup", L"这不是 TrayNest 备份"},
    {L"Replace your notes, tasks, alarms, timer presets and local calendars with this backup?", L"要用此备份替换你的笔记、任务、闹钟、计时器预设和本地日历吗？"},
    {L"The calendars in this backup could not be read", L"无法读取此备份中的日历"},
    {L"Backup restored", L"备份已恢复"},
    {L"TrayNest backup", L"TrayNest 备份"},
    {L"All files", L"所有文件"},

    // Time sync
    {L"Time synced", L"时间已同步"},
    {L"Time sync was cancelled", L"时间同步已取消"},
    {L"Time sync failed", L"时间同步失败"},

    // Notification panel
    {L"Notifications", L"通知"},
    {L"Clear all", L"全部清除"},
    {L"Can\u2019t read Windows notifications", L"无法读取 Windows 通知"},
    {L"TrayNest couldn\u2019t open the notification list on this PC.", L"TrayNest 无法在此电脑上打开通知列表。"},
    {L"Open Windows notifications", L"打开 Windows 通知"},
    {L"No new notifications", L"没有新通知"},
    {L"Do not disturb is on", L"勿扰模式已开启"},
    {L"Priority apps only; the rest arrive here silently", L"仅限优先应用；其余通知会静默显示在此处"},
    {L"Show less", L"收起"},
    {L"Show %d more notification", L"再显示 %d 条通知"},
    {L"Show %d more notifications", L"再显示 %d 条通知"},
    {L"Notification", L"通知"},
    {L"SW :", L"秒表 :"},
    {L"TI :", L"计时 :"},

    // Alert windows
    {L"Alarm  \u2022  ", L"闹钟  \u2022  "},
    {L"Timer ended  \u2022  ", L"计时器结束  \u2022  "},
    {L"While you were away", L"你离开期间"},
    {L"You missed 1 alarm or timer", L"你错过了 1 个闹钟或计时器"},
    {L"You missed %d alarms and timers", L"你错过了 %d 个闹钟和计时器"},
    {L"Timer ended", L"计时器结束"},
    {L"%d times", L"%d 次"},
    {L"Snooze %d min", L"%d 分钟后提醒"},
    {L"+1 min", L"+1 分钟"},
    {L"+5 min", L"+5 分钟"},

    // Edit placeholders
    {L"Timer name (optional)", L"计时器名称（可选）"},
    {L"Alarm name (optional)", L"闹钟名称（可选）"},
    {L"Add title", L"添加标题"},
    {L"Add location", L"添加位置"},
    {L"Calendar name", L"日历名称"},
    {L"New calendar name", L"新日历名称"},
    {L"iCalendar link (https://\u2026)", L"iCalendar 链接 (https://\u2026)"},
    {L"Client ID", L"客户端 ID"},
    {L"Client Secret (stored encrypted)", L"客户端密钥（加密存储）"},
    {L"Client ID saved. Type to replace", L"客户端 ID 已保存。输入以替换"},
    {L"Secret saved (encrypted). Type to replace", L"密钥已保存（加密）。输入以替换"},

    // Date patterns (used with the matching Windows locale)
    {L"dddd, MMMM d", L"M月d日 dddd"},
    {L"MMMM yyyy", L"yyyy年M月"},
    {L"ddd, MMM d", L"M月d日 ddd"},
    {L"ddd, MMM d, yyyy", L"yyyy年M月d日 ddd"},
    {L"MMM d", L"M月d日"},
    {L"MMM d, yyyy", L"yyyy年M月d日"},

    // Menu separators and counters that are built from fragments
    {L"+%d more", L"+%d 项"},
    {L"+ %d more", L"+ %d 项"},
    {L" %d more", L" 另外 %d 项"},
    // ---- TrayNest additions: multi-source calendars, notes vault ----
    {L"A link is downloaded once. Use Refresh on that calendar to fetch it again. Export is on each local calendar.", L"链接只会下载一次。使用该日历上的“刷新”可再次获取。每个本地日历都有导出。"},
    {L"Application (client) ID", L"应用程序（客户端）ID"},
    {L"Backup restored, but notes could not be written", L"备份已恢复，但笔记无法写入"},
    {L"CalDAV (iCloud, Nextcloud, Fastmail, …)", L"CalDAV（iCloud、Nextcloud、Fastmail 等）"},
    {L"CalDAV calendars are managed on the CalDAV server.", L"CalDAV 日历在 CalDAV 服务器上管理。"},
    {L"CalDAV server URL (empty = https://caldav.icloud.com/)", L"CalDAV 服务器 URL（留空 = https://caldav.icloud.com/）"},
    {L"CalDAV sign-in expired. Enter your password and connect again.", L"CalDAV 登录已过期。请重新输入密码并再次连接。"},
    {L"CalDAV username or password was not accepted.", L"CalDAV 用户名或密码未被接受。"},
    {L"Calendar files (*.zip;*.ics)\\0*.zip;*.ics\\0All files\\0*.*\\0", L"日历文件 (*.zip;*.ics)"},
    {L"Calendar sources", L"日历来源"},
    {L"Calendars", L"日历"},
    {L"Change…", L"更改…"},
    {L"Check the Application (client) ID, that the app allows public client flows, and that http://localhost is a registered Mobile & desktop redirect URI.", L"请检查应用程序（客户端）ID、应用是否允许公共客户端流，以及 http://localhost 是否已注册为“移动和桌面应用程序”的重定向 URI。"},
    {L"Choose a cloud provider first.", L"请先选择云服务商。"},
    {L"Cloud accounts", L"云账号"},
    {L"Connect a %s account first.", L"请先连接 %s 账号。"},
    {L"Connect a cloud calendar account first.", L"请先连接云日历账号。"},
    {L"Connected %s.", L"已连接 %s。"},
    {L"Connected %s. Switch to Outlook mode to see its events.", L"已连接 %s。切换至 Outlook 模式以查看事件。"},
    {L"Copy the Application (client) ID. Under Authentication add the Mobile and desktop applications platform with redirect URI http://localhost, and turn Allow public client flows to Yes.", L"复制应用程序（客户端）ID。在“身份验证”中添加“移动和桌面应用程序”平台，重定向 URI 填 http://localhost，并将“允许公共客户端流”设为“是”。"},
    {L"Could not create note", L"无法创建笔记"},
    {L"Could not delete note", L"无法删除笔记"},
    {L"Could not find a CalDAV principal at", L"无法在以下地址找到 CalDAV 主体："},
    {L"Could not open the notes folder", L"无法打开笔记文件夹"},
    {L"Could not reach Microsoft to finish the sign-in.", L"无法连接到 Microsoft 完成登录。"},
    {L"Could not read CalDAV calendars (HTTP %d).", L"无法读取 CalDAV 日历（HTTP %d）。"},
    {L"Could not read Outlook calendars (HTTP %d). ", L"无法读取 Outlook 日历（HTTP %d）。"},
    {L"Could not read the notes folder", L"无法读取笔记文件夹"},
    {L"Could not rename note", L"无法重命名笔记"},
    {L"Could not save note", L"无法保存笔记"},
    {L"Could not save note (file in use)", L"无法保存笔记（文件被占用）"},
    {L"Enter and save your Application (client) ID first (see Help).", L"请先输入并保存你的应用程序（客户端）ID（见帮助）。"},
    {L"Enter and save your Application (client) ID first.", L"请先输入并保存你的应用程序（客户端）ID。"},
    {L"Enter and save your CalDAV username and password first.", L"请先输入并保存你的 CalDAV 用户名和密码。"},
    {L"Enter and save your CalDAV username first.", L"请先输入并保存你的 CalDAV 用户名。"},
    {L"Enter the Application (client) ID above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Outlook.", L"在上方输入应用程序（客户端）ID，按“保存凭据”，然后按“连接账号”并在浏览器中批准访问。接着将日历模式切换为 Outlook。"},
    {L"Enter the server URL, your username / Apple ID and password, press Save credentials, then Connect account.", L"输入服务器 URL、用户名 / Apple ID 和密码，按“保存凭据”，然后按“连接账号”。"},
    {L"Enter your CalDAV username and password first", L"请先输入 CalDAV 用户名和密码"},
    {L"Import and export (local)", L"导入和导出（本地）"},
    {L"Importing calendars and cloud sync setup", L"日历导入与云同步设置"},
    {L"Markdown files, editable in any local editor", L"Markdown 文件，可用任意本地编辑器编辑"},
    {L"Microsoft Graph is busy (HTTP %d). Will retry.", L"Microsoft Graph 繁忙（HTTP %d）。稍后重试。"},
    {L"Microsoft Graph refused a change (HTTP %d). ", L"Microsoft Graph 拒绝了更改（HTTP %d）。"},
    {L"Microsoft Graph refused a delete (HTTP %d). ", L"Microsoft Graph 拒绝了删除请求（HTTP %d）。"},
    {L"Microsoft Graph refused access to calendars.", L"Microsoft Graph 拒绝访问日历。"},
    {L"Microsoft did not accept the sign-in:", L"Microsoft 未接受该登录："},
    {L"Microsoft returned an error:", L"Microsoft 返回错误："},
    {L"Microsoft sign-in did not refresh:", L"Microsoft 登录未能刷新："},
    {L"Microsoft sign-in expired. Connect the account again.", L"Microsoft 登录已过期。请重新连接账号。"},
    {L"No calendars in the selected sources.", L"所选来源中没有日历。"},
    {L"Notes folder", L"笔记文件夹"},
    {L"Notes folder changed", L"笔记文件夹已更改"},
    {L"Offline: changes are saved here and will sync when Microsoft Graph is reachable.", L"离线：更改已保存在本地，恢复连接 Microsoft Graph 后将同步。"},
    {L"Offline: changes are saved here and will sync when the CalDAV server is reachable.", L"离线：更改已保存在本地，恢复连接 CalDAV 服务器后将同步。"},
    {L"Offline: could not reach Microsoft Graph.", L"离线：无法连接到 Microsoft Graph。"},
    {L"Offline: could not reach Microsoft to refresh the sign-in.", L"离线：无法连接到 Microsoft 刷新登录。"},
    {L"Offline: could not reach the CalDAV server.", L"离线：无法连接到 CalDAV 服务器。"},
    {L"Open App registrations", L"打开应用注册"},
    {L"Open Apple Account", L"打开 Apple 账户"},
    {L"Open Microsoft Entra admin center, App registrations, New registration. Choose accounts in any organizational directory and personal Microsoft accounts, then Register. Add Microsoft Graph delegated permissions Calendars.ReadWrite and User.Read under API permissions.", L"打开 Microsoft Entra 管理中心，进入“应用注册”并选择“新注册”。选择“任何组织目录中的账户和个人 Microsoft 账户”，然后选择“注册”。在“API 权限”中添加 Microsoft Graph 委托权限 Calendars.ReadWrite 和 User.Read。"},
    {L"Open folder", L"打开文件夹"},
    {L"Other servers: Nextcloud https://your-host/remote.php/dav/ , Fastmail https://caldav.fastmail.com/ , Yandex https://caldav.yandex.ru/ , Zoho from Settings > Synchronize > CalDAV, or the CalDAV URL from your provider. Use an app password where the provider requires one.", L"其他服务器：Nextcloud https://your-host/remote.php/dav/ ，Fastmail https://caldav.fastmail.com/ ，Yandex https://caldav.yandex.ru/ ，Zoho 在“设置 > 同步 > CalDAV”中获取，或使用服务商提供的 CalDAV URL。如服务商要求，请使用应用专用密码。"},
    {L"Outlook Calendar (Microsoft Graph)", L"Outlook 日历（Microsoft Graph）"},
    {L"Outlook calendars are managed in the Outlook account.", L"Outlook 日历在 Outlook 账户中管理。"},
    {L"Password / app-specific password", L"密码 / 应用专用密码"},
    {L"Password saved (encrypted). Type to replace", L"密码已保存（已加密），输入以替换"},
    {L"Paste both above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Google.", L"将两者粘贴到上方，按“保存凭据”，然后按“连接账号”并在浏览器中批准访问。接着将日历模式切换为 Google。"},
    {L"Set up CalDAV (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, …)", L"设置 CalDAV（iCloud、Nextcloud、Fastmail、Posteo、Yandex、Zoho 等）"},
    {L"Set up Outlook Calendar", L"设置 Outlook 日历"},
    {L"Show calendars from these sources together.", L"同时显示这些来源的日历。"},
    {L"The CalDAV calendar home is not known yet.", L"尚不清楚 CalDAV 日历主目录。"},
    {L"The CalDAV server URL is not valid.", L"CalDAV 服务器 URL 无效。"},
    {L"The CalDAV server URL must start with https://.", L"CalDAV 服务器 URL 必须以 https:// 开头。"},
    {L"The CalDAV server did not accept the username or password. Check them and connect again.", L"CalDAV 服务器不接受该用户名或密码。请检查后重新连接。"},
    {L"The CalDAV server did not return a calendar home.", L"CalDAV 服务器未返回日历主目录。"},
    {L"The CalDAV server did not return the calendar home (HTTP %d).", L"CalDAV 服务器未返回日历主目录（HTTP %d）。"},
    {L"The CalDAV server is busy (HTTP %d). Will retry.", L"CalDAV 服务器繁忙（HTTP %d）。稍后重试。"},
    {L"The CalDAV server refused a change (HTTP %d).", L"CalDAV 服务器拒绝了更改（HTTP %d）。"},
    {L"The CalDAV server refused a delete (HTTP %d).", L"CalDAV 服务器拒绝了删除请求（HTTP %d）。"},
    {L"The Outlook sign-in expired. Connect the account again.", L"Outlook 登录已过期。请重新连接账号。"},
    {L"Username / Apple ID", L"用户名 / Apple ID"},
    {L"Username saved. Type to replace", L"用户名已保存，输入以替换"},
    {L"TrayNest contains no credentials of its own. Yours are stored encrypted for your Windows account and are only sent to the service you connect.", L"TrayNest 本身不包含任何凭据。你的凭据会为你的 Windows 账户加密存储，并且只会发送给你所连接的服务。"},
    {L"iCalendar (*.ics)\\0*.ics\\0", L"iCalendar (*.ics)"},
    {L"iCloud: open your Apple Account, sign in, and under Sign-In and Security choose App-Specific Passwords. Generate one for TrayNest. Use https://caldav.icloud.com/ as the server URL.", L"iCloud：打开 Apple 账户并登录，在“登录与安全”中选择“App 专用密码”，为 TrayNest 生成一个。服务器 URL 使用 https://caldav.icloud.com/。"},
    // ---- TrayNest additions (continued) ----
    {L"Choose the notes folder", L"选择笔记文件夹"},
    {L"Read-only calendar. Colour changes are stored locally.", L"只读日历。颜色更改仅保存在本地。"},
    {L"Colour changes are stored locally.", L"颜色更改仅保存在本地。"},
    {L"Server URL, username and password / app-specific password.", L"服务器 URL、用户名和密码 / 应用专用密码。"},
    {L"Use your own Microsoft Entra app (public client).", L"使用你自己的 Microsoft Entra 应用（公共客户端）。"},
    {L"Enter your Application (client) ID first", L"请先输入应用程序（客户端）ID"},
};

// ---- 繁體中文 -----------------------------------------------------------------
static const WkLangEntry kLangZhTW[] = {
    // Tabs and shared labels
    {L"Calendar", L"日曆"},
    {L"Clock", L"時鐘"},
    {L"Stopwatch", L"碼錶"},
    {L"Timer", L"計時器"},
    {L"Alarm", L"鬧鐘"},
    {L"Alarms", L"鬧鐘"},
    {L"Notes", L"備忘錄"},
    {L"Settings", L"設定"},
    {L"Tasks", L"待辦事項"},
    {L"All", L"全部"},
    {L"Active", L"進行中"},
    {L"Done", L"已完成"},
    {L"Delete", L"刪除"},
    {L"View", L"檢視"},
    {L"Laps", L"圈數"},
    {L"Help", L"說明"},
    {L"Colour", L"顏色"},
    {L"Off", L"關閉"},
    {L"On", L"開啟"},
    {L"Wk", L"週"},
    {L"Repeat", L"重複"},
    {L"Start", L"開始"},
    {L"End", L"結束"},
    {L"Description", L"描述"},
    {L"Read-only", L"唯讀"},
    {L"Imported", L"已匯入"},
    {L"Yes", L"是"},
    {L"No", L"否"},
    {L"Save", L"儲存"},
    {L"Cancel", L"取消"},
    {L"Close", L"關閉"},
    {L"Add", L"新增"},
    {L"Confirm", L"確認"},
    {L"Disconnect", L"中斷連結"},
    {L"Local", L"本機"},
    {L"Refresh", L"重新整理"},
    {L"Rename", L"重新命名"},
    {L"AM", L"上午"},
    {L"PM", L"下午"},
    {L"hours", L"小時"},
    {L"min", L"分鐘"},
    {L"sec", L"秒"},
    {L"Once", L"一次"},
    {L"Every day", L"每天"},
    {L"Sound", L"音效"},
    {L"Snooze", L"稍後提醒"},
    {L"Dismiss", L"關閉"},
    {L"Today", L"今天"},
    {L"Tomorrow", L"明天"},
    {L"Yesterday", L"昨天"},
    {L"Now", L"剛剛"},
    {L"Untitled", L"無標題"},
    {L"Empty note", L"空白備忘錄"},
    {L"Add a task", L"新增待辦事項"},
    {L"Title", L"標題"},
    {L"Event", L"活動"},
    {L"%d event", L"%d 個活動"},
    {L"%d events", L"%d 個活動"},

    // Alarm sounds
    {L"Windows Alarm", L"Windows 鬧鐘"},
    {L"Crystal Bells", L"水晶鈴聲"},
    {L"Soft Chimes", L"柔和風鈴"},
    {L"Marimba Morning", L"馬林巴晨曲"},
    {L"Golden Harp", L"金色豎琴"},
    {L"Sunrise", L"日出"},
    {L"Digital Pulse", L"數位脈衝"},
    {L"Music Box", L"音樂盒"},
    {L"Zen Gong", L"禪意鑼聲"},

    // Calendar
    {L"All day", L"全天"},
    {L"All events", L"所有活動"},
    {L"This event", L"此活動"},
    {L"New event", L"新增活動"},
    {L"Edit event", L"編輯活動"},
    {L"(No title)", L"（無標題）"},
    {L"No events on this day.", L"這一天沒有活動。"},
    {L"No events on this day. Press + to add one.", L"這一天沒有活動。按 + 新增一個。"},
    {L"Repeats \u00B7 edits change the whole series", L"重複 \u00B7 編輯將變更整個系列"},
    {L"None", L"無"},
    {L"Daily", L"每天"},
    {L"Weekly", L"每週"},
    {L"Monthly", L"每月"},
    {L"Yearly", L"每年"},
    {L"Custom", L"自訂"},
    {L"Confirm?", L"確認？"},
    {L"Delete all", L"全部刪除"},
    {L"No calendar can receive new events.", L"沒有可接收新活動的日曆。"},
    {L"That event no longer exists.", L"該活動已不存在。"},
    {L"The event no longer exists.", L"該活動已不存在。"},
    {L"Check the start date and time.", L"請檢查開始日期和時間。"},
    {L"Check the end date and time.", L"請檢查結束日期和時間。"},
    {L"The end must not be before the start.", L"結束時間不能早於開始時間。"},

    // Calendar settings
    {L"Calendar settings", L"日曆設定"},
    {L"Calendar mode", L"日曆模式"},
    {L"Local and Google data stay separate and untouched.", L"本機與 Google 資料保持獨立且互不影響。"},
    {L"Google Calendar", L"Google 日曆"},
    {L"Week numbers", L"週數"},
    {L"Show the week column in the calendar", L"在日曆中顯示週次欄"},
    {L"Google calendars", L"Google 日曆"},
    {L"Local calendars", L"本機日曆"},
    {L"Show all", L"全部顯示"},
    {L"Hide all", L"全部隱藏"},
    {L"No Google calendars yet. They appear after the first sync.", L"尚無 Google 日曆。首次同步後會顯示。"},
    {L"No calendars.", L"沒有日曆。"},
    {L"Repeat new events", L"新活動重複"},
    {L"Weekly and monthly repeats are set on each event.", L"每週與每月的重複會在每個活動上設定。"},
    {L"Export .ics", L"匯出 .ics"},
    {L"Confirm clear", L"確認清除"},
    {L"Clear events", L"清除活動"},
    {L"Read-only calendar. Colour changes are sent to Google Calendar.", L"唯讀日曆。顏色變更會傳送到 Google 日曆。"},
    {L"Colour changes are sent to Google Calendar.", L"顏色變更會傳送到 Google 日曆。"},
    {L"Delete calendar", L"刪除日曆"},
    {L"+  New calendar", L"+  新增日曆"},
    {L"Import and export", L"匯入與匯出"},
    {L"Google Takeout ZIP, .ics files or an iCalendar link.", L"Google Takeout ZIP、.ics 檔案或 iCalendar 連結。"},
    {L"Import file (.zip or .ics)\u2026", L"匯入檔案（.zip 或 .ics）\u2026"},
    {L"Import link", L"匯入連結"},
    {L"A link is downloaded once. Use Refresh on that calendar to fetch it again. Export is on each calendar.", L"連結只會下載一次。使用該日曆上的「重新整理」可再次取得。每個日曆上都有匯出。"},
    {L"Switch to Local mode to import or export calendars.", L"切換到本機模式以匯入或匯出日曆。"},
    {L"Google Calendar Sync (Advanced)", L"Google 日曆同步（進階）"},
    {L"Use your own Google Cloud OAuth client (Desktop app).", L"使用你自己的 Google Cloud OAuth 用戶端（桌面應用程式）。"},
    {L"Save credentials", L"儲存認證"},
    {L"Connect account", L"連結帳戶"},
    {L"Add account", L"新增帳戶"},
    {L"Sync now", L"立即同步"},
    {L"Importing calendars and Google sync setup", L"匯入日曆與 Google 同步設定"},
    {L"Import and export Google Calendar data", L"匯入與匯出 Google 日曆資料"},
    {L"Open Google Takeout", L"開啟 Google Takeout"},
    {L"Open Google Calendar settings", L"開啟 Google 日曆設定"},
    {L"Google Calendar Help Center", L"Google 日曆說明中心"},
    {L"Set up Google Calendar Sync", L"設定 Google 日曆同步"},
    {L"Create a Google Cloud project", L"建立 Google Cloud 專案"},
    {L"Create a project in the Google Cloud Console (any name).", L"在 Google Cloud Console 中建立一個專案（名稱任意）。"},
    {L"Turn on the Google Calendar API for that project.", L"為該專案啟用 Google Calendar API。"},
    {L"Enable the Google Calendar API", L"啟用 Google Calendar API"},
    {L"Open the OAuth consent screen", L"開啟 OAuth 同意畫面"},
    {L"Open Credentials", L"開啟憑證"},
    {L"TrayNest contains no credentials of its own. Yours are stored encrypted for your Windows account and are only sent to Google.", L"TrayNest 本身不包含任何認證。你的認證會為你的 Windows 帳戶加密儲存，且只會傳送給 Google。"},

    // Calendar help (long paragraphs)
    {L"All calendars at once: open Google Takeout, press \u201CDeselect all\u201D, tick Calendar, then Create export. Download the ZIP and choose it under Import file. Every calendar inside is added separately.", L"一次匯入所有日曆：開啟 Google Takeout，點選「取消全選」，勾選「日曆」，然後建立匯出。下載 ZIP 並在「匯入檔案」下選擇它。其中的每個日曆都會分別新增。"},
    {L"One calendar as a link: in Google Calendar open Settings, choose the calendar, then Integrate calendar. Copy the \u201CPublic address in iCal format\u201D or the \u201CSecret address in iCal format\u201D and paste it next to Import link. The link is downloaded once; press Refresh on the calendar to update it. Keep secret addresses private.", L"以連結匯入單一日曆：在 Google 日曆中開啟「設定」，選擇該日曆，然後選擇「整合日曆」。複製「iCal 格式的公開網址」或「iCal 格式的私密網址」，並貼到「匯入連結」旁。連結只會下載一次；在該日曆上按「重新整理」即可更新。請妥善保管私密網址。"},
    {L"Re-importing the same file or link never creates duplicates, and events you edited here are kept. To get a file out of TrayNest, open a calendar and press Export .ics.", L"重新匯入同一檔案或連結不會產生重複項目，你在此編輯過的活動會被保留。若要從 TrayNest 匯出檔案，請開啟一個日曆並按「匯出 .ics」。"},
    {L"Configure the OAuth consent screen: choose External, enter an app name and your e-mail, and add your own Google account under Test users. While the app stays in Testing, Google asks you to sign in again every 7 days.", L"設定 OAuth 同意畫面：選擇「外部」，輸入應用程式名稱與你的電子郵件，並在「測試使用者」下新增你自己的 Google 帳戶。當應用程式處於「測試」狀態時，Google 會每 7 天要求你重新登入。"},
    {L"On the consent screen open Data access, choose Add or remove scopes and tick: .../auth/calendar (See, edit, share and permanently delete all calendars). This one scope covers events, the calendar list and deleting calendars.", L"在同意畫面上開啟「資料存取」，選擇「新增或移除範圍」，然後勾選：.../auth/calendar（查看、編輯、共用和永久刪除所有日曆）。這一個範圍涵蓋活動、日曆清單和刪除日曆。"},
    {L"Open Credentials, choose Create credentials > OAuth client ID, set the application type to Desktop app and create it. Copy the Client ID and the Client secret.", L"開啟「憑證」，選擇「建立憑證」>「OAuth 用戶端 ID」，將應用程式類型設為「桌面應用程式」並建立。複製用戶端 ID 與用戶端密鑰。"},
    {L"Paste both above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Google Calendar.", L"將兩者貼到上方，按「儲存認證」，然後按「連結帳戶」並在瀏覽器中核准存取。接著將日曆模式切換為 Google 日曆。"},

    // Status and errors
    {L"Connect a Google account first.", L"請先連結 Google 帳戶。"},
    {L"Click Confirm to delete this calendar and its events", L"點選「確認」刪除此日曆及其活動"},
    {L"Calendar deleted. Updating Google\u2026", L"日曆已刪除。正在更新 Google\u2026"},
    {L"Click Confirm to remove every event", L"點選「確認」移除所有活動"},
    {L"Events removed. Updating Google\u2026", L"活動已移除。正在更新 Google\u2026"},
    {L"Removed %d event", L"已移除 %d 個活動"},
    {L"Removed %d events", L"已移除 %d 個活動"},
    {L"Credentials saved", L"認證已儲存"},
    {L"Enter a Client ID and Secret first", L"請先輸入用戶端 ID 與密鑰"},
    {L"Disconnected", L"已中斷連結"},
    {L"Another task is still running. Try again in a moment.", L"另一個工作仍在執行。請稍後再試。"},
    {L"The task failed.", L"工作失敗。"},
    {L"Syncing\u2026", L"正在同步\u2026"},
    {L"Enter a name for the calendar.", L"請輸入日曆名稱。"},
    {L"That name is reserved for the default calendar.", L"該名稱是預設日曆的保留名稱。"},
    {L"A calendar with that name already exists.", L"已存在同名日曆。"},
    {L"Calendar not found.", L"找不到日曆。"},
    {L"The default calendar cannot be renamed.", L"無法重新命名預設日曆。"},
    {L"The default calendar cannot be deleted.", L"無法刪除預設日曆。"},
    {L"The calendar no longer exists.", L"日曆已不存在。"},
    {L"The text is too long.", L"文字過長。"},
    {L"This event is read-only.", L"此活動為唯讀。"},
    {L"Switch to Local mode to manage local calendars.", L"切換到本機模式以管理本機日曆。"},
    {L"Google calendars are renamed in Google Calendar.", L"Google 日曆需在 Google 日曆中重新命名。"},
    {L"This ZIP file could not be read (it may be damaged).", L"無法讀取此 ZIP 檔案（可能已損毀）。"},
    {L"No calendar data was found. The file is not a valid iCalendar (.ics) or Google Takeout file.", L"未找到日曆資料。此檔案不是有效的 iCalendar (.ics) 或 Google Takeout 檔案。"},
    {L"No .ics calendar was found in this file.", L"此檔案中未找到 .ics 日曆。"},
    {L"New calendar \u201C%s\u201D: %d new", L"新增日曆「%s」：%d 個新增"},
    {L"Updated \u201C%s\u201D: %d new", L"已更新「%s」：%d 個新增"},
    {L", %d updated", L"，%d 個已更新"},
    {L", %d unchanged", L"，%d 個未變"},
    {L", %d edited here (kept)", L"，%d 個在此編輯（已保留）"},
    {L", %d removed (deleted at the source)", L"，%d 個已移除（來源已刪除）"},
    {L", %d skipped (unreadable)", L"，%d 個已略過（無法讀取）"},
    {L"Nothing was removed because the source was incomplete or empty.", L"未移除任何內容，因為來源不完整或為空。"},
    {L"%d event with an unknown time zone uses local time.", L"%d 個活動使用未知時區，已按本機時間處理。"},
    {L"%d events with an unknown time zone use local time.", L"%d 個活動使用未知時區，已按本機時間處理。"},
    {L"Import cancelled.", L"匯入已取消。"},
    {L"Importing\u2026", L"正在匯入\u2026"},
    {L"Downloading\u2026", L"正在下載\u2026"},
    {L"Refreshing\u2026", L"正在重新整理\u2026"},
    {L"Connecting\u2026", L"正在連結\u2026"},
    {L"Disconnecting\u2026", L"正在中斷連結\u2026"},
    {L"The file could not be opened or is too large.", L"無法開啟檔案，或檔案過大。"},
    {L"Enter a full link that starts with https:// (or webcal://).", L"請輸入以 https://（或 webcal://）開頭的完整連結。"},
    {L"This calendar was not imported from a link.", L"此日曆不是透過連結匯入的。"},
    {L"Last synced at %s.", L"上次同步：%s。"},
    {L"No account connected.", L"未連結帳戶。"},
    {L"Waiting for you to approve access in your browser\u2026", L"正在等待你在瀏覽器中核准存取\u2026"},
    {L"You can close this tab and return to TrayNest.", L"你可以關閉此分頁並返回 TrayNest。"},
    {L"Access was not granted.", L"未授予存取權限。"},
    {L"Google returned an error: ", L"Google 傳回錯誤："},
    {L"\nWarning: the changes could not be saved to disk.", L"\n警告：變更無法儲存到磁碟。"},
    {L"Applies immediately", L"立即生效"},
    {L"Only https:// links are supported. Nothing was changed.", L"僅支援 https:// 連結。未做任何變更。"},
    {L"The address could not be reached", L"無法連線至該位址"},
    {L"Nothing was changed.", L"未做任何變更。"},
    {L"The server answered with an error (HTTP", L"伺服器傳回錯誤 (HTTP"},
    {L"Check that the link is correct and public.", L"請檢查連結是否正確且公開。"},
    {L"The file could not be written. Choose another location.", L"無法寫入檔案。請選擇其他位置。"},
    {L"Exported %d event.", L"已匯出 %d 個活動。"},
    {L"Exported %d events.", L"已匯出 %d 個活動。"},
    {L"Enter your Client ID and Client Secret, then connect again.", L"請輸入用戶端 ID 與密鑰，然後重新連結。"},
    {L"Offline: could not reach Google. TrayNest will retry.", L"離線：無法連線至 Google。TrayNest 將重試。"},
    {L"Offline: could not reach Google.", L"離線：無法連線至 Google。"},
    {L"Offline: changes are saved here and will sync when Google is reachable.", L"離線：變更已儲存在此處，待 Google 可連線時會同步。"},
    {L"Google is busy (HTTP %d). Will retry.", L"Google 忙碌 (HTTP %d)。將重試。"},
    {L"Could not read the calendar list (HTTP %d).", L"無法讀取日曆清單 (HTTP %d)。"},
    {L"Could not read events of", L"無法讀取"},
    {L"Google is temporarily unavailable", L"Google 暫時無法使用"},
    {L"Google is temporarily unavailable (HTTP %d).", L"Google 暫時無法使用 (HTTP %d)。"},
    {L"Google refused a change", L"Google 拒絕了變更"},
    {L"Google refused. Press Connect account again to grant the Calendar permission.", L"Google 拒絕。請再次按「連結帳戶」以授予日曆權限。"},
    {L"Google sign-in expired or was revoked. Connect the account again.", L"Google 登入已過期或被撤銷。請重新連結帳戶。"},
    {L"Google rejected the credentials", L"Google 拒絕了這些認證"},
    {L"Check the Client ID and Secret.", L"請檢查用戶端 ID 與密鑰。"},
    {L"Time's up  (%s)", L"時間到  （%s）"},
    {L"%d file in the archive could not be read and was skipped.", L"壓縮檔中有 %d 個檔案無法讀取，已略過。"},
    {L"%d files in the archive could not be read and were skipped.", L"壓縮檔中有 %d 個檔案無法讀取，已略過。"},
    {L"Only calendars you own can be changed here.", L"只能在此變更你擁有的日曆。"},
    {L"The primary calendar cannot be deleted.", L"無法刪除主要日曆。"},
    {L"Enter and save your Client ID and Client Secret first.", L"請先輸入並儲存用戶端 ID 與密鑰。"},
    {L"Network support is not available.", L"網路支援無法使用。"},
    {L"Network support could not be started.", L"無法啟動網路支援。"},
    {L"Could not open a local port for the sign-in.", L"無法為登入開啟本機連接埠。"},
    {L"Could not listen on a local port for the sign-in.", L"無法在登入用的本機連接埠上接聽。"},
    {L"Could not read the local port.", L"無法讀取本機連接埠。"},
    {L"Cancelled.", L"已取消。"},
    {L"The sign-in timed out. Try connecting again.", L"登入逾時。請重新連結。"},
    {L"No answer was received from the browser.", L"未收到瀏覽器的回應。"},
    {L"Could not reach Google to finish the sign-in.", L"無法連線至 Google 以完成登入。"},
    {L"Google did not accept the credentials", L"Google 不接受這些認證"},
    {L"Check the Client ID, the Client Secret and that the OAuth client type is \u201CDesktop app\u201D.", L"請檢查用戶端 ID、用戶端密鑰，以及 OAuth 用戶端類型是否為「桌面應用程式」。"},
    {L"Google Calendar API is not enabled for your Cloud project. Enable it, then connect again (see Help).", L"你的 Cloud 專案未啟用 Google Calendar API。請啟用後重新連結（見說明）。"},
    {L"Connected %s. Switch to Google Calendar mode to see its events.", L"已連結 %s。切換到 Google 日曆模式以查看活動。"},
    {L"Connected, but the account could not be identified (HTTP", L"已連結，但無法識別帳戶 (HTTP"},

    // Stopwatch and timer
    {L"Start the stopwatch, then press the flag to record laps.", L"啟動碼錶，然後按旗標記錄圈數。"},
    {L"Lap %d", L"第 %d 圈"},
    {L"+ Save", L"+ 儲存"},
    {L"Right-click a preset to show its remove button", L"以滑鼠右鍵點選預設可顯示其刪除按鈕"},
    {L"Running timers", L"執行中的計時器"},
    {L"Set a time first", L"請先設定時間"},
    {L"Preset saved", L"預設已儲存"},
    {L"paused", L"已暫停"},
    {L"ends", L"結束於"},

    // Alarms
    {L"No alarms yet. Press + to add one.", L"尚無鬧鐘。按 + 新增一個。"},
    {L"Edit alarm", L"編輯鬧鐘"},
    {L"New alarm", L"新增鬧鐘"},
    {L"No days selected: rings once", L"未選擇日期：響一次"},
    {L"%d min", L"%d 分鐘"},
    {L"%d min ", L"%d 分鐘 "},
    {L"%d h", L"%d 小時"},
    {L"%d h ", L"%d 小時 "},
    {L"%d s", L"%d 秒"},

    // Notes
    {L"No notes yet. Press + to add one.", L"尚無備忘錄。按 + 新增一個。"},
    {L"No matching notes", L"沒有符合的備忘錄"},
    {L"Empty note. Tap the pencil to write or paste something.", L"空白備忘錄。點選鉛筆即可書寫或貼上內容。"},
    {L"%d character", L"%d 個字元"},
    {L"%d characters", L"%d 個字元"},
    {L"%d character  \u00B7  saved automatically", L"%d 個字元  \u00B7  自動儲存"},
    {L"%d characters  \u00B7  saved automatically", L"%d 個字元  \u00B7  自動儲存"},
    {L"Created", L"建立於"},
    {L"Nothing to copy", L"沒有可複製的內容"},
    {L"Note text copied", L"備忘錄內容已複製"},
    {L"Could not access the clipboard", L"無法存取剪貼簿"},
    {L"Note exported", L"備忘錄已匯出"},
    {L"Export note", L"匯出備忘錄"},
    {L"Import calendar", L"匯入日曆"},
    {L"Export calendar", L"匯出日曆"},
    {L"Calendar files (*.zip;*.ics)", L"日曆檔案 (*.zip;*.ics)"},
    {L"iCalendar (*.ics)", L"iCalendar (*.ics)"},
    {L"Markdown (*.md)", L"Markdown (*.md)"},
    {L"TrayNest backup (*.wkbak)", L"TrayNest 備份 (*.wkbak)"},

    // Tasks
    {L"The task list is full", L"待辦事項清單已滿"},
    {L"Click again to delete all tasks", L"再點一次以刪除所有待辦事項"},
    {L"Completed tasks", L"已完成的待辦事項"},
    {L"No tasks yet. Tap + to add one.", L"尚無待辦事項。點選 + 新增一個。"},
    {L"No completed tasks.", L"沒有已完成的待辦事項。"},
    {L"No active tasks.", L"沒有進行中的待辦事項。"},

    // Settings
    {L"General settings", L"一般設定"},
    {L"Notification settings", L"通知設定"},
    {L"Tabs, time format, horizontal position and look", L"索引標籤、時間格式、水平位置與外觀"},
    {L"Notification icon and panel", L"通知圖示與面板"},
    {L"Events, calendars, import and Google sync", L"活動、日曆、匯入與 Google 同步"},
    {L"Sync time now", L"立即同步時間"},
    {L"Syncing time\u2026", L"正在同步時間\u2026"},
    {L"About TrayNest", L"關於 TrayNest"},
    {L"Version", L"版本"},
    {L"Developer", L"開發者"},
    {L"License", L"授權條款"},
    {L"Windhawk Page", L"Windhawk 頁面"},
    {L"GitHub Repo", L"GitHub 儲存庫"},
    {L"Report a bug or suggest a feature", L"回報錯誤或建議功能"},
    {L"A calmer, smarter clock mod for Windows 11 taskbar.", L"更從容、更智慧的 Windows 11 工作列時鐘模組。"},

    // Notification settings
    {L"Notification panel", L"通知面板"},
    {L"Notification icon", L"通知圖示"},
    {L"Off, always shown, or only with notifications", L"關閉、永遠顯示或僅在收到通知時顯示"},
    {L"When notified", L"收到通知時"},
    {L"Icon position", L"圖示位置"},
    {L"Left of the clock", L"時鐘左側"},
    {L"Right of the clock", L"時鐘右側"},
    {L"Separate panel", L"獨立面板"},
    {L"Above TrayNest", L"顯示在 TrayNest 上方"},

    // General settings
    {L"Taskbar previews", L"工作列預覽"},
    {L"Stopwatch / timer next to the clock", L"時鐘旁的碼錶/計時器"},
    {L"Visible tabs", L"可見的索引標籤"},
    {L"Click to show or hide, drag to reorder", L"點選以顯示或隱藏，拖曳以重新排序"},
    {L"Time format", L"時間格式"},
    {L"12-hour", L"12 小時制"},
    {L"24-hour", L"24 小時制"},
    {L"Clock with seconds", L"顯示秒數的時鐘"},
    {L"At the top of the Calendar page", L"在日曆頁面頂端"},
    {L"Panel material", L"面板材質"},
    {L"Acrylic blur", L"壓克力模糊"},
    {L"Simple", L"簡約"},
    {L"Panel horizontal position", L"面板水平位置"},
    {L"Slide along the screen. Right is the default.", L"沿螢幕滑動。預設為右側。"},
    {L"Right edge", L"右邊緣"},
    {L"Left edge", L"左邊緣"},
    {L"%d px from right", L"距右側 %d 像素"},
    {L"Preview layout", L"預覽版面"},
    {L"Side by side", L"並排"},
    {L"Stacked (compact)", L"堆疊（精簡）"},
    {L"Default timer sound", L"預設計時器音效"},
    {L"Default alarm sound", L"預設鬧鐘音效"},
    {L"Backup", L"備份"},
    {L"Notes, tasks, alarms, presets, local calendars", L"備忘錄、待辦事項、鬧鐘、預設、本機日曆"},
    {L"Export\u2026", L"匯出\u2026"},
    {L"Restore\u2026", L"還原\u2026"},
    {L"Language", L"語言"},
    {L"Follow Windows", L"跟隨系統"},

    // Backup and restore
    {L"Backup saved", L"備份已儲存"},
    {L"Could not write the file", L"無法寫入檔案"},
    {L"Export TrayNest data", L"匯出 TrayNest 資料"},
    {L"Restore TrayNest data", L"還原 TrayNest 資料"},
    {L"This is not a TrayNest backup", L"這不是 TrayNest 備份"},
    {L"Replace your notes, tasks, alarms, timer presets and local calendars with this backup?", L"要用此備份取代你的備忘錄、待辦事項、鬧鐘、計時器預設與本機日曆嗎？"},
    {L"The calendars in this backup could not be read", L"無法讀取此備份中的日曆"},
    {L"Backup restored", L"備份已還原"},
    {L"TrayNest backup", L"TrayNest 備份"},
    {L"All files", L"所有檔案"},

    // Time sync
    {L"Time synced", L"時間已同步"},
    {L"Time sync was cancelled", L"時間同步已取消"},
    {L"Time sync failed", L"時間同步失敗"},

    // Notification panel
    {L"Notifications", L"通知"},
    {L"Clear all", L"全部清除"},
    {L"Can\u2019t read Windows notifications", L"無法讀取 Windows 通知"},
    {L"TrayNest couldn\u2019t open the notification list on this PC.", L"TrayNest 無法在此電腦上開啟通知清單。"},
    {L"Open Windows notifications", L"開啟 Windows 通知"},
    {L"No new notifications", L"沒有新通知"},
    {L"Do not disturb is on", L"勿擾模式已開啟"},
    {L"Priority apps only; the rest arrive here silently", L"僅限優先應用程式；其餘通知會在此靜默顯示"},
    {L"Show less", L"顯示較少"},
    {L"Show %d more notification", L"再顯示 %d 則通知"},
    {L"Show %d more notifications", L"再顯示 %d 則通知"},
    {L"Notification", L"通知"},
    {L"SW :", L"碼錶 :"},
    {L"TI :", L"計時 :"},

    // Alert windows
    {L"Alarm  \u2022  ", L"鬧鐘  \u2022  "},
    {L"Timer ended  \u2022  ", L"計時器結束  \u2022  "},
    {L"While you were away", L"你離開期間"},
    {L"You missed 1 alarm or timer", L"你錯過了 1 個鬧鐘或計時器"},
    {L"You missed %d alarms and timers", L"你錯過了 %d 個鬧鐘與計時器"},
    {L"Timer ended", L"計時器結束"},
    {L"%d times", L"%d 次"},
    {L"Snooze %d min", L"%d 分鐘後提醒"},
    {L"+1 min", L"+1 分鐘"},
    {L"+5 min", L"+5 分鐘"},

    // Edit placeholders
    {L"Timer name (optional)", L"計時器名稱（選填）"},
    {L"Alarm name (optional)", L"鬧鐘名稱（選填）"},
    {L"Add title", L"新增標題"},
    {L"Add location", L"新增位置"},
    {L"Calendar name", L"日曆名稱"},
    {L"New calendar name", L"新日曆名稱"},
    {L"iCalendar link (https://\u2026)", L"iCalendar 連結 (https://\u2026)"},
    {L"Client ID", L"用戶端 ID"},
    {L"Client Secret (stored encrypted)", L"用戶端密鑰（加密儲存）"},
    {L"Client ID saved. Type to replace", L"用戶端 ID 已儲存。輸入以取代"},
    {L"Secret saved (encrypted). Type to replace", L"密鑰已儲存（加密）。輸入以取代"},

    // Date patterns (used with the matching Windows locale)
    {L"dddd, MMMM d", L"M月d日 dddd"},
    {L"MMMM yyyy", L"yyyy年M月"},
    {L"ddd, MMM d", L"M月d日 ddd"},
    {L"ddd, MMM d, yyyy", L"yyyy年M月d日 ddd"},
    {L"MMM d", L"M月d日"},
    {L"MMM d, yyyy", L"yyyy年M月d日"},

    // Menu separators and counters that are built from fragments
    {L"+%d more", L"+%d 項"},
    {L"+ %d more", L"+ %d 項"},
    {L" %d more", L" 另外 %d 項"},
    // ---- TrayNest additions: multi-source calendars, notes vault ----
    {L"A link is downloaded once. Use Refresh on that calendar to fetch it again. Export is on each local calendar.", L"連結只會下載一次。使用該行事曆上的「重新整理」可再次取得。每個本機行事曆都有匯出。"},
    {L"Application (client) ID", L"應用程式（用戶端）ID"},
    {L"Backup restored, but notes could not be written", L"備份已還原，但筆記無法寫入"},
    {L"CalDAV (iCloud, Nextcloud, Fastmail, …)", L"CalDAV（iCloud、Nextcloud、Fastmail 等）"},
    {L"CalDAV calendars are managed on the CalDAV server.", L"CalDAV 行事曆在 CalDAV 伺服器上管理。"},
    {L"CalDAV server URL (empty = https://caldav.icloud.com/)", L"CalDAV 伺服器 URL（留空 = https://caldav.icloud.com/）"},
    {L"CalDAV sign-in expired. Enter your password and connect again.", L"CalDAV 登入已過期。請重新輸入密碼並再次連線。"},
    {L"CalDAV username or password was not accepted.", L"CalDAV 使用者名稱或密碼未被接受。"},
    {L"Calendar files (*.zip;*.ics)\\0*.zip;*.ics\\0All files\\0*.*\\0", L"行事曆檔案 (*.zip;*.ics)"},
    {L"Calendar sources", L"行事曆來源"},
    {L"Calendars", L"行事曆"},
    {L"Change…", L"變更…"},
    {L"Check the Application (client) ID, that the app allows public client flows, and that http://localhost is a registered Mobile & desktop redirect URI.", L"請檢查應用程式（用戶端）ID、應用程式是否允許公用用戶端流程，以及 http://localhost 是否已註冊為「行動裝置和桌面應用程式」的重新導向 URI。"},
    {L"Choose a cloud provider first.", L"請先選擇雲端服務商。"},
    {L"Cloud accounts", L"雲端帳號"},
    {L"Connect a %s account first.", L"請先連線 %s 帳號。"},
    {L"Connect a cloud calendar account first.", L"請先連線雲端行事曆帳號。"},
    {L"Connected %s.", L"已連線 %s。"},
    {L"Connected %s. Switch to Outlook mode to see its events.", L"已連線 %s。切換至 Outlook 模式以檢視事件。"},
    {L"Copy the Application (client) ID. Under Authentication add the Mobile and desktop applications platform with redirect URI http://localhost, and turn Allow public client flows to Yes.", L"複製應用程式（用戶端）ID。在「驗證」中新增「行動裝置和桌面應用程式」平台，重新導向 URI 填 http://localhost，並將「允許公用用戶端流程」設為「是」。"},
    {L"Could not create note", L"無法建立筆記"},
    {L"Could not delete note", L"無法刪除筆記"},
    {L"Could not find a CalDAV principal at", L"無法在下列位址找到 CalDAV 主體："},
    {L"Could not open the notes folder", L"無法開啟筆記資料夾"},
    {L"Could not reach Microsoft to finish the sign-in.", L"無法連線到 Microsoft 完成登入。"},
    {L"Could not read CalDAV calendars (HTTP %d).", L"無法讀取 CalDAV 行事曆（HTTP %d）。"},
    {L"Could not read Outlook calendars (HTTP %d). ", L"無法讀取 Outlook 行事曆（HTTP %d）。"},
    {L"Could not read the notes folder", L"無法讀取筆記資料夾"},
    {L"Could not rename note", L"無法重新命名筆記"},
    {L"Could not save note", L"無法儲存筆記"},
    {L"Could not save note (file in use)", L"無法儲存筆記（檔案被占用）"},
    {L"Enter and save your Application (client) ID first (see Help).", L"請先輸入並儲存你的應用程式（用戶端）ID（見說明）。"},
    {L"Enter and save your Application (client) ID first.", L"請先輸入並儲存你的應用程式（用戶端）ID。"},
    {L"Enter and save your CalDAV username and password first.", L"請先輸入並儲存你的 CalDAV 使用者名稱和密碼。"},
    {L"Enter and save your CalDAV username first.", L"請先輸入並儲存你的 CalDAV 使用者名稱。"},
    {L"Enter the Application (client) ID above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Outlook.", L"在上方輸入應用程式（用戶端）ID，按「儲存憑證」，然後按「連線帳號」並在瀏覽器中核准存取。接著將行事曆模式切換為 Outlook。"},
    {L"Enter the server URL, your username / Apple ID and password, press Save credentials, then Connect account.", L"輸入伺服器 URL、使用者名稱 / Apple ID 和密碼，按「儲存憑證」，然後按「連線帳號」。"},
    {L"Enter your CalDAV username and password first", L"請先輸入 CalDAV 使用者名稱和密碼"},
    {L"Import and export (local)", L"匯入與匯出（本機）"},
    {L"Importing calendars and cloud sync setup", L"行事曆匯入與雲端同步設定"},
    {L"Markdown files, editable in any local editor", L"Markdown 檔案，可用任意本機編輯器編輯"},
    {L"Microsoft Graph is busy (HTTP %d). Will retry.", L"Microsoft Graph 繁忙（HTTP %d）。稍後重試。"},
    {L"Microsoft Graph refused a change (HTTP %d). ", L"Microsoft Graph 拒絕了變更（HTTP %d）。"},
    {L"Microsoft Graph refused a delete (HTTP %d). ", L"Microsoft Graph 拒絕了刪除要求（HTTP %d）。"},
    {L"Microsoft Graph refused access to calendars.", L"Microsoft Graph 拒絕存取行事曆。"},
    {L"Microsoft did not accept the sign-in:", L"Microsoft 未接受該登入："},
    {L"Microsoft returned an error:", L"Microsoft 傳回錯誤："},
    {L"Microsoft sign-in did not refresh:", L"Microsoft 登入未能重新整理："},
    {L"Microsoft sign-in expired. Connect the account again.", L"Microsoft 登入已過期。請重新連線帳號。"},
    {L"No calendars in the selected sources.", L"所選來源中沒有行事曆。"},
    {L"Notes folder", L"筆記資料夾"},
    {L"Notes folder changed", L"筆記資料夾已變更"},
    {L"Offline: changes are saved here and will sync when Microsoft Graph is reachable.", L"離線：變更已儲存在本機，恢復連線 Microsoft Graph 後將同步。"},
    {L"Offline: changes are saved here and will sync when the CalDAV server is reachable.", L"離線：變更已儲存在本機，恢復連線 CalDAV 伺服器後將同步。"},
    {L"Offline: could not reach Microsoft Graph.", L"離線：無法連線到 Microsoft Graph。"},
    {L"Offline: could not reach Microsoft to refresh the sign-in.", L"離線：無法連線到 Microsoft 重新整理登入。"},
    {L"Offline: could not reach the CalDAV server.", L"離線：無法連線到 CalDAV 伺服器。"},
    {L"Open App registrations", L"開啟應用程式註冊"},
    {L"Open Apple Account", L"開啟 Apple 帳號"},
    {L"Open Microsoft Entra admin center, App registrations, New registration. Choose accounts in any organizational directory and personal Microsoft accounts, then Register. Add Microsoft Graph delegated permissions Calendars.ReadWrite and User.Read under API permissions.", L"開啟 Microsoft Entra 管理中心，進入「應用程式註冊」並選擇「新註冊」。選擇「任何組織目錄中的帳戶和個人 Microsoft 帳戶」，然後選擇「註冊」。在「API 權限」中新增 Microsoft Graph 委派權限 Calendars.ReadWrite 和 User.Read。"},
    {L"Open folder", L"開啟資料夾"},
    {L"Other servers: Nextcloud https://your-host/remote.php/dav/ , Fastmail https://caldav.fastmail.com/ , Yandex https://caldav.yandex.ru/ , Zoho from Settings > Synchronize > CalDAV, or the CalDAV URL from your provider. Use an app password where the provider requires one.", L"其他伺服器：Nextcloud https://your-host/remote.php/dav/ ，Fastmail https://caldav.fastmail.com/ ，Yandex https://caldav.yandex.ru/ ，Zoho 在「設定 > 同步 > CalDAV」中取得，或使用服務商提供的 CalDAV URL。如服務商要求，請使用應用程式專用密碼。"},
    {L"Outlook Calendar (Microsoft Graph)", L"Outlook 行事曆（Microsoft Graph）"},
    {L"Outlook calendars are managed in the Outlook account.", L"Outlook 行事曆在 Outlook 帳戶中管理。"},
    {L"Password / app-specific password", L"密碼 / 應用程式專用密碼"},
    {L"Password saved (encrypted). Type to replace", L"密碼已儲存（已加密），輸入以取代"},
    {L"Paste both above, press Save credentials, then Connect account and approve access in your browser. Then switch Calendar mode to Google.", L"將兩者貼到上方，按「儲存憑證」，然後按「連線帳號」並在瀏覽器中核准存取。接著將行事曆模式切換為 Google。"},
    {L"Set up CalDAV (iCloud, Nextcloud, Fastmail, Posteo, Yandex, Zoho, …)", L"設定 CalDAV（iCloud、Nextcloud、Fastmail、Posteo、Yandex、Zoho 等）"},
    {L"Set up Outlook Calendar", L"設定 Outlook 行事曆"},
    {L"Show calendars from these sources together.", L"同時顯示這些來源的行事曆。"},
    {L"The CalDAV calendar home is not known yet.", L"尚不清楚 CalDAV 行事曆主目錄。"},
    {L"The CalDAV server URL is not valid.", L"CalDAV 伺服器 URL 無效。"},
    {L"The CalDAV server URL must start with https://.", L"CalDAV 伺服器 URL 必須以 https:// 開頭。"},
    {L"The CalDAV server did not accept the username or password. Check them and connect again.", L"CalDAV 伺服器不接受該使用者名稱或密碼。請檢查後重新連線。"},
    {L"The CalDAV server did not return a calendar home.", L"CalDAV 伺服器未傳回行事曆主目錄。"},
    {L"The CalDAV server did not return the calendar home (HTTP %d).", L"CalDAV 伺服器未傳回行事曆主目錄（HTTP %d）。"},
    {L"The CalDAV server is busy (HTTP %d). Will retry.", L"CalDAV 伺服器繁忙（HTTP %d）。稍後重試。"},
    {L"The CalDAV server refused a change (HTTP %d).", L"CalDAV 伺服器拒絕了變更（HTTP %d）。"},
    {L"The CalDAV server refused a delete (HTTP %d).", L"CalDAV 伺服器拒絕了刪除要求（HTTP %d）。"},
    {L"The Outlook sign-in expired. Connect the account again.", L"Outlook 登入已過期。請重新連線帳號。"},
    {L"Username / Apple ID", L"使用者名稱 / Apple ID"},
    {L"Username saved. Type to replace", L"使用者名稱已儲存，輸入以取代"},
    {L"TrayNest contains no credentials of its own. Yours are stored encrypted for your Windows account and are only sent to the service you connect.", L"TrayNest 本身不包含任何憑證。你的憑證會為你的 Windows 帳戶加密儲存，並且只會傳送給你所連線的服務。"},
    {L"iCalendar (*.ics)\\0*.ics\\0", L"iCalendar (*.ics)"},
    {L"iCloud: open your Apple Account, sign in, and under Sign-In and Security choose App-Specific Passwords. Generate one for TrayNest. Use https://caldav.icloud.com/ as the server URL.", L"iCloud：開啟 Apple 帳號並登入，在「登入與安全性」中選擇「App 專用密碼」，為 TrayNest 產生一組。伺服器 URL 使用 https://caldav.icloud.com/。"},
    // ---- TrayNest additions (continued) ----
    {L"Choose the notes folder", L"選擇筆記資料夾"},
    {L"Read-only calendar. Colour changes are stored locally.", L"唯讀行事曆。顏色變更僅儲存在本機。"},
    {L"Colour changes are stored locally.", L"顏色變更僅儲存在本機。"},
    {L"Server URL, username and password / app-specific password.", L"伺服器 URL、使用者名稱和密碼 / 應用程式專用密碼。"},
    {L"Use your own Microsoft Entra app (public client).", L"使用你自己的 Microsoft Entra 應用程式（公開用戶端）。"},
    {L"Enter your Application (client) ID first", L"請先輸入應用程式（用戶端）ID"},
};

namespace i18n
{
    struct Pack
    {
        std::wstring code;   // "zh-CN"; empty only for the "follow Windows" entry
        std::wstring name;   // native name shown in Settings
        std::vector<std::pair<std::wstring, std::wstring>> entries;
    };

    struct Dict
    {
        // Sorted by the English key, so lookups never allocate.
        std::vector<std::pair<std::wstring, std::wstring>> rows;
    };

    static std::vector<Pack> g_packs;
    static std::wstring g_selected; // empty = follow the Windows UI language
    static std::atomic<Dict *> g_dict{nullptr};
    static std::vector<std::unique_ptr<Dict>> g_alive; // old dictionaries stay valid for concurrent readers
    static std::mutex g_mu;
    static bool g_inited = false;
    static std::atomic<const wchar_t *> g_locale{nullptr};

    static std::wstring TrimW(std::wstring s)
    {
        size_t a = 0, b = s.size();
        while (a < b && iswspace(s[a]))
            ++a;
        while (b > a && iswspace(s[b - 1]))
            --b;
        return s.substr(a, b - a);
    }

    static std::wstring LowerW(std::wstring s)
    {
        for (wchar_t &c : s)
            c = (wchar_t)towlower(c);
        return s;
    }

    // printf conversion specs of a format string, as "<spec>|" tokens (so nothing is
    // matched by accident). %% is recorded as a literal; flags, width, precision and the
    // length modifier are kept as part of the spec. A malformed or incomplete % adds
    // "%!|", which no valid format string produces: a row with one never matches its key.
    static std::wstring Specs(const std::wstring &s)
    {
        std::wstring out;
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] != L'%')
                continue;
            size_t j = i + 1;
            if (j < s.size() && s[j] == L'%')
            {
                out += L"%%|";
                i = j;
                continue;
            }
            while (j < s.size() && s[j] && wcschr(L"-+ #0", s[j]))
                ++j; // flags
            while (j < s.size() && iswdigit(s[j]))
                ++j; // width
            if (j < s.size() && s[j] == L'.')
            {
                ++j;
                while (j < s.size() && iswdigit(s[j]))
                    ++j; // precision
            }
            while (j < s.size() && s[j] && wcschr(L"hljztLwI", s[j]))
                ++j; // length modifier
            while (j < s.size() && iswdigit(s[j]))
                ++j; // I64 / I32
            if (j >= s.size() || !iswalpha(s[j]))
            {
                out += L"%!|"; // incomplete or malformed: never matches a valid format
                i = j;
                continue;
            }
            out.append(s, i, j - i + 1);
            out.push_back(L'|');
            i = j;
        }
        return out;
    }

    static std::wstring Utf8ToWide(const std::string &s)
    {
        if (s.empty())
            return std::wstring();
        UINT cp = CP_UTF8;
        DWORD flags = MB_ERR_INVALID_CHARS;
        int n = MultiByteToWideChar(cp, flags, s.data(), (int)s.size(), nullptr, 0);
        if (n <= 0)
        {
            cp = CP_ACP; // not valid UTF-8: accept a legacy-encoded file rather than dropping it
            flags = 0;
            n = MultiByteToWideChar(cp, flags, s.data(), (int)s.size(), nullptr, 0);
        }
        if (n <= 0)
            return std::wstring();
        std::wstring out((size_t)n, L'\0');
        MultiByteToWideChar(cp, flags, s.data(), (int)s.size(), out.data(), n);
        return out;
    }

    static std::string ReadAllBytes(const std::wstring &path)
    {
        std::string out;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return out;
        LARGE_INTEGER sz{};
        if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && sz.QuadPart <= (1 << 20))
        {
            out.resize((size_t)sz.QuadPart);
            size_t got = 0;
            while (got < out.size())
            {
                DWORD n = 0;
                if (!ReadFile(h, out.data() + got, (DWORD)(out.size() - got), &n, nullptr) || n == 0)
                {
                    out.clear();
                    break;
                }
                got += n;
            }
        }
        CloseHandle(h);
        return out;
    }

    static std::wstring DetectCode()
    {
        const LANGID id = GetUserDefaultUILanguage();
        if (PRIMARYLANGID(id) == LANG_CHINESE)
        {
            switch (SUBLANGID(id))
            {
            case SUBLANG_CHINESE_TRADITIONAL:
            case SUBLANG_CHINESE_HONGKONG:
            case SUBLANG_CHINESE_MACAU:
                return L"zh-TW";
            default:
                return L"zh-CN";
            }
        }
        return L"en";
    }

    static int FindPackLocked(const std::wstring &code)
    {
        for (size_t i = 1; i < g_packs.size(); ++i)
            if (_wcsicmp(g_packs[i].code.c_str(), code.c_str()) == 0)
                return (int)i;
        return -1;
    }

    static bool LoadPackFile(const std::wstring &path, Pack &out)
    {
        std::string raw = ReadAllBytes(path);
        if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB &&
            (unsigned char)raw[2] == 0xBF)
            raw.erase(0, 3);
        std::wstring text = Utf8ToWide(raw);
        if (text.empty())
            return false;
        size_t pos = 0;
        while (pos <= text.size())
        {
            size_t e = text.find(L'\n', pos);
            std::wstring line = text.substr(pos, e == std::wstring::npos ? std::wstring::npos : e - pos);
            pos = (e == std::wstring::npos) ? text.size() + 1 : e + 1;
            if (!line.empty() && line.back() == L'\r')
                line.pop_back();
            if (line.empty() || line[0] == L'#')
                continue;
            const std::wstring low = LowerW(TrimW(line));
            if (low.compare(0, 5, L"code=") == 0 || low.compare(0, 5, L"code:") == 0)
            {
                out.code = TrimW(line.substr(5));
                continue;
            }
            if (low.compare(0, 5, L"name=") == 0 || low.compare(0, 5, L"name:") == 0)
            {
                out.name = TrimW(line.substr(5));
                continue;
            }
            size_t sep = line.find(L'\t');
            size_t skip = 1;
            const bool tabSeparated = sep != std::wstring::npos;
            if (sep == std::wstring::npos)
            {
                sep = line.find(L" => ");
                skip = 4;
            }
            if (sep == std::wstring::npos)
            {
                sep = line.find(L'='); // convenient for simple keys; tab is preferred
                skip = 1;
            }
            if (sep == std::wstring::npos)
                continue;
            // With a tab, leading/trailing spaces are part of the English key ("%d min ",
            // "Alarm  •  ", ...). The convenience separators trim the key.
            std::wstring key = tabSeparated ? line.substr(0, sep) : TrimW(line.substr(0, sep));
            std::wstring value = line.substr(sep + skip);
            // A row whose printf placeholders differ from the English key is dropped,
            // so that text falls back to English instead of being formatted wrongly.
            if (key.empty() || value.empty() || Specs(key) != Specs(value))
                continue;
            out.entries.emplace_back(std::move(key), std::move(value));
        }
        // The saved language code is read back into a 64-character buffer, so keep codes short.
        return !out.code.empty() && out.code.size() <= 32 && !out.entries.empty();
    }

    static void LoadExternalPacksLocked()
    {
        // The packs live in the mod's own storage folder (Windhawk removes it with the mod), in a translations
        // subfolder of the user's SID directory with owner-only access: that storage folder is shared by every
        // Windows user of the PC.
        wchar_t base[MAX_PATH] = {};
        if (!Wh_GetModStoragePath(base, ARRAYSIZE(base)) || !base[0] || usr::UserSid().empty())
            return;
        const std::wstring userDir = std::wstring(base) + L"\\" + usr::UserSid();
        usr::OwnerOnly acl(true);
        if (!acl.Get())
            return;
        CreateDirectoryW(userDir.c_str(), acl.Get());
        const DWORD uat = GetFileAttributesW(userDir.c_str());
        if (uat == INVALID_FILE_ATTRIBUTES || !(uat & FILE_ATTRIBUTE_DIRECTORY))
            return;
        // Also secure an already-existing SID directory; if its DACL cannot be restricted, fail closed.
        if (!SetFileSecurityW(userDir.c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, acl.sd))
            return;
        const std::wstring dir = userDir + L"\\translations";
        CreateDirectoryW(dir.c_str(), acl.Get());
        const DWORD dat = GetFileAttributesW(dir.c_str());
        if (dat == INVALID_FILE_ATTRIBUTES || !(dat & FILE_ATTRIBUTE_DIRECTORY))
            return;
        // Same for the translations folder itself: it inherits the owner-only access, but set it explicitly.
        if (!SetFileSecurityW(dir.c_str(), DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, acl.sd))
            return;

        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((dir + L"\\*.wklang").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            return;
        do
        {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            Pack p;
            if (!LoadPackFile(dir + L"\\" + fd.cFileName, p))
                continue;
            if (p.name.empty())
                p.name = p.code;
            if (FindPackLocked(p.code) >= 0)
                continue; // built-in languages win; rename the file's code to override
            g_packs.push_back(std::move(p));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }

    static void AddBuiltinLocked(const wchar_t *code, const wchar_t *name, const WkLangEntry *table, size_t count)
    {
        Pack p;
        p.code = code;
        p.name = name;
        p.entries.reserve(count);
        for (size_t i = 0; i < count; ++i)
            p.entries.emplace_back(table[i].en, table[i].text);
        g_packs.push_back(std::move(p));
    }

    static std::wstring EffectiveCodeLocked()
    {
        std::wstring code = g_selected.empty() ? DetectCode() : g_selected;
        if (FindPackLocked(code) < 0)
            code = L"en";
        return code;
    }

    static void RebuildLocked()
    {
        const std::wstring code = EffectiveCodeLocked();
        const int idx = FindPackLocked(code);
        auto d = std::make_unique<Dict>();
        if (idx > 0)
        {
            d->rows = g_packs[(size_t)idx].entries;
            std::sort(d->rows.begin(), d->rows.end(),
                      [](const std::pair<std::wstring, std::wstring> &a,
                         const std::pair<std::wstring, std::wstring> &b)
                      { return a.first < b.first; });
            d->rows.erase(std::unique(d->rows.begin(), d->rows.end(),
                                      [](const std::pair<std::wstring, std::wstring> &a,
                                         const std::pair<std::wstring, std::wstring> &b)
                                      { return a.first == b.first; }),
                          d->rows.end());
            // Drop rows whose printf placeholders do not match the English key (a pack row or a future
            // table row): they fall back to English instead of being used with the wrong format.
            d->rows.erase(std::remove_if(d->rows.begin(), d->rows.end(),
                                         [](const std::pair<std::wstring, std::wstring> &a)
                                         { return Specs(a.first) != Specs(a.second); }),
                          d->rows.end());
        }
        g_alive.push_back(std::move(d));
        g_dict.store(g_alive.back().get(), std::memory_order_release);
        // Keep the Windows locale for English/Follow Windows (nullptr = user default) so date,
        // time and font fallback follow the system regional settings as before. Built-in
        // Chinese packs use their locale, and external packs may use their own code if valid.
        const wchar_t *locale = nullptr;
        if (code == L"zh-CN")
            locale = L"zh-CN";
        else if (code == L"zh-TW")
            locale = L"zh-TW";
        else if (code != L"en" && idx > 1 && IsValidLocaleName(g_packs[(size_t)idx].code.c_str()))
            locale = g_packs[(size_t)idx].code.c_str();
        g_locale.store(locale, std::memory_order_release);
    }

    void Init()
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_inited)
            return;
        g_packs.clear();
        Pack autoPack; // index 0: follow Windows
        g_packs.push_back(std::move(autoPack));
        AddBuiltinLocked(L"en", L"English", nullptr, 0);
        AddBuiltinLocked(L"zh-CN", L"简体中文", kLangZhCN, ARRAYSIZE(kLangZhCN));
        AddBuiltinLocked(L"zh-TW", L"繁體中文", kLangZhTW, ARRAYSIZE(kLangZhTW));
        LoadExternalPacksLocked();
        g_inited = true;
        RebuildLocked();
    }

    // English source text in, current-language text out. Unknown text is returned unchanged.
    const wchar_t *Tr(const wchar_t *s)
    {
        if (!s || !*s)
            return s;
        Dict *d = g_dict.load(std::memory_order_acquire);
        if (!d || d->rows.empty())
            return s;
        const std::wstring_view key(s);
        auto it = std::lower_bound(d->rows.begin(), d->rows.end(), key,
                                   [](const std::pair<std::wstring, std::wstring> &a, std::wstring_view b)
                                   { return std::wstring_view(a.first) < b; });
        if (it != d->rows.end() && it->first == s)
            return it->second.c_str();
        return s;
    }

    std::wstring Tr(const std::wstring &s)
    {
        const wchar_t *p = Tr(s.c_str());
        return p == s.c_str() ? s : std::wstring(p);
    }

    // %s + %d substitution, after translating the template (sync summaries).
    // Hand-written instead of _snwprintf: only %s, %d and %% are supported; anything else is copied unchanged.
    std::wstring FmtSI(const wchar_t *en, const std::wstring &value, int n)
    {
        const wchar_t *f = Tr(en);
        const std::wstring num = std::to_wstring(n);
        std::wstring out;
        for (const wchar_t *p = f; p && *p; ++p)
        {
            if (p[0] == L'%' && p[1] == L's')
            {
                out += value;
                ++p;
            }
            else if (p[0] == L'%' && p[1] == L'd')
            {
                out += num;
                ++p;
            }
            else if (p[0] == L'%' && p[1] == L'%')
            {
                out.push_back(L'%');
                ++p;
            }
            else
                out.push_back(*p);
        }
        return out;
    }

    // One %s substitution, after translating the template (for messages that carry a name
    // or an error detail from Windows/Google).
    std::wstring FmtS(const wchar_t *en, const std::wstring &value)
    {
        const wchar_t *f = Tr(en);
        std::wstring out;
        for (const wchar_t *p = f; p && *p; ++p)
        {
            if (p[0] == L'%' && p[1] == L's')
            {
                out += value;
                ++p;
            }
            else
                out.push_back(*p);
        }
        return out;
    }

    const wchar_t *LocaleName()
    {
        return g_locale.load(std::memory_order_acquire);
    }

    // DirectWrite requires a real locale string (nullptr is only valid for the Win32
    // date/time/locale APIs). Use the selected locale, or the current user's locale.
    const wchar_t *DWriteLocale()
    {
        if (const wchar_t *l = g_locale.load(std::memory_order_acquire))
            return l;
        static wchar_t user[LOCALE_NAME_MAX_LENGTH] = L"en-us";
        static const bool once = GetUserDefaultLocaleName(user, ARRAYSIZE(user)) > 0;
        (void)once;
        return user;
    }

    int PackCount()
    {
        std::lock_guard<std::mutex> lk(g_mu);
        return (int)g_packs.size();
    }

    int CurrentPackIndex()
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_selected.empty())
            return 0;
        const int i = FindPackLocked(g_selected);
        return i < 0 ? 0 : i;
    }

    std::wstring CurrentCode()
    {
        std::lock_guard<std::mutex> lk(g_mu);
        return g_selected;
    }

    std::wstring PackName(int i)
    {
        {
            std::lock_guard<std::mutex> lk(g_mu);
            if (i > 0 && i < (int)g_packs.size())
                return g_packs[(size_t)i].name;
        }
        return Tr(L"Follow Windows");
    }

    // 0 = follow Windows; 1 = English; the rest are the built-in and .wklang packs.
    void SetLanguageByIndex(int i)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (i <= 0)
            g_selected.clear();
        else if (i < (int)g_packs.size())
            g_selected = g_packs[(size_t)i].code;
        else
            return;
        RebuildLocked();
    }

    void SetLanguageCode(const std::wstring &code)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_selected = code;
        if (!g_selected.empty() && FindPackLocked(g_selected) < 0)
            g_selected.clear();
        RebuildLocked();
    }

    // Called from the Language row in Settings.
    void CycleLanguage(int dir)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        int n = (int)g_packs.size();
        if (n <= 0)
            return;
        int cur = g_selected.empty() ? 0 : FindPackLocked(g_selected);
        if (cur < 0)
            cur = 0;
        cur = (cur + (dir < 0 ? n - 1 : 1)) % n;
        g_selected = cur == 0 ? std::wstring() : g_packs[(size_t)cur].code;
        RebuildLocked();
    }
}
