# TrayNest

> **TrayNest — an unofficial multilingual fork of [WinKlok](https://github.com/shifting-whistler/WinKlok) by Shifting Whistler.**
> It adds UI localization (English, 简体中文, 繁體中文) and external `.wklang` language packs,
> multi-source calendars (Local / Google / CalDAV / Outlook) and local Markdown notes.
> Do not enable TrayNest together with the official WinKlok mod; both replace the same taskbar clock.
> 请勿与官方 WinKlok 同时启用；两者都会接管任务栏时钟。

**A multifunctional notification center replacement mod for Windows 11 — multilingual fork.**

TrayNest replaces the stock date/time flyout with a fast, native, Fluent-styled panel that
combines a **Calendar, Stopwatch, Timer, Alarm, Tasks, Notes** and **Settings** in one place, plus its own **notification panel**, and puts
live stopwatch and timer previews right next to the taskbar clock.

TrayNest is developed on the **`i18n-zh`** branch. On top of upstream WinKlok it adds:

* **Multilingual UI**: English, 简体中文, 繁體中文, plus external `.wklang` language packs;
* **All calendar sources together**: Local, Google, CalDAV and Outlook calendars, with multiple accounts per cloud provider;
* **Local Markdown notes**: notes are plain `.md` files in a local folder (default `Documents\WinKlok Notes`), editable in Obsidian, VS Code, Typora and other editors;
* **Modular sources & docs**: readable `src/` translation units (merged back into `WinKlok.wh.cpp`) and project documentation under `docs/`.

## Quick links

<table style="margin-left: auto; margin-right: auto; border-collapse: collapse; text-align: center; font-family: sans-serif;" align="center">
  <tbody>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Get this fork</td>
      <td style="padding: 10px 20px;"><a href="https://github.com/xuzhunzhi/TrayNest/blob/i18n-zh/WinKlok.wh.cpp" target="_blank"><code>WinKlok.wh.cpp</code> from the <code>i18n-zh</code> branch</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Get Windhawk</td>
      <td style="padding: 10px 20px;"><a href="https://windhawk.net/" target="_blank">Download Windhawk</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Source code</td>
      <td style="padding: 10px 20px;"><a href="https://github.com/xuzhunzhi/TrayNest/tree/i18n-zh" target="_blank">Browse the <code>i18n-zh</code> branch</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Documentation</td>
      <td style="padding: 10px 20px;"><a href="docs/README.md">docs/ — architecture, features, build and status</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Upstream TrayNest</td>
      <td style="padding: 10px 20px;"><a href="https://windhawk.net/mods/winklok" target="_blank">Official Windhawk page</a> / <a href="https://github.com/shifting-whistler/WinKlok" target="_blank">shifting-whistler/WinKlok</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">GitHub repository</td>
      <td style="padding: 10px 20px;"><a href="https://github.com/xuzhunzhi/TrayNest" target="_blank">xuzhunzhi/TrayNest</a></td>
    </tr>
    <tr style="border-bottom: 1px solid #ddd;">
      <td style="padding: 10px 20px; font-weight: bold;">Issues and suggestions</td>
      <td style="padding: 10px 20px;"><a href="https://github.com/xuzhunzhi/TrayNest/issues" target="_blank">Report a bug or suggest an improvement</a></td>
    </tr>
    <tr>
      <td style="padding: 10px 20px; font-weight: bold;">License</td>
      <td style="padding: 10px 20px;"><a href="https://www.gnu.org/licenses/gpl-3.0.html" target="_blank">GNU General Public License v3.0 or later</a></td>
    </tr>
  </tbody>
</table>


## A look at TrayNest

### 1. The full desktop

<p align="center">
  <img src="Images/desktopv1.3.0.png" alt="TrayNest open on the Windows 11 desktop" width="100%">
</p>

### 2. Right there on the taskbar

Ever felt tired of moving those bulky floating panels just for a stopwatch or timer ? No worries, now they are displayed directly on the taskbar.

<table align="center">
<p align="center">
  <img src="Images/modetable.jpg" alt="TrayNest open on the Windows 11 desktop" width="100%">
</p>
</table>

### 3. Inside the panel



<table>
  <tr>
    <td width="33.33%"><img src="Images/rowmono.png" alt="panel row 1" width="100%"></td>
 </tr>
 <tr>
  <td width="33.33%"><img src="Images/rowtwo.png" alt="panel row 2" width="100%"></td>
 </tr>
 <tr>
  <td width="33.33%"><img src="Images/rowtri.png" alt="panel row 3" width="100%"></td>
 </tr>

</table>

## Features

### Calendar
* Month, year and decade views, with smooth vertical month scrolling like the Windows calendar.
* Today and the selected date are marked with your accent colour.
* **Events**: a thin ring of coloured segments around every date that has events, a hover card (up to five events, then "+N more"), and a double-click editor with all-day, start/end, title, description, location, colour and **Repeat** (for local calendars: none, daily, weekly, monthly or yearly, kept at the same wall-clock time across daylight saving). When you edit a repeating event, choose **This event** (only that occurrence, which can get a repetition of its own) or **All events** (the whole series; set Repeat to None to stop repeating) at the top of the editor. Each local calendar (Settings > Calendar settings) can make new events repeat yearly by default, handy for birthdays and anniversaries.
* **Local calendars**: any number of local calendars (with a protected *TrayNest (default)* calendar), import of Google Takeout ZIPs, `.ics` files and iCalendar links (duplicate-safe, edits are kept), and `.ics` export.
* **Google Calendar** (Settings > Calendar settings): two-way sync with your own Google Cloud OAuth Desktop client. Multiple accounts are supported. Calendars you own can be deleted (the primary one can be emptied) from the same page; this needs the full `calendar` scope, see the Help section there.
* **CalDAV**: iCloud (with an app-specific password), Nextcloud/ownCloud, Fastmail, mailbox.org, Posteo, Yandex, Zoho, Synology, Radicale, Baïkal, SOGo, Zimbra and other CalDAV servers. Enter the server URL, username and password; calendars and events sync both ways. Any number of CalDAV accounts can be added (different servers and usernames), each managed with its own Disconnect and Sync entries.
* **Outlook Calendar** (Microsoft Graph): two-way sync with your own Microsoft Entra public-client app. Multiple accounts are supported.
* **All sources and accounts together**: Local, Google, CalDAV and Outlook calendars and every connected account are shown in the same month grid, day list and hover card. Calendar rows, hover cards and events show the platform and account they belong to. In Settings > Calendar settings, use the *Calendar sources* chips to show or hide each source; each cloud provider supports multiple accounts, and connecting a cloud account turns its source on automatically.
* **Note on credentials**: this fork contains no OAuth client IDs or secrets of its own. Each cloud provider uses the client/app you create and save (encrypted locally with DPAPI for your Windows account); you can disconnect each account independently from Settings > Calendar settings.
* A **+** button on the date row adds an event for the selected day, a target button next to the month arrows jumps to today, and an optional clock with seconds can be shown at the top (Settings > General).
* Week numbers sit in a narrow column on the left and can be switched off in Calendar settings. The first day of the week and the first week of the year follow your Windows regional settings (no hard-coded ISO or Sunday rules).

### Stopwatch
* Centisecond precision, up to 200 laps (the newest lap is always on top) and a smooth lap list.
* Keeps running while the panel is closed and shows a live preview next to the clock.

### Timer
* Hours / minutes / seconds pickers, optional timer names and one-click presets you can save and remove.
* Run several timers at once. The most recently touched timer is shown beside the clock. When a timer ends, its popup offers **+1m** / **+5m** to keep going.

### Alarm
* Repeat on any days, custom label, snooze length and one of nine built-in sounds with live audition.
* The sound and snooze length you pick become the defaults for your next alarm.
* If an alarm or timer came due while the PC was off or asleep, it never rings late. One popup lists
  everything you missed, with dates and times.

### Tasks
* A minimal task list: **+** drops down the input (cursor ready, Enter adds), the trash icon deletes all tasks (two clicks to confirm).
* Slim cards with the date and time each task was created; edit or delete a task from its card.
* View: All / Active / Done. Finished tasks sink under a dimmed *Completed tasks* heading with its own Delete button.

### Notification panel
* The taskbar bell opens TrayNest's own notification panel instead of the Windows one: notifications grouped by app, relative times, dismiss one, dismiss a whole app, clear all, click to open the app.
* The icon can be left or right of the date and time, and can be always on, off, or shown only while there are notifications. It shows the number of waiting notifications. A **Do not disturb** button (a bell with a strike through it) next to the settings gear switches Windows' own Do not disturb on and off, in the same *Priority only* mode as Windows: apps on your Windows priority list can still notify you, every other app is silenced. Your priority list is never changed, and the button follows what Windows is really applying (including automatic rules and focus sessions). Notifications slide out when dismissed and the panel scrolls with the same momentum as the main panel.
* In Settings > Notification settings choose **Separate panel** (the bell opens it on its own) or **Above TrayNest**: then the clock opens the TrayNest panel with the notifications stacked above it, sliding in from the right like the native flyout. A chevron in the tab bar folds the TrayNest panel into a slim strip so the notifications extend, and back (remembered).
* Notifications are read locally from the Windows notification database (read-only copy, nothing leaves your PC). If Windows ever blocks that, the panel says so and offers the native one.

### Notes
* Any number of notes, saved automatically as plain **Markdown files** in a local folder (default `Documents\WinKlok Notes`; change it in Settings > General), so Obsidian, VS Code, Typora or any local editor can read and edit them directly. Existing notes from older versions are exported to `.md` once; outside edits are picked up automatically, and a save that races with an external edit keeps both versions as a `(conflict ...)` copy.
* A rich preview of Markdown and LaTeX maths.
* **Paste from ChatGPT, Gemini, Google and the web and keep the structure**: headings, lists,
  tables, block quotes, code blocks, links and equations are converted to Markdown as you paste.
* Links in the preview are clickable (only the link itself), plain URLs are detected automatically.
* One-tap **Copy** button for the whole note body (the title is not included), adjustable text size, **search** (Ctrl+F) over the note list and **Export** of a note as a .md file.

### Settings
* Settings is split into **General**, **Notification** and **Calendar** pages.
* General: taskbar previews, **Language** (Follow Windows / English / 简体中文 / 繁體中文 / external packs), which tabs are shown (drag them to reorder), preview layout, 12/24-hour time (applied everywhere), clock with seconds, panel material (acrylic or simple), default timer / alarm sounds, the **panel horizontal position**, the **notes folder** (Markdown files) and backup / restore.
* The panel opens in the corner next to the clock (below the taskbar when the taskbar is at the top). The position slider moves it along the screen in single-pixel steps, up to the left edge (useful on ultrawide screens); the notification stack then rises from the taskbar instead of sliding in from the edge.
* **Backup and restore** of your notes (from the Markdown notes folder), tasks, alarms, timer presets and local calendars in one file (Settings > General). Cloud calendar caches, sync queues and credentials (Google / CalDAV / Outlook) are never included.
* **Sync time now** (Windows asks for administrator permission whenever it is needed).
* A compact **About** card with the version, developer, project links and a bug / feature request button.


---

## First-run defaults
Notification icon on (left of the clock) when the Windows bell was showing (off otherwise), taskbar previews on, language following Windows (简体中文 on Chinese Windows), time format following Windows, acrylic blur, side-by-side layout, the *Windows Alarm* tone for both timers and alarms, and notes stored in `Documents\WinKlok Notes` (changeable in Settings > General).

## Getting started
1. Download `WinKlok.wh.cpp` from the [`i18n-zh` branch](https://github.com/xuzhunzhi/TrayNest/blob/i18n-zh/WinKlok.wh.cpp) and install it in Windhawk as a local/manual mod (or install it from a local checkout with `windhawk-cli.exe mod install --file WinKlok.wh.cpp`).
2. Enable **TrayNest Multilingual** in Windhawk. Do **not** enable the official TrayNest mod at the same time: both replace the taskbar clock.
3. TrayNest takes over the taskbar clock within a second or so. If the clock does not change, restart
   Windows Explorer from Task Manager.
4. Open the panel, then choose your language in **Settings > General > Language** if needed.

## Tips
* Scroll over the tab bar to reveal more tabs, or click a tab to slide it to the centre.
* Right-click a timer preset to reveal its remove button.
* TrayNest always hides the Windows notification bell while it runs. Its own notification icon is optional: turn it off in Settings and, with *Above TrayNest*, the clock still opens the notifications together with the panel.
* Notes are plain Markdown files: open the notes folder from Settings > General > **Open folder** and edit them in any external editor; TrayNest refreshes the list automatically. If an outside edit races with saving, both versions are kept (one with a `(conflict ...)` suffix).
* Cloud calendars are optional: local calendars, tasks and notes work without any account. Only configure the providers you use.

## Compatibility
* Windows 11 with the XAML taskbar, 64-bit only.
* Do not combine with the official TrayNest mod or other mods that rebuild the taskbar clock area (for example *Taskbar Clock
  Customization*) until you have verified they coexist.
* Notes require a local folder you can write to (default `Documents\WinKlok Notes`); only UTF-8 `.md` files up to 2 MiB are read, and files with unsupported encodings are left untouched.
* Cloud calendar sync requires network access and your own OAuth client / app password for each provider; no credentials are bundled in the mod.
* The panel always rests next to the taskbar (above a bottom taskbar, below a top one), even when it is set to auto-hide (it keeps clear of the area the taskbar occupies when shown).
* TrayNest does not change the taskbar height. Use the *Taskbar height and icon size* mod for that.
* To turn TrayNest off, disable the mod in Windhawk: the taskbar clock goes back to Windows immediately.
* If something misbehaves, enable logging for this mod in Windhawk and check the log.

## Languages

English, 简体中文 and 繁體中文 are built in. Choose one in **Settings > General > Language**,
or keep **Follow Windows**.

To add another language without rebuilding, put a UTF-8 `.wklang` file in the `translations`
subfolder of the mod's per-user Windhawk storage directory
(`<Windhawk data>\ModsWritable\mod-storage\<mod id>\<your SID>\translations\`), then restart
Explorer or reload the mod. The file starts with `code=xx-XX` and `name=...`, followed by one
`English text<TAB>translation` pair per line. Missing rows fall back to English. printf
placeholders (`%s`, `%d`, ...) must match the English key, and a literal percent sign is
written `%%`; rows with different placeholders are ignored.

内置英文、简体中文和繁体中文。可在 **设置 > 常规设置 > 语言** 中切换，或保留“跟随系统”。
如需添加其他语言，将 UTF-8 `.wklang` 文件放入 mod 每用户 Windhawk 存储目录下的 `translations`
子目录，然后重启 Explorer 或重新加载 mod；缺失条目会自动回退英文。译文中的 printf 占位符
（`%s`、`%d` 等）必须与英文 key 一致，字面百分号写 `%%`；占位符不一致的条目会被忽略。
See [`translations/README.md`](translations/README.md) for details. / 详见 [`translations/README.md`](translations/README.md)。

## For developers
* This fork lives on the `i18n-zh` branch; `main` tracks upstream v1.3.0. Full project documentation, organized by topic, starts at [`docs/README.md`](docs/README.md): architecture, feature modules (multi-source calendars and accounts, Markdown notes, notifications, UI), build instructions, current state and roadmap.
* Modular C++ sources live under `src/`, one module per concern: engine and persistence
  (`engine.*`), translations (`i18n.*`), taskbar XAML integration (`taskbar.*`), native UI primitives (`ui_core.*`,
  `ui_window.h`), sound synthesis (`sound.*`), rich-text and LaTeX engine (`rich_text.*`),
  calendar (`calendar_core.*` plus `calendar_google.cpp`, `calendar_caldav.cpp`,
  `calendar_outlook.cpp` providers), panel pages (`panel_window.h`, `panel.cpp`,
  `flyout_window.h`), notifications (`notifications_db.*`, `notif_window.h`, `notifications.cpp`),
  alerts (`alerts.*`), time sync (`time_sync.*`) and Windhawk entry points (`entry.cpp`).
* `WinKlok.wh.cpp` is the generated single-file mod required by Windhawk. Edit `src/`, then run
  `python tools/amalgamate.py` to rebuild it; `python tools/amalgamate.py --check` verifies it is
  up to date. The same sources also compile as separate translation units (see [`docs/development/building.md`](docs/development/building.md) for the Windhawk clang flags and checks).
* UI strings are English source keys translated at draw time in `src/i18n.cpp` (`kLangZhCN` / `kLangZhTW`). Add new UI text to both tables, use `Text()` for UI labels and `TextRaw()` for user data, and see [`translations/README.md`](translations/README.md) for external `.wklang` packs. Language is stored under the `language` setting key.
* Rendering is plain Win32 + Direct2D/DirectWrite. There is no browser engine and no external asset.
* Alarm sounds are synthesised at runtime into in-memory WAV buffers, so nothing needs to be shipped.
* The pasted-HTML to Markdown converter lives next to the Notes editor and understands the clipboard
  *HTML Format* produced by modern browsers and chat apps.
* The fork is tested by compiling all `src/*.cpp` translation units to a DLL, syntax-checking the generated single `WinKlok.wh.cpp`, and checking `amalgamate.py --check`; there is no automated test suite for cloud accounts or UI interaction yet.
* Contributions, bug reports and ideas are welcome on GitHub.

## Contributing and support

Bug reports, compatibility notes, ideas, and pull requests are welcome in the [GitHub Issues](https://github.com/xuzhunzhi/TrayNest/issues) and [repository](https://github.com/xuzhunzhi/TrayNest).

Made by **Shifting Whistler**. This unofficial multilingual fork is maintained by **XuZhunzhi**.

---

TrayNest is free and open-source software licensed under **GPL-3.0-or-later**. See the [full licence text](https://www.gnu.org/licenses/gpl-3.0.html) for the terms.

