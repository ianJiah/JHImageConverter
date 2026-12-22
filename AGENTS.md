# AGENTS.md

本文件为参与 **ImageConverter（图片转换器）** 开发的 AI 代理（Agent）与开发者提供统一的项目背景、编码规范、注释要求与 Git 提交约束。修改或新增代码前，请先阅读并严格遵守本规范。

## 1. 项目介绍

**ImageConverter** 是一款面向桌面端的高性能批量图片转换器，采用清新自然的薄荷绿界面风格，支持「精简 / 专业」双模式。

- **技术栈**：CMake 3.22+ / C++20 / Qt 6 (Quick / QML)
- **支持格式**：JPG、PNG、WebP、AVIF、HEIC、JXL、TIFF、BMP
- **核心能力**：
  - 质量、编码速度、色度抽样（4:2:0 / 4:2:2 / 4:4:4）、位深、渐进式/无损、Alpha 质量控制
  - 色彩管理（Little CMS 2：ICC 转换、渲染意图、黑点补偿 BPC）
  - 尺寸与重采样（zimg / libyuv：Lanczos3 等插值与等比锁定）
  - 元数据控制（Exiv2：EXIF / GPS / ICC / XMP 保留与剥离）
- **性能架构**：基于 C++20 协程、`std::jthread` 计算/IO 分离线程池及 `MemoryBudget` 内存背压控制，配合 `TaskListModel` 批量节流更新与异步缩略图缓存。

### 目录结构速览

```text
ImageConverter/
├── include/          # C++20 头文件（按 core/async/codec/pipeline/models/controllers/providers/utils 划分）
├── src/              # 与 include/ 镜像对应的 .cpp 实现
├── qml/              # QML 视图层（Main.qml、theme/、components/、panels/、sections/）
├── resources/        # 静态资源（icons/、icc/、presets/、fonts/、i18n/）
├── third_party/      # 外部第三方库（cmake/、prebuilt/、deps/、licenses/）
└── CMakeLists.txt    # 根构建脚本
```

## 2. 编码风格规范

### 2.1 排版与格式

- **大括号风格**：严格使用 **Allman（换行）风格**，函数、类、`if / else`、`while`、`for`、`switch` 的左大括号 `{` 独占一行。
- **缩进**：统一使用 **4 个空格**，禁止使用 Tab。
- **空行**：逻辑代码块之间保留一个空行，保持代码清晰易读。
- **字符串编码**：MSVC 下开启 `/utf-8`，源码文件统一保存为 UTF-8（无 BOM）。

### 2.2 命名规范

- **类名 / 结构体 / 枚举**：大驼峰 `PascalCase`（如 `ConvertPipeline`、`ImageBuffer`、`TaskListModel`）。
- **成员函数 / 信号 / 槽 / 普通函数**：小驼峰 `camelCase`（如 `startBatchConvert()`、`onTaskFinished()`）。
- **成员变量**：统一使用 `m_` 前缀（如 `m_threadPool`、`m_isRunning`、`m_taskModel`）。
- **局部变量**：小驼峰 `camelCase`，语义直观（如 `task`、`buffer`、`srcPath`）。

### 2.3 注释与日志要求（强制）

- **类与结构体注释**：每个类或结构体定义前必须编写**中文注释**，说明其职责与核心用途。
- **函数注释**：每个函数声明或实现前必须编写**中文注释**，说明功能、关键参数与返回值含义。
- **逻辑行内注释**：关键步骤使用简短中文单行注释（`// ...`）说明意图。
- **调试日志**：统一使用 `qDebug()`、`qWarning()` 或项目封装的日志宏，输出清晰的中文提示与关键上下文信息。

### 2.4 C++ / Qt 风格参考示例

```cpp
// 图片转换控制器：负责接收 QML 指令并调度批量转换任务
class ConverterController : public QObject
{
    Q_OBJECT

public:
    // 启动当前队列中的批量转换任务
    void startBatchConvert();

private:
    bool m_isRunning = false;           // 当前是否正在执行转换
    TaskListModel* m_taskModel = nullptr; // 任务队列数据模型
};

// 启动当前队列中的批量转换任务
void ConverterController::startBatchConvert()
{
    // 检查当前是否已有任务在运行
    if(m_isRunning)
    {
        qDebug() << "当前已有转换任务正在运行，忽略重复触发！";
        return;
    }

    // 获取待转换任务列表
    QList<ConvertTask> pendingTasks = m_taskModel->getPendingTasks();
    if(pendingTasks.isEmpty())
    {
        qDebug() << "没有需要转换的图片任务。";
        return;
    }

    m_isRunning = true;
    emit runningStateChanged(true);
    qDebug() << "开始批量转换，任务总数：" << pendingTasks.size();

    for(const ConvertTask& task : pendingTasks)
    {
        // 检查是否收到取消请求
        if(m_cancelSource.stop_requested())
        {
            qDebug() << "检测到取消信号，停止派发新任务！";
            break;
        }

        // 将任务提交到 C++20 协程调度管线
        dispatchTask(task, m_settings->currentConfig());
    }
}
```

### 2.5 C++20 与性能约束

- 严格遵循 `CMAKE_CXX_STANDARD 20`（关闭编译器扩展），**不要使用 C++23 特性**（如 `std::expected` 需使用 `include/core/Result.hpp` 替代）。
- 图像像素缓冲（`ImageBuffer`）优先使用 `std::move` 转移所有权或 `std::span<const std::byte>` 传递只读视图，避免无意义拷贝。
- 耗时操作（读写文件、解码、缩放、色彩转换、编码）严禁在 Qt 主线程执行。

## 3. Git 提交规范

### 3.1 提交原则

- **按步骤小粒度提交**：每完成一个独立的逻辑步骤（如新建一个类、完成一个模块接口、修复一个 bug、调整一处样式）就执行一次提交，禁止把多个不相关的改动塞进同一个提交。
- **使用中文提交说明**：提交标题与正文均须使用清晰、简洁的中文。
- **提交前自检**：确保本次提交内容符合本文件编码风格与注释要求，且不包含 `build/`、`.qtcreator/` 等构建临时文件。

### 3.2 提交信息格式

```text
<类型>(<模块>): <简短中文描述>

[可选正文：说明改动原因、实现要点或影响范围]
```

常用 `<类型>`：
- `feat`：新增功能
- `fix`：修复问题
- `refactor`：代码重构（不改变外部行为）
- `perf`：性能优化
- `style`：代码格式、注释或 UI 样式调整
- `docs`：文档更新（如 README、DESIGN、AGENTS.md）
- `build`：CMake、依赖库或构建脚本调整
- `chore`：杂项维护（如 `.gitignore`）

### 3.3 提交示例

```text
build(cmake): 初始化 C++20 与 Qt 6 基础构建脚本
feat(core): 新增 Result 与 64 字节对齐 ImageBuffer 封装
feat(async): 实现 C++20 协程 Task 类型与内存背压控制
feat(codec): 接入 libwebp 编解码器并支持质量与无损参数
style(qml): 应用清新薄荷绿主题配色令牌
fix(model): 修复批量更新状态时 QML 列表闪烁问题
docs: 新增项目详细设计文档与 AGENTS.md 协作规范
```