#include "utils/MagicSniffer.hpp"

#include <QByteArray>
#include <QFile>

#include <algorithm>
#include <cstring>

namespace jh::MagicSniffer
{

namespace
{

// 读取指定偏移处的 1 字节无符号整数
unsigned char byteAt(std::span<const std::byte> data, std::size_t index) noexcept
{
    return std::to_integer<unsigned char>(data[index]);
}

// 判断指定偏移处是否匹配给定的 ASCII 字符串
bool matchesAscii(std::span<const std::byte> data, std::size_t offset, const char* text) noexcept
{
    const std::size_t len = std::strlen(text);
    if(data.size() < offset + len)
    {
        return false;
    }

    for(std::size_t i = 0; i < len; ++i)
    {
        if(byteAt(data, offset + i) != static_cast<unsigned char>(text[i]))
        {
            return false;
        }
    }

    return true;
}

} // namespace

// 读取文件头魔数字节并识别真实图片格式
ImageFormat detectFromFile(const QString& filePath)
{
    QFile file(filePath);
    if(!file.open(QIODevice::ReadOnly))
    {
        return ImageFormat::Unknown;
    }

    // 读取前 64 字节即可覆盖所有主流图像格式的魔数签名
    const QByteArray header = file.read(64);
    if(header.isEmpty())
    {
        return ImageFormat::Unknown;
    }

    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(header.constData()),
        static_cast<std::size_t>(header.size())
    );
    return detectFromBytes(view);
}

// 基于内存中的文件头字节视图识别图片格式
ImageFormat detectFromBytes(std::span<const std::byte> header)
{
    if(header.size() < 2)
    {
        return ImageFormat::Unknown;
    }

    // JPEG: FF D8 FF
    if(header.size() >= 3 && byteAt(header, 0) == 0xFF && byteAt(header, 1) == 0xD8 && byteAt(header, 2) == 0xFF)
    {
        return ImageFormat::Jpeg;
    }

    // PNG: 89 50 4E 47 0D 0A 1A 0A
    if(header.size() >= 8 &&
        byteAt(header, 0) == 0x89 && byteAt(header, 1) == 0x50 &&
        byteAt(header, 2) == 0x4E && byteAt(header, 3) == 0x47 &&
        byteAt(header, 4) == 0x0D && byteAt(header, 5) == 0x0A &&
        byteAt(header, 6) == 0x1A && byteAt(header, 7) == 0x0A)
    {
        return ImageFormat::Png;
    }

    // WebP: "RIFF" ???? "WEBP"
    if(header.size() >= 12 && matchesAscii(header, 0, "RIFF") && matchesAscii(header, 8, "WEBP"))
    {
        return ImageFormat::WebP;
    }

    // JXL 裸码流: FF 0A；或 ISOBMFF 容器: 00 00 00 0C 4A 58 4C 20 0D 0A 87 0A
    if(byteAt(header, 0) == 0xFF && byteAt(header, 1) == 0x0A)
    {
        return ImageFormat::Jxl;
    }
    if(header.size() >= 12 &&
        byteAt(header, 0) == 0x00 && byteAt(header, 1) == 0x00 &&
        byteAt(header, 2) == 0x00 && byteAt(header, 3) == 0x0C &&
        matchesAscii(header, 4, "JXL ") &&
        byteAt(header, 8) == 0x0D && byteAt(header, 9) == 0x0A &&
        byteAt(header, 10) == 0x87 && byteAt(header, 11) == 0x0A)
    {
        return ImageFormat::Jxl;
    }

    // ISOBMFF 家族：检查 offset 4 的 "ftyp" 及主品牌 / 兼容品牌
    if(header.size() >= 12 && matchesAscii(header, 4, "ftyp"))
    {
        if(matchesAscii(header, 8, "avif") || matchesAscii(header, 8, "avis"))
        {
            return ImageFormat::Avif;
        }
        if(matchesAscii(header, 8, "heic") || matchesAscii(header, 8, "heix") ||
            matchesAscii(header, 8, "hevc") || matchesAscii(header, 8, "hevx"))
        {
            return ImageFormat::Heic;
        }

        // 部分 AVIF/HEIC 使用 mif1/msf1 作为主品牌，必须优先扫描兼容品牌列表区分二者
        const std::size_t scanLimit = std::min<std::size_t>(header.size(), 64);
        for(std::size_t offset = 16; offset + 4 <= scanLimit; offset += 4)
        {
            if(matchesAscii(header, offset, "avif") || matchesAscii(header, offset, "avis"))
            {
                return ImageFormat::Avif;
            }
            if(matchesAscii(header, offset, "heic") || matchesAscii(header, offset, "heix") ||
                matchesAscii(header, offset, "hevc") || matchesAscii(header, offset, "hevx"))
            {
                return ImageFormat::Heic;
            }
        }

        if(matchesAscii(header, 8, "mif1") || matchesAscii(header, 8, "msf1"))
        {
            return ImageFormat::Heic;
        }
    }

    // TIFF: "II*\0" (小端) 或 "MM\0*" (大端)
    if(header.size() >= 4 &&
        ((byteAt(header, 0) == 'I' && byteAt(header, 1) == 'I' && byteAt(header, 2) == 0x2A && byteAt(header, 3) == 0x00) ||
         (byteAt(header, 0) == 'M' && byteAt(header, 1) == 'M' && byteAt(header, 2) == 0x00 && byteAt(header, 3) == 0x2A)))
    {
        return ImageFormat::Tiff;
    }

    // BMP: "BM"
    if(byteAt(header, 0) == 'B' && byteAt(header, 1) == 'M')
    {
        return ImageFormat::Bmp;
    }

    return ImageFormat::Unknown;
}

} // namespace jh::MagicSniffer
