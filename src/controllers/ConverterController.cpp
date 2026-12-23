#include "controllers/ConverterController.hpp"

#include "async/Task.hpp"
#include "pipeline/FileScanner.hpp"
#include "utils/AndroidStorage.hpp"
#include "utils/FormatUtils.hpp"

#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>

namespace jh
{

namespace
{

// RAII 守卫：在协程退出时自动递减在途计数并在归零时唤醒析构等待线程
template <typename StateType>
class InFlightGuard
{
public:
    // 接管一个已在派发前递增过计数的生命周期状态
    explicit InFlightGuard(std::shared_ptr<StateType> state) noexcept
        : m_state(std::move(state))
    {
    }

    InFlightGuard(const InFlightGuard&) = delete;
    InFlightGuard& operator=(const InFlightGuard&) = delete;

    // 协程帧退出前归还在途计数
    ~InFlightGuard()
    {
        if(!m_state)
        {
            return;
        }

        bool notify = false;
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            if(m_state->inFlight > 0)
            {
                --m_state->inFlight;
            }
            notify = (m_state->inFlight == 0);
        }

        if(notify)
        {
            m_state->cv.notify_all();
        }
    }

private:
    std::shared_ptr<StateType> m_state; // 共享生命周期状态
};

} // namespace

// 构造控制器并绑定任务模型与设置对象
ConverterController::ConverterController(
    TaskListModel* taskModel,
    ConversionSettings* settings,
    QObject* parent)
    : QObject(parent)
    , m_taskModel(taskModel)
    , m_settings(settings)
    , m_memoryBudget(0, &m_computePool)
    , m_pipeline(m_computePool, m_ioPool, m_memoryBudget, m_codecRegistry)
    , m_lifecycle(std::make_shared<LifecycleState>())
#ifdef Q_OS_ANDROID
    , m_statusMessage(tr("就绪 — 点击选择图片开始转换"))
#else
    , m_statusMessage(tr("就绪 — 拖入图片或文件夹开始"))
#endif
{
}

// 析构控制器：发出取消信号并等待全部在途后台协程安全退出，避免悬空访问
ConverterController::~ConverterController()
{
    m_lifecycle->shuttingDown.store(true, std::memory_order_release);
    m_cancelSource.request_stop();

    std::unique_lock<std::mutex> lock(m_lifecycle->mutex);
    if(m_lifecycle->inFlight > 0)
    {
        qDebug() << "程序正在退出，等待在途后台协程收尾，数量：" << m_lifecycle->inFlight;
        m_lifecycle->cv.wait(lock, [this]()
        {
            return m_lifecycle->inFlight == 0;
        });
        qDebug() << "全部在途后台协程已安全退出。";
    }
}

// 登记一个在途后台协程（在派发协程前调用）
void ConverterController::beginInFlightTask()
{
    std::lock_guard<std::mutex> lock(m_lifecycle->mutex);
    ++m_lifecycle->inFlight;
}

// 获取应用版本号
QString ConverterController::appVersion() const
{
    return QStringLiteral(APP_VERSION);
}

// 当前是否运行在 Android 平台
bool ConverterController::isAndroid() const
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

// 查询指定输出格式在当前构建中是否已接入编码器
bool ConverterController::isFormatSupported(int formatCode) const
{
    return m_codecRegistry.findEncoder(static_cast<ImageFormat>(formatCode)) != nullptr;
}

// 查询指定输出格式当前实际生效的编码参数能力（供 QML 动态禁用与提示）
QVariantMap ConverterController::formatCapabilities(int formatCode) const
{
    const ImageFormat format = static_cast<ImageFormat>(formatCode);
    const ICodec* encoder = m_codecRegistry.findEncoder(format);
    const bool supported = (encoder != nullptr);

    bool supportsQuality = false;
    bool supportsLossless = false;
    bool alwaysLossless = false;
    bool supportsSpeed = false;
    bool supportsChroma = false;
    bool bitDepthSelectable = false;
    bool supportsAlphaQuality = false;
    bool supportsProgressive = false;
    bool supportsIcc = false;

    if(supported)
    {
        switch(format)
        {
        case ImageFormat::Jpeg:
            supportsQuality = true;
            supportsChroma = true;
            supportsProgressive = true;
            supportsIcc = true;
            break;
        case ImageFormat::Png:
            supportsLossless = true;
            alwaysLossless = true;
            supportsSpeed = true;
            supportsIcc = true;
            break;
        case ImageFormat::WebP:
            supportsQuality = true;
            supportsLossless = true;
            supportsSpeed = true;
            supportsAlphaQuality = true;
#ifdef JH_ENABLE_WEBPMUX
            supportsIcc = true;
#endif
            break;
        case ImageFormat::Avif:
            supportsQuality = true;
            supportsLossless = true;
            supportsSpeed = true;
            supportsChroma = true;
            bitDepthSelectable = true;
            supportsAlphaQuality = true;
            supportsIcc = true;
            break;
        case ImageFormat::Heic:
            supportsQuality = true;
            supportsLossless = true;
            supportsSpeed = true;
            supportsChroma = true;
            supportsIcc = true;
            break;
        case ImageFormat::Jxl:
            supportsQuality = true;
            supportsLossless = true;
            supportsSpeed = true;
            supportsIcc = true;
            break;
        case ImageFormat::Tiff:
            supportsLossless = true;
            alwaysLossless = true;
            supportsIcc = true;
            break;
        case ImageFormat::Bmp:
            supportsLossless = true;
            alwaysLossless = true;
            break;
        default:
            break;
        }
    }

    return {
        {QStringLiteral("supported"), supported},
        {QStringLiteral("quality"), supportsQuality},
        {QStringLiteral("lossless"), supportsLossless},
        {QStringLiteral("alwaysLossless"), alwaysLossless},
        {QStringLiteral("encoderSpeed"), supportsSpeed},
        {QStringLiteral("chroma"), supportsChroma},
        {QStringLiteral("bitDepthSelectable"), bitDepthSelectable},
        {QStringLiteral("alphaQuality"), supportsAlphaQuality},
        {QStringLiteral("progressive"), supportsProgressive},
        {QStringLiteral("icc"), supportsIcc}
    };
}

// 更新底部状态栏提示（供 QML 复用）
void ConverterController::notifyMessage(const QString& message)
{
    m_hasCustomStatus = true;
    setStatusMessage(message);
}

// 语言切换后刷新默认空闲态提示文案
void ConverterController::refreshLanguage()
{
    if(!m_hasCustomStatus && !m_isRunning && !m_isScanning)
    {
#ifdef Q_OS_ANDROID
        setStatusMessage(tr("就绪 — 点击选择图片开始转换"));
#else
        setStatusMessage(tr("就绪 — 拖入图片或文件夹开始"));
#endif
    }
}

// 接收拖拽或文件选择对话框返回的 URL 列表并在 IO 线程池异步扫描导入
void ConverterController::addUrls(const QList<QUrl>& urls)
{
    if(urls.isEmpty())
    {
        return;
    }

    const QSet<QString> existingPaths = m_taskModel->existingPaths();
    quint64 startId = m_nextTaskId;

    m_isScanning = true;
    m_hasCustomStatus = true;
    emit scanningStateChanged(true);
    setStatusMessage(tr("正在扫描图片文件…"));

    // 通过具名 C++20 协程切换到 IO 线程池执行扫描，保证主界面不卡顿
    beginInFlightTask();
    spawn(scanUrlsAsync(urls, existingPaths, startId, m_lifecycle));
}

// 拉取并导入 Android 系统分享（SEND / SEND_MULTIPLE）传入的图片
void ConverterController::importPendingSharedImages()
{
    const QList<QUrl> sharedUrls = AndroidStorage::takePendingSharedUrls();
    if(sharedUrls.isEmpty())
    {
        return;
    }

    qDebug() << "检测到系统分享图片，开始导入队列，数量：" << sharedUrls.size();
    addUrls(sharedUrls);
}

// 在 IO 线程池异步执行文件扫描的具名协程函数
Task<void> ConverterController::scanUrlsAsync(
    QList<QUrl> targetUrls,
    QSet<QString> existing,
    quint64 beginId,
    std::shared_ptr<LifecycleState> lifecycle)
{
    InFlightGuard guard(lifecycle);

    co_await m_ioPool.schedule();

    if(lifecycle->shuttingDown.load(std::memory_order_acquire))
    {
        co_return;
    }

    quint64 nextId = beginId;
    QList<ConvertTask> scanned = FileScanner::scanUrls(targetUrls, existing, nextId);

    if(lifecycle->shuttingDown.load(std::memory_order_acquire))
    {
        co_return;
    }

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
            setStatusMessage(tr("已添加 %1 张图片，当前共 %2 项。")
                .arg(addedCount)
                .arg(m_taskModel->rowCount()));
        }
        else
        {
            setStatusMessage(tr("未发现新的支持格式图片（或已在列表中）。"));
        }
    }, Qt::QueuedConnection);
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
    m_hasCustomStatus = true;
    setStatusMessage(tr("输出目录已设为：%1").arg(localPath));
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
        m_hasCustomStatus = true;
        setStatusMessage(tr("请先添加需要转换的图片。"));
        return;
    }

    dispatchBatch(pendingTasks);
}

// 重新转换指定单个任务（仅执行这一张图片）
void ConverterController::reconvertTask(quint64 taskId)
{
    if(m_isRunning)
    {
        qDebug() << "当前已有转换任务正在运行，忽略单图重转请求！";
        return;
    }

    if(!m_taskModel->resetTask(taskId))
    {
        return;
    }

    ConvertTask task;
    if(!m_taskModel->getTaskById(taskId, task))
    {
        return;
    }

    dispatchBatch({task});
}

// 派发指定任务列表进入批量转换协程管线
void ConverterController::dispatchBatch(const QList<ConvertTask>& tasks)
{
    if(tasks.isEmpty())
    {
        return;
    }

    // 重置取消信号源
    m_cancelSource = std::stop_source{};

    const ConversionConfig config = m_settings->currentConfig();
    if(m_codecRegistry.findEncoder(config.targetFormat) == nullptr)
    {
        m_hasCustomStatus = true;
        setStatusMessage(
            tr("暂未接入 %1 编码器，请选择当前构建已启用的格式。")
                .arg(FormatUtils::formatDisplayName(config.targetFormat))
        );
        return;
    }

    m_isRunning = true;
    m_isCancelling = false;
    m_hasCustomStatus = true;
    emit runningStateChanged(true);
    emit cancellingStateChanged(false);

    auto batchState = std::make_shared<BatchState>();
    batchState->batchId = ++m_activeBatchId;
    batchState->total = static_cast<int>(tasks.size());
    m_batchCompleted = 0;
    m_batchTotal = batchState->total;
    emit batchProgressChanged();

    setStatusMessage(
        tr("正在批量转换 %1 张图片为 %2…")
            .arg(batchState->total)
            .arg(FormatUtils::formatDisplayName(config.targetFormat))
    );
    qDebug() << "开始批量转换，批次：" << batchState->batchId
             << "任务总数：" << batchState->total
             << "目标格式：" << FormatUtils::formatDisplayName(config.targetFormat)
             << "质量：" << config.quality
             << "无损：" << config.lossless;

    const std::stop_token stopToken = m_cancelSource.get_token();
    for(const ConvertTask& task : tasks)
    {
        // 将任务提交到 C++20 协程调度管线（确保 total 与实际派发数一致）
        beginInFlightTask();
        spawn(runSingleTaskAsync(task, config, stopToken, batchState, m_lifecycle));
    }
}

// 执行单图转换并在结束后汇总批量进度
Task<void> ConverterController::runSingleTaskAsync(
    ConvertTask task,
    ConversionConfig config,
    std::stop_token stopToken,
    std::shared_ptr<BatchState> batchState,
    std::shared_ptr<LifecycleState> lifecycle)
{
    InFlightGuard guard(lifecycle);
    TaskStatus finalStatus = TaskStatus::Failed;
    const ImageFormat targetFormat = config.targetFormat;

    auto onUpdate = [this, &finalStatus, &lifecycle, targetFormat](
        quint64 taskId,
        TaskStatus status,
        int progress,
        qint64 outputSize,
        const QString& errorMessage,
        const QString& outputPath)
    {
        finalStatus = status;
        if(!lifecycle->shuttingDown.load(std::memory_order_acquire))
        {
            const ImageFormat recordedFormat = (status == TaskStatus::Pending || status == TaskStatus::Cancelled)
                ? ImageFormat::Unknown
                : targetFormat;
            m_taskModel->enqueueStatusUpdate(taskId, status, progress, outputSize, errorMessage, outputPath, recordedFormat);
        }
    };

    co_await m_pipeline.processTask(std::move(task), std::move(config), stopToken, std::move(onUpdate));

    if(lifecycle->shuttingDown.load(std::memory_order_acquire))
    {
        co_return;
    }

    switch(finalStatus)
    {
    case TaskStatus::Completed:
        batchState->succeeded.fetch_add(1);
        break;
    case TaskStatus::Skipped:
        batchState->skipped.fetch_add(1);
        break;
    case TaskStatus::Cancelled:
        batchState->cancelled.fetch_add(1);
        break;
    default:
        batchState->failed.fetch_add(1);
        break;
    }

    const int done = batchState->finished.fetch_add(1) + 1;
    QMetaObject::invokeMethod(this, [this, done, batchState]()
    {
        // 忽略已过期批次的延迟回调，避免覆盖新批次状态
        if(batchState->batchId != m_activeBatchId)
        {
            return;
        }

        m_batchCompleted = done;
        m_batchTotal = batchState->total;
        emit batchProgressChanged();
    }, Qt::QueuedConnection);

    if(done >= batchState->total)
    {
        QMetaObject::invokeMethod(this, [this, batchState]()
        {
            if(batchState->batchId != m_activeBatchId)
            {
                return;
            }

            const bool wasCancelling = m_isCancelling;
            m_isRunning = false;
            m_isCancelling = false;
            emit runningStateChanged(false);
            if(wasCancelling)
            {
                emit cancellingStateChanged(false);
            }

            const int ok = batchState->succeeded.load();
            const int fail = batchState->failed.load();
            const int skip = batchState->skipped.load();
            const int cancel = batchState->cancelled.load();

            QString summary = wasCancelling
                ? tr("已取消转换：成功 %1").arg(ok)
                : tr("转换结束：成功 %1").arg(ok);
            if(skip > 0) summary += tr("，跳过 %1").arg(skip);
            if(fail > 0) summary += tr("，失败 %1").arg(fail);
            if(cancel > 0) summary += tr("，取消 %1").arg(cancel);

            setStatusMessage(summary);
            qDebug() << summary;
        }, Qt::QueuedConnection);
    }
}

// 取消当前转换任务（等待在途任务实际结束后再恢复空闲状态，避免并发竞态）
void ConverterController::cancelConvert()
{
    if(!m_isRunning || m_isCancelling)
    {
        return;
    }

    m_cancelSource.request_stop();
    m_isCancelling = true;
    m_hasCustomStatus = true;
    emit cancellingStateChanged(true);
    setStatusMessage(tr("正在取消剩余转换任务，请稍候…"));
    qDebug() << "收到取消转换请求，等待当前批次任务安全收尾。批次：" << m_activeBatchId;
}

// 打开系统文件管理器定位指定文件
void ConverterController::revealInExplorer(const QString& filePath)
{
    if(filePath.isEmpty())
    {
        return;
    }

#ifdef Q_OS_ANDROID
    if(!AndroidStorage::shareFile(filePath))
    {
        setStatusMessage(QStringLiteral("无法打开或分享该图片。"));
    }
#elif defined(_WIN32)
    if(!QFileInfo::exists(filePath))
    {
        return;
    }
    QProcess::startDetached(
        QStringLiteral("explorer.exe"),
        {QStringLiteral("/select,%1").arg(QDir::toNativeSeparators(filePath))}
    );
#else
    if(!QFileInfo::exists(filePath))
    {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(filePath).absolutePath()));
#endif
}

// 打开当前输出目录（优先使用自定义输出目录，否则使用首个已完成任务输出目录）
void ConverterController::openOutputFolder() const
{
#ifdef Q_OS_ANDROID
    if(AndroidStorage::openGallery())
    {
        return;
    }
#endif

    QString targetDir;
    if(!m_settings->outputToSourceDir() && !m_settings->outputDir().isEmpty())
    {
        targetDir = m_settings->outputDir();
    }
    else
    {
        targetDir = m_taskModel->firstCompletedOutputDir();
    }

    if(targetDir.isEmpty() || AndroidStorage::isContentUri(targetDir) || !QDir(targetDir).exists())
    {
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(targetDir));
}

// 分享转换后的图片文件（Android 拉起系统分享面板，桌面端回退到定位文件）
void ConverterController::shareFile(const QString& filePath)
{
    if(filePath.isEmpty())
    {
        return;
    }

#ifdef Q_OS_ANDROID
    if(!AndroidStorage::shareFile(filePath))
    {
        setStatusMessage(QStringLiteral("无法拉起系统分享面板。"));
    }
#else
    revealInExplorer(filePath);
#endif
}

// 获取支持的文件对话框过滤器字符串列表
QStringList ConverterController::nameFilters() const
{
    const QString patterns = FormatUtils::supportedExtensionFilters().join(QLatin1Char(' '));
    return {
        tr("图片文件 (%1)").arg(patterns),
        tr("所有文件 (*)")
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
