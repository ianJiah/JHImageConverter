# 更新日志

## v0.5.0

### 新功能

- **目标体积自适应拟合（`SizeFitter`）**：参考 Filee `FitToSize` 思路，实现全内存迭代的目标文件大小上限控制（`不限制 / 100 KB / 200 KB / 500 KB / 1 MB / 2 MB / 5 MB`）；超限时先以步长 `-10` 降质量，再按面积比等比缩小像素（长边保底 `640px`），达标后在区间内最多 7 轮二分回升至最高可用质量，零临时写盘。
- **输出路径并发预留表（`OutputReservation`）**：锁内原子检查磁盘与内存预留状态，杜绝多线程同名输出路径竞态；通过 RAII `OutputLease` 在失败/取消时仅清理本任务独占的半成品（保护 `Overwrite` 原文件）并自动向上回收新建空目录。
- **透明边缘自动裁剪**：新增 `ImageBuffer::trimTransparentBorders()`（支持 `Rgba8 / Rgba16 / RgbaF32`），仅去除 `alpha == 0` 的四周留白而不误裁纯色背景；无透明边、全透明或无 Alpha 时零拷贝返回，接入「图像变换」面板与四语言译文。
- **目标格式最大边长自动钳制**：编码前按各格式硬上限等比向下钳制尺寸（JPEG `65500`、WebP `16383`、AVIF/HEIC `16384`），避免超长图编码失败，并同步纳入 16-bit 降采样判定。
- **仅在体积更小时保存**：专业模式输出栏新增开关，同格式且未改动像素/几何/色彩空间时，若输出体积未小于源文件则跳过保存并回收空目录。
- **Android 端全面完善（首次同步发布 APK）**：
  - 新增自定义 `MainActivity.java` 与动态 JNI 回调，打通从系统相册/文件管理器通过 `SEND` / `SEND_MULTIPLE` 分享图片到本应用的冷启动与热启动接收链路；
  - 健壮化 `StorageBridge.java`（SAF 写入异常自动清理 0 字节残余文档、Android 9 及以下相册自动避重、兼容 Android 14+ `READ_MEDIA_VISUAL_USER_SELECTED` 部分授权）；
  - 更新 Android 自适应图标 `ic_launcher_foreground.xml` 与全部 5 档密度（`mdpi ~ xxxhdpi`）的 `JH` 标志薄荷绿图标；
  - 移动端 QML 适配 Qt 6.12 `SafeArea.margins`（Android 15/16 Edge-to-Edge 状态栏/导航手势条安全区）与系统返回键拦截；
  - 移动端补齐「图像变换」卡片、「仅在体积更小时保存」、「界面语言」热切换、「移除已完成」、主按钮智能「重新转换」与单图「重转」按钮；
  - 补齐 46 条移动端多语言词条（总计 185 条，简体中文 / 繁體中文 / English / 日本語全部完成）。

### 修复

- 修复几何变换（EXIF 方向校正、旋转/翻转、透明裁剪、缩放、最大边长钳制或体积拟合缩放）后回写 EXIF 未清除内嵌旧缩略图的问题，通过 `Exiv2::ExifThumb::erase()` 清理旧缩略图并保留其他 EXIF 标签。

### 注意事项

- Windows 桌面端提供 `JHImageConverter-v0.5.0-win64-setup.exe`（安装程序，支持覆盖安装、桌面快捷方式与卸载）与 `JHImageConverter-v0.5.0-win64.zip`（免安装便携包）。
- Android 端提供 `JHImageConverter-v0.5.0-arm64-v8a.apk`（支持 **JPG / PNG / WebP / TIFF / BMP** 与 **Little CMS 2** 色彩管理；`Exiv2 / AVIF / HEIC / JXL` 暂未编译进 `arm64-v8a` 预编译依赖，界面已自动隐藏未启用格式）。
- 本次发布的 APK 使用测试签名密钥（`debug.keystore`）签名，仅供安装体验与测试，覆盖升级后续正式签名包前可能需要卸载旧版。
- 桌面端静态链接了 `Exiv2` v0.28.3（`GPL-2.0-or-later`）与 `x265` 4.0（`GPL-2.0-or-later`），第三方许可证见 `licenses/`。

## v0.4.0

### 新功能

- **多语言国际化（热切换）**：接入 `Qt6::LinguistTools` 与 `LanguageManager`，标题栏支持一键实时切换 **简体中文 / 繁體中文 / English / 日本語**（无需重启，设置自动持久化），覆盖桌面端全部界面、文件过滤器与任务状态文案（共 133 条）。
- **色彩空间增强（RGB → 灰度图）**：基于 Little CMS 2 `cmsCreateGrayProfile` 新增 `ColorSpaceTarget::Grayscale`，支持 `RGB / RGBA`（8/16-bit）精确转灰度并生成标准灰度 ICC 配置，全 8 种格式均可正常导出；并在「图像变换」区提供一键「转换为灰度图」快捷开关。
- **图像旋转与翻转**：新增 `0° / 90° / 180° / 270°` 顺时针旋转与水平/垂直镜像翻转，接入转换流水线并持久化至本地配置。
- **重采样插值算法扩展**：在原有 `Lanczos3 / Bicubic / Bilinear / Nearest` 基础上新增 **Lanczos2**、**Mitchell-Netravali**、**区域平均（Area）** 与 **Spline36** 四种经典算法；开启缩放后即可直接选择插值算法。
- **多次转换体验优化**：队列无待转换项时底部主按钮自动切换为 **「重新转换（N 项）」**，点击自动重置并再次执行；单张已结束任务悬停新增 **「↻」** 快捷按钮支持仅重转该图。
- **全新桌面应用图标**：重绘带 `JH` 几何矢量标志的薄荷绿主题图标（`app_icon.svg`），并生成含 `16 ~ 256` 共 7 个尺寸层的 `app_icon.ico`。
- **界面文案优化**：将队列工具栏「清理已完成」调整为更直观的 **「移除已完成图片」** 并同步四语言译文。
- **Android 跨平台基础代码**：仓库已合入 Android 存储桥接、CMake 交叉编译脚本与移动端 QML 界面基础实现（本版本发布包聚焦 Windows 64-bit）。

### 修复

- 修复 `StyledComboBox` 绑定 C++ `QVariantList` 时展开项文字空白的问题，改为直接使用 `control.textAt(index)` 并加宽语言选择器。
- 修复携带灰度 ICC 配置（`cmsSigGrayData`）的 `RGB8 / RGBA8` 缓冲（如灰度 `TIFF / WebP` 解码后）再次转灰度或转 `sRGB` 时报 `创建灰度色彩转换管线失败` 的问题；新增 `openMatchingSourceProfile()` 校验源 ICC 色彩空间一致性并补充回归测试。

### 注意事项

- 下载 `JHImageConverter-v0.4.0-win64-setup.exe` 可直接安装（支持覆盖安装、桌面快捷方式与卸载）；如需免安装便携版，请下载 `JHImageConverter-v0.4.0-win64.zip` 解压后运行 `JHImageConverter.exe`。
- 本版本主要面向 Windows 桌面端；Android 端将在后续版本进一步优化与发布。
- 当前静态链接了 `Exiv2` v0.28.3（`GPL-2.0-or-later`）与 `x265` 4.0（`GPL-2.0-or-later`），第三方许可证见 `licenses/`；仓库根目录独立 `LICENSE` 将在后续版本补齐。

## v0.3.0

### 新功能

- 自定义输出目录新增「保留原目录结构」开关（支持配置持久化），按导入文件夹相对子路径自动重建输出目录层级。
- 任务队列新增「重试失败」与「重置队列」操作，支持失败项一键重试以及同一批图片切换格式后重新转换。
- 新增 `AVIF / HEIC / JXL` 容器头尺寸轻量读取与 `ThumbnailProvider` 内置编解码回退，在未安装对应 Qt 图像插件的 Windows 环境下仍可正常显示分辨率与缩略图。
- 接入 `libwebpmux` 与 `libwebpdemux`，补齐 `WebP` 内嵌 `ICCP` 色彩配置文件读取与写入支持。
- 底部输出栏新增批量转换体积变化汇总（如 `节省 62.3%（-18.40 MB）`）与「打开目录」快捷按钮。
- 专业模式编码参数与元数据开关按目标格式实际能力动态启用/禁用并附带中文说明提示（`保留 GPS` 随 `保留 EXIF` 联动）。
- 任务队列记录每个任务实际执行时的目标格式，切换全局目标格式不再改动已完成历史任务的目标格式徽章。

### 修复

- 补齐无边框窗口左上、右上、左下三个角的斜向拖拽缩放热区，内缩四边热区并显式设置层级，全屏与最大化时自动隐藏缩放热区。
- 在转换流水线接入 `EXIF Orientation`（1~8）像素自动旋转规范化（仅对未自动旋转像素的 `JPEG / PNG / WebP` 解码器生效），修复手机竖拍照片导出后方向错误问题。
- 补齐 `ColorManager` 的 `Rgb16 / Rgba16` 16 位色彩空间转换与 `ImageBuffer::to8Bit()` 安全降采样兜底，修复高色深 `AVIF / JXL` 跨格式转换或缩放时失败的问题。
- 透明 `RGBA` 图像转 `JPEG` 时默认按纯白背景（`#FFFFFF`）执行 Alpha 合成，避免透明区域变黑或出现脏色。

### 注意事项

- 同时提供 `JHImageConverter-v0.3.0-win64-setup.exe`（Windows 安装程序，支持覆盖安装、桌面快捷方式与卸载）和 `JHImageConverter-v0.3.0-win64.zip`（免安装便携包）。
- 当前静态链接了 `Exiv2` v0.28.3（`GPL-2.0-or-later`）与 `x265` 4.0（`GPL-2.0-or-later`），第三方许可证见 `licenses/`；仓库根目录独立 `LICENSE` 将在后续版本补齐。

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
