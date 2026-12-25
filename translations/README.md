# TrayNest translations / TrayNest 多语言

TrayNest ships with English, Simplified Chinese (`zh-CN`) and Traditional Chinese
(`zh-TW`). Select the language in **Settings → General → Language**, or keep
**Follow Windows**.

TrayNest 内置英文、简体中文（`zh-CN`）和繁体中文（`zh-TW`）。可在
**设置 → 常规设置 → 语言** 中切换，或保留“跟随系统”。

## Add a language without rebuilding / 无需重新编译添加语言

Put a UTF-8 `.wklang` file in the `translations` subfolder of the mod's per-user
Windhawk storage folder:

```text
<Windhawk data>\ModsWritable\mod-storage\<mod id>\<your SID>\translations\
```

On a default install `<Windhawk data>` is `C:\ProgramData\Windhawk` and `<mod id>`
is `external@winklok-multilingual` (or `local@winklok-multilingual` when installed
as a local build); `whoami /user` shows your SID. Restart Explorer or reload the
mod after adding a file. The language then appears in the **Language** list.
Missing rows fall back to English, so a partial translation is valid.

将 UTF-8 编码的 `.wklang` 文件放入 mod 每用户 Windhawk 存储目录下的 `translations`
子目录（默认安装为 `C:\ProgramData\Windhawk\ModsWritable\mod-storage\<mod id>\<你的 SID>\translations\`；
`<mod id>` 通常是 `external@winklok-multilingual`），重启 Explorer 或重新加载 mod
后即可在语言列表中选择。缺失的条目会自动回退英文，因此可以逐步补全。

```text
# Lines starting with # are comments. code and name are required.
code=fr-FR
name=Français

# English source text <TAB> translation
Settings	Paramètres
Calendar	Calendrier
Tasks	Tâches
```

Use a tab between the columns; `English => translation` and `English=translation`
also work. Keep placeholders such as `%d` and `%s` unchanged. With a tab separator,
leading and trailing spaces in the English key are significant; the convenience
separators (`=>` or `=`) trim the key. Rows whose printf placeholders differ from
the English key are ignored.

两列之间使用制表符；也支持 `English => translation` 和 `English=translation`。
请保留 `%d`、`%s` 等占位符不变。使用制表符分隔时，英文 key 的首尾空格有意义；
需要裁剪 key 时请用 `=>` 或 `=`。占位符不一致的条目会被忽略。

## Add a built-in language / 添加内置语言

In the modular sources, translation tables live in `src/i18n.cpp`. Copy
`kLangZhCN` or `kLangZhTW`, translate the right-hand column, then add one line in
`i18n::Init()` and regenerate `WinKlok.wh.cpp` with `python tools/amalgamate.py`.
(For the single-file release, the same tables live in `WinKlok.wh.cpp`.)

复制 `src/i18n.cpp` 中的 `kLangZhCN` 或 `kLangZhTW`，翻译右侧列，然后在
`i18n::Init()` 中添加一行，再用 `python tools/amalgamate.py` 重新生成 `WinKlok.wh.cpp`。

```cpp
AddBuiltinLocked(L"fr-FR", L"Français", kLangFrFR, ARRAYSIZE(kLangFrFR));
```

To add a new string, add one row to each language table. Unknown text stays in
English, so existing translations keep working. UI labels drawn through `Text()`
are translated automatically; user data (event titles, note text, account names,
etc.) is drawn with `TextRaw()` and is never translated.

新增界面文字时，在每个语言表中添加一行即可；未翻译的文字保持英文，不会影响已有翻译。
通过 `Text()` 绘制的界面标签会自动翻译；事件标题、笔记正文、账号名等用户数据使用
`TextRaw()`，不会被翻译。

## Notes / 说明

- Date patterns such as `dddd, MMMM d` are Windows date format strings and are
  translated through the same tables.
- Weekday and month names follow the locale of the selected language.
- Event titles, task text and other user data are never translated.

- `dddd, MMMM d` 等日期格式使用 Windows 日期格式字符串，也同样通过翻译表翻译。
- 星期和月份名称跟随所选语言对应的区域设置。
- 事件标题、任务内容等用户数据不会被翻译。
