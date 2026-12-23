#include "models/TaskListModel.hpp"

#include "utils/FormatUtils.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QMutexLocker>
#include <QUrl>

#include <algorithm>

namespace jh
{

// 构造任务列表模型并初始化 40ms 批量刷新定时器
TaskListModel::TaskListModel(QObject* parent)
    : QAbstractListModel(parent)
{
    // 每 40ms 合并刷新一次任务状态，防止高并发下 QML 列表信号风暴
    m_flushTimer.setInterval(40);
    m_flushTimer.setSingleShot(true);
    connect(&m_flushTimer, &QTimer::timeout, this, &TaskListModel::flushPendingUpdates);
}

// 返回当前任务总数
int TaskListModel::rowCount(const QModelIndex& parent) const
{
    if(parent.isValid())
    {
        return 0;
    }

    return static_cast<int>(m_tasks.size());
}

// 根据索引和角色返回 QML 所需数据
QVariant TaskListModel::data(const QModelIndex& index, int role) const
{
    if(!index.isValid() || index.row() < 0 || index.row() >= m_tasks.size())
    {
        return QVariant();
    }

    const ConvertTask& task = m_tasks.at(index.row());

    switch(role)
    {
    case IdRole:
        return QVariant::fromValue(task.id);
    case SourcePathRole:
        return task.sourcePath;
    case OutputPathRole:
        return task.outputPath;
    case FileNameRole:
        return task.fileName;
    case SourceFormatNameRole:
        return FormatUtils::formatDisplayName(task.sourceFormat);
    case SourceFormatCodeRole:
        return static_cast<int>(task.sourceFormat);
    case WidthRole:
        return task.width;
    case HeightRole:
        return task.height;
    case DimensionsTextRole:
        return FormatUtils::formatDimensions(task.width, task.height);
    case FileSizeRole:
        return task.fileSize;
    case FileSizeTextRole:
        return FormatUtils::formatFileSize(task.fileSize);
    case OutputSizeTextRole:
        return task.outputSize > 0 ? FormatUtils::formatFileSize(task.outputSize) : QString();
    case StatusCodeRole:
        return static_cast<int>(task.status);
    case StatusTextRole:
        return FormatUtils::statusDisplayName(task.status);
    case ProgressRole:
        return task.progress;
    case ErrorMessageRole:
        return task.errorMessage;
    case ThumbnailUrlRole:
        // 使用百分号编码传递完整路径给异步缩略图提供器
        return QStringLiteral("image://thumbnail/%1")
            .arg(QString::fromLatin1(QUrl::toPercentEncoding(task.sourcePath)));
    case TargetFormatNameRole:
        return task.targetFormat != ImageFormat::Unknown
            ? FormatUtils::formatDisplayName(task.targetFormat)
            : QString();
    default:
        return QVariant();
    }
}

// 返回角色名映射表
QHash<int, QByteArray> TaskListModel::roleNames() const
{
    return {
        {IdRole, "taskId"},
        {SourcePathRole, "sourcePath"},
        {OutputPathRole, "outputPath"},
        {FileNameRole, "fileName"},
        {SourceFormatNameRole, "sourceFormatName"},
        {SourceFormatCodeRole, "sourceFormatCode"},
        {WidthRole, "imageWidth"},
        {HeightRole, "imageHeight"},
        {DimensionsTextRole, "dimensionsText"},
        {FileSizeRole, "fileSize"},
        {FileSizeTextRole, "fileSizeText"},
        {OutputSizeTextRole, "outputSizeText"},
        {StatusCodeRole, "statusCode"},
        {StatusTextRole, "statusText"},
        {ProgressRole, "progress"},
        {ErrorMessageRole, "errorMessage"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {TargetFormatNameRole, "targetFormatName"}
    };
}

// 批量追加新任务（自动跳过已存在路径）
void TaskListModel::appendTasks(QList<ConvertTask> newTasks)
{
    QList<ConvertTask> filtered;
    filtered.reserve(newTasks.size());

    for(ConvertTask& task : newTasks)
    {
        if(task.sourcePath.isEmpty() || m_pathSet.contains(task.sourcePath))
        {
            continue;
        }

        m_pathSet.insert(task.sourcePath);
        filtered.append(std::move(task));
    }

    if(filtered.isEmpty())
    {
        return;
    }

    const int firstRow = static_cast<int>(m_tasks.size());
    const int lastRow = firstRow + static_cast<int>(filtered.size()) - 1;

    beginInsertRows(QModelIndex(), firstRow, lastRow);
    for(ConvertTask& task : filtered)
    {
        const int row = static_cast<int>(m_tasks.size());
        m_idToRow.insert(task.id, row);
        m_tasks.append(std::move(task));
    }
    endInsertRows();

    emit countChanged();
    emit summaryChanged();
    qDebug() << "已向任务队列批量添加图片：" << filtered.size() << "，当前总数：" << m_tasks.size();
}

// 移除指定任务编号的任务
void TaskListModel::removeTask(quint64 taskId)
{
    auto it = m_idToRow.constFind(taskId);
    if(it == m_idToRow.constEnd())
    {
        return;
    }

    const int row = it.value();
    beginRemoveRows(QModelIndex(), row, row);
    m_pathSet.remove(m_tasks.at(row).sourcePath);
    m_tasks.removeAt(row);
    rebuildIndexMap();
    endRemoveRows();

    emit countChanged();
    emit summaryChanged();
}

// 清空所有任务
void TaskListModel::clearAll()
{
    if(m_tasks.isEmpty())
    {
        return;
    }

    beginResetModel();
    m_tasks.clear();
    m_idToRow.clear();
    m_pathSet.clear();
    endResetModel();

    {
        QMutexLocker locker(&m_updateMutex);
        m_pendingUpdates.clear();
    }

    emit countChanged();
    emit summaryChanged();
    qDebug() << "已清空全部任务队列。";
}

// 移除所有已完成任务
void TaskListModel::clearCompleted()
{
    QList<ConvertTask> remaining;
    remaining.reserve(m_tasks.size());

    bool removedAny = false;
    for(ConvertTask& task : m_tasks)
    {
        if(task.status == TaskStatus::Completed)
        {
            m_pathSet.remove(task.sourcePath);
            removedAny = true;
            continue;
        }

        remaining.append(std::move(task));
    }

    if(!removedAny)
    {
        return;
    }

    beginResetModel();
    m_tasks = std::move(remaining);
    rebuildIndexMap();
    endResetModel();

    emit countChanged();
    emit summaryChanged();
    qDebug() << "已清理已完成任务，剩余任务数：" << m_tasks.size();
}

// 将所有失败任务重置为待转换状态，返回重置数量
int TaskListModel::resetFailedTasks()
{
    int minRow = static_cast<int>(m_tasks.size());
    int maxRow = -1;
    int resetCount = 0;

    for(int i = 0; i < m_tasks.size(); ++i)
    {
        ConvertTask& task = m_tasks[i];
        if(task.status != TaskStatus::Failed)
        {
            continue;
        }

        task.status = TaskStatus::Pending;
        task.progress = 0;
        task.outputSize = 0;
        task.outputPath.clear();
        task.errorMessage.clear();
        task.targetFormat = ImageFormat::Unknown;

        minRow = std::min(minRow, i);
        maxRow = std::max(maxRow, i);
        ++resetCount;
    }

    if(resetCount > 0)
    {
        emit dataChanged(
            index(minRow, 0),
            index(maxRow, 0),
            {OutputPathRole, StatusCodeRole, StatusTextRole, ProgressRole, OutputSizeTextRole, ErrorMessageRole, TargetFormatNameRole}
        );
        emit summaryChanged();
        qDebug() << "已重置失败任务等待重试，数量：" << resetCount;
    }

    return resetCount;
}

// 将队列中全部非待转换任务重置为待转换状态（便于换格式重新转换），返回重置数量
int TaskListModel::resetAllTasks()
{
    int minRow = static_cast<int>(m_tasks.size());
    int maxRow = -1;
    int resetCount = 0;

    for(int i = 0; i < m_tasks.size(); ++i)
    {
        ConvertTask& task = m_tasks[i];
        if(task.status == TaskStatus::Pending)
        {
            continue;
        }

        task.status = TaskStatus::Pending;
        task.progress = 0;
        task.outputSize = 0;
        task.outputPath.clear();
        task.errorMessage.clear();
        task.targetFormat = ImageFormat::Unknown;

        minRow = std::min(minRow, i);
        maxRow = std::max(maxRow, i);
        ++resetCount;
    }

    if(resetCount > 0)
    {
        emit dataChanged(
            index(minRow, 0),
            index(maxRow, 0),
            {OutputPathRole, StatusCodeRole, StatusTextRole, ProgressRole, OutputSizeTextRole, ErrorMessageRole, TargetFormatNameRole}
        );
        emit summaryChanged();
        qDebug() << "已重置全部任务等待重新转换，数量：" << resetCount;
    }

    return resetCount;
}

// 将指定单个任务重置为待转换状态（处理中或排队中任务不可重置）
bool TaskListModel::resetTask(quint64 taskId)
{
    auto it = m_idToRow.constFind(taskId);
    if(it == m_idToRow.constEnd())
    {
        return false;
    }

    const int row = it.value();
    ConvertTask& task = m_tasks[row];
    if(task.status == TaskStatus::Processing || task.status == TaskStatus::Queued)
    {
        return false;
    }

    task.status = TaskStatus::Pending;
    task.progress = 0;
    task.outputSize = 0;
    task.outputPath.clear();
    task.errorMessage.clear();
    task.targetFormat = ImageFormat::Unknown;

    const QModelIndex idx = index(row, 0);
    emit dataChanged(
        idx,
        idx,
        {OutputPathRole, StatusCodeRole, StatusTextRole, ProgressRole, OutputSizeTextRole, ErrorMessageRole, TargetFormatNameRole}
    );
    emit summaryChanged();
    return true;
}

// 根据任务编号获取任务快照
bool TaskListModel::getTaskById(quint64 taskId, ConvertTask& outTask) const
{
    auto it = m_idToRow.constFind(taskId);
    if(it == m_idToRow.constEnd())
    {
        return false;
    }

    outTask = m_tasks.at(it.value());
    return true;
}

// 获取首个已完成任务的输出目录路径（为空表示无已完成任务）
QString TaskListModel::firstCompletedOutputDir() const
{
    for(const ConvertTask& task : m_tasks)
    {
        if(task.status == TaskStatus::Completed && !task.outputPath.isEmpty())
        {
            // Android content:// 输出无传统目录路径
            if(task.outputPath.startsWith(QLatin1String("content://"), Qt::CaseInsensitive))
            {
                return QString();
            }
            return QFileInfo(task.outputPath).absolutePath();
        }
    }

    return QString();
}

// 获取所有待转换任务快照
QList<ConvertTask> TaskListModel::getPendingTasks() const
{
    QList<ConvertTask> pending;
    for(const ConvertTask& task : m_tasks)
    {
        if(task.status == TaskStatus::Pending)
        {
            pending.append(task);
        }
    }

    return pending;
}

// 获取当前已加入队列的规范化路径集合
QSet<QString> TaskListModel::existingPaths() const
{
    return m_pathSet;
}

// 线程安全接口：由后台工作线程投递状态变更，交由主线程定时器批量刷新
void TaskListModel::enqueueStatusUpdate(
    quint64 taskId,
    TaskStatus status,
    int progress,
    qint64 outputSize,
    const QString& errorMessage,
    const QString& outputPath,
    ImageFormat targetFormat)
{
    {
        QMutexLocker locker(&m_updateMutex);
        m_pendingUpdates.append(PendingUpdate{
            taskId,
            status,
            std::clamp(progress, 0, 100),
            outputSize,
            errorMessage,
            outputPath,
            targetFormat
        });
    }

    // 使用原子标记防抖投递到主线程启动定时器，避免工作线程直接访问非线程安全的 QTimer
    if(!m_flushScheduled.exchange(true, std::memory_order_acq_rel))
    {
        QMetaObject::invokeMethod(this, [this]()
        {
            if(!m_flushTimer.isActive())
            {
                m_flushTimer.start();
            }
        }, Qt::QueuedConnection);
    }
}

// 获取待转换任务数量
int TaskListModel::pendingCount() const
{
    return static_cast<int>(std::count_if(m_tasks.cbegin(), m_tasks.cend(), [](const ConvertTask& task)
    {
        return task.status == TaskStatus::Pending;
    }));
}

// 获取已完成任务数量
int TaskListModel::completedCount() const
{
    return static_cast<int>(std::count_if(m_tasks.cbegin(), m_tasks.cend(), [](const ConvertTask& task)
    {
        return task.status == TaskStatus::Completed;
    }));
}

// 获取失败任务数量
int TaskListModel::failedCount() const
{
    return static_cast<int>(std::count_if(m_tasks.cbegin(), m_tasks.cend(), [](const ConvertTask& task)
    {
        return task.status == TaskStatus::Failed;
    }));
}

// 获取已跳过任务数量
int TaskListModel::skippedCount() const
{
    return static_cast<int>(std::count_if(m_tasks.cbegin(), m_tasks.cend(), [](const ConvertTask& task)
    {
        return task.status == TaskStatus::Skipped;
    }));
}

// 获取全部已完成任务的源体积总和（字节）
qint64 TaskListModel::totalInputBytes() const
{
    qint64 sum = 0;
    for(const ConvertTask& task : m_tasks)
    {
        if(task.status == TaskStatus::Completed && task.fileSize > 0 && task.outputSize > 0)
        {
            sum += task.fileSize;
        }
    }

    return sum;
}

// 获取全部已完成任务的输出体积总和（字节）
qint64 TaskListModel::totalOutputBytes() const
{
    qint64 sum = 0;
    for(const ConvertTask& task : m_tasks)
    {
        if(task.status == TaskStatus::Completed && task.fileSize > 0 && task.outputSize > 0)
        {
            sum += task.outputSize;
        }
    }

    return sum;
}

// 获取全部已完成任务的体积变化汇总文本
QString TaskListModel::savingsSummary() const
{
    const qint64 inBytes = totalInputBytes();
    const qint64 outBytes = totalOutputBytes();
    if(inBytes <= 0 || outBytes <= 0)
    {
        return QString();
    }

    const qint64 delta = inBytes - outBytes;
    const double percent = (static_cast<double>(std::abs(delta)) / static_cast<double>(inBytes)) * 100.0;
    if(delta > 0)
    {
        return QCoreApplication::translate("TaskListModel", "节省 %1%（-%2）")
            .arg(QString::number(percent, 'f', 1))
            .arg(FormatUtils::formatFileSize(delta));
    }
    if(delta < 0)
    {
        return QCoreApplication::translate("TaskListModel", "增加 %1%（+%2）")
            .arg(QString::number(percent, 'f', 1))
            .arg(FormatUtils::formatFileSize(-delta));
    }

    return QCoreApplication::translate("TaskListModel", "体积基本持平");
}

// 语言切换后通知视图重新读取状态徽章与汇总文案
void TaskListModel::refreshTranslations()
{
    if(!m_tasks.isEmpty())
    {
        emit dataChanged(
            index(0, 0),
            index(static_cast<int>(m_tasks.size()) - 1, 0),
            {StatusTextRole, SourceFormatNameRole}
        );
    }
    emit summaryChanged();
}

// 定时器触发：批量应用挂起的状态更新并合并发送 dataChanged
void TaskListModel::flushPendingUpdates()
{
    // 在交换队列前复位投递标记，确保后续新投递一定会再次触发主线程定时器
    m_flushScheduled.store(false, std::memory_order_release);

    QList<PendingUpdate> batch;
    {
        QMutexLocker locker(&m_updateMutex);
        if(m_pendingUpdates.isEmpty())
        {
            return;
        }
        batch.swap(m_pendingUpdates);
    }

    int minRow = static_cast<int>(m_tasks.size());
    int maxRow = -1;
    bool statusChanged = false;

    for(const PendingUpdate& update : batch)
    {
        auto it = m_idToRow.constFind(update.taskId);
        if(it == m_idToRow.constEnd())
        {
            continue;
        }

        const int row = it.value();
        ConvertTask& task = m_tasks[row];
        if(task.status != update.status)
        {
            statusChanged = true;
        }

        task.status = update.status;
        task.progress = update.progress;
        if(update.outputSize > 0)
        {
            task.outputSize = update.outputSize;
        }
        if(!update.outputPath.isEmpty())
        {
            task.outputPath = update.outputPath;
        }
        if(update.targetFormat != ImageFormat::Unknown)
        {
            task.targetFormat = update.targetFormat;
        }
        task.errorMessage = update.errorMessage;

        minRow = std::min(minRow, row);
        maxRow = std::max(maxRow, row);
    }

    if(maxRow >= minRow)
    {
        emit dataChanged(
            index(minRow, 0),
            index(maxRow, 0),
            {OutputPathRole, StatusCodeRole, StatusTextRole, ProgressRole, OutputSizeTextRole, ErrorMessageRole, TargetFormatNameRole}
        );
    }

    if(statusChanged)
    {
        emit summaryChanged();
    }
}

// 重建 taskId -> row 行号映射表
void TaskListModel::rebuildIndexMap()
{
    m_idToRow.clear();
    m_idToRow.reserve(m_tasks.size());
    for(int i = 0; i < m_tasks.size(); ++i)
    {
        m_idToRow.insert(m_tasks.at(i).id, i);
    }
}

} // namespace jh
