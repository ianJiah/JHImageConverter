#pragma once

#include "core/Types.hpp"

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QSet>
#include <QTimer>

#include <atomic>

namespace jh
{

// 任务队列数据模型：向 QML 虚拟化 ListView 提供图片任务列表，并通过 40ms 节流批量合并状态更新
class TaskListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY summaryChanged)
    Q_PROPERTY(int completedCount READ completedCount NOTIFY summaryChanged)
    Q_PROPERTY(int failedCount READ failedCount NOTIFY summaryChanged)
    Q_PROPERTY(int skippedCount READ skippedCount NOTIFY summaryChanged)
    Q_PROPERTY(qint64 totalInputBytes READ totalInputBytes NOTIFY summaryChanged)
    Q_PROPERTY(qint64 totalOutputBytes READ totalOutputBytes NOTIFY summaryChanged)
    Q_PROPERTY(QString savingsSummary READ savingsSummary NOTIFY summaryChanged)

public:
    // QML 角色定义
    enum TaskRoles
    {
        IdRole = Qt::UserRole + 1,
        SourcePathRole,
        OutputPathRole,
        FileNameRole,
        SourceFormatNameRole,
        SourceFormatCodeRole,
        WidthRole,
        HeightRole,
        DimensionsTextRole,
        FileSizeRole,
        FileSizeTextRole,
        OutputSizeTextRole,
        StatusCodeRole,
        StatusTextRole,
        ProgressRole,
        ErrorMessageRole,
        ThumbnailUrlRole,
        TargetFormatNameRole
    };
    Q_ENUM(TaskRoles)

    // 构造任务列表模型并初始化 40ms 批量刷新定时器
    explicit TaskListModel(QObject* parent = nullptr);

    // 返回当前任务总数
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;

    // 根据索引和角色返回 QML 所需数据
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    // 返回角色名映射表
    QHash<int, QByteArray> roleNames() const override;

    // 批量追加新任务（自动跳过已存在路径）
    void appendTasks(QList<ConvertTask> newTasks);

    // 移除指定任务编号的任务
    Q_INVOKABLE void removeTask(quint64 taskId);

    // 清空所有任务
    Q_INVOKABLE void clearAll();

    // 移除所有已完成任务
    Q_INVOKABLE void clearCompleted();

    // 将所有失败任务重置为待转换状态，返回重置数量
    Q_INVOKABLE int resetFailedTasks();

    // 将队列中全部非待转换任务重置为待转换状态（便于换格式重新转换），返回重置数量
    Q_INVOKABLE int resetAllTasks();

    // 将指定单个任务重置为待转换状态，成功返回 true
    Q_INVOKABLE bool resetTask(quint64 taskId);

    // 获取指定任务编号的任务快照（不存在则返回空 optional 语义，由 bool 出参标识）
    bool getTaskById(quint64 taskId, ConvertTask& outTask) const;

    // 获取首个已完成任务的输出目录路径（为空表示无已完成任务）
    QString firstCompletedOutputDir() const;

    // 获取所有待转换任务快照
    QList<ConvertTask> getPendingTasks() const;

    // 获取当前已加入队列的规范化路径集合（用于导入去重）
    QSet<QString> existingPaths() const;

    // 线程安全接口：由后台工作线程投递状态变更，交由主线程定时器批量刷新
    void enqueueStatusUpdate(
        quint64 taskId,
        TaskStatus status,
        int progress = 0,
        qint64 outputSize = 0,
        const QString& errorMessage = QString(),
        const QString& outputPath = QString(),
        ImageFormat targetFormat = ImageFormat::Unknown
    );

    // 获取待转换任务数量
    int pendingCount() const;

    // 获取已完成任务数量
    int completedCount() const;

    // 获取失败任务数量
    int failedCount() const;

    // 获取已跳过任务数量
    int skippedCount() const;

    // 获取全部已完成任务的源体积总和（字节）
    qint64 totalInputBytes() const;

    // 获取全部已完成任务的输出体积总和（字节）
    qint64 totalOutputBytes() const;

    // 获取全部已完成任务的体积变化汇总文本
    QString savingsSummary() const;

    // 语言切换后刷新所有任务状态文案与体积汇总
    Q_INVOKABLE void refreshTranslations();

signals:
    // 任务总数发生变化
    void countChanged();

    // 任务状态统计发生变化
    void summaryChanged();

private slots:
    // 定时器触发：批量应用挂起的状态更新并合并发送 dataChanged
    void flushPendingUpdates();

private:
    // 挂起的状态更新记录
    struct PendingUpdate
    {
        quint64 taskId = 0;         // 目标任务编号
        TaskStatus status;          // 新状态
        int progress = 0;           // 新进度百分比
        qint64 outputSize = 0;      // 输出文件字节数
        QString errorMessage;       // 错误说明（如有）
        QString outputPath;         // 输出文件绝对路径（完成后更新）
        ImageFormat targetFormat = ImageFormat::Unknown; // 实际转换的目标格式
    };

    // 重建 taskId -> row 行号映射表
    void rebuildIndexMap();

    QList<ConvertTask> m_tasks;             // 主线程持有的任务列表
    QHash<quint64, int> m_idToRow;          // 任务编号到行号的快速索引
    QSet<QString> m_pathSet;                // 已存在文件路径集合（用于去重）

    mutable QMutex m_updateMutex;           // 保护挂起更新队列的互斥锁
    QList<PendingUpdate> m_pendingUpdates;  // 后台线程投递的待合并状态更新
    std::atomic<bool> m_flushScheduled{false}; // 是否已向主线程投递刷新调度（避免跨线程访问 QTimer）
    QTimer m_flushTimer;                    // 40ms 批量刷新定时器
};

} // namespace jh
