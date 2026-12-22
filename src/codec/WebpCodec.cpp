#include "codec/WebpCodec.hpp"

#include <webp/decode.h>
#include <webp/encode.h>

#ifdef JH_ENABLE_WEBPMUX
#include <webp/demux.h>
#include <webp/mux.h>
#endif

#include <algorithm>
#include <cstring>
#include <vector>

namespace jh
{

// 解码 WebP 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> WebpCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("WebP 输入数据为空。"))
        );
    }

    const uint8_t* srcPtr = reinterpret_cast<const uint8_t*>(encodedBytes.data());
    WebPBitstreamFeatures features{};
    if(WebPGetFeatures(srcPtr, encodedBytes.size(), &features) != VP8_STATUS_OK)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无法解析 WebP 文件头。"))
        );
    }

    const bool hasAlpha = (features.has_alpha != 0);
    const PixelFormat dstFormat = hasAlpha ? PixelFormat::Rgba8 : PixelFormat::Rgb8;

    auto bufferResult = ImageBuffer::allocate(features.width, features.height, dstFormat, 8);
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());
    uint8_t* dstPtr = reinterpret_cast<uint8_t*>(buffer.mutableBytes().data());

    uint8_t* decoded = nullptr;
    if(hasAlpha)
    {
        decoded = WebPDecodeRGBAInto(
            srcPtr,
            encodedBytes.size(),
            dstPtr,
            buffer.byteSize(),
            static_cast<int>(buffer.stride())
        );
    }
    else
    {
        decoded = WebPDecodeRGBInto(
            srcPtr,
            encodedBytes.size(),
            dstPtr,
            buffer.byteSize(),
            static_cast<int>(buffer.stride())
        );
    }

    if(decoded == nullptr)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("WebP 像素解码失败。"))
        );
    }

#ifdef JH_ENABLE_WEBPMUX
    // 提取 WebP 内嵌 ICC 色彩配置文件（ICCP chunk）
    WebPData rawData{srcPtr, encodedBytes.size()};
    if(WebPDemuxer* demux = WebPDemux(&rawData))
    {
        WebPChunkIterator chunkIter{};
        if(WebPDemuxGetChunk(demux, "ICCP", 1, &chunkIter))
        {
            if(chunkIter.chunk.bytes != nullptr && chunkIter.chunk.size > 0)
            {
                buffer.metadata().iccProfile.resize(chunkIter.chunk.size);
                std::memcpy(
                    buffer.metadata().iccProfile.data(),
                    chunkIter.chunk.bytes,
                    chunkIter.chunk.size
                );
            }
            WebPDemuxReleaseChunkIterator(&chunkIter);
        }
        WebPDemuxDelete(demux);
    }
#endif

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 按质量、无损、速度档位与 Alpha 质量编码 ImageBuffer 为 WebP 字节流
Result<QByteArray> WebpCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    // WebP 规范单边最大尺寸为 16383 像素
    if(buffer.width() > WEBP_MAX_DIMENSION || buffer.height() > WEBP_MAX_DIMENSION)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("图像尺寸超过 WebP 单边上限（16383 px）。"))
        );
    }

    WebPConfig webpConfig;
    if(!WebPConfigInit(&webpConfig))
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法初始化 WebP 编码配置。"))
        );
    }

    webpConfig.lossless = config.lossless ? 1 : 0;
    webpConfig.quality = static_cast<float>(std::clamp(config.quality, 1, 100));
    webpConfig.alpha_quality = std::clamp(config.alphaQuality, 1, 100);
    // 将 UI 速度档位（0 最慢 ~ 9 最快）映射为 libwebp method（6 最慢压缩最好 ~ 0 最快）
    webpConfig.method = std::clamp(6 - (config.encoderSpeed * 6) / 9, 0, 6);

    if(!WebPValidateConfig(&webpConfig))
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("WebP 编码参数校验失败。"))
        );
    }

    WebPPicture picture;
    if(!WebPPictureInit(&picture))
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法初始化 WebP 图像容器。"))
        );
    }

    picture.width = buffer.width();
    picture.height = buffer.height();
    picture.use_argb = config.lossless ? 1 : 0;

    int importOk = 0;
    const uint8_t* srcPtr = reinterpret_cast<const uint8_t*>(buffer.bytes().data());
    const int stride = static_cast<int>(buffer.stride());

    switch(buffer.pixelFormat())
    {
    case PixelFormat::Rgb8:
        importOk = WebPPictureImportRGB(&picture, srcPtr, stride);
        break;
    case PixelFormat::Rgba8:
        importOk = WebPPictureImportRGBA(&picture, srcPtr, stride);
        break;
    case PixelFormat::Gray8:
        {
            // 将灰度数据展开为紧凑 RGB 后导入 libwebp
            std::vector<uint8_t> rgb(static_cast<std::size_t>(buffer.width()) * buffer.height() * 3);
            for(int y = 0; y < buffer.height(); ++y)
            {
                const auto srcSpan = buffer.row(y);
                const uint8_t* srcRow = reinterpret_cast<const uint8_t*>(srcSpan.data());
                uint8_t* dstRow = rgb.data() + static_cast<std::size_t>(y) * buffer.width() * 3;
                for(int x = 0; x < buffer.width(); ++x)
                {
                    dstRow[x * 3 + 0] = srcRow[x];
                    dstRow[x * 3 + 1] = srcRow[x];
                    dstRow[x * 3 + 2] = srcRow[x];
                }
            }
            importOk = WebPPictureImportRGB(&picture, rgb.data(), buffer.width() * 3);
            break;
        }
    default:
        WebPPictureFree(&picture);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("WebP 编码器当前仅支持 8-bit Gray/RGB/RGBA 输入。"))
        );
    }

    if(!importOk)
    {
        WebPPictureFree(&picture);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("导入像素数据至 libwebp 失败。"))
        );
    }

    WebPMemoryWriter writer;
    WebPMemoryWriterInit(&writer);
    picture.writer = WebPMemoryWrite;
    picture.custom_ptr = &writer;

    const int encodeOk = WebPEncode(&webpConfig, &picture);
    WebPPictureFree(&picture);

    if(!encodeOk)
    {
        WebPMemoryWriterClear(&writer);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("WebP 编码失败（错误码：%1）。")
                .arg(static_cast<int>(picture.error_code)))
        );
    }

    QByteArray output(reinterpret_cast<const char*>(writer.mem), static_cast<qsizetype>(writer.size));
    WebPMemoryWriterClear(&writer);

#ifdef JH_ENABLE_WEBPMUX
    // 若勾选保留 ICC 且图像携带 ICC 数据，则通过 libwebpmux 写入 ICCP chunk
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        WebPData bitstream{
            reinterpret_cast<const uint8_t*>(output.constData()),
            static_cast<std::size_t>(output.size())
        };
        if(WebPMux* mux = WebPMuxCreate(&bitstream, 1))
        {
            WebPData iccData{
                reinterpret_cast<const uint8_t*>(icc.data()),
                icc.size()
            };
            WebPData assembled{};
            WebPDataInit(&assembled);
            if(WebPMuxSetChunk(mux, "ICCP", &iccData, 1) == WEBP_MUX_OK &&
               WebPMuxAssemble(mux, &assembled) == WEBP_MUX_OK &&
               assembled.bytes != nullptr && assembled.size > 0)
            {
                output = QByteArray(
                    reinterpret_cast<const char*>(assembled.bytes),
                    static_cast<qsizetype>(assembled.size)
                );
            }
            WebPDataClear(&assembled);
            WebPMuxDelete(mux);
        }
    }
#endif

    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
