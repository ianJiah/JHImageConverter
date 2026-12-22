#include "codec/HeicCodec.hpp"

#include <libheif/heif.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace jh
{

namespace
{

// 全局一次性初始化 libheif 运行时（全静态内置 libde265 与 x265）
void ensureHeifInitialized()
{
    static std::once_flag initFlag;
    std::call_once(initFlag, []()
    {
        heif_init(nullptr);
    });
}

// heif_context RAII 销毁器
struct HeifContextDeleter
{
    void operator()(heif_context* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            heif_context_free(ptr);
        }
    }
};

// heif_image_handle RAII 销毁器
struct HeifHandleDeleter
{
    void operator()(heif_image_handle* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            heif_image_handle_release(ptr);
        }
    }
};

// heif_image RAII 销毁器
struct HeifImageDeleter
{
    void operator()(heif_image* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            heif_image_release(ptr);
        }
    }
};

// heif_encoder RAII 销毁器
struct HeifEncoderDeleter
{
    void operator()(heif_encoder* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            heif_encoder_release(ptr);
        }
    }
};

// libheif 内存写入回调：将编码结果追加至 QByteArray
heif_error writeToByteArray(
    heif_context* /*ctx*/,
    const void* data,
    size_t size,
    void* userdata)
{
    QByteArray* output = static_cast<QByteArray*>(userdata);
    if(output != nullptr && data != nullptr && size > 0)
    {
        output->append(static_cast<const char*>(data), static_cast<qsizetype>(size));
    }

    return heif_error{heif_error_Ok, heif_suberror_Unspecified, ""};
}

} // namespace

// 解码 HEIC 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> HeicCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("HEIC 输入数据为空。"))
        );
    }

    ensureHeifInitialized();

    std::unique_ptr<heif_context, HeifContextDeleter> ctx(heif_context_alloc());
    if(!ctx)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法创建 libheif 上下文。"))
        );
    }

    heif_error err = heif_context_read_from_memory_without_copy(
        ctx.get(),
        encodedBytes.data(),
        encodedBytes.size(),
        nullptr
    );
    if(err.code != heif_error_Ok)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("读取 HEIC 容器失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }

    heif_image_handle* rawHandle = nullptr;
    err = heif_context_get_primary_image_handle(ctx.get(), &rawHandle);
    if(err.code != heif_error_Ok || rawHandle == nullptr)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("获取 HEIC 主图像句柄失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }
    std::unique_ptr<heif_image_handle, HeifHandleDeleter> handle(rawHandle);

    const bool hasAlpha = (heif_image_handle_has_alpha_channel(handle.get()) != 0);
    const heif_chroma targetChroma = hasAlpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB;

    heif_image* rawImage = nullptr;
    err = heif_decode_image(handle.get(), &rawImage, heif_colorspace_RGB, targetChroma, nullptr);
    if(err.code != heif_error_Ok || rawImage == nullptr)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("解码 HEIC 图像失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }
    std::unique_ptr<heif_image, HeifImageDeleter> image(rawImage);

    const int width = heif_image_get_width(image.get(), heif_channel_interleaved);
    const int height = heif_image_get_height(image.get(), heif_channel_interleaved);
    int srcStride = 0;
    const uint8_t* srcData = heif_image_get_plane_readonly(image.get(), heif_channel_interleaved, &srcStride);
    if(srcData == nullptr || width <= 0 || height <= 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("读取 HEIC 交错像素平面失败。"))
        );
    }

    const PixelFormat dstFormat = hasAlpha ? PixelFormat::Rgba8 : PixelFormat::Rgb8;
    const std::size_t rowBytes = static_cast<std::size_t>(width) * (hasAlpha ? 4ULL : 3ULL);
    auto bufferResult = ImageBuffer::allocate(width, height, dstFormat, 8);
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());
    for(int y = 0; y < height; ++y)
    {
        auto dstRow = buffer.mutableRow(y);
        std::memcpy(dstRow.data(), srcData + static_cast<std::size_t>(y) * srcStride, rowBytes);
    }

    // 读取内嵌 ICC 色彩配置文件
    const size_t iccSize = heif_image_handle_get_raw_color_profile_size(handle.get());
    if(iccSize > 0)
    {
        auto& icc = buffer.metadata().iccProfile;
        icc.resize(iccSize);
        heif_image_handle_get_raw_color_profile(handle.get(), icc.data());
    }

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 按当前配置编码 ImageBuffer 为 HEIC 字节流
Result<QByteArray> HeicCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    ensureHeifInitialized();

    const int width = buffer.width();
    const int height = buffer.height();
    const bool hasAlpha = (buffer.pixelFormat() == PixelFormat::Rgba8);

    if(buffer.pixelFormat() != PixelFormat::Rgb8 &&
       buffer.pixelFormat() != PixelFormat::Rgba8 &&
       buffer.pixelFormat() != PixelFormat::Gray8)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("HEIC 编码器当前仅支持 8-bit Gray/RGB/RGBA 输入。"))
        );
    }

    heif_image* rawImage = nullptr;
    heif_error err = heif_image_create(
        width,
        height,
        heif_colorspace_RGB,
        hasAlpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB,
        &rawImage
    );
    if(err.code != heif_error_Ok || rawImage == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("创建 libheif 图像容器失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }
    std::unique_ptr<heif_image, HeifImageDeleter> heifImg(rawImage);

    err = heif_image_add_plane(heifImg.get(), heif_channel_interleaved, width, height, 8);
    if(err.code != heif_error_Ok)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("分配 libheif 像素平面失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }

    int dstStride = 0;
    uint8_t* dstData = heif_image_get_plane(heifImg.get(), heif_channel_interleaved, &dstStride);
    if(dstData == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("获取 libheif 像素平面指针失败。"))
        );
    }

    for(int y = 0; y < height; ++y)
    {
        const auto srcSpan = buffer.row(y);
        const uint8_t* srcRow = reinterpret_cast<const uint8_t*>(srcSpan.data());
        uint8_t* dstRow = dstData + static_cast<std::size_t>(y) * dstStride;

        if(buffer.pixelFormat() == PixelFormat::Gray8)
        {
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 3 + 0] = srcRow[x];
                dstRow[x * 3 + 1] = srcRow[x];
                dstRow[x * 3 + 2] = srcRow[x];
            }
        }
        else
        {
            const std::size_t rowBytes = static_cast<std::size_t>(width) * (hasAlpha ? 4ULL : 3ULL);
            std::memcpy(dstRow, srcRow, rowBytes);
        }
    }

    // 按需透传 ICC 色彩配置
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        heif_image_set_raw_color_profile(heifImg.get(), "prof", icc.data(), icc.size());
    }

    std::unique_ptr<heif_context, HeifContextDeleter> ctx(heif_context_alloc());
    if(!ctx)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("创建 libheif 上下文失败。"))
        );
    }

    heif_encoder* rawEncoder = nullptr;
    err = heif_context_get_encoder_for_format(ctx.get(), heif_compression_HEVC, &rawEncoder);
    if(err.code != heif_error_Ok || rawEncoder == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法获取 HEIC(x265) 编码器：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }
    std::unique_ptr<heif_encoder, HeifEncoderDeleter> encoder(rawEncoder);

    if(config.lossless)
    {
        heif_encoder_set_lossless(encoder.get(), 1);
    }
    else
    {
        heif_encoder_set_lossless(encoder.get(), 0);
        heif_encoder_set_lossy_quality(encoder.get(), std::clamp(config.quality, 1, 100));
    }

    // 将 UI 速度档位（0 最慢 ~ 9 最快）映射至 x265 preset
    const char* preset = "medium";
    if(config.encoderSpeed <= 1) preset = "slow";
    else if(config.encoderSpeed <= 4) preset = "medium";
    else if(config.encoderSpeed <= 6) preset = "fast";
    else if(config.encoderSpeed <= 8) preset = "veryfast";
    else preset = "ultrafast";
    heif_encoder_set_parameter_string(encoder.get(), "preset", preset);

    // 传递色度抽样配置
    const char* chromaStr = "420";
    if(config.lossless || config.chroma == ChromaSubsampling::YUV444)
    {
        chromaStr = "444";
    }
    else if(config.chroma == ChromaSubsampling::YUV422)
    {
        chromaStr = "422";
    }
    heif_encoder_set_parameter_string(encoder.get(), "chroma", chromaStr);

    heif_image_handle* encodedHandle = nullptr;
    err = heif_context_encode_image(ctx.get(), heifImg.get(), encoder.get(), nullptr, &encodedHandle);
    if(encodedHandle != nullptr)
    {
        heif_image_handle_release(encodedHandle);
    }
    if(err.code != heif_error_Ok)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("HEIC 编码失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }

    QByteArray output;
    heif_writer writer{};
    writer.writer_api_version = 1;
    writer.write = &writeToByteArray;

    err = heif_context_write(ctx.get(), &writer, &output);
    if(err.code != heif_error_Ok || output.isEmpty())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("序列化 HEIC 输出失败：%1")
                .arg(QString::fromUtf8(err.message)))
        );
    }

    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
