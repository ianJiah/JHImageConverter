# third_party 第三方依赖说明

本目录用于管理 **JHImageConverter** 的外部图像处理依赖，所有源码与静态库均保存在 **F 盘**（`deps/`、`prebuilt/`）及用户指定的 **D 盘**，不占用 C 盘空间，且 `deps/` 与 `prebuilt/` 不提交到 Git 主仓库。

## 已接入依赖（MinGW 64-bit 静态链接）

| 库名 | 版本 / 来源 | 作用 |
| :--- | :--- | :--- |
| `libjpeg-turbo` | 3.2.2（`D:/libjpeg-turbo-gcc64`） | JPG 高速 SIMD 编解码（TurboJPEG 3 API） |
| `zlib-ng` | 2.2.4（F 盘源码构建，AVX2/AVX-512） | PNG / TIFF / Exiv2 高速压缩底层 |
| `libpng` | v1.6.47（F 盘源码构建） | PNG 编解码与 ICC 透传 |
| `libwebp` | v1.5.0（F 盘源码构建） | WebP 有损/无损/Alpha 编解码 |
| `libtiff` | v4.7.0（F 盘源码构建） | TIFF Deflate 无损编解码与 ICC 透传 |
| `Little CMS 2` | lcms2.16（F 盘源码构建） | ICC 色彩空间转换、渲染意图与 BPC |
| `expat` | R_2_6_4（F 盘源码构建） | Exiv2 XMP XML 解析依赖 |
| `Exiv2` | v0.28.3（F 盘源码构建） | EXIF / GPS / XMP 元数据迁移与剥离 |
| `libaom` | v3.12.1（F 盘源码构建，NASM 汇编加速） | AV1 视频/图像底层编解码 |
| `libavif` | v1.2.1（F 盘源码构建） | AVIF 编解码、Alpha 与 ICC 透传 |
| `libde265` | v1.0.15（F 盘源码构建） | HEVC 静态解码器 |
| `x265` | 4.0（F 盘源码构建，NASM 汇编加速） | HEVC 静态编码器（GPL-2.0-or-later） |
| `libheif` | v1.19.7（F 盘源码构建，全静态无插件 DLL） | HEIC 容器编解码与 ICC 透传 |
| `libjxl` | v0.11.1（F 盘源码构建，含 Highway/Brotli/skcms） | JPEG XL 编解码、无损、高位深与 ICC 透传 |

## 复现构建命令

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\fetch_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\build_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\build_m4_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\fetch_m6_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\build_m6_deps.ps1 -Target all
```

> 说明：构建 `libaom` 与 `x265` 汇编加速需安装 `NASM` 与 `Ninja`（`build_m6_deps.ps1` 会自动复用 Git for Windows 自带的 `perl.exe`）。
