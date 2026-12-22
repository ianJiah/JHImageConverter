#pragma once

#include "async/IoPool.hpp"
#include "async/MemoryBudget.hpp"
#include "async/Task.hpp"
#include "async/ThreadPool.hpp"
#include "codec/CodecRegistry.hpp"
#include "models/ConversionSettings.hpp"
#include "models/TaskListModel.hpp"
#include "pipeline/ConvertPipeline.hpp"

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <atomic>
#include <memory>
#include <stop_token>

namespace jh
{

// 图片转换控制器：负责接收 QML 指令、后台扫描导入文件并调度批量转换生命周期
class ConverterController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isRunning READ isRunning NOTIFY runningStateChanged)
    Q_PROPERTY(bool isScanning READ isScanning NOTIFY scanningStateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString engineSummary READ engineSummary CONSTANT)
    Q_PROPERTY(double overallProgress READ overallProgress NOTIFY batchProgressChanged)
    Q_PROPERTY(int batchCompleted READ batchCompleted NOTIFY batchProgressChanged)
    Q_PROPERTY(int batchTotal READ batchTotal NOTIFY batchProgressChanged)

public:
    // 构造控制器并绑定任务模型与设置对象
    ConverterController(
        TaskListModel* taskModel,
        ConversionSettings* settings,
        QObject* parent = nullptr
    );

    // 是否正在执行批量转换
    bool isRunning() const { return m_isRunning; }

    // 是否正在扫描导入图片文件
    bool isScanning() const { return m_isScanning; }

    // 当前底部状态提示文本
    QString statusMessage() const { return m_statusMessage; }

    // 获取应用版本号
    QString appVersion() const;

    // 获取异步引擎配置摘要（用于状态栏展示）
    QString engineSummary() const;

    // 获取当前批量任务整体进度（0.0 ~ 1.0）
    double overallProgress() const { return m_batchTotal > 0 ? static_cast<double>(m_batchCompleted) / m_batchTotal : 0.0; }

    // 获取本批次已完成任务数
    int batchCompleted() const { return m_batchCompleted; }

    // 获取本批次任务总数
    int batchTotal() const { return m_batchTotal; }

    // 查询指定输出格式在当前构建中是否已接入编码器
    Q_INVOKABLE bool isFormatSupported(int formatCode) const;

    // 更新底部状态栏提示（供 QML 交互提示复用）
    Q_INVOKABLE void notifyMessage(const QString& message);

    // 获取计算线程池引用（供后续 M3 流水线调度使用）
    ThreadPool& computePool() noexcept { return m_computePool; }

    // 获取 IO 线程池引用
    IoPool& ioPool() noexcept { return m_ioPool; }

    // 获取内存背压控制器引用
    MemoryBudget& memoryBudget() noexcept { return m_memoryBudget; }

    // 接收拖拽或文件选择对话框返回的 URL 列表并在后台线程扫描导入
    Q_INVOKABLE void addUrls(const QList<QUrl>& urls);

    // 设置自定义输出目录（接收 FolderDialog 返回的 URL）
    Q_INVOKABLE void setOutputDirFromUrl(const QUrl& url);

    // 启动当前队列中的批量转换任务（异步协程管线）
    Q_INVOKABLE void startBatchConvert();

    // 取消当前转换任务
    Q_INVOKABLE void cancelConvert();

    // 打开系统文件管理器定位指定文件
    Q_INVOKABLE void revealInExplorer(const QString& filePath);

    // 获取支持的文件对话框过滤器字符串列表
    Q_INVOKABLE QStringList nameFilters() const;

signals:
    // 转换运行状态变更
    void runningStateChanged(bool running);

    // 扫描导入状态变更
    void scanningStateChanged(bool scanning);

    // 底部状态提示文本变更
    void statusMessageChanged(const QString& message);

    // 批量转换整体进度变更
    void batchProgressChanged();

private:
    // 单次批量任务的共享完成计数状态
    struct BatchState
    {
        int total = 0;                          // 总任务数
        std::atomic<int> finished{0};           // 已结束任务数
        std::atomic<int> succeeded{0};          // 成功数
        std::atomic<int> failed{0};             // 失败数
        std::atomic<int> skipped{0};            // 跳过数
        std::atomic<int> cancelled{0};          // 取消数
    };

    // 在 IO 线程池异步执行文件扫描的具名协程函数（避免 lambda 协程悬空捕获）
    Task<void> scanUrlsAsync(QList<QUrl> targetUrls, QSet<QString> existing, quint64 beginId);

    // 执行单图转换并在结束后汇总批量进度
    Task<void> runSingleTaskAsync(
        ConvertTask task,
        ConversionConfig config,
        std::stop_token stopToken,
        std::shared_ptr<BatchState> batchState
    );

    // 更新底部状态提示文本
    void setStatusMessage(const QString& message);

    TaskListModel* m_taskModel = nullptr;       // 任务队列数据模型
    ConversionSettings* m_settings = nullptr;   // 转换参数设置对象
    ThreadPool m_computePool;                   // 计算线程池（解码/色彩/缩放/编码与槽位调度）
    IoPool m_ioPool;                            // IO 线程池（扫描/读写/原子替换）
    MemoryBudget m_memoryBudget;                // 内存背压控制器
    CodecRegistry m_codecRegistry;              // 编解码器注册表
    ConvertPipeline m_pipeline;                 // 单图协程转换流水线
    std::stop_source m_cancelSource;            // 批量转换取消信号源
    bool m_isRunning = false;                   // 当前是否正在转换
    bool m_isScanning = false;                  // 当前是否正在扫描文件
    int m_batchCompleted = 0;                   // 本批次已结束任务数
    int m_batchTotal = 0;                       // 本批次总任务数
    quint64 m_nextTaskId = 1;                   // 递增任务编号生成器
    QString m_statusMessage;                    // 当前提示文本
};

} // namespace jh
