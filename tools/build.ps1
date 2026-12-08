# ============================================================================
#  build.ps1 —— 一键构建脚本
#
#  为什么需要它：
#    工程路径含中文（D:\嵌入式\c++项目\C++_item）时，
#      * qmake 会把非 ASCII 字符替换成 '?'，生成 -LD:\???\... 这样的坏路径；
#      * mingw32-make 又会用 OEM 代码页(936) 把中文参数传给 g++ 造成乱码；
#    两者都会导致链接阶段找不到 SeetaFace6 的导入库。
#
#  本脚本的做法：
#    1. 在 build\deps 建立【纯 ASCII 名字的目录联接】指向 SeetaFace6\lib，
#       这样给链接器的 -L"deps" 全程是 ASCII。
#    2. 用 qmake / mingw32-make 正常构建，不再需要任何路径改写。
#    3. 构建完把 Seeta DLL 复制到输出目录。
#
#  用法：
#      powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
#      ... -Release      以 release 方式构建
#      ... -Clean        先清空 build 目录（保留 deps 联接）
#      ... -Run          构建完成后直接运行
# ============================================================================
param(
    [string]$QtBin    = "D:\Qt\5.12.0\mingw73_64\bin",
    [string]$MingwBin = "D:\Qt\Tools\mingw730_64\bin",
    [string]$BuildDir = "",
    [switch]$Release,
    [switch]$Clean,
    [switch]$Run
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrEmpty($BuildDir)) { $BuildDir = Join-Path $projectRoot 'build' }

$qmake = Join-Path $QtBin 'qmake.exe'
$make  = Join-Path $MingwBin 'mingw32-make.exe'
if (-not (Test-Path -LiteralPath $qmake)) { Write-Error "找不到 qmake: $qmake" }
if (-not (Test-Path -LiteralPath $make))  { Write-Error "找不到 mingw32-make: $make" }

$env:PATH = "$QtBin;$MingwBin;" + $env:PATH

# ---- 1. 导入库自检 ---------------------------------------------------------
$libDir = Join-Path $projectRoot 'SeetaFace6\lib'
$needLibs = @('libSeetaFaceDetector600.a', 'libSeetaFaceLandmarker600.a',
              'libSeetaFaceRecognizer610.a', 'libSeetaFaceAuthorize.a',
              'libtennis.a', 'libORZ.a')
$missing = @($needLibs | Where-Object { -not (Test-Path -LiteralPath (Join-Path $libDir $_)) })
if ($missing.Count -gt 0) {
    Write-Host "缺少导入库：$($missing -join ', ')，正在自动生成"
    & (Join-Path $PSScriptRoot 'gen_import_libs.ps1') -MingwBin $MingwBin
}

# ---- 2. 清理 ---------------------------------------------------------------
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
if ($Clean) {
    Write-Host "清理构建目录：$BuildDir"
    Get-ChildItem -LiteralPath $BuildDir -Force |
        Where-Object { $_.Name -ne 'deps' } |
        Remove-Item -Recurse -Force
}

# ---- 3. 建立纯 ASCII 目录联接 ----------------------------------------------
# 因为 .pro 里的 INCLUDEPATH / LIBS 只能是 ASCII，这里用 junction 把
# 含中文的真实目录映射成 build 下的纯英文名字：
#     build\seeta_inc  ->  SeetaFace6\include
#     build\deps       ->  SeetaFace6\lib
function New-AsciiJunction([string]$linkPath, [string]$targetPath) {
    if (Test-Path -LiteralPath $linkPath) {
        $item = Get-Item -LiteralPath $linkPath -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { return }
        Remove-Item -LiteralPath $linkPath -Recurse -Force
    }
    $target = (Get-Item -LiteralPath $targetPath).FullName
    cmd /c mklink /J "$linkPath" "$target" | Out-Null
    if ($LASTEXITCODE -ne 0) { Write-Error "创建目录联接失败：$linkPath -> $target" }
    Write-Host "已建立目录联接：$linkPath -> $target"
}

New-AsciiJunction (Join-Path $BuildDir 'seeta_inc') (Join-Path $projectRoot 'SeetaFace6\include')
New-AsciiJunction (Join-Path $BuildDir 'deps')      $libDir
# ---- 4. qmake --------------------------------------------------------------
Push-Location -LiteralPath $projectRoot
try {
    $qmakeArgs = @('AttendanceCardSystem.pro', '-o', 'build\Makefile')
    if ($Release) { $qmakeArgs += @('CONFIG+=release', 'CONFIG-=debug') }
    else          { $qmakeArgs += @('CONFIG+=debug',   'CONFIG-=release') }

    Write-Host "qmake $($qmakeArgs -join ' ')"
    $out = & $qmake $qmakeArgs 2>&1
    if ($out) { $out | ForEach-Object { Write-Host $_ } }
}
finally { Pop-Location }

$makefile = Join-Path $BuildDir 'Makefile'
if (-not (Test-Path -LiteralPath $makefile)) {
    Write-Error "qmake 未生成 Makefile，请检查 .pro 与 SeetaFace6 目录是否完整。"
}

# ---- 5. make ---------------------------------------------------------------
$jobs = [Environment]::ProcessorCount
Write-Host "mingw32-make -j$jobs"

# 输出重定向到文件再读取：PowerShell 5.1 会把编译器的 stderr 当作
# NativeCommandError 抛出，直接捕获会导致构建中断。
$outFile = Join-Path $BuildDir '_build_out.txt'
$errFile = Join-Path $BuildDir '_build_err.txt'
Push-Location -LiteralPath $BuildDir
try {
    $proc = Start-Process -FilePath $make -ArgumentList "-j$jobs" `
                          -RedirectStandardOutput $outFile -RedirectStandardError $errFile `
                          -NoNewWindow -Wait -PassThru
    $code = $proc.ExitCode
}
finally { Pop-Location }

$log = @()
if (Test-Path -LiteralPath $outFile) { $log += Get-Content -LiteralPath $outFile }
if (Test-Path -LiteralPath $errFile) { $log += Get-Content -LiteralPath $errFile }
Remove-Item -LiteralPath $outFile, $errFile -Force -ErrorAction SilentlyContinue

$warnings = @($log | Where-Object { $_ -match 'warning:' })
$errors   = @($log | Where-Object { $_ -match 'error:|Error [0-9]|undefined reference' })

if ($code -ne 0) {
    Write-Host ""
    Write-Host "构建失败（exit=$code）" -ForegroundColor Red
    $errors | Select-Object -First 40 | ForEach-Object { Write-Host $_ -ForegroundColor Yellow }
    exit $code
}

if ($warnings.Count -gt 0) {
    Write-Host "编译警告 $($warnings.Count) 条：" -ForegroundColor Yellow
    $warnings | Select-Object -First 25 | ForEach-Object { Write-Host $_ }
} else {
    Write-Host "编译通过，无警告。" -ForegroundColor Green
}

# ---- 6. 复制运行时 DLL ------------------------------------------------------
$sub = if ($Release) { 'release' } else { 'debug' }
$exeDir = Join-Path $BuildDir $sub
$exe = Join-Path $exeDir 'AttendanceCardSystem.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    Write-Host "构建结束但未找到 exe：$exe" -ForegroundColor Yellow
    exit 1
}
Copy-Item -Path (Join-Path $libDir '*.dll') -Destination $exeDir -Force

# 复制 SeetaFace6 模型目录到输出目录（程序启动时优先从 exe 同目录找模型）
$modelsSrc = Join-Path $projectRoot 'SeetaFace6\models'
$modelsDst = Join-Path $exeDir 'models'
if (Test-Path -LiteralPath $modelsSrc) {
    if (-not (Test-Path -LiteralPath $modelsDst)) {
        Write-Host "复制模型文件到 $modelsDst （约 300MB，首次构建稍慢）"
        New-Item -ItemType Directory -Force -Path $modelsDst | Out-Null
    }
    Copy-Item -Path (Join-Path $modelsSrc '*') -Destination $modelsDst -Force
}

# 复制示例人脸照片（照片模式下用）
$sampleSrc = Join-Path $projectRoot 'sample'
$sampleDst = Join-Path $exeDir 'sample'
if (Test-Path -LiteralPath $sampleSrc) {
    New-Item -ItemType Directory -Force -Path $sampleDst | Out-Null
    Copy-Item -Path (Join-Path $sampleSrc '*') -Destination $sampleDst -Force
}

# ---- 7. 部署 Qt 运行时（关键：否则双击 exe 会报“找不到 Qt5Core.dll”）-------
# 用 windeployqt 把 Qt 的 DLL、platforms/qwindows.dll、sqldrivers/qsqlite.dll、
# imageformats 等全部拷到 exe 旁边，这样双击就能直接运行。
Write-Host ""
Write-Host "部署 Qt 运行时依赖…"
$windeploy = Join-Path $QtBin 'windeployqt.exe'
if (Test-Path -LiteralPath $windeploy) {
    $deployArgs = @('--no-translations', '--no-system-d3d-compiler', '--no-opengl-sw')
    if ($Release) { $deployArgs += '--release' } else { $deployArgs += '--debug' }
    $deployArgs += $exe

    # windeployqt 的 stderr 会让 PowerShell 5.1 抛 NativeCommandError，
    # 所以重定向到文件再读。
    $depOut = Join-Path $BuildDir '_deploy_out.txt'
    $depErr = Join-Path $BuildDir '_deploy_err.txt'
    $proc = Start-Process -FilePath $windeploy -ArgumentList $deployArgs `
                          -RedirectStandardOutput $depOut -RedirectStandardError $depErr `
                          -NoNewWindow -Wait -PassThru
    $depLog = @()
    if (Test-Path -LiteralPath $depOut) { $depLog += Get-Content -LiteralPath $depOut }
    if (Test-Path -LiteralPath $depErr) { $depLog += Get-Content -LiteralPath $depErr }
    Remove-Item -LiteralPath $depOut, $depErr -Force -ErrorAction SilentlyContinue

    if ($proc.ExitCode -eq 0) {
        Write-Host "Qt 运行时部署完成" -ForegroundColor Green
    } else {
        Write-Host "windeployqt 返回 $($proc.ExitCode)，改用手工兜底复制" -ForegroundColor Yellow
        $depLog | Select-Object -First 10 | ForEach-Object { Write-Host $_ }
    }
} else {
    Write-Host "未找到 windeployqt，使用手工兜底复制" -ForegroundColor Yellow
}

# ---- 8. 兜底：确保关键 Qt 文件一定存在 -------------------------------------
# windeployqt 偶尔漏文件（尤其是 sqlite 驱动），这里显式补一遍。
$qtDllSuffix = if ($Release) { '' } else { 'd' }
$qtBinDir = $QtBin
$qtPlugins = Join-Path (Split-Path -Parent $QtBin) 'plugins'

$mustDlls = @(
    "Qt5Core$qtDllSuffix.dll",
    "Qt5Gui$qtDllSuffix.dll",
    "Qt5Widgets$qtDllSuffix.dll",
    "Qt5Sql$qtDllSuffix.dll",
    "Qt5SerialPort$qtDllSuffix.dll",
    "Qt5Multimedia$qtDllSuffix.dll",
    "Qt5Network$qtDllSuffix.dll"
)
foreach ($d in $mustDlls) {
    $src = Join-Path $qtBinDir $d
    $dst = Join-Path $exeDir $d
    if ((Test-Path -LiteralPath $src) -and -not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

# 必备插件：平台插件（没有它程序根本起不来）+ SQLite 驱动
$pluginMap = @(
    @{ Src = "platforms\qwindows$qtDllSuffix.dll";   Dst = 'platforms' },
    @{ Src = "sqldrivers\qsqlite$qtDllSuffix.dll";   Dst = 'sqldrivers' },
    @{ Src = "imageformats\qjpeg$qtDllSuffix.dll";   Dst = 'imageformats' },
    @{ Src = "imageformats\qgif$qtDllSuffix.dll";    Dst = 'imageformats' }
)
foreach ($p in $pluginMap) {
    $src = Join-Path $qtPlugins $p.Src
    if (-not (Test-Path -LiteralPath $src)) { continue }
    $pluginSub = Join-Path $exeDir $p.Dst
    New-Item -ItemType Directory -Force -Path $pluginSub | Out-Null
    $leaf = Split-Path -Leaf $src
    $dst = Join-Path $pluginSub $leaf
    if (-not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

# 编译器运行时（MinGW 的 libgcc / libstdc++ / libwinpthread）
$mingwDlls = @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll', 'libgomp-1.dll')
foreach ($m in $mingwDlls) {
    $src = Join-Path $MingwBin $m
    $dst = Join-Path $exeDir $m
    if ((Test-Path -LiteralPath $src) -and -not (Test-Path -LiteralPath $dst)) {
        Copy-Item -LiteralPath $src -Destination $dst -Force
    }
}

# ---- 9. 校验：核心文件是否齐全 ---------------------------------------------
$pPlatform = 'platforms\qwindows' + $qtDllSuffix + '.dll'
$pSqlite   = 'sqldrivers\qsqlite' + $qtDllSuffix + '.dll'
$qCore     = "Qt5Core$qtDllSuffix.dll"
$checkFiles = @($qCore, $pPlatform, $pSqlite,
                'libSeetaFaceDetector600.dll', 'models\face_detector.csta')
$missing2 = @()
foreach ($f in $checkFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $exeDir $f))) { $missing2 += $f }
}
if ($missing2.Count -gt 0) {
    Write-Host "运行时文件缺失：$($missing2 -join ', ')" -ForegroundColor Yellow
} else {
    Write-Host "运行时文件校验通过（可脱离 Qt Creator 双击运行）" -ForegroundColor Green
}

# ---- 10. 生成便携发布目录 dist\AttendanceCardSystem ---------------------
# 只放运行必需的东西（exe + Qt DLL + 插件 + Seeta DLL + models），
# 去掉 .o / moc 等中间文件，方便拷贝给别人或打包提交。
$distDir = Join-Path $projectRoot ("dist\AttendanceCardSystem_" + $sub)
if (-not $Release) {
    # debug 版的 Qt DLL 体积巨大（约 1.5GB），不生成便携副本；
    # 需要发布时请用 build.ps1 -Release
    Write-Host ""
    Write-Host "debug 构建：跳过便携目录（发布请用 -Release）"
    Write-Host ""
    Write-Host "构建成功：$exe" -ForegroundColor Green
    if ($Run) { Start-Process -FilePath $exe -WorkingDirectory $exeDir }
    return
}
Write-Host ""
Write-Host "生成便携发布目录：$distDir"
if (Test-Path -LiteralPath $distDir) {
    Remove-Item -LiteralPath $distDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

# exe
Copy-Item -LiteralPath $exe -Destination $distDir -Force

# 所有 DLL（Qt + Seeta + MinGW 运行时）
Get-ChildItem -LiteralPath $exeDir -Filter '*.dll' -File |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $distDir -Force }

# 插件目录 + 模型目录
foreach ($d in @('platforms', 'sqldrivers', 'imageformats', 'styles', 'iconengines',
                 'audio', 'mediaservice', 'playlistformats', 'bearer', 'models', 'sample')) {
    $src = Join-Path $exeDir $d
    if (Test-Path -LiteralPath $src) {
        Copy-Item -LiteralPath $src -Destination $distDir -Recurse -Force
    }
}

$distSize = [math]::Round(((Get-ChildItem -LiteralPath $distDir -Recurse -File |
                            Measure-Object Length -Sum).Sum) / 1MB, 0)
Write-Host ("便携目录就绪（约 {0} MB，models 占大部分）" -f $distSize) -ForegroundColor Green

Write-Host ""
Write-Host "构建成功：$exe" -ForegroundColor Green
Write-Host "双击可运行：$distDir\AttendanceCardSystem.exe" -ForegroundColor Green

if ($Run) {
    Write-Host "启动程序"
    Start-Process -FilePath (Join-Path $distDir 'AttendanceCardSystem.exe') -WorkingDirectory $distDir
}
