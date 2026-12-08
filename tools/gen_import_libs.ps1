# ============================================================================
#  gen_import_libs.ps1
#
#  SeetaFace6 官方 Windows 版本只发布 *.dll，没有 MinGW/ld 需要的导入库 (*.a)。
#  本脚本用 MinGW 自带的 objdump + dlltool，从 DLL 的【导出表】生成导入库：
#        SeetaFace6\lib\libSeetaFaceDetector600.dll -> libSeetaFaceDetector600.a
#  生成的 .a 作用等同于 Linux 版同目录下的 .so。
#
#  关键点（踩过的坑，不要随意改动）：
#   1) 必须读取 PE 导出表，而不是 nm 的符号表。nm 会把非导出的内部符号也列出来，
#      用这些符号生成的导入库会在运行时报 0xC0000139（程序无法正常启动）。
#   2) 只收录 C++ 修饰名 (_Z...)，跳过 .bss / __CTOR_LIST__ 等节区符号，
#      以及 GCC 局部克隆后缀（xxx.isra.495）这类含 '.' 的非法符号。
#   3) 不收录 C 运行时符号（__imp_strlen 等），否则会和 libmsvcrt 冲突。
#
#  用法（在任意目录执行均可）：
#      powershell -NoProfile -ExecutionPolicy Bypass -File tools\gen_import_libs.ps1
#  可指定 MinGW 路径：
#      ... -File tools\gen_import_libs.ps1 -MingwBin "D:\Qt\Tools\mingw730_64\bin"
# ============================================================================
param(
    [string]$MingwBin = "",
    [string]$LibDir   = ""
)

$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrEmpty($LibDir)) { $LibDir = Join-Path $projectRoot 'SeetaFace6\lib' }

# ---- 1. 定位 MinGW 工具链 -------------------------------------------------
if ([string]::IsNullOrEmpty($MingwBin)) {
    foreach ($c in @('D:\Qt\Tools\mingw730_64\bin', 'C:\Qt\Tools\mingw730_64\bin',
                     'D:\Qt\Tools\mingw530_32\bin', 'C:\Qt\Tools\mingw530_32\bin')) {
        if ((Test-Path (Join-Path $c 'dlltool.exe')) -and (Test-Path (Join-Path $c 'objdump.exe'))) {
            $MingwBin = $c; break
        }
    }
}
if ([string]::IsNullOrEmpty($MingwBin) -or -not (Test-Path (Join-Path $MingwBin 'dlltool.exe'))) {
    Write-Error "未找到 MinGW 工具链（需要 dlltool.exe / objdump.exe）。请用 -MingwBin 指定路径。"
}
$objdump = Join-Path $MingwBin 'objdump.exe'
$dlltool = Join-Path $MingwBin 'dlltool.exe'
Write-Host "MinGW : $MingwBin"
Write-Host "LibDir: $LibDir"
Write-Host ""

# 读取 PE 导出表，返回 “导出名 + 序号(0 起)” 的有序列表
function Get-PeExports($dllPath) {
    $txt = @(& $objdump -p $dllPath 2>$null)
    $nExp = 0
    foreach ($l in $txt) {
        if ($l -match 'Export Address Table\s+([0-9a-fA-F]+)\s*$') { $nExp = [Convert]::ToInt32($Matches[1], 16); break }
    }
    $start = ($txt | Select-String '^\[Ordinal/Name Pointer\] Table').LineNumber
    $result = New-Object System.Collections.Generic.List[object]
    if (-not $start) { return $result }
    $limit = [Math]::Min($txt.Count - 1, $start + $nExp + 5)
    for ($i = $start; $i -le $limit; $i++) {
        if ($txt[$i] -match '^\s*\[\s*(\d+)\]\s+(\S+)\s*$') {
            $result.Add([pscustomobject]@{ Index = [int]$Matches[1]; Name = $Matches[2] })
        }
    }
    return $result
}

$symbolFilter = '^_Z\S+$'
$badSuffix    = '\.[A-Za-z0-9_]+$'

# ---- 2. 逐个 DLL 生成导入库 ------------------------------------------------
$dlls = @(Get-ChildItem -Path $LibDir -Filter '*.dll' | Sort-Object Name)
if ($dlls.Count -eq 0) { Write-Error "在 $LibDir 中没有找到任何 DLL" }

$okCount = 0
foreach ($dll in $dlls) {
    $base   = $dll.BaseName
    $def    = Join-Path $LibDir "$base.def"
    $tmpOut = Join-Path $LibDir "$base.a.tmp"
    $impLib = Join-Path $LibDir "$base.a"

    $exports = Get-PeExports $dll.FullName
    $symbols = @($exports | Where-Object { $_.Name -match $symbolFilter -and $_.Name -notmatch $badSuffix } |
                 Select-Object -ExpandProperty Name -Unique)
    if ($symbols.Count -eq 0) {
        Write-Warning "跳过 $($dll.Name)：导出表中没有 C++ 符号"
        continue
    }

    # 写 .def（ASCII + CRLF）
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine("LIBRARY $($dll.Name)")
    [void]$sb.AppendLine("EXPORTS")
    foreach ($s in $symbols) { [void]$sb.AppendLine("    $s") }
    [System.IO.File]::WriteAllText($def, $sb.ToString(), [System.Text.Encoding]::ASCII)

    & $dlltool -d $def -l $tmpOut -D $dll.Name
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $tmpOut)) { Write-Error "dlltool 处理 $($dll.Name) 失败" }
    Move-Item -Force $tmpOut $impLib
    Remove-Item -Force $def -ErrorAction SilentlyContinue

    Write-Host ("  {0,-34} 导出名 {1,5} 个 -> {2}  ({3} symbols)" -f $dll.Name, $exports.Count, (Split-Path -Leaf $impLib), $symbols.Count)
    $okCount++
}

Write-Host ""
Write-Host "完成：共生成 $okCount 个导入库 (.a)"

# ---- 3. 生成 libseeta_bridge.a（纯 ASCII 的库搜索锚点） ---------------------
# 说明：qmake 与 mingw32-make 在含中文的路径下会破坏 -L 参数，
# 因此 .pro 里使用 -L"deps"（build\deps 是指向本目录的 ASCII 目录联接）。
# libseeta_bridge.a 是一个只含空符号的静态库，作用是把链接器的工作目录
# 拉进 build\deps，使其余 -l 参数能正确找到 *.a。
$stubDir = Join-Path $env:TEMP ("seeta_bridge_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $stubDir | Out-Null
$stubC   = Join-Path $stubDir 'bridge.c'
$stubO   = Join-Path $stubDir 'bridge.o'
[System.IO.File]::WriteAllText($stubC, "void __seeta_bridge_anchor(void) { }" + [Environment]::NewLine, [System.Text.Encoding]::ASCII)

$gcc  = Join-Path $MingwBin 'gcc.exe'
$ar   = Join-Path $MingwBin 'ar.exe'
$bridge = Join-Path $LibDir 'libseeta_bridge.a'
Remove-Item -Force $bridge -ErrorAction SilentlyContinue
& $gcc -c -o $stubO $stubC
& $ar rcs $bridge $stubO
Remove-Item -Recurse -Force $stubDir -ErrorAction SilentlyContinue
Write-Host ("  生成锚点静态库 {0}" -f (Split-Path -Leaf $bridge))
