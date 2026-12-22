#include "codec/BmpCodec.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace jh
{

namespace
{

// 按小端序读取 16 位无符号整数
std::uint16_t readLe16(std::span<const std::byte> data, std::size_t offset) noexcept
{
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(std::to_integer<unsigned char>(data[offset])) |
        (static_cast<std::uint16_t>(std::to_integer<unsigned char>(data[offset + 1])) << 8)
    );
}

// 按小端序读取 32 位无符号整数
std::uint32_t readLe32(std::span<const std::byte> data, std::size_t offset) noexcept
{
    return static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[offset])) |
           (static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[offset + 1])) << 8) |
           (static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[offset + 2])) << 16) |
           (static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[offset + 3])) << 24);
}

// 按小端序读取 32 位有符号整数
std::int32_t readLeS32(std::span<const std::byte> data, std::size_t offset) noexcept
{
    return static_cast<std::int32_t>(readLe32(data, offset));
}

// 按小端序写入 16 位无符号整数
void writeLe16(char* dst, std::uint16_t value) noexcept
{
    dst[0] = static_cast<char>(value & 0xFF);
    dst[1] = static_cast<char>((value >> 8) & 0xFF);
}

// 按小端序写入 32 位无符号整数
void writeLe32(char* dst, std::uint32_t value) noexcept
{
    dst[0] = static_cast<char>(value & 0xFF);
    dst[1] = static_cast<char>((value >> 8) & 0xFF);
    dst[2] = static_cast<char>((value >> 16) & 0xFF);
    dst[3] = static_cast<char>((value >> 24) & 0xFF);
}

} // namespace

// 解码未压缩 24-bit / 32-bit BMP 字节流为 ImageBuffer
Result<ImageBuffer> BmpCodec::decode(std::span<const std::byte> encodedBytes) const
{
    // 检查最小文件头长度（14 字节文件头 + 40 字节 BITMAPINFOHEADER）
    if(encodedBytes.size() < 54)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("BMP 文件头不完整。"))
        );
    }

    if(std::to_integer<unsigned char>(encodedBytes[0]) != 'B' ||
       std::to_integer<unsigned char>(encodedBytes[1]) != 'M')
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无效的 BMP 签名。"))
        );
    }

    const std::uint32_t pixelOffset = readLe32(encodedBytes, 10);
    const std::uint32_t infoHeaderSize = readLe32(encodedBytes, 14);
    if(infoHeaderSize < 40 || encodedBytes.size() < 14 + infoHeaderSize)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("不支持的 BMP 信息头格式。"))
        );
    }

    const std::int32_t width = readLeS32(encodedBytes, 18);
    const std::int32_t rawHeight = readLeS32(encodedBytes, 22);
    const std::uint16_t planes = readLe16(encodedBytes, 26);
    const std::uint16_t bitCount = readLe16(encodedBytes, 28);
    const std::uint32_t compression = readLe32(encodedBytes, 30);

    if(width <= 0 || rawHeight == 0 || rawHeight == std::numeric_limits<std::int32_t>::min())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("BMP 图像尺寸非法。"))
        );
    }

    if(planes != 1 || (bitCount != 24 && bitCount != 32))
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("当前自研 BMP 解码器仅支持 24-bit 与 32-bit 位深。"))
        );
    }

    // BI_RGB = 0；部分 32-bit BMP 使用 BI_BITFIELDS = 3 声明通道掩码
    if(compression != 0 && !(compression == 3 && bitCount == 32))
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("不支持压缩格式 BMP（仅支持未压缩 BI_RGB）。"))
        );
    }

    const bool topDown = rawHeight < 0;
    const int height = topDown ? -rawHeight : rawHeight;
    const std::size_t srcBpp = bitCount / 8;
    const std::size_t srcRowStride = ((static_cast<std::size_t>(width) * srcBpp) + 3) & ~static_cast<std::size_t>(3);
    const std::size_t requiredBytes = static_cast<std::size_t>(pixelOffset) + srcRowStride * static_cast<std::size_t>(height);

    if(encodedBytes.size() < requiredBytes)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("BMP 像素数据长度不足或已损坏。"))
        );
    }

    const PixelFormat dstFormat = (bitCount == 32) ? PixelFormat::Rgba8 : PixelFormat::Rgb8;
    auto bufferResult = ImageBuffer::allocate(width, height, dstFormat, 8);
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());
    const unsigned char* srcBase = reinterpret_cast<const unsigned char*>(encodedBytes.data()) + pixelOffset;

    for(int y = 0; y < height; ++y)
    {
        const int srcY = topDown ? y : (height - 1 - y);
        const unsigned char* srcRow = srcBase + static_cast<std::size_t>(srcY) * srcRowStride;
        auto dstSpan = buffer.mutableRow(y);
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstSpan.data());

        if(bitCount == 24)
        {
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 3 + 0] = srcRow[x * 3 + 2]; // R
                dstRow[x * 3 + 1] = srcRow[x * 3 + 1]; // G
                dstRow[x * 3 + 2] = srcRow[x * 3 + 0]; // B
            }
        }
        else
        {
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 4 + 0] = srcRow[x * 4 + 2]; // R
                dstRow[x * 4 + 1] = srcRow[x * 4 + 1]; // G
                dstRow[x * 4 + 2] = srcRow[x * 4 + 0]; // B
                dstRow[x * 4 + 3] = srcRow[x * 4 + 3]; // A
            }
        }
    }

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 将 ImageBuffer 编码为未压缩 24-bit 或 32-bit BMP 字节流
Result<QByteArray> BmpCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& /*config*/) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    const PixelFormat fmt = buffer.pixelFormat();
    if(fmt != PixelFormat::Rgb8 && fmt != PixelFormat::Rgba8 && fmt != PixelFormat::Gray8)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("BMP 编码器当前仅支持 Gray8 / Rgb8 / Rgba8 输入。"))
        );
    }

    const int width = buffer.width();
    const int height = buffer.height();
    const bool hasAlpha = (fmt == PixelFormat::Rgba8);
    const std::uint16_t bitCount = hasAlpha ? 32 : 24;
    const std::size_t dstBpp = hasAlpha ? 4 : 3;
    const std::size_t dstRowStride = ((static_cast<std::size_t>(width) * dstBpp) + 3) & ~static_cast<std::size_t>(3);
    const std::size_t pixelDataSize = dstRowStride * static_cast<std::size_t>(height);
    constexpr std::size_t kHeaderSize = 54;
    const std::size_t totalSize = kHeaderSize + pixelDataSize;

    if(totalSize > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("BMP 输出体积超过 4GB 格式上限。"))
        );
    }

    QByteArray output(static_cast<qsizetype>(totalSize), Qt::Uninitialized);
    char* outPtr = output.data();
    std::memset(outPtr, 0, kHeaderSize);

    // 写入 BITMAPFILEHEADER（14 字节）
    outPtr[0] = 'B';
    outPtr[1] = 'M';
    writeLe32(outPtr + 2, static_cast<std::uint32_t>(totalSize));
    writeLe32(outPtr + 10, static_cast<std::uint32_t>(kHeaderSize));

    // 写入 BITMAPINFOHEADER（40 字节）
    writeLe32(outPtr + 14, 40);
    writeLe32(outPtr + 18, static_cast<std::uint32_t>(width));
    writeLe32(outPtr + 22, static_cast<std::uint32_t>(height)); // 正数表示自底向上存储，兼容度最高
    writeLe16(outPtr + 26, 1);
    writeLe16(outPtr + 28, bitCount);
    writeLe32(outPtr + 30, 0); // BI_RGB 无压缩
    writeLe32(outPtr + 34, static_cast<std::uint32_t>(pixelDataSize));
    writeLe32(outPtr + 38, 2835); // 默认 72 DPI
    writeLe32(outPtr + 42, 2835);

    char* dstBase = outPtr + kHeaderSize;
    for(int y = 0; y < height; ++y)
    {
        const int dstY = height - 1 - y;
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstBase + static_cast<std::size_t>(dstY) * dstRowStride);
        const auto srcSpan = buffer.row(y);
        const unsigned char* srcRow = reinterpret_cast<const unsigned char*>(srcSpan.data());

        // 清零行尾对齐填充字节
        if(dstRowStride > static_cast<std::size_t>(width) * dstBpp)
        {
            std::memset(dstRow + static_cast<std::size_t>(width) * dstBpp, 0, dstRowStride - static_cast<std::size_t>(width) * dstBpp);
        }

        if(fmt == PixelFormat::Rgba8)
        {
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 4 + 0] = srcRow[x * 4 + 2]; // B
                dstRow[x * 4 + 1] = srcRow[x * 4 + 1]; // G
                dstRow[x * 4 + 2] = srcRow[x * 4 + 0]; // R
                dstRow[x * 4 + 3] = srcRow[x * 4 + 3]; // A
            }
        }
        else if(fmt == PixelFormat::Rgb8)
        {
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 3 + 0] = srcRow[x * 3 + 2]; // B
                dstRow[x * 3 + 1] = srcRow[x * 3 + 1]; // G
                dstRow[x * 3 + 2] = srcRow[x * 3 + 0]; // R
            }
        }
        else
        {
            for(int x = 0; x < width; ++x)
            {
                const unsigned char g = srcRow[x];
                dstRow[x * 3 + 0] = g;
                dstRow[x * 3 + 1] = g;
                dstRow[x * 3 + 2] = g;
            }
        }
    }

    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
