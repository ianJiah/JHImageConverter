# 在 F 盘 third_party/prebuilt/ 下构建并安装 M4 静态第三方库（lcms2 / libtiff / expat / exiv2）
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
    "-DCMAKE_PREFIX_PATH=$installDir",
    "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
    "-DBUILD_SHARED_LIBS=OFF"
)

# 1. Little CMS 2（纯 C 零依赖色彩管理）
Write-Host "=== 构建 lcms2 ==="
$lcmsBuild = Join-Path $buildRoot "lcms2"
cmake -S (Join-Path $rootDir "cmake\lcms2_shim") -B $lcmsBuild @commonArgs `
    -DLCMS2_SRC_DIR="$(Join-Path $depsDir 'lcms2')"
if ($LASTEXITCODE -ne 0) { throw "lcms2 配置失败" }
cmake --build $lcmsBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "lcms2 构建失败" }
cmake --install $lcmsBuild
if ($LASTEXITCODE -ne 0) { throw "lcms2 安装失败" }

# 2. libtiff（静态链接 F 盘 zlib-ng，关闭未装可选项）
Write-Host "=== 构建 libtiff ==="
$tiffBuild = Join-Path $buildRoot "libtiff"
cmake -S (Join-Path $depsDir "libtiff") -B $tiffBuild @commonArgs `
    -DZLIB_ROOT="$installDir" `
    -Dtiff-tools=OFF `
    -Dtiff-tests=OFF `
    -Dtiff-contrib=OFF `
    -Dtiff-docs=OFF `
    -Dlzma=OFF `
    -Dzstd=OFF `
    -Dlerc=OFF `
    -Djbig=OFF `
    -Djpeg12=OFF `
    -Djpeg=OFF `
    -Dwebp=OFF
if ($LASTEXITCODE -ne 0) { throw "libtiff 配置失败" }
cmake --build $tiffBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "libtiff 构建失败" }
cmake --install $tiffBuild
if ($LASTEXITCODE -ne 0) { throw "libtiff 安装失败" }

# 3. expat（供 exiv2 XMP 解析使用）
Write-Host "=== 构建 expat ==="
$expatBuild = Join-Path $buildRoot "expat"
cmake -S (Join-Path $depsDir "expat\expat") -B $expatBuild @commonArgs `
    -DEXPAT_BUILD_TOOLS=OFF `
    -DEXPAT_BUILD_EXAMPLES=OFF `
    -DEXPAT_BUILD_TESTS=OFF `
    -DEXPAT_BUILD_DOCS=OFF `
    -DEXPAT_SHARED_LIBS=OFF
if ($LASTEXITCODE -ne 0) { throw "expat 配置失败" }
cmake --build $expatBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "expat 构建失败" }
cmake --install $expatBuild
if ($LASTEXITCODE -ne 0) { throw "expat 安装失败" }

# 4. Exiv2（静态链接 expat 与 zlib-ng，禁用非必需命令行与可选依赖）
Write-Host "=== 构建 exiv2 ==="
$exivBuild = Join-Path $buildRoot "exiv2"
cmake -S (Join-Path $depsDir "exiv2") -B $exivBuild @commonArgs `
    -DZLIB_ROOT="$installDir" `
    -DEXIV2_ENABLE_XMP=ON `
    -DEXIV2_ENABLE_PNG=ON `
    -DEXIV2_ENABLE_NLS=OFF `
    -DEXIV2_ENABLE_BROTLI=OFF `
    -DEXIV2_ENABLE_INIH=OFF `
    -DEXIV2_ENABLE_VIDEO=OFF `
    -DEXIV2_ENABLE_BMFF=ON `
    -DEXIV2_ENABLE_WEBREADY=OFF `
    -DEXIV2_BUILD_EXIV2_COMMAND=OFF `
    -DEXIV2_BUILD_SAMPLES=OFF `
    -DEXIV2_BUILD_UNIT_TESTS=OFF
if ($LASTEXITCODE -ne 0) { throw "exiv2 配置失败" }
cmake --build $exivBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "exiv2 构建失败" }
cmake --install $exivBuild
if ($LASTEXITCODE -ne 0) { throw "exiv2 安装失败" }

Write-Host "=== 全部 M4 第三方静态库已安装至 $installDir ==="
