#pragma once

#include "core/Types.hpp"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace jh
{

// 文件扫描器：负责解析拖拽 URL、递归扫描文件夹并预读取图片尺寸与格式信息
class FileScanner
{
public:
    // 将 QML 传来的本地路径或 file:// URL 列表展开为去重后的图片任务列表
    static QList<ConvertTask> scanUrls(
        const QList<QUrl>& urls,
        const QSet<QString>& existingPaths,
        quint64& nextTaskId
    );

    // 扫描单个本地文件或目录，返回新识别出的图片任务列表
    static QList<ConvertTask> scanPaths(
        const QStringList& paths,
        const QSet<QString>& existingPaths,
        quint64& nextTaskId
    );

    // 根据单个图片文件路径构造 ConvertTask（识别魔数、读取文件大小与图像尺寸）
    static bool inspectImageFile(const QString& filePath, quint64 taskId, ConvertTask& outTask);
};

} // namespace jh
