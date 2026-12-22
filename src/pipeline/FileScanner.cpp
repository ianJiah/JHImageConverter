#include "pipeline/FileScanner.hpp"

#include "utils/AndroidStorage.hpp"
#include "utils/FormatUtils.hpp"
#include "utils/MagicSniffer.hpp"

#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSize>

#ifdef JH_ENABLE_AVIF
#include <avif/avif.h>
#endif

#ifdef JH_ENABLE_HEIC
#include <libheif/heif.h>
#endif

#ifdef JH_ENABLE_JXL
#include <jxl/decode_cxx.h>
#endif

namespace jh
{

namespace
{

// 轻量读取新格式（AVIF / HEIC / JXL）图像头尺寸，仅解析容器头不解码像素
QSize peekHeaderSizeFallback(const QString& filePath, ImageFormat format)
{
    if(format != ImageFormat::Avif && format != ImageFormat::Heic && format != ImageFormat::Jxl)
    {
        return QSize();
    }

    QFile file(filePath);
    if(!file.open(QIODevice::ReadOnly))
    {
        return QSize();
    }

    const QByteArray bytes = file.readAll();
    if(bytes.isEmpty())
    {
        return QSize();
    }

#ifdef JH_ENABLE_AVIF
    if(format == ImageFormat::Avif)
    {
        avifDecoder* decoder = avifDecoderCreate();
        if(decoder == nullptr)
        {
            return QSize();
        }

        QSize result;
        if(avifDecoderSetIOMemory(
               decoder,
               reinterpret_cast<const uint8_t*>(bytes.constData()),
               static_cast<std::size_t>(bytes.size())) == AVIF_RESULT_OK &&
           avifDecoderParse(decoder) == AVIF_RESULT_OK &&
           decoder->image != nullptr)
        {
            result = QSize(
                static_cast<int>(decoder->image->width),
                static_cast<int>(decoder->image->height)
            );
        }

        avifDecoderDestroy(decoder);
        return result;
    }
#endif

#ifdef JH_ENABLE_HEIC
    if(format == ImageFormat::Heic)
    {
        heif_context* ctx = heif_context_alloc();
        if(ctx == nullptr)
        {
            return QSize();
        }

        QSize result;
        if(heif_context_read_from_memory_without_copy(
               ctx,
               bytes.constData(),
               static_cast<std::size_t>(bytes.size()),
               nullptr).code == heif_error_Ok)
        {
            heif_image_handle* handle = nullptr;
            if(heif_context_get_primary_image_handle(ctx, &handle).code == heif_error_Ok &&
               handle != nullptr)
            {
                result = QSize(
                    heif_image_handle_get_width(handle),
                    heif_image_handle_get_height(handle)
                );
                heif_image_handle_release(handle);
            }
        }

        heif_context_free(ctx);
        return result;
    }
#endif

#ifdef JH_ENABLE_JXL
    if(format == ImageFormat::Jxl)
    {
        auto dec = JxlDecoderMake(nullptr);
        if(!dec)
        {
            return QSize();
        }

        if(JxlDecoderSubscribeEvents(dec.get(), JXL_DEC_BASIC_INFO) != JXL_DEC_SUCCESS)
        {
            return QSize();
        }
        if(JxlDecoderSetInput(
               dec.get(),
               reinterpret_cast<const uint8_t*>(bytes.constData()),
               static_cast<std::size_t>(bytes.size())) != JXL_DEC_SUCCESS)
        {
            return QSize();
        }
        JxlDecoderCloseInput(dec.get());

        if(JxlDecoderProcessInput(dec.get()) == JXL_DEC_BASIC_INFO)
        {
            JxlBasicInfo info{};
            if(JxlDecoderGetBasicInfo(dec.get(), &info) == JXL_DEC_SUCCESS)
            {
                return QSize(static_cast<int>(info.xsize), static_cast<int>(info.ysize));
            }
        }
    }
#endif

    return QSize();
}

} // namespace

// 将 QML 传来的本地路径或 file:// URL 列表展开为去重后的图片任务列表
QList<ConvertTask> FileScanner::scanUrls(
    const QList<QUrl>& urls,
    const QSet<QString>& existingPaths,
    quint64& nextTaskId)
{
    QStringList localPaths;
    localPaths.reserve(urls.size());

    for(const QUrl& url : urls)
    {
        if(url.isLocalFile())
        {
            localPaths.append(url.toLocalFile());
        }
        else if(url.scheme().compare(QLatin1String("content"), Qt::CaseInsensitive) == 0)
        {
            // Android 分区存储返回的 content:// URI 直接交给扫描逻辑处理
            localPaths.append(url.toString());
        }
        else if(url.isRelative() || !url.scheme().isEmpty())
        {
            const QString raw = url.toString();
            if(QFileInfo::exists(raw))
            {
                localPaths.append(raw);
            }
        }
    }

    return scanPaths(localPaths, existingPaths, nextTaskId);
}

// 扫描单个本地文件或目录，返回新识别出的图片任务列表
QList<ConvertTask> FileScanner::scanPaths(
    const QStringList& paths,
    const QSet<QString>& existingPaths,
    quint64& nextTaskId)
{
    QList<ConvertTask> tasks;
    QSet<QString> seenPaths = existingPaths;

    for(const QString& rawPath : paths)
    {
        // Android content:// URI 无法通过 QFileInfo 探测目录属性，直接按单文件检查
        if(AndroidStorage::isContentUri(rawPath))
        {
            if(seenPaths.contains(rawPath))
            {
                continue;
            }

            ConvertTask task;
            if(inspectImageFile(rawPath, nextTaskId, task))
            {
                seenPaths.insert(rawPath);
                tasks.append(std::move(task));
                ++nextTaskId;
            }
            continue;
        }

        const QFileInfo info(rawPath);
        if(!info.exists())
        {
            qWarning() << "忽略不存在的路径：" << rawPath;
            continue;
        }

        // 目录则递归遍历所有文件
        if(info.isDir())
        {
            const QString rootPath = info.absoluteFilePath();
            const QDir rootDir(rootPath);
            QDirIterator it(
                rootPath,
                QDir::Files | QDir::Readable,
                QDirIterator::Subdirectories
            );

            while(it.hasNext())
            {
                const QString nextPath = it.next();
                const QString filePath = QFileInfo(nextPath).canonicalFilePath();
                if(filePath.isEmpty() || seenPaths.contains(filePath))
                {
                    continue;
                }

                ConvertTask task;
                if(inspectImageFile(filePath, nextTaskId, task))
                {
                    // 记录相对于导入根目录的子路径，用于自定义输出目录时还原层级
                    task.relativePath = rootDir.relativeFilePath(nextPath);
                    seenPaths.insert(filePath);
                    tasks.append(std::move(task));
                    ++nextTaskId;
                }
            }
        }
        else if(info.isFile())
        {
            const QString filePath = info.canonicalFilePath().isEmpty()
                ? info.absoluteFilePath()
                : info.canonicalFilePath();

            if(seenPaths.contains(filePath))
            {
                continue;
            }

            ConvertTask task;
            if(inspectImageFile(filePath, nextTaskId, task))
            {
                seenPaths.insert(filePath);
                tasks.append(std::move(task));
                ++nextTaskId;
            }
        }
    }

    qDebug() << "扫描完成，新增有效图片数量：" << tasks.size();
    return tasks;
}

// 根据单个图片文件路径或 Android content:// URI 构造 ConvertTask（识别魔数、读取文件大小与图像尺寸）
bool FileScanner::inspectImageFile(const QString& filePath, quint64 taskId, ConvertTask& outTask)
{
    const bool isContent = AndroidStorage::isContentUri(filePath);
    QString displayName;
    qint64 fileSize = 0;

    if(isContent)
    {
        displayName = AndroidStorage::resolveDisplayName(filePath);
        QFile file(filePath);
        if(file.open(QIODevice::ReadOnly))
        {
            fileSize = file.size();
            file.close();
        }
        else
        {
            return false;
        }
    }
    else
    {
        const QFileInfo info(filePath);
        if(!info.exists() || !info.isFile())
        {
            return false;
        }
        displayName = info.fileName();
        fileSize = info.size();
    }

    // 优先通过文件魔数判断格式，失败时回退到扩展名推断
    ImageFormat format = MagicSniffer::detectFromFile(filePath);
    if(format == ImageFormat::Unknown)
    {
        format = FormatUtils::formatFromExtension(QFileInfo(displayName).suffix());
    }

    if(format == ImageFormat::Unknown)
    {
        return false;
    }

    // 使用 QImageReader 仅读取图片头尺寸（不完整解码整图，保证导入大批量图片的速度）
    int width = 0;
    int height = 0;
    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    QSize imgSize = reader.size();
    if(!imgSize.isValid())
    {
        // 当系统未安装 AVIF/HEIC/JXL 的 Qt 图像插件时，回退至内置编解码库仅读取容器头尺寸
        imgSize = peekHeaderSizeFallback(filePath, format);
    }
    if(imgSize.isValid())
    {
        width = imgSize.width();
        height = imgSize.height();
    }

    outTask = ConvertTask{};
    outTask.id = taskId;
    outTask.sourcePath = filePath;
    outTask.fileName = displayName;
    outTask.sourceFormat = format;
    outTask.width = width;
    outTask.height = height;
    outTask.fileSize = fileSize;
    outTask.status = TaskStatus::Pending;
    outTask.progress = 0;

    return true;
}

} // namespace jh
