#include "pipeline/ConvertPipeline.hpp"

#include "pipeline/ColorManager.hpp"
#include "pipeline/ImageResizer.hpp"
#include "pipeline/MetadataService.hpp"
#include "utils/AndroidStorage.hpp"
#include "utils/AtomicFile.hpp"
#include "utils/FormatUtils.hpp"

#include <QDebug>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace jh
{

namespace
{

// 默认未知尺寸时的保守内存估算（32 MB）
constexpr std::size_t kFallbackEstimatedBytes = 32ULL * 1024ULL * 1024ULL;

// 估算值最小下限（1 MB），避免微小图片频繁触发零字节特判
constexpr std::size_t kMinEstimatedBytes = 1024ULL * 1024ULL;

} // namespace

// 构造转换流水线
ConvertPipeline::ConvertPipeline(
    ThreadPool& computePool,
    IoPool& ioPool,
    MemoryBudget& memoryBudget,
    const CodecRegistry& codecRegistry)
    : m_computePool(computePool)
    , m_ioPool(ioPool)
    , m_memoryBudget(memoryBudget)
    , m_registry(codecRegistry)
{
}

// 执行单张图片的完整异步转换协程流程
Task<void> ConvertPipeline::processTask(
    ConvertTask task,
    ConversionConfig config,
    std::stop_token stopToken,
    TaskProgressCallback onUpdate) const
{
    auto report = [&onUpdate, taskId = task.id](
        TaskStatus status,
        int progress,
        qint64 outputSize = 0,
        const QString& errorMessage = QString(),
        const QString& resolvedOutPath = QString())
    {
        if(onUpdate)
        {
            onUpdate(taskId, status, progress, outputSize, errorMessage, resolvedOutPath);
        }
    };

    // 检查取消请求
    if(stopToken.stop_requested())
    {
        report(TaskStatus::Cancelled, 0, 0, QStringLiteral("已取消"));
        co_return;
    }

    report(TaskStatus::Queued, 5);

    // 1. 解析目标输出路径并处理重名冲突策略
    bool skipped = false;
    const QString outputPath = resolveOutputPath(task.sourcePath, config, skipped, task.relativePath);
    if(skipped)
    {
        report(TaskStatus::Skipped, 100, 0, QStringLiteral("目标文件已存在，已跳过"));
        co_return;
    }

    if(outputPath.isEmpty())
    {
        report(TaskStatus::Failed, 0, 0, QStringLiteral("无法生成有效的目标输出路径"));
        co_return;
    }

    // 提前校验目标格式编码器是否可用
    const ICodec* encoder = m_registry.findEncoder(config.targetFormat);
    if(encoder == nullptr)
    {
        report(
            TaskStatus::Failed,
            0,
            0,
            QStringLiteral("当前版本暂不支持导出为 %1 格式")
                .arg(FormatUtils::formatDisplayName(config.targetFormat))
        );
        co_return;
    }

    // 2. 异步申请内存背压配额（不阻塞工作线程）
    const std::size_t estimatedBytes = estimateMemoryBytes(task);
    MemoryLease memoryLease = co_await m_memoryBudget.acquire(estimatedBytes);

    if(stopToken.stop_requested())
    {
        report(TaskStatus::Cancelled, 0, 0, QStringLiteral("已取消"));
        co_return;
    }

    // 3. 切换到 IO 线程池异步读取原图字节
    co_await m_ioPool.schedule();
    report(TaskStatus::Processing, 15);

    auto readResult = AtomicFile::readAllBytes(task.sourcePath);
    if(!readResult)
    {
        report(TaskStatus::Failed, 0, 0, readResult.error().message);
        co_return;
    }

    QByteArray encodedInput = std::move(readResult.value());
    const std::span<const std::byte> inputView(
        reinterpret_cast<const std::byte*>(encodedInput.constData()),
        static_cast<std::size_t>(encodedInput.size())
    );

    // 4. 基于文件魔数匹配解码器
    const ICodec* decoder = m_registry.findDecoder(inputView);
    if(decoder == nullptr)
    {
        report(
            TaskStatus::Failed,
            0,
            0,
            QStringLiteral("暂不支持解码源文件格式（%1）")
                .arg(FormatUtils::formatDisplayName(task.sourceFormat))
        );
        co_return;
    }

    if(stopToken.stop_requested())
    {
        report(TaskStatus::Cancelled, 0, 0, QStringLiteral("已取消"));
        co_return;
    }

    // 5. 申请动态并发槽位并切换到计算线程池执行解码与编码
    const int needSlots = std::max(
        decoder->capabilities().recommendedThreadSlots,
        encoder->capabilities().recommendedThreadSlots
    );
    SlotGuard slotGuard = co_await m_computePool.acquireSlots(needSlots);
    co_await m_computePool.schedule();
    report(TaskStatus::Processing, 35);

    // 解码为 64 字节对齐 ImageBuffer
    auto decodeResult = decoder->decode(inputView);
    if(!decodeResult)
    {
        report(TaskStatus::Failed, 0, 0, decodeResult.error().message);
        co_return;
    }

    // 提前读取 EXIF 方向信息（仅对未自动旋转像素的解码器生效，避免 TIFF/HEIC/AVIF/JXL 二次旋转）
    const ImageFormat decodedFormat = decoder->format();
    const bool decoderNeedsOrientation =
        (decodedFormat == ImageFormat::Jpeg ||
         decodedFormat == ImageFormat::Png ||
         decodedFormat == ImageFormat::WebP);
    const int exifOrientation = decoderNeedsOrientation
        ? MetadataService::readOrientation(inputView)
        : 1;

    // 若无需迁移 EXIF/XMP 元数据，提前释放原始压缩输入缓冲以减轻内存压力
    const bool needSourceMetadata = (config.keepExif || config.keepXmp) && MetadataService::isExiv2Enabled();
    if(!needSourceMetadata)
    {
        encodedInput.clear();
        encodedInput.squeeze();
    }

    ImageBuffer imageBuffer = std::move(decodeResult.value());

    // 执行 EXIF 方向像素规范化，保证竖拍照片与查看器显示一致
    if(exifOrientation > 1)
    {
        auto orientedResult = ImageBuffer::applyExifOrientation(std::move(imageBuffer), exifOrientation);
        if(!orientedResult)
        {
            report(TaskStatus::Failed, 0, 0, orientedResult.error().message);
            co_return;
        }
        imageBuffer = std::move(orientedResult.value());
    }

    // 执行用户手动指定的旋转与水平/垂直翻转
    if(config.rotationDegrees != 0 || config.flipHorizontal || config.flipVertical)
    {
        auto transformedResult = ImageBuffer::applyUserTransform(
            std::move(imageBuffer),
            config.rotationDegrees,
            config.flipHorizontal,
            config.flipVertical
        );
        if(!transformedResult)
        {
            report(TaskStatus::Failed, 0, 0, transformedResult.error().message);
            co_return;
        }
        imageBuffer = std::move(transformedResult.value());
    }
    report(TaskStatus::Processing, 50);

    // 色彩管理：执行 ICC 色彩空间转换、渲染意图与黑点补偿（BPC）
    auto colorResult = ColorManager::transform(std::move(imageBuffer), config);
    if(!colorResult)
    {
        report(TaskStatus::Failed, 0, 0, colorResult.error().message);
        co_return;
    }
    imageBuffer = std::move(colorResult.value());
    report(TaskStatus::Processing, 60);

    // 位深兼容兜底：当目标编码器不支持高位深（或非 JXL 的 16 位灰度）或需经过当前 8-bit 重采样器时，安全降采样为 8-bit
    const QSize targetSize = ImageResizer::calculateTargetSize(imageBuffer.width(), imageBuffer.height(), config);
    const bool willResize = (targetSize.width() != imageBuffer.width() || targetSize.height() != imageBuffer.height());
    const bool is16Bit = (imageBuffer.pixelFormat() == PixelFormat::Gray16 ||
                          imageBuffer.pixelFormat() == PixelFormat::Rgb16 ||
                          imageBuffer.pixelFormat() == PixelFormat::Rgba16);
    const bool gray16Unsupported = (imageBuffer.pixelFormat() == PixelFormat::Gray16 &&
                                    encoder->format() != ImageFormat::Jxl);
    if(is16Bit && (!encoder->capabilities().supportsHighBitDepth || gray16Unsupported || willResize))
    {
        auto downResult = ImageBuffer::to8Bit(std::move(imageBuffer));
        if(!downResult)
        {
            report(TaskStatus::Failed, 0, 0, downResult.error().message);
            co_return;
        }
        imageBuffer = std::move(downResult.value());
    }

    // 尺寸与重采样：按配置执行 Lanczos3 / Bicubic / Bilinear / Nearest 缩放
    auto resizeResult = ImageResizer::resize(std::move(imageBuffer), config);
    if(!resizeResult)
    {
        report(TaskStatus::Failed, 0, 0, resizeResult.error().message);
        co_return;
    }
    imageBuffer = std::move(resizeResult.value());
    report(TaskStatus::Processing, 70);

    if(stopToken.stop_requested())
    {
        report(TaskStatus::Cancelled, 0, 0, QStringLiteral("已取消"));
        co_return;
    }

    // 编码为目标格式字节流
    auto encodeResult = encoder->encode(imageBuffer, config);
    if(!encodeResult)
    {
        report(TaskStatus::Failed, 0, 0, encodeResult.error().message);
        co_return;
    }

    QByteArray encodedOutput = std::move(encodeResult.value());
    // 提前释放像素缓冲与并发槽位，让后续计算任务立即接力
    imageBuffer.reset();
    slotGuard.release();

    // 元数据迁移/剥离（EXIF / GPS / XMP）
    if(needSourceMetadata)
    {
        const std::span<const std::byte> metaSourceView(
            reinterpret_cast<const std::byte*>(encodedInput.constData()),
            static_cast<std::size_t>(encodedInput.size())
        );
        encodedOutput = MetadataService::apply(metaSourceView, std::move(encodedOutput), config);
        encodedInput.clear();
        encodedInput.squeeze();
    }

    if(stopToken.stop_requested())
    {
        report(TaskStatus::Cancelled, 0, 0, QStringLiteral("已取消"));
        co_return;
    }

    // 6. 切换到 IO 线程池写入目标输出（桌面端原子落盘，Android 兼容 MediaStore / SAF）
    co_await m_ioPool.schedule();
    report(TaskStatus::Processing, 88);

    const qint64 outputSize = encodedOutput.size();
    auto writeResult = AtomicFile::writeOutput(outputPath, encodedOutput);
    if(!writeResult)
    {
        report(TaskStatus::Failed, 0, 0, writeResult.error().message);
        co_return;
    }

    const QString actualOutputPath = writeResult.value();

    // 显式归还内存配额（析构也会兜底释放）
    memoryLease.release();

    qDebug() << "转换完成：" << task.fileName << "->" << actualOutputPath << "输出大小：" << outputSize;
    report(TaskStatus::Completed, 100, outputSize, QString(), actualOutputPath);
}

// 根据源路径与输出设置计算最终目标路径
QString ConvertPipeline::resolveOutputPath(
    const QString& sourcePath,
    const ConversionConfig& config,
    bool& outSkipped,
    const QString& relativePath)
{
    outSkipped = false;

    const QString ext = FormatUtils::formatExtension(config.targetFormat);
    if(ext.isEmpty())
    {
        return QString();
    }

    // Android content:// 输入或 SAF 目录树输出：生成对应的虚拟输出 URI
    const bool sourceIsContent = AndroidStorage::isContentUri(sourcePath);
    const bool outputIsContent = !config.outputToSourceDir && AndroidStorage::isContentUri(config.outputDir);
    if(sourceIsContent || outputIsContent)
    {
        const QString displayName = AndroidStorage::resolveDisplayName(sourcePath);
        QString baseName = QFileInfo(displayName).completeBaseName();
        if(baseName.isEmpty())
        {
            baseName = QStringLiteral("converted");
        }
        const QString outputFileName = QStringLiteral("%1.%2").arg(baseName, ext);

        if(outputIsContent)
        {
            return AndroidStorage::makeSafOutputUri(config.outputDir, outputFileName);
        }

        if(!config.outputToSourceDir && !config.outputDir.isEmpty())
        {
            const QDir dir(config.outputDir);
            QString candidate = dir.filePath(outputFileName);
            if(!QFileInfo::exists(candidate))
            {
                return candidate;
            }
            if(config.conflictPolicy == ConflictPolicy::Skip)
            {
                outSkipped = true;
                return QString();
            }
            if(config.conflictPolicy == ConflictPolicy::Overwrite)
            {
                return candidate;
            }
            for(int index = 1; index < 10000; ++index)
            {
                candidate = dir.filePath(QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(ext));
                if(!QFileInfo::exists(candidate))
                {
                    return candidate;
                }
            }
            return QString();
        }

#ifdef Q_OS_ANDROID
        return AndroidStorage::makeMediaStoreOutputUri(outputFileName);
#else
        return QString();
#endif
    }

    const QFileInfo srcInfo(sourcePath);

    QString baseDir = (!config.outputToSourceDir && !config.outputDir.isEmpty())
        ? config.outputDir
        : srcInfo.absolutePath();

    // 在自定义输出目录下按需保留导入文件夹的子目录层级
    if(!config.outputToSourceDir &&
       !config.outputDir.isEmpty() &&
       config.preserveFolderStructure &&
       !relativePath.isEmpty())
    {
        const QString subDir = QFileInfo(relativePath).path();
        if(!subDir.isEmpty() && subDir != QStringLiteral(".") && !subDir.startsWith(QStringLiteral("..")))
        {
            baseDir = QDir(config.outputDir).filePath(subDir);
        }
    }

    const QDir dir(baseDir);
    const QString baseName = srcInfo.completeBaseName();
    QString candidate = dir.filePath(QStringLiteral("%1.%2").arg(baseName, ext));

    const bool sameAsSource = (QFileInfo(candidate).absoluteFilePath().compare(
        srcInfo.absoluteFilePath(), Qt::CaseInsensitive) == 0);

    if(!QFileInfo::exists(candidate) && !sameAsSource)
    {
        return candidate;
    }

    // 存在冲突：按用户策略处理
    if(config.conflictPolicy == ConflictPolicy::Skip && !sameAsSource)
    {
        outSkipped = true;
        return QString();
    }

    if(config.conflictPolicy == ConflictPolicy::Overwrite && !sameAsSource)
    {
        return candidate;
    }

    // 默认自动重命名（也用于防止同格式转换原地覆盖原图）
    for(int index = 1; index < 10000; ++index)
    {
        candidate = dir.filePath(QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(ext));
        if(!QFileInfo::exists(candidate))
        {
            return candidate;
        }
    }

    return QString();
}

// 估算解码后图像驻留内存字节数
std::size_t ConvertPipeline::estimateMemoryBytes(const ConvertTask& task) noexcept
{
    if(task.width <= 0 || task.height <= 0)
    {
        return kFallbackEstimatedBytes;
    }

    // 估算 RGBA 像素缓冲 + 输入/输出缓冲冗余（约 8 字节/像素）
    const std::size_t pixels = static_cast<std::size_t>(task.width) * static_cast<std::size_t>(task.height);
    const std::size_t estimate = pixels * 8ULL;
    return std::max(estimate, kMinEstimatedBytes);
}

} // namespace jh
