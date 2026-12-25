# 构建与验证

## 仓库与生成关系

```
src/                        多文件源码（修改这里）
tools/amalgamate.py         合并脚本
WinKlok.wh.cpp              生成物：Windhawk 实际编译/发布的单文件
```

- `WinKlok.wh.cpp` 顶部必须保留 `// ==WindhawkMod==` 与内置 README，因此元数据单独放在 `src/00_windhawk_meta.inc`，由 `amalgamate.py` 放在最前面。
- `src/winklok.h` 放公共 include；各 `.h` 放类型/声明；各 `.cpp` 放实现。
- **不要直接编辑 `WinKlok.wh.cpp`**；改 `src/` 后重新生成。

## 合并（单文件发布物）

```powershell
python tools/amalgamate.py            # 重新生成 WinKlok.wh.cpp
python tools/amalgamate.py --check    # 检查 WinKlok.wh.cpp 是否落后于 src/
```

`tools/amalgamate.py` 顶部的 `HEADERS` 和 `SOURCES` 列表决定顺序：

- 先按依赖顺序输出所有 header（去掉 `#pragma once` 和相对 `#include "..."`），再依次输出 `.cpp`（同样去掉本地 include）；
- 因此源文件里不要依赖 C/C++ 预处理器之外的一些“超单文件”特性；所有跨文件声明必须由前面已输出的 header 提供；
- 新增 `.h` / `.cpp` 时务必把文件名加入 `HEADERS` / `SOURCES` 对应位置，并确认 `amalgamate.py --check` 通过。

## 使用 Windhawk 自带 clang 做编译检查

本机 Windhawk 安装路径下自带 clang 20.1.3（`C:\Program Files\Windhawk\Compiler\bin\clang++.exe`）与 `C:\Program Files\Windhawk\Compiler\include`（包含 `windhawk_utils.h` / `windhawk_api.h` / WinRT 头文件）。基线编译参数：

```powershell
$clang = 'C:\Program Files\Windhawk\Compiler\bin\clang++.exe'
$inc   = 'C:\Program Files\Windhawk\Compiler\include'
$flags = @(
  '-x','c++','-std=c++23','-target','x86_64-w64-mingw32',
  '-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
  '-D_WIN32_IE=0x0A00','-DNTDDI_VERSION=0x0A000008','-D__USE_MINGW_ANSI_STDIO=0',
  '-DWH_MOD','-DWH_EDITING','-include','windhawk_api.h','-I',$inc,'-I','src'
)
```

### 1) 单文件语法检查

```powershell
& $clang @flags -fsyntax-only WinKlok.wh.cpp
```

完整目标文件：

```powershell
& $clang @flags -c -o "$env:TEMP\winklok.o" WinKlok.wh.cpp
```

### 2) 多翻译单元编译与链接（推荐同时做）

```powershell
$outdir = Join-Path $env:TEMP 'wk_build'
New-Item -ItemType Directory -Force $outdir | Out-Null
$objs = @()
foreach ($f in Get-ChildItem src -Filter *.cpp) {
  $o = Join-Path $outdir ($f.BaseName + '.o')
  & $clang @flags -c -o $o $f.FullName
  if ($LASTEXITCODE -ne 0) { throw "compile failed: $($f.Name)" }
  $objs += $o
}
$libs = '-lcomctl32','-lole32','-loleaut32','-lruntimeobject','-luser32','-lgdi32',
        '-ld2d1','-ldwrite','-ldwmapi','-lwinmm','-lshell32','-ladvapi32','-lwinhttp','-lcomdlg32'
& $clang -shared -target x86_64-w64-mingw32 -o (Join-Path $outdir 'winklok_mod.dll') @objs @libs
```

`@compilerOptions` 在 `src/00_windhawk_meta.inc` 顶部，添加新系统库依赖时需同步更新。

## 验证范围（当前）

- 已通过：所有 `src/*.cpp` 单独编译、链接成 DLL、`WinKlok.wh.cpp` 单文件语法/对象编译、`amalgamate.py --check`。
- **未包含**：自动化的真实 Google/CalDAV/Outlook 账号联调、网络协议录制回放、UI 交互自动化；仓库目前没有 tests/ 目录。云服务商改动后需要人工在 Windhawk 中装模组并用真实账号测试。
- 运行环境：Windows 11 x64，Windhawk 已安装；测试时可启用 Windhawk 自身日志（`Wh_Log` 输出）帮助定位任务栏/日历问题。
