# Release 构建、单元测试与 Windows 便携包 / 安装程序打包脚本（MinGW 64-bit）
param(
    [string]$Version = "0.5.0",
    [string]$QtDir = $(if ($env:QT_DIR) { $env:QT_DIR } else { "D:\Qt\6.12.0\mingw_64" }),
    [string]$MinGwBin = $(if ($env:MINGW_BIN) { $env:MINGW_BIN } else { "D:\Qt\Tools\mingw1310_64\bin" }),
    [string]$CMakeBin = $(if ($env:CMAKE_BIN) { $env:CMAKE_BIN } else { "D:\Qt\Tools\CMake_64\bin" }),
    [string]$LibJpegTurboRoot = $(if ($env:LIBJPEG_TURBO_ROOT) { $env:LIBJPEG_TURBO_ROOT } else { "D:/libjpeg-turbo-gcc64" }),
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"

$rootDir = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $rootDir "build\release"
$distRoot = Join-Path $rootDir "build\dist"
$packageName = "JHImageConverter-v$Version-win64"
$stageDir = Join-Path $distRoot $packageName
$zipPath = Join-Path $distRoot "$packageName.zip"

$env:PATH = "$QtDir\bin;$MinGwBin;$CMakeBin;" + $env:PATH

if (-not $SkipBuild) {
    Write-Host "=== 1. 配置 Release 构建 ==="
    cmake -S $rootDir -B $buildDir -G "MinGW Makefiles" `
        -DCMAKE_BUILD_TYPE=Release `
        -DCMAKE_PREFIX_PATH="$QtDir" `
        -DLIBJPEG_TURBO_ROOT="$LibJpegTurboRoot" `
        -DJH_BUILD_TESTS=ON
    if ($LASTEXITCODE -ne 0) { throw "Release 配置失败" }

    Write-Host "=== 2. 编译 Release 目标 ==="
    cmake --build $buildDir -j 8
    if ($LASTEXITCODE -ne 0) { throw "Release 编译失败" }
}

if (-not $SkipTests) {
    Write-Host "=== 3. 运行 Release 单元测试 ==="
    ctest --test-dir $buildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "Release 测试未全部通过" }
}

$exeSrc = Join-Path $buildDir "JHImageConverter.exe"
if (-not (Test-Path $exeSrc)) {
    throw "未找到可执行文件：$exeSrc"
}

Write-Host "=== 4. 组装便携发布目录 ==="
if (Test-Path $stageDir) {
    Remove-Item -Recurse -Force $stageDir
}
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
Copy-Item $exeSrc (Join-Path $stageDir "JHImageConverter.exe") -Force

Write-Host "=== 5. 调用 windeployqt 部署 Qt 与 QML 运行时 ==="
$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) {
    throw "未找到 windeployqt：$windeployqt"
}
& $windeployqt `
    --release `
    --qmldir (Join-Path $rootDir "qml") `
    --no-translations `
    --no-system-d3d-compiler `
    --no-opengl-sw `
    (Join-Path $stageDir "JHImageConverter.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt 部署失败" }

# 补齐 MinGW 运行时 DLL（避免目标机器缺少运行时库）
$mingwRuntimeDlls = @("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")
foreach ($dll in $mingwRuntimeDlls) {
    $dllSrc = Join-Path $MinGwBin $dll
    $dllDst = Join-Path $stageDir $dll
    if ((Test-Path $dllSrc) -and -not (Test-Path $dllDst)) {
        Copy-Item $dllSrc $dllDst -Force
    }
}

# 附带文档与第三方许可证
Copy-Item (Join-Path $rootDir "README.md") (Join-Path $stageDir "README.md") -Force
$licDst = Join-Path $stageDir "licenses"
New-Item -ItemType Directory -Force -Path $licDst | Out-Null
Copy-Item (Join-Path $rootDir "third_party\licenses\*") $licDst -Force
Remove-Item (Join-Path $licDst ".gitkeep") -Force -ErrorAction SilentlyContinue

Write-Host "=== 6. 生成发布压缩包 ==="
if (Test-Path $zipPath) {
    Remove-Item -Force $zipPath
}
Compress-Archive -Path $stageDir -DestinationPath $zipPath -CompressionLevel Optimal

$zipInfo = Get-Item $zipPath
Write-Host ("便携包打包完成：{0} ({1:N2} MB)" -f $zipInfo.FullName, ($zipInfo.Length / 1MB))

if (-not $SkipInstaller) {
    Write-Host "=== 7. 生成 Inno Setup Windows 安装程序 ==="
    $isccCandidates = @(
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe",
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
    )
    $isccExe = $isccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $isccExe) {
        $cmdIscc = Get-Command iscc -ErrorAction SilentlyContinue
        if ($cmdIscc) { $isccExe = $cmdIscc.Source }
    }
    if (-not $isccExe) {
        throw "未找到 Inno Setup (ISCC.exe)，请安装 JRSoftware.InnoSetup 或使用 -SkipInstaller 跳过。"
    }

    $issScript = Join-Path $PSScriptRoot "installer\JHImageConverter.iss"
    & $isccExe `
        "/DMyAppVersion=$Version" `
        "/DSourceDir=$stageDir" `
        "/DOutputDir=$distRoot" `
        $issScript
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup 安装程序构建失败" }

    $setupPath = Join-Path $distRoot "$packageName-setup.exe"
    if (Test-Path $setupPath) {
        $setupInfo = Get-Item $setupPath
        Write-Host ("安装程序打包完成：{0} ({1:N2} MB)" -f $setupInfo.FullName, ($setupInfo.Length / 1MB))
    }
}
