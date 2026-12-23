#include "utils/FormatUtils.hpp"

#include <QCoreApplication>
#include <QLocale>

#include <algorithm>
#include <cmath>

namespace jh::FormatUtils
{

// 将格式枚举转换为界面展示的短名称
QString formatDisplayName(ImageFormat format)
{
    switch(format)
    {
    case ImageFormat::Jpeg:
        return QStringLiteral("JPG");
    case ImageFormat::Png:
        return QStringLiteral("PNG");
    case ImageFormat::WebP:
        return QStringLiteral("WebP");
    case ImageFormat::Avif:
        return QStringLiteral("AVIF");
    case ImageFormat::Heic:
        return QStringLiteral("HEIC");
    case ImageFormat::Jxl:
        return QStringLiteral("JXL");
    case ImageFormat::Tiff:
        return QStringLiteral("TIFF");
    case ImageFormat::Bmp:
        return QStringLiteral("BMP");
    case ImageFormat::Unknown:
    default:
        return QCoreApplication::translate("FormatUtils", "未知");
    }
}

// 将格式枚举转换为标准输出文件扩展名（不含点号）
QString formatExtension(ImageFormat format)
{
    switch(format)
    {
    case ImageFormat::Jpeg:
        return QStringLiteral("jpg");
    case ImageFormat::Png:
        return QStringLiteral("png");
    case ImageFormat::WebP:
        return QStringLiteral("webp");
    case ImageFormat::Avif:
        return QStringLiteral("avif");
    case ImageFormat::Heic:
        return QStringLiteral("heic");
    case ImageFormat::Jxl:
        return QStringLiteral("jxl");
    case ImageFormat::Tiff:
        return QStringLiteral("tiff");
    case ImageFormat::Bmp:
        return QStringLiteral("bmp");
    case ImageFormat::Unknown:
    default:
        return QString();
    }
}

// 根据文件扩展名推断图片格式
ImageFormat formatFromExtension(const QString& extension)
{
    QString normalized = extension.trimmed().toLower();
    if(normalized.startsWith(QLatin1Char('.')))
    {
        normalized.remove(0, 1);
    }

    if(normalized == QStringLiteral("jpg") || normalized == QStringLiteral("jpeg") || normalized == QStringLiteral("jpe"))
    {
        return ImageFormat::Jpeg;
    }
    if(normalized == QStringLiteral("png"))
    {
        return ImageFormat::Png;
    }
    if(normalized == QStringLiteral("webp"))
    {
        return ImageFormat::WebP;
    }
    if(normalized == QStringLiteral("avif"))
    {
        return ImageFormat::Avif;
    }
    if(normalized == QStringLiteral("heic") || normalized == QStringLiteral("heif"))
    {
        return ImageFormat::Heic;
    }
    if(normalized == QStringLiteral("jxl"))
    {
        return ImageFormat::Jxl;
    }
    if(normalized == QStringLiteral("tif") || normalized == QStringLiteral("tiff"))
    {
        return ImageFormat::Tiff;
    }
    if(normalized == QStringLiteral("bmp"))
    {
        return ImageFormat::Bmp;
    }

    return ImageFormat::Unknown;
}

// 获取所有支持的目标格式列表（按 UI 展示顺序）
QList<ImageFormat> supportedTargetFormats()
{
    return {
        ImageFormat::Jpeg,
        ImageFormat::Png,
        ImageFormat::WebP,
        ImageFormat::Avif,
        ImageFormat::Heic,
        ImageFormat::Jxl,
        ImageFormat::Tiff,
        ImageFormat::Bmp
    };
}

// 获取用于文件对话框与扩展名过滤器的扩展名列表
QStringList supportedExtensionFilters()
{
    return {
        QStringLiteral("*.jpg"),
        QStringLiteral("*.jpeg"),
        QStringLiteral("*.jpe"),
        QStringLiteral("*.png"),
        QStringLiteral("*.webp"),
        QStringLiteral("*.avif"),
        QStringLiteral("*.heic"),
        QStringLiteral("*.heif"),
        QStringLiteral("*.jxl"),
        QStringLiteral("*.tif"),
        QStringLiteral("*.tiff"),
        QStringLiteral("*.bmp")
    };
}

// 将任务状态枚举转换为界面徽章文本（支持多语言实时翻译）
QString statusDisplayName(TaskStatus status)
{
    switch(status)
    {
    case TaskStatus::Pending:
        return QCoreApplication::translate("FormatUtils", "待转换");
    case TaskStatus::Queued:
        return QCoreApplication::translate("FormatUtils", "排队中");
    case TaskStatus::Processing:
        return QCoreApplication::translate("FormatUtils", "转换中");
    case TaskStatus::Completed:
        return QCoreApplication::translate("FormatUtils", "已完成");
    case TaskStatus::Failed:
        return QCoreApplication::translate("FormatUtils", "失败");
    case TaskStatus::Skipped:
        return QCoreApplication::translate("FormatUtils", "已跳过");
    case TaskStatus::Cancelled:
        return QCoreApplication::translate("FormatUtils", "已取消");
    default:
        return QCoreApplication::translate("FormatUtils", "未知");
    }
}

// 将字节数格式化为易读体积字符串
QString formatFileSize(qint64 bytes)
{
    if(bytes < 0)
    {
        return QStringLiteral("—");
    }

    constexpr double kKb = 1024.0;
    constexpr double kMb = kKb * 1024.0;
    constexpr double kGb = kMb * 1024.0;

    if(bytes < 1024)
    {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if(bytes < static_cast<qint64>(kMb))
    {
        return QStringLiteral("%1 KB").arg(QString::number(bytes / kKb, 'f', 1));
    }
    if(bytes < static_cast<qint64>(kGb))
    {
        return QStringLiteral("%1 MB").arg(QString::number(bytes / kMb, 'f', 2));
    }

    return QStringLiteral("%1 GB").arg(QString::number(bytes / kGb, 'f', 2));
}

// 将像素尺寸格式化为分辨率文本
QString formatDimensions(int width, int height)
{
    if(width <= 0 || height <= 0)
    {
        return QStringLiteral("—");
    }

    return QStringLiteral("%1 × %2").arg(width).arg(height);
}

// 返回指定目标格式的单边最大允许像素数（0 表示无实用硬上限限制）
int maxSideForFormat(ImageFormat format) noexcept
{
    switch(format)
    {
    case ImageFormat::Jpeg:
        // JPEG 标准单边上限 65535，预留余量避免取整溢出
        return 65500;
    case ImageFormat::WebP:
        // WebP (VP8/VP8L) 编码规范硬上限 16383
        return 16383;
    case ImageFormat::Avif:
    case ImageFormat::Heic:
        // AVIF / HEIC 常规安全上限
        return 16384;
    case ImageFormat::Png:
    case ImageFormat::Jxl:
    case ImageFormat::Tiff:
    case ImageFormat::Bmp:
    case ImageFormat::Unknown:
    default:
        return 0;
    }
}

// 将尺寸按目标格式单边硬上限等比钳制（向下取整，确保结果绝不越界）
QSize clampToFormatMaxSide(int width, int height, ImageFormat format) noexcept
{
    if(width <= 0 || height <= 0)
    {
        return QSize(width, height);
    }

    const int maxSide = maxSideForFormat(format);
    if(maxSide <= 0)
    {
        return QSize(width, height);
    }

    const int currentMax = std::max(width, height);
    if(currentMax <= maxSide)
    {
        return QSize(width, height);
    }

    const double scale = static_cast<double>(maxSide) / static_cast<double>(currentMax);
    const int dstW = std::clamp(static_cast<int>(std::floor(width * scale)), 1, maxSide);
    const int dstH = std::clamp(static_cast<int>(std::floor(height * scale)), 1, maxSide);
    return QSize(dstW, dstH);
}

} // namespace jh::FormatUtils
