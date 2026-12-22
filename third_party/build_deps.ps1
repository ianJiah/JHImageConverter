# 在 F 盘 third_party/prebuilt/ 下构建并安装 M3 静态第三方库（MinGW 64-bit，不占用 C 盘）
param(
    [string]$MinGwBin = $(if ($env:MINGW_BIN) { $env:MINGW_BIN } else { "D:\Qt\Tools\mingw1310_64\bin" }),
    [string]$CMakeBin = $(if ($env:CMAKE_BIN) { $env:CMAKE_BIN } else { "D:\Qt\Tools\CMake_64\bin" })
)

$ErrorActionPreference = "Stop"

$env:PATH = "$MinGwBin;$CMakeBin;" + $env:PATH
$gccExe = (Join-Path $MinGwBin "gcc.exe").Replace('\', '/')
$gxxExe = (Join-Path $MinGwBin "g++.exe").Replace('\', '/')

$rootDir = $PSScriptRoot
$depsDir = Join-Path $rootDir "deps"
$installDir = Join-Path $rootDir "prebuilt\mingw64"
$buildRoot = Join-Path $rootDir "prebuilt\_build"

New-Item -ItemType Directory -Force -Path $installDir, $buildRoot | Out-Null

$commonArgs = @(
    "-G", "MinGW Makefiles",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_C_COMPILER=$gccExe",
    "-DCMAKE_CXX_COMPILER=$gxxExe",
    "-DCMAKE_INSTALL_PREFIX=$installDir",
    "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
    "-DBUILD_SHARED_LIBS=OFF"
)

# 1. zlib-ng（开启 ZLIB_COMPAT 以兼容 libpng）
Write-Host "=== 构建 zlib-ng ==="
$zlibBuild = Join-Path $buildRoot "zlib-ng"
cmake -S (Join-Path $depsDir "zlib-ng") -B $zlibBuild @commonArgs `
    -DZLIB_COMPAT=ON `
    -DZLIB_ENABLE_TESTS=OFF `
    -DZLIBNG_ENABLE_TESTS=OFF `
    -DWITH_GTEST=OFF
if ($LASTEXITCODE -ne 0) { throw "zlib-ng 配置失败" }
cmake --build $zlibBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "zlib-ng 构建失败" }
cmake --install $zlibBuild
if ($LASTEXITCODE -ne 0) { throw "zlib-ng 安装失败" }

# 2. libpng（静态链接刚安装的 zlib-ng）
Write-Host "=== 构建 libpng ==="
$pngBuild = Join-Path $buildRoot "libpng"
cmake -S (Join-Path $depsDir "libpng") -B $pngBuild @commonArgs `
    -DCMAKE_PREFIX_PATH="$installDir" `
    -DZLIB_ROOT="$installDir" `
    -DPNG_SHARED=OFF `
    -DPNG_STATIC=ON `
    -DPNG_TESTS=OFF `
    -DPNG_TOOLS=OFF
if ($LASTEXITCODE -ne 0) { throw "libpng 配置失败" }
cmake --build $pngBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "libpng 构建失败" }
cmake --install $pngBuild
if ($LASTEXITCODE -ne 0) { throw "libpng 安装失败" }

# 3. libwebp（仅静态库 + webpmux/webpdemux）
Write-Host "=== 构建 libwebp ==="
$webpBuild = Join-Path $buildRoot "libwebp"
cmake -S (Join-Path $depsDir "libwebp") -B $webpBuild @commonArgs `
    -DWEBP_BUILD_ANIM_UTILS=OFF `
    -DWEBP_BUILD_CWEBP=OFF `
    -DWEBP_BUILD_DWEBP=OFF `
    -DWEBP_BUILD_GIF2WEBP=OFF `
    -DWEBP_BUILD_IMG2WEBP=OFF `
    -DWEBP_BUILD_VWEBP=OFF `
    -DWEBP_BUILD_WEBPINFO=OFF `
    -DWEBP_BUILD_WEBPMUX=OFF `
    -DWEBP_BUILD_EXTRAS=OFF `
    -DWEBP_BUILD_LIBWEBPMUX=ON
if ($LASTEXITCODE -ne 0) { throw "libwebp 配置失败" }
cmake --build $webpBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "libwebp 构建失败" }
cmake --install $webpBuild
if ($LASTEXITCODE -ne 0) { throw "libwebp 安装失败" }

Write-Host "=== 全部第三方静态库已安装至 $installDir ==="
