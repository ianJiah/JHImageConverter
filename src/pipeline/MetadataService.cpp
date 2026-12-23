#include "pipeline/MetadataService.hpp"

#include <QDebug>

#ifdef JH_ENABLE_EXIV2
#include <exiv2/exiv2.hpp>
#endif

namespace jh
{

// 读取源图像字节流中的 EXIF Orientation 标签（1~8）；缺失、不支持或读取失败时返回 1
int MetadataService::readOrientation(std::span<const std::byte> sourceBytes) noexcept
{
#ifndef JH_ENABLE_EXIV2
    (void)sourceBytes;
    return 1;
#else
    if(sourceBytes.empty())
    {
        return 1;
    }

    try
    {
        auto srcImage = Exiv2::ImageFactory::open(
            reinterpret_cast<const Exiv2::byte*>(sourceBytes.data()),
            sourceBytes.size()
        );
        if(!srcImage || !srcImage->good())
        {
            return 1;
        }

        srcImage->readMetadata();
        const Exiv2::ExifData& exifData = srcImage->exifData();
        const auto it = exifData.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
        if(it == exifData.end())
        {
            return 1;
        }

        const int value = static_cast<int>(it->toInt64());
        return (value >= 1 && value <= 8) ? value : 1;
    }
    catch(...)
    {
        return 1;
    }
#endif
}

// 判断当前构建是否已启用 Exiv2 支持
bool MetadataService::isExiv2Enabled() noexcept
{
#ifdef JH_ENABLE_EXIV2
    return true;
#else
    return false;
#endif
}

// 从原始源字节流读取 EXIF / XMP 并按配置应用到目标编码字节流
QByteArray MetadataService::apply(
    std::span<const std::byte> sourceBytes,
    QByteArray targetBytes,
    const ConversionConfig& config,
    bool stripThumbnail)
{
#ifndef JH_ENABLE_EXIV2
    (void)sourceBytes;
    (void)config;
    (void)stripThumbnail;
    return targetBytes;
#else
    // 若 EXIF 与 XMP 均不保留，直接跳过（编码器默认不写 EXIF/XMP）
    if(!config.keepExif && !config.keepXmp)
    {
        return targetBytes;
    }

    if(sourceBytes.empty() || targetBytes.isEmpty())
    {
        return targetBytes;
    }

    try
    {
        auto srcImage = Exiv2::ImageFactory::open(
            reinterpret_cast<const Exiv2::byte*>(sourceBytes.data()),
            sourceBytes.size()
        );
        if(!srcImage || !srcImage->good())
        {
            return targetBytes;
        }
        srcImage->readMetadata();

        Exiv2::ExifData exifData = srcImage->exifData();
        Exiv2::XmpData xmpData = srcImage->xmpData();

        const bool hasExif = config.keepExif && !exifData.empty();
        const bool hasXmp = config.keepXmp && !xmpData.empty();
        if(!hasExif && !hasXmp)
        {
            return targetBytes;
        }

        // 若保留 EXIF 但取消勾选 GPS，精准移除所有 GPS 标签以保护拍摄位置隐私
        if(hasExif && !config.keepGps)
        {
            for(auto it = exifData.begin(); it != exifData.end();)
            {
                if(it->groupName() == "GPSInfo")
                {
                    it = exifData.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        // 目标格式使用 Exiv2 写入元数据（注意：若目标格式不支持 Exiv2 写元数据会抛异常，捕获后安全返回）
        auto dstImage = Exiv2::ImageFactory::open(
            reinterpret_cast<const Exiv2::byte*>(targetBytes.constData()),
            static_cast<std::size_t>(targetBytes.size())
        );
        if(!dstImage || !dstImage->good())
        {
            return targetBytes;
        }

        dstImage->readMetadata();
        if(hasExif)
        {
            // 清除旋转方向标签（编码前像素已规范化，防止查看器二次旋转）
            auto orientIt = exifData.findKey(Exiv2::ExifKey("Exif.Image.Orientation"));
            if(orientIt != exifData.end())
            {
                exifData.erase(orientIt);
            }

            // 若像素已发生旋转、翻转、裁剪或缩放，清除 EXIF 内嵌的旧缩略图以防止外部查看器显示错乱
            if(stripThumbnail)
            {
                Exiv2::ExifThumb thumb(exifData);
                thumb.erase();
            }

            dstImage->setExifData(exifData);
        }
        if(hasXmp)
        {
            dstImage->setXmpData(xmpData);
        }

        dstImage->writeMetadata();

        auto& io = dstImage->io();
        if(io.open() != 0)
        {
            return targetBytes;
        }

        // writeMetadata() 后 IO 游标可能位于末尾，必须重置到开头再读取全部字节
        io.seek(0, Exiv2::BasicIo::beg);
        const Exiv2::DataBuf outBuf = io.read(io.size());
        io.close();

        if(outBuf.empty())
        {
            return targetBytes;
        }

        return QByteArray(
            reinterpret_cast<const char*>(outBuf.c_data()),
            static_cast<qsizetype>(outBuf.size())
        );
    }
    catch(const Exiv2::Error& ex)
    {
        qWarning() << "写入元数据时跳过（目标格式可能不支持）：" << ex.what();
        return targetBytes;
    }
    catch(...)
    {
        qWarning() << "写入元数据时发生未知异常，保留原始编码数据。";
        return targetBytes;
    }
#endif
}

} // namespace jh
