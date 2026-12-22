# 使用 Qt 6 for Android 构建 JHImageConverter APK（建议配合 build_android_deps.ps1 先编译静态依赖）
param(
    [ValidateSet("Debug", "Release")]
    [string]$BuildType = "Release",

    [ValidateSet("arm64-v8a", "armeabi-v7a", "x86_64")]
    [string]$Abi = "arm64-v8a",

    [string]$QtAndroidDir = "D:/Qt/6.12.0/android_arm64_v8a",
    [string]$QtHostDir = "D:/Qt/6.12.0/mingw_64",
    [string]$AndroidSdk = "D:/Android/android-sdk",
    [string]$AndroidNdk = $env:ANDROID_NDK_ROOT,
    [string]$NinjaBin = "D:/Qt/Tools/Ninja/ninja.exe",
    [int]$Jobs = [Environment]::ProcessorCount
)

$ErrorActionPreference = "Stop"

# 前置环境自检，给出明确安装提示
if (-not (Test-Path "$QtAndroidDir/lib/cmake/Qt6/qt.toolchain.cmake")) {
    throw @"
未找到完整的 Qt for Android 套件：$QtAndroidDir
请运行 D:\Qt\MaintenanceTool.exe，勾选并安装 Qt 6.12.0 -> Android（android_arm64_v8a）完整组件后重试。
"@
}

if ([string]::IsNullOrWhiteSpace($AndroidSdk) -or -not (Test-Path $AndroidSdk)) {
    throw "未找到 Android SDK！请通过 -AndroidSdk 或 ANDROID_SDK_ROOT 指定路径。"
}

if ([string]::IsNullOrWhiteSpace($AndroidNdk) -or -not (Test-Path "$AndroidNdk/build/cmake/android.toolchain.cmake")) {
    throw "未找到 Android NDK！请通过 -AndroidNdk 或 ANDROID_NDK_ROOT 指定路径。"
}

$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$BuildDir = Join-Path $RepoRoot "build/android-$Abi-$($BuildType.ToLower())"
$QtCMake = Join-Path $QtAndroidDir "bin/qt-cmake.bat"

$env:ANDROID_SDK_ROOT = $AndroidSdk
$env:ANDROID_HOME = $AndroidSdk
$env:ANDROID_NDK_ROOT = $AndroidNdk

Write-Host "=== 配置 JHImageConverter Android 构建 ===" -ForegroundColor Cyan
Write-Host "BuildType: $BuildType | ABI: $Abi"
Write-Host "QtAndroid: $QtAndroidDir"
Write-Host "SDK: $AndroidSdk"
Write-Host "NDK: $AndroidNdk"

$ConfigureArgs = @(
    "-S", $RepoRoot,
    "-B", $BuildDir,
    "-G", "Ninja",
    "-DCMAKE_MAKE_PROGRAM=$NinjaBin",
    "-DCMAKE_BUILD_TYPE=$BuildType",
    "-DQT_HOST_PATH=$QtHostDir",
    "-DANDROID_SDK_ROOT=$AndroidSdk",
    "-DANDROID_NDK_ROOT=$AndroidNdk",
    "-DANDROID_ABI=$Abi",
    "-DQT_ANDROID_ABIS=$Abi",
    "-DJH_BUILD_TESTS=OFF"
)

if (Test-Path $QtCMake) {
    & $QtCMake @ConfigureArgs
} else {
    & cmake @ConfigureArgs "-DCMAKE_TOOLCHAIN_FILE=$QtAndroidDir/lib/cmake/Qt6/qt.toolchain.cmake"
}
if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败！" }

Write-Host "`n=== 编译并打包 APK ===" -ForegroundColor Green
& cmake --build $BuildDir --target apk --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw "Android APK 构建失败！" }

Write-Host "`nAPK 构建完成！请查看目录：$BuildDir/android-build/build/outputs/apk/" -ForegroundColor Cyan
