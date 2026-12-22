# 一键拉取 M3 + M4 第三方源码依赖至 third_party/deps/（不占用 C 盘）
$ErrorActionPreference = "Stop"

$depsDir = Join-Path $PSScriptRoot "deps"
if (-not (Test-Path $depsDir)) {
    New-Item -ItemType Directory -Path $depsDir | Out-Null
}

$repos = @(
    @{ Name = "zlib-ng"; Url = "https://github.com/zlib-ng/zlib-ng.git"; Branch = "2.2.4" },
    @{ Name = "libpng";  Url = "https://github.com/pnggroup/libpng.git"; Branch = "v1.6.47" },
    @{ Name = "libwebp"; Url = "https://github.com/webmproject/libwebp.git"; Branch = "v1.5.0" },
    @{ Name = "lcms2";   Url = "https://github.com/mm2/Little-CMS.git"; Branch = "lcms2.16" },
    @{ Name = "libtiff"; Url = "https://gitlab.com/libtiff/libtiff.git"; Branch = "v4.7.0" },
    @{ Name = "expat";   Url = "https://github.com/libexpat/libexpat.git"; Branch = "R_2_6_4" },
    @{ Name = "exiv2";   Url = "https://github.com/Exiv2/exiv2.git"; Branch = "v0.28.3" }
)

foreach ($repo in $repos) {
    $target = Join-Path $depsDir $repo.Name
    if (Test-Path $target) {
        Write-Host "[跳过] 已存在：$($repo.Name)"
        continue
    }
    Write-Host "[拉取] $($repo.Name) ($($repo.Branch)) -> $target"
    git clone --depth 1 --branch $repo.Branch $repo.Url $target
}

Write-Host "全部依赖拉取完成！libjpeg-turbo 请通过 CMake 变量 LIBJPEG_TURBO_ROOT 指定路径（如 D:/libjpeg-turbo-gcc64）。"
