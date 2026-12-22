#include "pipeline/FileScanner.hpp"

#include "utils/FormatUtils.hpp"
#include "utils/MagicSniffer.hpp"

#include <QDebug>
#include <QDirIterator>
#include <QFileInfo>
#include <QImageReader>
#include <QSize>

namespace jh
{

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
        const QFileInfo info(rawPath);
        if(!info.exists())
        {
            qWarning() << "忽略不存在的路径：" << rawPath;
            continue;
        }

        // 目录则递归遍历所有文件
        if(info.isDir())
        {
            QDirIterator it(
                info.absoluteFilePath(),
                QDir::Files | QDir::Readable,
                QDirIterator::Subdirectories
            );

            while(it.hasNext())
            {
                const QString filePath = QFileInfo(it.next()).canonicalFilePath();
                if(filePath.isEmpty() || seenPaths.contains(filePath))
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

// 根据单个图片文件路径构造 ConvertTask（识别魔数、读取文件大小与图像尺寸）
bool FileScanner::inspectImageFile(const QString& filePath, quint64 taskId, ConvertTask& outTask)
{
    const QFileInfo info(filePath);
    if(!info.exists() || !info.isFile())
    {
        return false;
    }

    // 优先通过文件魔数判断格式，失败时回退到扩展名推断
    ImageFormat format = MagicSniffer::detectFromFile(filePath);
    if(format == ImageFormat::Unknown)
    {
        format = FormatUtils::formatFromExtension(info.suffix());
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
    const QSize imgSize = reader.size();
    if(imgSize.isValid())
    {
        width = imgSize.width();
        height = imgSize.height();
    }

    outTask = ConvertTask{};
    outTask.id = taskId;
    outTask.sourcePath = filePath;
    outTask.fileName = info.fileName();
    outTask.sourceFormat = format;
    outTask.width = width;
    outTask.height = height;
    outTask.fileSize = info.size();
    outTask.status = TaskStatus::Pending;
    outTask.progress = 0;

    return true;
}

} // namespace jh
