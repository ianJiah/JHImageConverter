#include "codec/TiffCodec.hpp"

#include <tiffio.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace jh
{

namespace
{

// libtiff 内存读流上下文
struct TiffReadContext
{
    const std::byte* data = nullptr;
    toff_t size = 0;
    toff_t offset = 0;
};

// libtiff 内存写流上下文
struct TiffWriteContext
{
    QByteArray* buffer = nullptr;
    toff_t offset = 0;
};

tmsize_t tiffMemRead(thandle_t handle, void* dst, tmsize_t size)
{
    auto* ctx = static_cast<TiffReadContext*>(handle);
    if(ctx->offset >= ctx->size)
    {
        return 0;
    }
    const toff_t available = ctx->size - ctx->offset;
    const toff_t toRead = std::min<toff_t>(available, static_cast<toff_t>(size));
    std::memcpy(dst, ctx->data + ctx->offset, static_cast<std::size_t>(toRead));
    ctx->offset += toRead;
    return static_cast<tmsize_t>(toRead);
}

tmsize_t tiffMemWriteReadNoop(thandle_t /*handle*/, void* /*dst*/, tmsize_t /*size*/)
{
    return 0;
}

tmsize_t tiffMemWrite(thandle_t handle, void* src, tmsize_t size)
{
    auto* ctx = static_cast<TiffWriteContext*>(handle);
    const qsizetype needed = static_cast<qsizetype>(ctx->offset) + static_cast<qsizetype>(size);
    if(needed > ctx->buffer->size())
    {
        ctx->buffer->resize(needed);
    }
    std::memcpy(ctx->buffer->data() + ctx->offset, src, static_cast<std::size_t>(size));
    ctx->offset += static_cast<toff_t>(size);
    return size;
}

tmsize_t tiffReadOnlyWrite(thandle_t /*handle*/, void* /*src*/, tmsize_t /*size*/)
{
    return 0;
}

toff_t tiffReadSeek(thandle_t handle, toff_t offset, int whence)
{
    auto* ctx = static_cast<TiffReadContext*>(handle);
    toff_t next = ctx->offset;
    if(whence == SEEK_SET) next = offset;
    else if(whence == SEEK_CUR) next = ctx->offset + offset;
    else if(whence == SEEK_END) next = ctx->size + offset;
    if(next > ctx->size) return static_cast<toff_t>(-1);
    ctx->offset = next;
    return next;
}

toff_t tiffWriteSeek(thandle_t handle, toff_t offset, int whence)
{
    auto* ctx = static_cast<TiffWriteContext*>(handle);
    const toff_t curSize = static_cast<toff_t>(ctx->buffer->size());
    toff_t next = ctx->offset;
    if(whence == SEEK_SET) next = offset;
    else if(whence == SEEK_CUR) next = ctx->offset + offset;
    else if(whence == SEEK_END) next = curSize + offset;
    ctx->offset = next;
    return next;
}

int tiffCloseNoop(thandle_t /*handle*/)
{
    return 0;
}

toff_t tiffReadSize(thandle_t handle)
{
    return static_cast<TiffReadContext*>(handle)->size;
}

toff_t tiffWriteSize(thandle_t handle)
{
    return static_cast<toff_t>(static_cast<TiffWriteContext*>(handle)->buffer->size());
}

int tiffMapNoop(thandle_t /*handle*/, void** /*base*/, toff_t* /*size*/)
{
    return 0;
}

void tiffUnmapNoop(thandle_t /*handle*/, void* /*base*/, toff_t /*size*/)
{
}

// 静默错误处理器（避免 libtiff 向 stderr 刷屏）
void tiffSilentHandler(const char* /*module*/, const char* /*fmt*/, va_list /*ap*/)
{
}

} // namespace

// 解码 TIFF 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> TiffCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.size() < 8)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("TIFF 输入数据不完整。"))
        );
    }

    TIFFSetErrorHandler(tiffSilentHandler);
    TIFFSetWarningHandler(tiffSilentHandler);

    TiffReadContext ctx{encodedBytes.data(), static_cast<toff_t>(encodedBytes.size()), 0};
    TIFF* tif = TIFFClientOpen(
        "mem",
        "rm",
        &ctx,
        tiffMemRead,
        tiffReadOnlyWrite,
        tiffReadSeek,
        tiffCloseNoop,
        tiffReadSize,
        tiffMapNoop,
        tiffUnmapNoop
    );

    if(tif == nullptr)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无法解析 TIFF 文件结构。"))
        );
    }

    uint32_t width = 0;
    uint32_t height = 0;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &width);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &height);

    if(width == 0 || height == 0)
    {
        TIFFClose(tif);
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("TIFF 图像尺寸非法。"))
        );
    }

    // 统一读取为 RGBA 像素（libtiff 返回的 uint32 像素在内存中为 R,G,B,A 小端字节序）
    std::vector<uint32_t> raster(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    if(!TIFFReadRGBAImageOriented(tif, width, height, raster.data(), ORIENTATION_TOPLEFT, 0))
    {
        TIFFClose(tif);
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("TIFF 像素解码失败。"))
        );
    }

    // 判断源文件是否携带额外 Alpha 通道
    uint16_t samplesPerPixel = 3;
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);
    const bool hasAlpha = (samplesPerPixel >= 4);

    auto allocRes = ImageBuffer::allocate(
        static_cast<int>(width),
        static_cast<int>(height),
        hasAlpha ? PixelFormat::Rgba8 : PixelFormat::Rgb8,
        8
    );
    if(!allocRes)
    {
        TIFFClose(tif);
        return allocRes;
    }

    ImageBuffer buffer = std::move(allocRes.value());
    for(uint32_t y = 0; y < height; ++y)
    {
        const uint32_t* srcRow = raster.data() + static_cast<std::size_t>(y) * width;
        auto dstSpan = buffer.mutableRow(static_cast<int>(y));
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstSpan.data());

        if(hasAlpha)
        {
            for(uint32_t x = 0; x < width; ++x)
            {
                const uint32_t p = srcRow[x];
                dstRow[x * 4 + 0] = static_cast<unsigned char>(TIFFGetR(p));
                dstRow[x * 4 + 1] = static_cast<unsigned char>(TIFFGetG(p));
                dstRow[x * 4 + 2] = static_cast<unsigned char>(TIFFGetB(p));
                dstRow[x * 4 + 3] = static_cast<unsigned char>(TIFFGetA(p));
            }
        }
        else
        {
            for(uint32_t x = 0; x < width; ++x)
            {
                const uint32_t p = srcRow[x];
                dstRow[x * 3 + 0] = static_cast<unsigned char>(TIFFGetR(p));
                dstRow[x * 3 + 1] = static_cast<unsigned char>(TIFFGetG(p));
                dstRow[x * 3 + 2] = static_cast<unsigned char>(TIFFGetB(p));
            }
        }
    }

    // 提取 ICC 配置文件（若有）
    uint32_t iccLen = 0;
    void* iccData = nullptr;
    if(TIFFGetField(tif, TIFFTAG_ICCPROFILE, &iccLen, &iccData) && iccData != nullptr && iccLen > 0)
    {
        buffer.metadata().iccProfile.resize(iccLen);
        std::memcpy(buffer.metadata().iccProfile.data(), iccData, iccLen);
    }

    TIFFClose(tif);
    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 编码 ImageBuffer 为 TIFF 字节流
Result<QByteArray> TiffCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    uint16_t samplesPerPixel = 3;
    uint16_t photometric = PHOTOMETRIC_RGB;
    bool hasAlpha = false;

    switch(buffer.pixelFormat())
    {
    case PixelFormat::Gray8:
        samplesPerPixel = 1;
        photometric = PHOTOMETRIC_MINISBLACK;
        break;
    case PixelFormat::Rgb8:
        samplesPerPixel = 3;
        photometric = PHOTOMETRIC_RGB;
        break;
    case PixelFormat::Rgba8:
        samplesPerPixel = 4;
        photometric = PHOTOMETRIC_RGB;
        hasAlpha = true;
        break;
    default:
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("TIFF 编码器当前仅支持 8-bit Gray/RGB/RGBA 输入。"))
        );
    }

    TIFFSetErrorHandler(tiffSilentHandler);
    TIFFSetWarningHandler(tiffSilentHandler);

    QByteArray output;
    TiffWriteContext ctx{&output, 0};
    TIFF* tif = TIFFClientOpen(
        "mem",
        "wm",
        &ctx,
        tiffMemWriteReadNoop,
        tiffMemWrite,
        tiffWriteSeek,
        tiffCloseNoop,
        tiffWriteSize,
        tiffMapNoop,
        tiffUnmapNoop
    );

    if(tif == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法创建内存 TIFF 编码器。"))
        );
    }

    const uint32_t width = static_cast<uint32_t>(buffer.width());
    const uint32_t height = static_cast<uint32_t>(buffer.height());

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, samplesPerPixel);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 8);
    TIFFSetField(tif, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, photometric);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, width * samplesPerPixel));

    // 默认采用无损 Deflate/ZIP 压缩（通过 zlib-ng 加速）
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);

    if(hasAlpha)
    {
        uint16_t extraSample = EXTRASAMPLE_UNASSALPHA;
        TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, &extraSample);
    }

    // 透传 ICC 配置文件
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        TIFFSetField(tif, TIFFTAG_ICCPROFILE, static_cast<uint32_t>(icc.size()), icc.data());
    }

    for(uint32_t y = 0; y < height; ++y)
    {
        auto rowSpan = buffer.row(static_cast<int>(y));
        if(TIFFWriteScanline(tif, const_cast<std::byte*>(rowSpan.data()), y, 0) < 0)
        {
            TIFFClose(tif);
            return Result<QByteArray>::err(
                Error::make(ErrorCode::EncodeFailed, QStringLiteral("写入 TIFF 扫描行失败。"))
            );
        }
    }

    TIFFClose(tif);
    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
