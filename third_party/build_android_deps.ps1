# 交叉编译第三方静态库到 Android ABI（复用 third_party/deps 源码，不占用 C 盘）
param(
    [ValidateSet("arm64-v8a", "armeabi-v7a", "x86_64")]
    [string]$Abi = "arm64-v8a",

    [int]$ApiLevel = 26,

    [ValidateSet("core", "advanced", "all")]
    [string]$Target = "core",

    [string]$AndroidNdk = $env:ANDROID_NDK_ROOT,
    [string]$CMakeBin = "cmake",
    [string]$NinjaBin = "D:/Qt/Tools/Ninja/ninja.exe",
    [int]$Jobs = [Environment]::ProcessorCount
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($AndroidNdk) -or -not (Test-Path "$AndroidNdk/build/cmake/android.toolchain.cmake")) {
    throw "未找到有效的 Android NDK！请通过 -AndroidNdk 或 ANDROID_NDK_ROOT 指定包含 build/cmake/android.toolchain.cmake 的 NDK 路径。"
}

if (-not (Test-Path $NinjaBin)) {
    $ninjaCmd = Get-Command ninja -ErrorAction SilentlyContinue
    if ($ninjaCmd) {
        $NinjaBin = $ninjaCmd.Source
    } else {
        throw "未找到 Ninja 构建工具（尝试了 $NinjaBin 与 PATH）。"
    }
}

$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$DepsDir = Join-Path $PSScriptRoot "deps"
$Prefix = Join-Path $PSScriptRoot "prebuilt/android-$Abi"
$BuildRoot = Join-Path $PSScriptRoot "prebuilt/_build_android_$Abi"
$Toolchain = Join-Path $AndroidNdk "build/cmake/android.toolchain.cmake"

New-Item -ItemType Directory -Force -Path $Prefix, $BuildRoot | Out-Null

Write-Host "=== Android 第三方依赖交叉编译 ===" -ForegroundColor Cyan
Write-Host "ABI: $Abi | API: $ApiLevel | Target: $Target"
Write-Host "NDK: $AndroidNdk"
Write-Host "Prefix: $Prefix"

function Invoke-AndroidCMakeBuild {
    param(
        [string]$Name,
        [string]$SourceDir,
        [string[]]$ExtraArgs = @()
    )

    if (-not (Test-Path $SourceDir)) {
        Write-Warning "跳过 $Name：未找到源码目录 $SourceDir"
        return
    }

    $BuildDir = Join-Path $BuildRoot $Name
    Write-Host "`n>>> 构建 $Name ($Abi) ..." -ForegroundColor Green

    $ConfigureArgs = @(
        "-S", $SourceDir,
        "-B", $BuildDir,
        "-G", "Ninja",
        "-DCMAKE_MAKE_PROGRAM=$NinjaBin",
        "-DCMAKE_TOOLCHAIN_FILE=$Toolchain",
        "-DANDROID_ABI=$Abi",
        "-DANDROID_PLATFORM=android-$ApiLevel",
        "-DANDROID_STL=c++_shared",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DCMAKE_INSTALL_PREFIX=$Prefix",
        "-DCMAKE_PREFIX_PATH=$Prefix",
        "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
        "-DBUILD_SHARED_LIBS=OFF"
    ) + $ExtraArgs

    & $CMakeBin @ConfigureArgs
    if ($LASTEXITCODE -ne 0) { throw "$Name CMake 配置失败！" }

    & $CMakeBin --build $BuildDir --parallel $Jobs
    if ($LASTEXITCODE -ne 0) { throw "$Name 编译失败！" }

    & $CMakeBin --install $BuildDir
    if ($LASTEXITCODE -ne 0) { throw "$Name 安装失败！" }
}

# 核心轻量库（建议手机端默认使用 core，包体小且编码快）
if ($Target -eq "core" -or $Target -eq "all") {
    # 0. libjpeg-turbo（如未拉取源码则自动提示）
    $JpegSrc = Join-Path $DepsDir "libjpeg-turbo"
    if (Test-Path $JpegSrc) {
        Invoke-AndroidCMakeBuild -Name "libjpeg-turbo" -SourceDir $JpegSrc -ExtraArgs @(
            "-DENABLE_SHARED=OFF",
            "-DENABLE_STATIC=ON",
            "-DWITH_TURBOJPEG=ON",
            "-DWITH_JAVA=OFF",
            "-DWITH_TESTS=OFF"
        )
    } else {
        Write-Warning "未找到 $JpegSrc；如需编译 Android 版 libjpeg-turbo，请先克隆到 third_party/deps/libjpeg-turbo。"
    }

    # 1. zlib-ng（兼容标准 zlib API）
    Invoke-AndroidCMakeBuild -Name "zlib-ng" -SourceDir (Join-Path $DepsDir "zlib-ng") -ExtraArgs @(
        "-DZLIB_COMPAT=ON",
        "-DZLIB_ENABLE_TESTS=OFF",
        "-DWITH_GTEST=OFF"
    )

    # 2. libpng
    Invoke-AndroidCMakeBuild -Name "libpng" -SourceDir (Join-Path $DepsDir "libpng") -ExtraArgs @(
        "-DPNG_SHARED=OFF",
        "-DPNG_STATIC=ON",
        "-DPNG_TESTS=OFF",
        "-DPNG_EXECUTABLES=OFF",
        "-DPNG_FRAMEWORK=OFF",
        "-DZLIB_ROOT=$Prefix"
    )

    # 3. libwebp（含 webpmux / webpdemux）
    Invoke-AndroidCMakeBuild -Name "libwebp" -SourceDir (Join-Path $DepsDir "libwebp") -ExtraArgs @(
        "-DWEBP_BUILD_ANIM_UTILS=OFF",
        "-DWEBP_BUILD_CWEBP=OFF",
        "-DWEBP_BUILD_DWEBP=OFF",
        "-DWEBP_BUILD_GIF2WEBP=OFF",
        "-DWEBP_BUILD_IMG2WEBP=OFF",
        "-DWEBP_BUILD_VWEBP=OFF",
        "-DWEBP_BUILD_WEBPINFO=OFF",
        "-DWEBP_BUILD_WEBPMUX=OFF",
        "-DWEBP_BUILD_EXTRAS=OFF",
        "-DWEBP_BUILD_LIBWEBPMUX=ON"
    )

    # 4. libtiff
    Invoke-AndroidCMakeBuild -Name "libtiff" -SourceDir (Join-Path $DepsDir "libtiff") -ExtraArgs @(
        "-Dtiff-tools=OFF",
        "-Dtiff-tests=OFF",
        "-Dtiff-contrib=OFF",
        "-Dtiff-docs=OFF",
        "-Djbig=OFF",
        "-Dlerc=OFF",
        "-Dlzma=OFF",
        "-Dzstd=OFF",
        "-Dwebp=OFF",
        "-Djpeg=OFF"
    )

    # 5. Little CMS 2（复用仓库内 CMake 垫片）
    $LcmsShim = Join-Path $PSScriptRoot "cmake/lcms2_shim"
    $LcmsSrc = Join-Path $DepsDir "lcms2"
    if ((Test-Path $LcmsShim) -and (Test-Path $LcmsSrc)) {
        Invoke-AndroidCMakeBuild -Name "lcms2" -SourceDir $LcmsShim -ExtraArgs @(
            "-DLCMS2_SRC_DIR=$LcmsSrc"
        )
    }
}

# 高级格式与元数据库（注意：x265 与 Exiv2 为 GPL-2.0，且 libaom/x265 手机软编耗时高、体积大）
if ($Target -eq "advanced" -or $Target -eq "all") {
    # expat + Exiv2
    Invoke-AndroidCMakeBuild -Name "expat" -SourceDir (Join-Path $DepsDir "expat/expat") -ExtraArgs @(
        "-DEXPAT_BUILD_EXAMPLES=OFF",
        "-DEXPAT_BUILD_TESTS=OFF",
        "-DEXPAT_BUILD_TOOLS=OFF",
        "-DEXPAT_SHARED_LIBS=OFF"
    )

    Invoke-AndroidCMakeBuild -Name "exiv2" -SourceDir (Join-Path $DepsDir "exiv2") -ExtraArgs @(
        "-DEXIV2_BUILD_SAMPLES=OFF",
        "-DEXIV2_BUILD_EXIV2_COMMAND=OFF",
        "-DEXIV2_BUILD_UNIT_TESTS=OFF",
        "-DEXIV2_BUILD_DOC=OFF",
        "-DEXIV2_ENABLE_NLS=OFF",
        "-DEXIV2_ENABLE_BMFF=ON",
        "-DEXIV2_ENABLE_XMP=ON",
        "-DEXIV2_ENABLE_BROTLI=OFF",
        "-DEXIV2_ENABLE_INIH=OFF",
        "-DEXIV2_ENABLE_CURL=OFF"
    )

    # libaom + libavif
    Invoke-AndroidCMakeBuild -Name "aom" -SourceDir (Join-Path $DepsDir "aom") -ExtraArgs @(
        "-DENABLE_DOCS=OFF",
        "-DENABLE_EXAMPLES=OFF",
        "-DENABLE_TESTS=OFF",
        "-DENABLE_TOOLS=OFF",
        "-DCONFIG_AV1_ENCODER=1",
        "-DCONFIG_AV1_DECODER=1"
    )

    Invoke-AndroidCMakeBuild -Name "libavif" -SourceDir (Join-Path $DepsDir "libavif") -ExtraArgs @(
        "-DAVIF_CODEC_AOM=SYSTEM",
        "-DAVIF_ENABLE_WERROR=OFF",
        "-DAVIF_BUILD_APPS=OFF",
        "-DAVIF_BUILD_TESTS=OFF",
        "-DAVIF_LIBYUV=OFF"
    )

    # libde265 + x265 + libheif
    Invoke-AndroidCMakeBuild -Name "libde265" -SourceDir (Join-Path $DepsDir "libde265") -ExtraArgs @(
        "-DENABLE_SDL=OFF",
        "-DDISABLE_SSE=ON"
    )

    Invoke-AndroidCMakeBuild -Name "x265" -SourceDir (Join-Path $DepsDir "x265/source") -ExtraArgs @(
        "-DENABLE_CLI=OFF",
        "-DENABLE_SHARED=OFF",
        "-DENABLE_ASSEMBLY=OFF"
    )

    Invoke-AndroidCMakeBuild -Name "libheif" -SourceDir (Join-Path $DepsDir "libheif") -ExtraArgs @(
        "-DBUILD_TESTING=OFF",
        "-DWITH_EXAMPLES=OFF",
        "-DWITH_LIBDE265=ON",
        "-DWITH_X265=ON",
        "-DWITH_AOM_DECODER=OFF",
        "-DWITH_AOM_ENCODER=OFF",
        "-DENABLE_PLUGIN_LOADING=OFF"
    )

    # libjxl
    Invoke-AndroidCMakeBuild -Name "libjxl" -SourceDir (Join-Path $DepsDir "libjxl") -ExtraArgs @(
        "-DJPEGXL_ENABLE_TOOLS=OFF",
        "-DJPEGXL_ENABLE_MANPAGES=OFF",
        "-DJPEGXL_ENABLE_BENCHMARK=OFF",
        "-DJPEGXL_ENABLE_EXAMPLES=OFF",
        "-DJPEGXL_ENABLE_SJPEG=OFF",
        "-DJPEGXL_ENABLE_OPENEXR=OFF",
        "-DJPEGXL_ENABLE_JPEGLI=OFF",
        "-DBUILD_TESTING=OFF"
    )
}

Write-Host "`nAndroid 依赖构建完成！输出目录：$Prefix" -ForegroundColor Cyan
