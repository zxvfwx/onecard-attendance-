# ============================================================================
#  deploy.ps1 —— 给任意构建产物补齐 Qt 运行时依赖
#
#  为什么需要它：
#    qmake 只负责编译链接，不会把 Qt 的 DLL 拷到 exe 旁边。
#    直接用资源管理器双击 exe 会报「找不到 Qt5Cored.dll / Qt5Core.dll」。
#    在 Qt Creator 里点“运行”能跑，是因为 IDE 帮忙设了 PATH。
#
#  什么时候用：
#    * 在 Qt Creator 里构建完之后，想让 exe 能双击运行
#    * 从别人那拿到构建目录，想补全依赖
#
#  用法：
#    powershell -NoProfile -ExecutionPolicy Bypass -File tools\deploy.ps1
#    ... deploy.ps1 -Exe build\debug\AttendanceCardSystem.exe
#    ... deploy.ps1 -Exe build\release\AttendanceCardSystem.exe -Dist
#
#  参数：
#    -Exe      要部署的 exe（默认自动找 build\release 再找 build\debug）
#    -QtBin    Qt 的 bin 目录
#    -Dist     同时在 dist\ 下生成一份干净的可拷贝目录
# ============================================================================
param(
    [string]$Exe    = "",
    [string]$QtBin  = "D:\Qt\5.12.0\mingw73_64\bin",
    [string]$MingwBin = "D:\Qt\Tools\mingw730_64\bin",
    [switch]$Dist
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot

# ---- 1. 定位 exe -----------------------------------------------------------
if ([string]::IsNullOrEmpty($Exe)) {
    foreach ($cand in @("build\release\AttendanceCardSystem.exe",
                        "build\debug\AttendanceCardSystem.exe")) {
        $full = Join-Path $projectRoot $cand
        if (Test-Path -LiteralPath $full) { $Exe = $full; break }
    }
}
if (-not (Test-Path -LiteralPath $Exe)) {
    Write-Error "找不到 exe。请用 -Exe 指定路径。"
}
$Exe = (Get-Item -LiteralPath $Exe).FullName
$exeDir = Split-Path -Parent $Exe
Write-Host "目标 exe : $Exe"

# 判断是 debug 还是 release（看链接了哪个 Qt 库）
$isDebug = $Exe -match '\\debug\\'
$suffix  = if ($isDebug) { 'd' } else { '' }
Write-Host ("构建类型 : {0}" -f $(if ($isDebug) { 'debug（需要 Qt5*：  带 d 后缀）' } else { 'release' }))

$windeploy = Join-Path $QtBin 'windeployqt.exe'
if (-not (Test-Path -LiteralPath $windeploy)) {
    Write-Error "找不到 windeployqt：$windeploy"
}

# ---- 2. windeployqt --------------------------------------------------------
Write-Host ""
Write-Host "调用 windeployqt 部署 Qt 依赖…"
$tmpOut = Join-Path $env:TEMP ("dep_out_" + [Guid]::NewGuid().ToString("N") + ".txt")
$tmpErr = Join-Path $env:TEMP ("dep_err_" + [Guid]::NewGuid().ToString("N") + ".txt")

$args = @('--no-translations', '--no-system-d3d-compiler', '--no-opengl-sw')
if ($isDebug) { $args += '--debug' } else { $args += '--release' }
$args += $Exe

$proc = Start-Process -FilePath $windeploy -ArgumentList $args `
                      -RedirectStandardOutput $tmpOut -RedirectStandardError $tmpErr `
                      -NoNewWindow -Wait -PassThru
$log = @()
if (Test-Path $tmpOut) { $log += Get-Content $tmpOut }
if (Test-Path $tmpErr) { $log += Get-Content $tmpErr }
Remove-Item $tmpOut, $tmpErr -Force -ErrorAction SilentlyContinue

if ($proc.ExitCode -eq 0) {
    Write-Host "windeployqt 完成" -ForegroundColor Green
} else {
    Write-Host "windeployqt 返回 $($proc.ExitCode)，走手工兜底" -ForegroundColor Yellow
    $log | Select-Object -First 8 | ForEach-Object { Write-Host $_ }
}

# ---- 3. 手工兜底：确保关键文件齐全 -----------------------------------------
$qtPlugins = Join-Path (Split-Path -Parent $QtBin) 'plugins'

$mustDlls = @(
    "Qt5Core$suffix.dll", "Qt5Gui$suffix.dll", "Qt5Widgets$suffix.dll",
    "Qt5Sql$suffix.dll", "Qt5SerialPort$suffix.dll",
    "Qt5Multimedia$suffix.dll", "Qt5Network$suffix.dll"
)
foreach ($d in $mustDlls) {
    $src = Join-Path $QtBin $d
    $dst = Join-Path $exeDir $d
    if ((Test-Path -LiteralPath $src) -and -not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

$pluginMap = @(
    @{ Src = "platforms\qwindows$suffix.dll";  Dst = 'platforms' },
    @{ Src = "sqldrivers\qsqlite$suffix.dll";  Dst = 'sqldrivers' },
    @{ Src = "imageformats\qjpeg$suffix.dll";  Dst = 'imageformats' },
    @{ Src = "imageformats\qgif$suffix.dll";   Dst = 'imageformats' }
)
foreach ($p in $pluginMap) {
    $src = Join-Path $qtPlugins $p.Src
    if (-not (Test-Path -LiteralPath $src)) { continue }
    $subDir = Join-Path $exeDir $p.Dst
    New-Item -ItemType Directory -Force -Path $subDir | Out-Null
    $dst = Join-Path $subDir (Split-Path -Leaf $src)
    if (-not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

foreach ($m in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll',
                 'libwinpthread-1.dll', 'libgomp-1.dll')) {
    $src = Join-Path $MingwBin $m
    $dst = Join-Path $exeDir $m
    if ((Test-Path -LiteralPath $src) -and -not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

# SeetaFace6 的 DLL 和模型
$seetaLib = Join-Path $projectRoot 'SeetaFace6\lib'
if (Test-Path -LiteralPath $seetaLib) {
    Get-ChildItem -LiteralPath $seetaLib -Filter '*.dll' -File |
        ForEach-Object {
            $dst = Join-Path $exeDir $_.Name
            if (-not (Test-Path -LiteralPath $dst)) {
                Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
            }
        }
}
$modelsSrc = Join-Path $projectRoot 'SeetaFace6\models'
$modelsDst = Join-Path $exeDir 'models'
if ((Test-Path -LiteralPath $modelsSrc) -and -not (Test-Path -LiteralPath (Join-Path $modelsDst 'face_detector.csta'))) {
    Write-Host "复制人脸模型（约 140MB）…"
    New-Item -ItemType Directory -Force -Path $modelsDst | Out-Null
    Copy-Item -Path (Join-Path $modelsSrc '*') -Destination $modelsDst -Force
}

# ---- 4. 校验 ---------------------------------------------------------------
$pPlat = 'platforms\qwindows' + $suffix + '.dll'
$pSql  = 'sqldrivers\qsqlite' + $suffix + '.dll'
$qCore = "Qt5Core$suffix.dll"
$checks = @($qCore, $pPlat, $pSql,
            'libSeetaFaceDetector600.dll', 'models\face_detector.csta')
$missing = @()
foreach ($f in $checks) {
    if (-not (Test-Path -LiteralPath (Join-Path $exeDir $f))) { $missing += $f }
}

Write-Host ""
if ($missing.Count -eq 0) {
    Write-Host "依赖校验通过，现在可以直接双击运行：" -ForegroundColor Green
    Write-Host "  $Exe" -ForegroundColor Green
} else {
    Write-Host "仍然缺失：$($missing -join ', ')" -ForegroundColor Red
    exit 1
}

# ---- 5. 可选：生成干净的便携目录 -------------------------------------------
if ($Dist) {
    $tag = if ($isDebug) { 'debug' } else { 'release' }
    $distDir = Join-Path $projectRoot "dist\AttendanceCardSystem_$tag"
    Write-Host ""
    Write-Host "生成便携目录：$distDir"
    if (Test-Path -LiteralPath $distDir) {
        Remove-Item -LiteralPath $distDir -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $distDir | Out-Null
    Copy-Item -LiteralPath $Exe -Destination $distDir -Force
    Get-ChildItem -LiteralPath $exeDir -Filter '*.dll' -File |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $distDir -Force }
    foreach ($d in @('platforms', 'sqldrivers', 'imageformats', 'styles', 'iconengines',
                     'audio', 'mediaservice', 'playlistformats', 'bearer', 'models')) {
        $src = Join-Path $exeDir $d
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination $distDir -Recurse -Force
        }
    }
    Write-Host "便携目录就绪" -ForegroundColor Green
}
