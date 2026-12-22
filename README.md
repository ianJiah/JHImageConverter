# JHImageConverter（图片转换器）

一款基于 **C++20 / Qt 6 (Quick / QML)** 的桌面端高性能批量图片转换器，采用清新自然的薄荷绿界面风格，支持「精简 / 专业」双模式。

## 当前进度

- **M1 基础骨架（进行中）**：
  - CMake + Qt 6 + C++20 工程结构
  - 薄荷绿主题 QML 主界面框架（自定义标题栏、拖拽区、虚拟化任务列表、精简/专业双模式设置面板）
  - 递归文件扫描、文件魔数识别、`TaskListModel` 批量节流更新、`ThumbnailProvider` 异步缩略图 LRU 缓存
- **后续计划**：
  - M2：C++20 协程任务引擎、`ThreadPool` / `IoPool` 与 `MemoryBudget` 内存背压
  - M3：接入 `libjpeg-turbo`、`libpng`、`libwebp` 与自研 BMP 编解码器
  - M4：接入 `Little CMS 2`、`zimg`、`Exiv2` 及 `AVIF / HEIC / JXL / TIFF`
  - M5：交互细节打磨、预设持久化与异常提示完善

## 构建要求

- CMake 3.22+
- Qt 6.5+（Core / Gui / Qml / Quick / QuickControls2 / Svg）
- 支持 C++20 的编译器（MinGW GCC 13+ 或 MSVC 2022+）

## 快速构建（MinGW 示例）

```powershell
cmake -B build/debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="D:/Qt/6.12.0/mingw_64"
cmake --build build/debug -j
```

## 文档

- 详细设计文档：[docs/图片转换器详细设计文档.md](docs/图片转换器详细设计文档.md)
- 协作与编码规范：[AGENTS.md](AGENTS.md)
