# 一键拉取 AVIF / HEIC / JXL 第三方源码依赖至 third_party/deps/（不占用 C 盘）
param(
    [string]$Proxy = $(if ($env:HTTPS_PROXY) { $env:HTTPS_PROXY } else { "" })
)

$ErrorActionPreference = "Stop"

$depsDir = Join-Path $PSScriptRoot "deps"
if (-not (Test-Path $depsDir)) {
    New-Item -ItemType Directory -Path $depsDir | Out-Null
}

$gitArgs = @()
if (-not [string]::IsNullOrWhiteSpace($Proxy)) {
    $gitArgs += @("-c", "http.proxy=$Proxy", "-c", "https.proxy=$Proxy")
    $env:HTTP_PROXY = $Proxy
    $env:HTTPS_PROXY = $Proxy
}

$repos = @(
    @{ Name = "aom";      Url = "https://aomedia.googlesource.com/aom";              Branch = "v3.12.1" },
    @{ Name = "libavif";  Url = "https://github.com/AOMediaCodec/libavif.git";       Branch = "v1.2.1" },
    @{ Name = "libde265"; Url = "https://github.com/strukturag/libde265.git";        Branch = "v1.0.15" },
    @{ Name = "x265";     Url = "https://bitbucket.org/multicoreware/x265_git.git";  Branch = "4.0" },
    @{ Name = "libheif";  Url = "https://github.com/strukturag/libheif.git";         Branch = "v1.19.7" },
    @{ Name = "libjxl";   Url = "https://github.com/libjxl/libjxl.git";              Branch = "v0.11.1" }
)

foreach ($repo in $repos) {
    $target = Join-Path $depsDir $repo.Name
    if (Test-Path $target) {
        Write-Host "[跳过] 已存在：$($repo.Name)"
        continue
    }
    Write-Host "[拉取] $($repo.Name) ($($repo.Branch)) -> $target"
    & git @gitArgs clone --depth 1 --branch $repo.Branch $repo.Url $target
    if ($LASTEXITCODE -ne 0) { throw "拉取 $($repo.Name) 失败" }
}

# 仅初始化 libjxl 编译静态核心所需的子模块（避免拉取海量测试语料）
$jxlDir = Join-Path $depsDir "libjxl"
if (Test-Path $jxlDir) {
    Write-Host "[子模块] 初始化 libjxl 必要依赖 (highway / brotli / skcms)..."
    & git @gitArgs -C $jxlDir submodule update --init --depth 1 third_party/highway third_party/brotli third_party/skcms
    if ($LASTEXITCODE -ne 0) { throw "初始化 libjxl 子模块失败" }
}

Write-Host "全部 AVIF / HEIC / JXL 依赖拉取完成！"
