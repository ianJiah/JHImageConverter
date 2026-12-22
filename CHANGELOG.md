# 更新日志

## v0.2.0

### 新功能

- 新增 `AVIF`（`libavif v1.2.1` + `libaom v3.12.1`）、`HEIC`（`libheif v1.19.7` + `libde265 v1.0.15` + `x265 4.0`）和 `JXL`（`libjxl v0.11.1`）三种格式的静态编解码支持，实现全部 8 种格式互转。
- 新增 `resources/icons/app_icon.ico` 多尺寸图标与 `resources/app_icon.rc` 版本资源，并接入 Inno Setup 安装脚本，同时提供便携版 `.zip` 与 Windows 安装程序 `-setup.exe`。
- 统一减小界面窗口外壳、卡片、按钮、控件、徽章与缩略图的边框圆角幅度，视觉更加利落。
- 新增 `fetch_m6_deps.ps1` 与 `build_m6_deps.ps1`（Ninja + NASM 汇编加速），并补齐新增第三方库许可证与专利声明。

### 修复

- 修复 `MagicSniffer` 在主品牌为 `mif1`/`msf1` 时提前判定为 `HEIC`、漏判兼容品牌 `avif`/`avis` 的问题。
- 修复 MinGW-w64 GCC 13 下 `libjxl` AVX2 32 字节栈未对齐导致的崩溃，改为保留 `SSE4`/`SSE2` SIMD 稳定运行。
- 移除主界面右下角 `C++20 / 槽位 / 已接入` 技术摘要，精简面向用户的格式不可用提示文案。

### 注意事项

- 提供两种安装包：`JHImageConverter-v0.2.0-win64-setup.exe`（标准安装程序，支持桌面快捷方式与卸载）和 `JHImageConverter-v0.2.0-win64.zip`（免安装便携版，解压即用）。
- 当前静态链接了 `Exiv2` v0.28.3（`GPL-2.0-or-later`）与 `x265` 4.0（`GPL-2.0-or-later`），第三方许可证见 `licenses/`；仓库根目录独立 `LICENSE` 将在后续版本补齐。

## v0.1.0

### 新功能

- 实现基于 C++20 / Qt 6 (Quick / QML) 的桌面端批量图片转换器，采用清新薄荷绿界面风格，支持「精简模式 / 专业模式」双模式切换与无边框四边缩放。
- 接入统一 `ICodec` / `CodecRegistry` 与 C++20 协程异步转换流水线（`ThreadPool` 计算/IO 分离、`MemoryBudget` 内存背压、`AtomicFile` 原子写入），支持 BMP、JPG（`libjpeg-turbo`）、PNG（`libpng` + `zlib-ng`）、WebP（`libwebp`）和 TIFF（`libtiff`）五种格式编解码互转。
- 支持 `Little CMS 2 (lcms2)` ICC 色彩空间转换（sRGB / Display P3 / Adobe RGB、四种渲染意图、黑点补偿 BPC）、可分离卷积重采样（`Lanczos3` / `Bicubic` / `Bilinear` / `Nearest`）以及 `Exiv2` 元数据迁移与 GPS 隐私剥离。
- 支持拖拽与文件/文件夹递归扫描导入、文件魔数识别、40ms 批量节流更新、异步缩略图 LRU 缓存（32 MB）、`SettingsStore` JSON 配置防抖持久化、整体与单任务进度条、失败/跳过原因悬浮提示、输出文件快捷定位及常用快捷键（`Ctrl+O` / `Ctrl+Shift+O` / `Ctrl+Return` / `Esc`）。
- 补齐 `third_party/fetch_deps.ps1` 的 M4 依赖拉取配置、第三方开源许可证文件集合（`third_party/licenses/`）及 Windows 便携包打包脚本（`third_party/package_release.ps1`）。

### 修复

- 修复 `ConverterController::cancelConvert()` 在发出取消请求后立即将运行状态置为 `false` 导致的并发竞态问题；改为等待在途任务实际收尾后再恢复空闲状态，并增加 `batchId` 批次隔离与 `isCancelling` 防连点状态。
- 修复 `ConverterController` 析构时未等待在途分离协程（`DetachedTask`）退出的问题，引入共享 `LifecycleState` 与 `InFlightGuard`，避免关闭窗口时发生悬空访问。
- 修复 `TaskListModel::enqueueStatusUpdate()` 在后台工作线程直接读取非线程安全 `QTimer::isActive()` 的隐患，改为使用 `std::atomic<bool>` 标记防抖投递到主线程启动定时器。
- 修复 `third_party/fetch_deps.ps1` 遗漏 `lcms2`、`libtiff`、`expat`、`exiv2` 四个 M4 依赖导致复现构建失败的问题，并将构建脚本工具链路径调整为支持参数与环境变量覆盖。

### 注意事项

- 本版本为 Windows 64-bit 便携包（`JHImageConverter-v0.1.0-win64.zip`），解压后直接运行 `JHImageConverter.exe` 即可，无需预先安装 Qt 运行时。
- AVIF、HEIC、JPEG XL 三种格式已预留 CMake 开关与界面占位标识，当前版本尚未接入对应编码器，点击时会提示暂未启用。
- 「输出位深（8-bit / 10-bit / 12-bit）」等部分专业编码参数在当前版本尚未接入全部编码器，具体生效范围以各格式能力为准。
- 当前构建静态链接了 `Exiv2` v0.28.3（GPL-2.0-or-later），全部第三方许可证文件已附带于发布包 `licenses/` 及仓库 `third_party/licenses/` 目录；主项目仓库根目录独立 `LICENSE` 文件将在后续确认协议后补齐。
