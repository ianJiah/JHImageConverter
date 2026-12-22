# 在 F 盘 third_party/prebuilt/ 下静态构建并安装 AVIF / HEIC / JXL 依赖（MinGW 64-bit + Ninja + NASM）
param(
    [ValidateSet("all", "aom", "avif", "heif", "jxl")]
    [string]$Target = "all",
    [string]$MinGwBin = $(if ($env:MINGW_BIN) { $env:MINGW_BIN } else { "D:\Qt\Tools\mingw1310_64\bin" }),
    [string]$CMakeBin = $(if ($env:CMAKE_BIN) { $env:CMAKE_BIN } else { "D:\Qt\Tools\CMake_64\bin" }),
    [string]$NinjaBin = $(if ($env:NINJA_BIN) { $env:NINJA_BIN } else { "D:\Qt\Tools\Ninja" }),
    [string]$NasmBin = $(if ($env:NASM_BIN) { $env:NASM_BIN } else { "$env:LOCALAPPDATA\bin\NASM" }),
    [int]$Jobs = 12
)

$ErrorActionPreference = "Stop"

# 若系统未单独安装 Perl，则自动复用 Git for Windows 自带的 perl（libaom 配置需要）
$gitUsrBin = "D:\Program Files\Git\usr\bin"
$extraPaths = @()
if (Test-Path (Join-Path $gitUsrBin "perl.exe")) {
    $extraPaths += $gitUsrBin
}

$env:PATH = (@($MinGwBin, $CMakeBin, $NinjaBin, $NasmBin) + $extraPaths -join ";") + ";" + $env:PATH
$gccExe = (Join-Path $MinGwBin "gcc.exe").Replace('\', '/')
$gxxExe = (Join-Path $MinGwBin "g++.exe").Replace('\', '/')
$nasmExe = (Join-Path $NasmBin "nasm.exe").Replace('\', '/')
$ninjaExe = (Join-Path $NinjaBin "ninja.exe").Replace('\', '/')

if (-not (Test-Path $nasmExe)) {
    $foundNasm = Get-Command nasm -ErrorAction SilentlyContinue
    if ($foundNasm) { $nasmExe = $foundNasm.Source.Replace('\', '/') }
}

$rootDir = $PSScriptRoot
$depsDir = Join-Path $rootDir "deps"
$installDir = (Join-Path $rootDir "prebuilt\mingw64").Replace('\', '/')
$buildRoot = Join-Path $rootDir "prebuilt\_build"

New-Item -ItemType Directory -Force -Path $installDir, $buildRoot | Out-Null

$commonArgs = @(
    "-G", "Ninja",
    "-DCMAKE_MAKE_PROGRAM=$ninjaExe",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_C_COMPILER=$gccExe",
    "-DCMAKE_CXX_COMPILER=$gxxExe",
    "-DCMAKE_ASM_NASM_COMPILER=$nasmExe",
    "-DCMAKE_INSTALL_PREFIX=$installDir",
    "-DCMAKE_PREFIX_PATH=$installDir",
    "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
    "-DBUILD_SHARED_LIBS=OFF"
)

function Invoke-CMakeBuildAndInstall {
    param(
        [string]$Name,
        [string]$SourceDir,
        [string]$BuildDir,
        [string[]]$ExtraArgs
    )
    Write-Host "=== 构建 $Name ==="
    cmake -S $SourceDir -B $BuildDir @commonArgs @ExtraArgs
    if ($LASTEXITCODE -ne 0) { throw "$Name 配置失败" }
    cmake --build $BuildDir -j $Jobs
    if ($LASTEXITCODE -ne 0) { throw "$Name 构建失败" }
    cmake --install $BuildDir
    if ($LASTEXITCODE -ne 0) { throw "$Name 安装失败" }
}

# 1. libaom（AV1 编解码核心，开启 NASM 汇编加速）
if ($Target -in @("all", "aom", "avif")) {
    # 兼容 NASM 3.x：-Ox 帮助信息从 nasm -hf 迁移至 nasm -hO，避免误判不支持 multipass optimization
    $aomOptCmake = Join-Path $depsDir "aom\build\cmake\aom_optimization.cmake"
    if (Test-Path $aomOptCmake) {
        $optContent = Get-Content $aomOptCmake -Raw
        if ($optContent -match 'if\(NOT "\$\{nasm_helptext\}" MATCHES "-Ox"\)') {
            $patched = $optContent -replace `
                'execute_process\(COMMAND \$\{CMAKE_ASM_NASM_COMPILER\} -hf\s+OUTPUT_VARIABLE nasm_helptext\)\s+if\(NOT "\$\{nasm_helptext\}" MATCHES "-Ox"\)', `
                "execute_process(COMMAND `${CMAKE_ASM_NASM_COMPILER} -hf OUTPUT_VARIABLE nasm_helptext)`n  execute_process(COMMAND `${CMAKE_ASM_NASM_COMPILER} -hO OUTPUT_VARIABLE nasm_opt_helptext)`n  if(NOT `"`${nasm_helptext} `${nasm_opt_helptext}`" MATCHES `"-Ox`")"
            Set-Content -Path $aomOptCmake -Value $patched -NoNewline
            Write-Host "[补丁] 已适配 aom test_nasm() 兼容 NASM 3.x"
        }
    }

    Invoke-CMakeBuildAndInstall `
        -Name "aom" `
        -SourceDir (Join-Path $depsDir "aom") `
        -BuildDir (Join-Path $buildRoot "aom") `
        -ExtraArgs @(
            "-DENABLE_DOCS=OFF",
            "-DENABLE_EXAMPLES=OFF",
            "-DENABLE_TESTDATA=OFF",
            "-DENABLE_TESTS=OFF",
            "-DENABLE_TOOLS=OFF",
            "-DENABLE_NASM=ON",
            "-DCONFIG_AV1_HIGHBITDEPTH=1",
            "-DCMAKE_POLICY_DEFAULT_CMP0091=NEW"
        )
}

# 2. libavif（静态链接 libaom，关闭外部 libyuv）
if ($Target -in @("all", "avif")) {
    Invoke-CMakeBuildAndInstall `
        -Name "libavif" `
        -SourceDir (Join-Path $depsDir "libavif") `
        -BuildDir (Join-Path $buildRoot "libavif") `
        -ExtraArgs @(
            "-DAVIF_CODEC_AOM=SYSTEM",
            "-DAVIF_CODEC_AOM_ENCODE=ON",
            "-DAVIF_CODEC_AOM_DECODE=ON",
            "-DAVIF_LIBYUV=OFF",
            "-DAVIF_BUILD_APPS=OFF",
            "-DAVIF_BUILD_TESTS=OFF",
            "-DAVIF_BUILD_EXAMPLES=OFF",
            "-DAVIF_ENABLE_GTEST=OFF"
        )
}

# 3. libde265 + x265 + libheif（HEIC 静态编解码）
if ($Target -in @("all", "heif")) {
    Invoke-CMakeBuildAndInstall `
        -Name "libde265" `
        -SourceDir (Join-Path $depsDir "libde265") `
        -BuildDir (Join-Path $buildRoot "libde265") `
        -ExtraArgs @(
            "-DENABLE_SDL=OFF",
            "-DENABLE_ENCODER=OFF",
            "-DENABLE_DECODER=ON",
            "-DWITH_EXAMPLES=OFF"
        )

    Invoke-CMakeBuildAndInstall `
        -Name "x265" `
        -SourceDir (Join-Path $depsDir "x265\source") `
        -BuildDir (Join-Path $buildRoot "x265") `
        -ExtraArgs @(
            "-DENABLE_SHARED=OFF",
            "-DENABLE_CLI=OFF",
            "-DENABLE_ASSEMBLY=ON",
            "-DENABLE_PIC=ON",
            "-DHIGH_BIT_DEPTH=OFF",
            "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"
        )

    Invoke-CMakeBuildAndInstall `
        -Name "libheif" `
        -SourceDir (Join-Path $depsDir "libheif") `
        -BuildDir (Join-Path $buildRoot "libheif") `
        -ExtraArgs @(
            "-DENABLE_PLUGIN_LOADING=OFF",
            "-DWITH_LIBDE265=ON",
            "-DWITH_X265=ON",
            "-DWITH_AOM_DECODER=OFF",
            "-DWITH_AOM_ENCODER=OFF",
            "-DWITH_DAV1D=OFF",
            "-DWITH_RAV1E=OFF",
            "-DWITH_SvtEnc=OFF",
            "-DWITH_JPEG_DECODER=OFF",
            "-DWITH_JPEG_ENCODER=OFF",
            "-DWITH_OpenJPEG_DECODER=OFF",
            "-DWITH_OpenJPEG_ENCODER=OFF",
            "-DWITH_OpenH264_DECODER=OFF",
            "-DWITH_UVG266=OFF",
            "-DWITH_VVDEC=OFF",
            "-DWITH_VVENC=OFF",
            "-DWITH_GDK_PIXBUF=OFF",
            "-DWITH_EXAMPLES=OFF",
            "-DWITH_REDUCED_VISIBILITY=OFF"
        )
}

# 4. libjxl（JPEG XL 静态编解码，使用自带 Highway / Brotli / skcms）
if ($Target -in @("all", "jxl")) {
    # 规避 MinGW-w64 GCC 13 下 Windows 16 字节栈与 AVX2 32 字节 vmovaps 栈对齐冲突，保留 SSE4/SSE2 SIMD
    $jxlCmake = Join-Path $depsDir "libjxl\CMakeLists.txt"
    if (Test-Path $jxlCmake) {
        $jxlContent = Get-Content $jxlCmake -Raw
        if ($jxlContent -notmatch 'JH_DISABLE_AVX2_MINGW') {
            $patched = $jxlContent -replace `
                'set\(HWY_DISABLED_TARGETS "HWY_SSSE3"\)', `
                "set(HWY_DISABLED_TARGETS `"HWY_SSSE3|HWY_AVX2`") # JH_DISABLE_AVX2_MINGW"
            Set-Content -Path $jxlCmake -Value $patched -NoNewline
            Write-Host "[补丁] 已在 libjxl 中禁用 AVX2（规避 MinGW-w64 栈对齐崩溃），保留 SSE4/SSE2"
        }
    }

    Invoke-CMakeBuildAndInstall `
        -Name "libjxl" `
        -SourceDir (Join-Path $depsDir "libjxl") `
        -BuildDir (Join-Path $buildRoot "libjxl") `
        -ExtraArgs @(
            "-DBUILD_TESTING=OFF",
            "-DJPEGXL_STATIC=OFF",
            "-DJPEGXL_ENABLE_TOOLS=OFF",
            "-DJPEGXL_ENABLE_DOXYGEN=OFF",
            "-DJPEGXL_ENABLE_MANPAGES=OFF",
            "-DJPEGXL_ENABLE_BENCHMARK=OFF",
            "-DJPEGXL_ENABLE_EXAMPLES=OFF",
            "-DJPEGXL_ENABLE_JNI=OFF",
            "-DJPEGXL_ENABLE_SJPEG=OFF",
            "-DJPEGXL_ENABLE_OPENEXR=OFF",
            "-DJPEGXL_ENABLE_SKCMS=ON",
            "-DJPEGXL_ENABLE_TCMALLOC=OFF",
            "-DJPEGXL_ENABLE_JPEGLI=OFF",
            "-DJPEGXL_ENABLE_VIEWERS=OFF",
            "-DJPEGXL_ENABLE_TRANSCODE_JPEG=OFF",
            "-DJPEGXL_BUNDLE_LIBPNG=OFF",
            "-DJPEGXL_FORCE_SYSTEM_BROTLI=OFF",
            "-DJPEGXL_FORCE_SYSTEM_HWY=OFF",
            "-DJPEGXL_ENABLE_PLUGINS=OFF",
            "-DJPEGXL_ENABLE_FUZZERS=OFF"
        )
}

Write-Host "=== 目标 $Target 构建完成，已安装至 $installDir ==="
