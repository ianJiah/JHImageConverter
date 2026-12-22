# 第三方开源组件许可证说明

JHImageConverter 在构建与二进制分发中静态或动态使用了以下第三方开源库，各库的完整许可证文本均保留在本目录中：

| 组件 | 版本 | 许可证 | 本目录对应文件 |
| :--- | :--- | :--- | :--- |
| Qt 6（Core / Gui / Qml / Quick / QuickControls2 / Svg） | 6.12.0（动态链接） | LGPL-3.0 / GPL-3.0 / Commercial | 随运行时分发，详见 Qt 官方许可说明 |
| `libjpeg-turbo` | 3.2.2 | IJG / BSD-3-Clause / zlib | `libjpeg-turbo-LICENSE.md`、`libjpeg-turbo-README.ijg` |
| `zlib-ng` | 2.2.4 | zlib | `zlib-ng-LICENSE.md` |
| `libpng` | v1.6.47 | Libpng-2.0 | `libpng-LICENSE.txt` |
| `libwebp` | v1.5.0 | BSD-3-Clause | `libwebp-COPYING.txt` |
| `libtiff` | v4.7.0 | libtiff License | `libtiff-LICENSE.md` |
| `Little CMS 2 (lcms2)` | lcms2.16 | MIT | `lcms2-LICENSE.txt` |
| `expat` | R_2_6_4 | MIT | `expat-COPYING.txt` |
| `Exiv2` | v0.28.3 | GPL-2.0-or-later | `exiv2-LICENSE.txt`、`exiv2-GPL-2.0-COPYING.txt` |
| `libaom` | v3.12.1 | BSD-2-Clause + Alliance for Open Media Patent License | `aom-LICENSE.txt`、`aom-PATENTS.txt` |
| `libavif` | v1.2.1 | BSD-2-Clause | `libavif-LICENSE.txt` |
| `libde265` | v1.0.15 | LGPL-3.0-or-later | `libde265-LGPL-3.0-COPYING.txt` |
| `x265` | 4.0 | GPL-2.0-or-later | `x265-GPL-2.0-COPYING.txt` |
| `libheif` | v1.19.7 | LGPL-3.0-or-later | `libheif-LGPL-3.0-COPYING.txt` |
| `libjxl`（含 `highway` / `brotli` / `skcms`） | v0.11.1 | BSD-3-Clause | `libjxl-LICENSE.txt`、`libjxl-PATENTS.txt` |

> 说明：由于当前构建静态链接了 `Exiv2`（GPL-2.0-or-later）与 `x265`（GPL-2.0-or-later），对外分发二进制安装包时须遵守 GPL-2.0-or-later 的相关条款；主项目仓库根目录独立许可证文件将在作者确认协议后补齐。
