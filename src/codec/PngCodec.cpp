#include "codec/PngCodec.hpp"

#include <png.h>

#include <algorithm>
#include <csetjmp>
#include <cstring>
#include <vector>

namespace jh
{

namespace
{

// 内存读取游标
struct MemoryReadCursor
{
    const std::byte* data = nullptr;
    std::size_t size = 0;
    std::size_t offset = 0;
};

// libpng 自定义内存读取回调
void pngReadFromMemory(png_structp pngPtr, png_bytep outBytes, png_size_t byteCount)
{
    auto* cursor = static_cast<MemoryReadCursor*>(png_get_io_ptr(pngPtr));
    if(cursor == nullptr || cursor->offset + byteCount > cursor->size)
    {
        png_error(pngPtr, "PNG 输入流提前结束");
        return;
    }

    std::memcpy(outBytes, cursor->data + cursor->offset, byteCount);
    cursor->offset += byteCount;
}

// libpng 自定义内存写入回调
void pngWriteToMemory(png_structp pngPtr, png_bytep data, png_size_t length)
{
    auto* output = static_cast<QByteArray*>(png_get_io_ptr(pngPtr));
    output->append(reinterpret_cast<const char*>(data), static_cast<qsizetype>(length));
}

// libpng 刷盘回调（内存写入无需操作）
void pngFlushNoop(png_structp /*pngPtr*/)
{
}

// 静默错误回调：将错误交由 setjmp 处理，避免库直接打印到 stderr
void pngSilentError(png_structp pngPtr, png_const_charp message)
{
    if(auto* errMsg = static_cast<QString*>(png_get_error_ptr(pngPtr)))
    {
        *errMsg = QString::fromUtf8(message);
    }
    png_longjmp(pngPtr, 1);
}

// 静默警告回调
void pngSilentWarning(png_structp /*pngPtr*/, png_const_charp /*message*/)
{
}

} // namespace

// 解码 PNG 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> PngCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.size() < 8 || png_sig_cmp(reinterpret_cast<png_const_bytep>(encodedBytes.data()), 0, 8) != 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无效的 PNG 文件签名。"))
        );
    }

    QString lastError;
    png_structp pngPtr = png_create_read_struct(PNG_LIBPNG_VER_STRING, &lastError, pngSilentError, pngSilentWarning);
    if(pngPtr == nullptr)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无法初始化 libpng 解码器。"))
        );
    }

    png_infop infoPtr = png_create_info_struct(pngPtr);
    if(infoPtr == nullptr)
    {
        png_destroy_read_struct(&pngPtr, nullptr, nullptr);
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无法创建 libpng 信息结构。"))
        );
    }

    std::vector<png_bytep> rowPointers;
    ImageBuffer buffer;

    if(setjmp(png_jmpbuf(pngPtr)))
    {
        png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("PNG 解码失败：%1")
                .arg(lastError.isEmpty() ? QStringLiteral("数据已损坏") : lastError))
        );
    }

    MemoryReadCursor cursor{encodedBytes.data(), encodedBytes.size(), 0};
    png_set_read_fn(pngPtr, &cursor, pngReadFromMemory);
    png_read_info(pngPtr, infoPtr);

    const png_uint_32 width = png_get_image_width(pngPtr, infoPtr);
    const png_uint_32 height = png_get_image_height(pngPtr, infoPtr);
    const png_byte colorType = png_get_color_type(pngPtr, infoPtr);
    const png_byte bitDepth = png_get_bit_depth(pngPtr, infoPtr);

    // 统一归一化到 8-bit 标准排布（Gray8 / Rgb8 / Rgba8）
    if(bitDepth == 16)
    {
        png_set_strip_16(pngPtr);
    }
    if(colorType == PNG_COLOR_TYPE_PALETTE)
    {
        png_set_palette_to_rgb(pngPtr);
    }
    if(colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8)
    {
        png_set_expand_gray_1_2_4_to_8(pngPtr);
    }
    if(png_get_valid(pngPtr, infoPtr, PNG_INFO_tRNS))
    {
        png_set_tRNS_to_alpha(pngPtr);
    }
    if(colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
    {
        png_set_gray_to_rgb(pngPtr);
    }

    png_read_update_info(pngPtr, infoPtr);

    const int channels = png_get_channels(pngPtr, infoPtr);
    PixelFormat dstFormat = PixelFormat::Rgb8;
    if(channels == 1)
    {
        dstFormat = PixelFormat::Gray8;
    }
    else if(channels == 4)
    {
        dstFormat = PixelFormat::Rgba8;
    }

    auto allocRes = ImageBuffer::allocate(static_cast<int>(width), static_cast<int>(height), dstFormat, 8);
    if(!allocRes)
    {
        png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
        return Result<ImageBuffer>::err(allocRes.error());
    }

    buffer = std::move(allocRes.value());
    rowPointers.resize(height);
    for(png_uint_32 y = 0; y < height; ++y)
    {
        rowPointers[y] = reinterpret_cast<png_bytep>(buffer.mutableRow(static_cast<int>(y)).data());
    }

    png_read_image(pngPtr, rowPointers.data());
    png_read_end(pngPtr, infoPtr);

    // 提取 iCCP 配置文件（若有）
    png_charp iccName = nullptr;
    int compressionType = 0;
    png_bytep iccProfile = nullptr;
    png_uint_32 iccLen = 0;
    if(png_get_iCCP(pngPtr, infoPtr, &iccName, &compressionType, &iccProfile, &iccLen) == PNG_INFO_iCCP &&
       iccProfile != nullptr && iccLen > 0)
    {
        buffer.metadata().iccProfile.resize(iccLen);
        std::memcpy(buffer.metadata().iccProfile.data(), iccProfile, iccLen);
    }

    png_destroy_read_struct(&pngPtr, &infoPtr, nullptr);
    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 编码 ImageBuffer 为 PNG 字节流
Result<QByteArray> PngCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    int colorType = PNG_COLOR_TYPE_RGB;
    switch(buffer.pixelFormat())
    {
    case PixelFormat::Gray8:
        colorType = PNG_COLOR_TYPE_GRAY;
        break;
    case PixelFormat::Rgb8:
        colorType = PNG_COLOR_TYPE_RGB;
        break;
    case PixelFormat::Rgba8:
        colorType = PNG_COLOR_TYPE_RGB_ALPHA;
        break;
    default:
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("PNG 编码器当前仅支持 8-bit Gray/RGB/RGBA 输入。"))
        );
    }

    QString lastError;
    png_structp pngPtr = png_create_write_struct(PNG_LIBPNG_VER_STRING, &lastError, pngSilentError, pngSilentWarning);
    if(pngPtr == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法初始化 libpng 编码器。"))
        );
    }

    png_infop infoPtr = png_create_info_struct(pngPtr);
    if(infoPtr == nullptr)
    {
        png_destroy_write_struct(&pngPtr, nullptr);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法创建 libpng 信息结构。"))
        );
    }

    QByteArray output;
    if(setjmp(png_jmpbuf(pngPtr)))
    {
        png_destroy_write_struct(&pngPtr, &infoPtr);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("PNG 编码失败：%1")
                .arg(lastError.isEmpty() ? QStringLiteral("内部错误") : lastError))
        );
    }

    png_set_write_fn(pngPtr, &output, pngWriteToMemory, pngFlushNoop);

    // 将 UI 的编码速度档位（0 最慢最省体积 ~ 9 最快）映射为 zlib 压缩级别（9~0）
    const int zlibLevel = std::clamp(9 - config.encoderSpeed, 0, 9);
    png_set_compression_level(pngPtr, zlibLevel);

    png_set_IHDR(
        pngPtr,
        infoPtr,
        static_cast<png_uint_32>(buffer.width()),
        static_cast<png_uint_32>(buffer.height()),
        8,
        colorType,
        PNG_INTERLACE_NONE,
        PNG_COMPRESSION_TYPE_DEFAULT,
        PNG_FILTER_TYPE_DEFAULT
    );

    // 透传 ICC 配置文件
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        png_set_iCCP(
            pngPtr,
            infoPtr,
            "ICC Profile",
            PNG_COMPRESSION_TYPE_BASE,
            reinterpret_cast<png_const_bytep>(icc.data()),
            static_cast<png_uint_32>(icc.size())
        );
    }

    png_write_info(pngPtr, infoPtr);

    std::vector<png_const_bytep> rowPointers(static_cast<std::size_t>(buffer.height()));
    for(int y = 0; y < buffer.height(); ++y)
    {
        rowPointers[static_cast<std::size_t>(y)] =
            reinterpret_cast<png_const_bytep>(buffer.row(y).data());
    }

    png_write_image(pngPtr, const_cast<png_bytepp>(rowPointers.data()));
    png_write_end(pngPtr, infoPtr);

    png_destroy_write_struct(&pngPtr, &infoPtr);
    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
