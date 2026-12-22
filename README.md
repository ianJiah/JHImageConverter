# JHImageConverter（图片转换器）

一款基于 **C++20 / Qt 6 (Quick / QML)** 的桌面端高性能批量图片转换器，采用清新自然的薄荷绿界面风格，支持「精简 / 专业」双模式。

## 当前进度（M1 ~ M5 已全部完成）

- **M1 基础骨架**：CMake + Qt 6 + C++20 工程结构、薄荷绿主题双模式 QML 主界面、拖拽扫描、文件魔数识别、`TaskListModel` 批量节流更新（40ms）、`ThumbnailProvider` 异步缩略图 LRU 缓存（32 MB）。
- **M2 异步引擎**：C++20 惰性协程 `Task<T>`（对称转移 + 异常传播）、`ThreadPool`（`std::jthread` + 动态并发槽位限流）、`IoPool`（IO 解耦池）、`MemoryBudget`（非阻塞异步内存背压 + 超大单图防死锁）、`AtomicFile` 原子写入。
- **M3 基础编解码**：统一 `ICodec` / `CodecRegistry` 与 `ConvertPipeline` 协程流水线，已静态接入 **BMP**（自研零依赖）、**JPG**（`libjpeg-turbo` TurboJPEG 3）、**PNG**（`libpng` + `zlib-ng` AVX2/AVX-512）、**WebP**（`libwebp`）。
- **M4 高级处理与新格式**：
  - 色彩管理：`Little CMS 2 (lcms2)`（sRGB / Display P3 / Adobe RGB、4 种渲染意图、黑点补偿 BPC、Alpha 保留）
  - 重采样：`ImageResizer` 两遍可分离卷积（`Lanczos3` / `Bicubic` / `Bilinear` / `Nearest`，RGBA 预乘无黑边）
  - 元数据：`Exiv2`（保留/剥离 EXIF / GPS / ICC / XMP，保留 EXIF 时可精准剥离 GPS 隐私标签）
  - 新格式：**TIFF**（`libtiff` 无损 Deflate 压缩 + ICC 透传）
  - *注：`AVIF / HEIC / JXL` 已预留 CMake 开关与扩展点，后续安装 `meson` / `nasm` 后可按需启用。*
- **M5 体验打磨**：`SettingsStore` JSON 防抖配置持久化、输出格式可用状态标识、精简/专业切换平滑动画、整体与单任务进度条、失败/跳过原因悬浮提示、输出文件快捷定位、无边框四边缩放、常用快捷键（`Ctrl+O` / `Ctrl+Shift+O` / `Ctrl+Return` / `Esc`）与矢量空态图标。

## 构建要求

- CMake 3.22+
- Qt 6.5+（Core / Gui / Qml / Quick / QuickControls2 / Svg）
- 支持 C++20 的编译器（MinGW GCC 13+ 或 MSVC 2022+）

## 依赖准备（D 盘 / F 盘，不占用 C 盘）

详见 [third_party/README.md](third_party/README.md)。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\fetch_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\build_deps.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\build_m4_deps.ps1
```

## 快速构建与测试（MinGW 示例）

```powershell
cmake -B build/debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="D:/Qt/6.12.0/mingw_64"
cmake --build build/debug -j
ctest --test-dir build/debug --output-on-failure
```

## Release 构建与 Windows 打包（便携包 + 安装程序）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File third_party\package_release.ps1 -Version 0.2.0
```

可通过 `-QtDir`、`-MinGwBin`、`-CMakeBin`、`-LibJpegTurboRoot` 参数或对应环境变量指定自定义路径；产物输出至：
- `build/dist/JHImageConverter-v0.2.0-win64.zip`（免安装便携包）
- `build/dist/JHImageConverter-v0.2.0-win64-setup.exe`（Inno Setup 安装程序，可用 `-SkipInstaller` 跳过）

## 许可证说明

第三方开源组件许可证文本见 [third_party/licenses/THIRD_PARTY_NOTICES.md](third_party/licenses/THIRD_PARTY_NOTICES.md)。

## 文档

- 详细设计文档：[docs/图片转换器详细设计文档.md](docs/图片转换器详细设计文档.md)
- 协作与编码规范：[AGENTS.md](AGENTS.md)
