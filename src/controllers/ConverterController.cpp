#include "controllers/ConverterController.hpp"

#include "pipeline/FileScanner.hpp"
#include "utils/FormatUtils.hpp"

#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>

namespace jh
{

// 构造控制器并绑定任务模型与设置对象
ConverterController::ConverterController(
    TaskListModel* taskModel,
    ConversionSettings* settings,
    QObject* parent)
    : QObject(parent)
    , m_taskModel(taskModel)
    , m_settings(settings)
    , m_statusMessage(QStringLiteral("就绪 — 拖入图片或文件夹开始"))
{
    m_scanPool.setMaxThreadCount(2);
}

// 获取应用版本号
QString ConverterController::appVersion() const
{
    return QStringLiteral(APP_VERSION);
}

// 接收拖拽或文件选择对话框返回的 URL 列表并在后台线程扫描导入
void ConverterController::addUrls(const QList<QUrl>& urls)
{
    if(urls.isEmpty())
    {
        return;
    }

    const QSet<QString> existingPaths = m_taskModel->existingPaths();
    quint64 startId = m_nextTaskId;

    m_isScanning = true;
    emit scanningStateChanged(true);
    setStatusMessage(QStringLiteral("正在扫描图片文件…"));

    // 在后台扫描线程中展开文件夹并读取魔数/尺寸信息，保证主界面不卡顿
    m_scanPool.start([this, urls, existingPaths, startId]()
    {
        quint64 nextId = startId;
        QList<ConvertTask> scanned = FileScanner::scanUrls(urls, existingPaths, nextId);

        QMetaObject::invokeMethod(this, [this, scanned = std::move(scanned), nextId]() mutable
        {
            if(nextId > m_nextTaskId)
            {
                m_nextTaskId = nextId;
            }

            const int addedCount = static_cast<int>(scanned.size());
            m_taskModel->appendTasks(std::move(scanned));

            m_isScanning = false;
            emit scanningStateChanged(false);

            if(addedCount > 0)
            {
                setStatusMessage(QStringLiteral("已添加 %1 张图片，当前共 %2 项。")
                    .arg(addedCount)
                    .arg(m_taskModel->rowCount()));
            }
            else
            {
                setStatusMessage(QStringLiteral("未发现新的支持格式图片（或已在列表中）。"));
            }
        }, Qt::QueuedConnection);
    });
}

// 设置自定义输出目录
void ConverterController::setOutputDirFromUrl(const QUrl& url)
{
    if(!url.isValid())
    {
        return;
    }

    const QString localPath = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if(localPath.isEmpty())
    {
        return;
    }

    m_settings->setOutputDir(localPath);
    m_settings->setOutputToSourceDir(false);
    setStatusMessage(QStringLiteral("输出目录已设为：%1").arg(localPath));
    qDebug() << "已更新自定义输出目录：" << localPath;
}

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
    const QList<ConvertTask> pendingTasks = m_taskModel->getPendingTasks();
    if(pendingTasks.isEmpty())
    {
        qDebug() << "没有需要转换的图片任务。";
        setStatusMessage(QStringLiteral("请先添加需要转换的图片。"));
        return;
    }

    const ConversionConfig config = m_settings->currentConfig();
    qDebug() << "收到批量转换请求，任务数：" << pendingTasks.size()
             << "目标格式：" << FormatUtils::formatDisplayName(config.targetFormat)
             << "质量：" << config.quality
             << "无损：" << config.lossless;

    // M1 基础骨架尚未接入第三方编解码库，给出清晰提示而非伪造转换结果
    setStatusMessage(
        QStringLiteral("骨架已就绪（%1 项 -> %2，Q%3）：编解码引擎将在 M2/M3 阶段接入。")
            .arg(pendingTasks.size())
            .arg(FormatUtils::formatDisplayName(config.targetFormat))
            .arg(config.quality)
    );
}

// 取消当前转换任务
void ConverterController::cancelConvert()
{
    if(!m_isRunning)
    {
        return;
    }

    m_isRunning = false;
    emit runningStateChanged(false);
    setStatusMessage(QStringLiteral("已请求取消转换任务。"));
    qDebug() << "收到取消转换请求。";
}

// 打开系统文件管理器定位指定文件
void ConverterController::revealInExplorer(const QString& filePath)
{
    if(filePath.isEmpty() || !QFileInfo::exists(filePath))
    {
        return;
    }

#ifdef _WIN32
    QProcess::startDetached(
        QStringLiteral("explorer.exe"),
        {QStringLiteral("/select,%1").arg(QDir::toNativeSeparators(filePath))}
    );
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(filePath).absolutePath()));
#endif
}

// 获取支持的文件对话框过滤器字符串列表
QStringList ConverterController::nameFilters() const
{
    const QString patterns = FormatUtils::supportedExtensionFilters().join(QLatin1Char(' '));
    return {
        QStringLiteral("图片文件 (%1)").arg(patterns),
        QStringLiteral("所有文件 (*)")
    };
}

// 更新底部状态提示文本
void ConverterController::setStatusMessage(const QString& message)
{
    if(m_statusMessage == message)
    {
        return;
    }

    m_statusMessage = message;
    emit statusMessageChanged(m_statusMessage);
}

} // namespace jh
