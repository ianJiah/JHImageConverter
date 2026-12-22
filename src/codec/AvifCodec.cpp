#include "codec/AvifCodec.hpp"

#include <avif/avif.h>

#include <algorithm>
#include <cstring>
#include <memory>

namespace jh
{

namespace
{

// avifDecoder RAII 销毁器
struct AvifDecoderDeleter
{
    void operator()(avifDecoder* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            avifDecoderDestroy(ptr);
        }
    }
};

// avifEncoder RAII 销毁器
struct AvifEncoderDeleter
{
    void operator()(avifEncoder* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            avifEncoderDestroy(ptr);
        }
    }
};

// avifImage RAII 销毁器
struct AvifImageDeleter
{
    void operator()(avifImage* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            avifImageDestroy(ptr);
        }
    }
};

// 将色度抽样枚举映射为 libavif 像素格式
avifPixelFormat toAvifPixelFormat(ChromaSubsampling chroma, bool lossless) noexcept
{
    if(lossless)
    {
        return AVIF_PIXEL_FORMAT_YUV444;
    }

    switch(chroma)
    {
    case ChromaSubsampling::YUV422:
        return AVIF_PIXEL_FORMAT_YUV422;
    case ChromaSubsampling::YUV444:
        return AVIF_PIXEL_FORMAT_YUV444;
    case ChromaSubsampling::YUV420:
    default:
        return AVIF_PIXEL_FORMAT_YUV420;
    }
}

// 规范化输出位深（8 / 10 / 12）
uint32_t normalizeAvifDepth(int requestedDepth) noexcept
{
    if(requestedDepth == 12)
    {
        return 12;
    }
    if(requestedDepth == 10)
    {
        return 10;
    }
    return 8;
}

} // namespace

// 解码 AVIF 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> AvifCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("AVIF 输入数据为空。"))
        );
    }

    std::unique_ptr<avifDecoder, AvifDecoderDeleter> decoder(avifDecoderCreate());
    if(!decoder)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法创建 AVIF 解码器。"))
        );
    }

    decoder->maxThreads = 2;

    avifResult res = avifDecoderSetIOMemory(
        decoder.get(),
        reinterpret_cast<const uint8_t*>(encodedBytes.data()),
        encodedBytes.size()
    );
    if(res != AVIF_RESULT_OK)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("绑定 AVIF 内存输入失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    res = avifDecoderParse(decoder.get());
    if(res != AVIF_RESULT_OK)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("解析 AVIF 容器失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    res = avifDecoderNextImage(decoder.get());
    if(res != AVIF_RESULT_OK)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("解码 AVIF 图像帧失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    const avifImage* img = decoder->image;
    const bool hasAlpha = (decoder->alphaPresent == AVIF_TRUE) || (img->alphaPlane != nullptr);
    const int bitDepth = img->depth > 8 ? 16 : 8;
    const PixelFormat dstFormat = hasAlpha
        ? (bitDepth == 16 ? PixelFormat::Rgba16 : PixelFormat::Rgba8)
        : (bitDepth == 16 ? PixelFormat::Rgb16 : PixelFormat::Rgb8);

    auto bufferResult = ImageBuffer::allocate(
        static_cast<int>(img->width),
        static_cast<int>(img->height),
        dstFormat,
        bitDepth
    );
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());

    avifRGBImage rgb{};
    avifRGBImageSetDefaults(&rgb, img);
    rgb.depth = static_cast<uint32_t>(bitDepth);
    rgb.format = hasAlpha ? AVIF_RGB_FORMAT_RGBA : AVIF_RGB_FORMAT_RGB;
    rgb.pixels = reinterpret_cast<uint8_t*>(buffer.mutableBytes().data());
    rgb.rowBytes = static_cast<uint32_t>(buffer.stride());
    rgb.maxThreads = 2;

    res = avifImageYUVToRGB(img, &rgb);
    if(res != AVIF_RESULT_OK)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("AVIF YUV 转 RGB 失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    // 保留内嵌 ICC 色彩配置文件
    if(img->icc.data != nullptr && img->icc.size > 0)
    {
        auto& icc = buffer.metadata().iccProfile;
        icc.resize(img->icc.size);
        std::memcpy(icc.data(), img->icc.data, img->icc.size);
    }

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 按当前配置编码 ImageBuffer 为 AVIF 字节流
Result<QByteArray> AvifCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    const int width = buffer.width();
    const int height = buffer.height();
    const uint32_t outDepth = normalizeAvifDepth(config.bitDepth);
    const avifPixelFormat yuvFormat = toAvifPixelFormat(config.chroma, config.lossless);

    std::unique_ptr<avifImage, AvifImageDeleter> avifImg(
        avifImageCreate(static_cast<uint32_t>(width), static_cast<uint32_t>(height), outDepth, yuvFormat)
    );
    if(!avifImg)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法分配 AVIF 图像结构。"))
        );
    }

    // 设置色彩矩阵与范围
    avifImg->colorPrimaries = AVIF_COLOR_PRIMARIES_BT709;
    avifImg->transferCharacteristics = AVIF_TRANSFER_CHARACTERISTICS_SRGB;
    avifImg->matrixCoefficients = config.lossless
        ? AVIF_MATRIX_COEFFICIENTS_IDENTITY
        : AVIF_MATRIX_COEFFICIENTS_BT601;
    avifImg->yuvRange = AVIF_RANGE_FULL;

    // 按需写入 ICC 配置文件
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        const avifResult iccRes = avifImageSetProfileICC(
            avifImg.get(),
            reinterpret_cast<const uint8_t*>(icc.data()),
            icc.size()
        );
        if(iccRes != AVIF_RESULT_OK)
        {
            return Result<QByteArray>::err(
                Error::make(ErrorCode::EncodeFailed, QStringLiteral("写入 AVIF ICC 配置失败：%1")
                    .arg(QString::fromUtf8(avifResultToString(iccRes))))
            );
        }
    }

    avifRGBImage rgb{};
    avifRGBImageSetDefaults(&rgb, avifImg.get());

    // 灰度输入展开为临时紧凑 RGB8 缓冲供 libavif 转换
    std::vector<uint8_t> expandedRgb;
    switch(buffer.pixelFormat())
    {
    case PixelFormat::Rgb8:
        rgb.depth = 8;
        rgb.format = AVIF_RGB_FORMAT_RGB;
        rgb.pixels = const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(buffer.bytes().data()));
        rgb.rowBytes = static_cast<uint32_t>(buffer.stride());
        break;
    case PixelFormat::Rgba8:
        rgb.depth = 8;
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.pixels = const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(buffer.bytes().data()));
        rgb.rowBytes = static_cast<uint32_t>(buffer.stride());
        break;
    case PixelFormat::Rgb16:
        rgb.depth = 16;
        rgb.format = AVIF_RGB_FORMAT_RGB;
        rgb.pixels = const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(buffer.bytes().data()));
        rgb.rowBytes = static_cast<uint32_t>(buffer.stride());
        break;
    case PixelFormat::Rgba16:
        rgb.depth = 16;
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.pixels = const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(buffer.bytes().data()));
        rgb.rowBytes = static_cast<uint32_t>(buffer.stride());
        break;
    case PixelFormat::Gray8:
        expandedRgb.resize(static_cast<std::size_t>(width) * height * 3);
        for(int y = 0; y < height; ++y)
        {
            const auto srcSpan = buffer.row(y);
            const uint8_t* srcRow = reinterpret_cast<const uint8_t*>(srcSpan.data());
            uint8_t* dstRow = expandedRgb.data() + static_cast<std::size_t>(y) * width * 3;
            for(int x = 0; x < width; ++x)
            {
                dstRow[x * 3 + 0] = srcRow[x];
                dstRow[x * 3 + 1] = srcRow[x];
                dstRow[x * 3 + 2] = srcRow[x];
            }
        }
        rgb.depth = 8;
        rgb.format = AVIF_RGB_FORMAT_RGB;
        rgb.pixels = expandedRgb.data();
        rgb.rowBytes = static_cast<uint32_t>(width * 3);
        break;
    default:
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("AVIF 编码器暂不支持当前像素格式。"))
        );
    }

    avifResult res = avifImageRGBToYUV(avifImg.get(), &rgb);
    if(res != AVIF_RESULT_OK)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("AVIF RGB 转 YUV 失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    std::unique_ptr<avifEncoder, AvifEncoderDeleter> encoder(avifEncoderCreate());
    if(!encoder)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法创建 AVIF 编码器。"))
        );
    }

    encoder->codecChoice = AVIF_CODEC_CHOICE_AUTO;
    encoder->maxThreads = 2;
    encoder->autoTiling = AVIF_TRUE;
    // 将 UI 速度档位（0 最慢 ~ 9 最快）映射至 libavif speed（0 ~ 10）
    encoder->speed = std::clamp((config.encoderSpeed * 10) / 9, AVIF_SPEED_SLOWEST, AVIF_SPEED_FASTEST);

    if(config.lossless)
    {
        encoder->quality = AVIF_QUALITY_LOSSLESS;
        encoder->qualityAlpha = AVIF_QUALITY_LOSSLESS;
    }
    else
    {
        encoder->quality = std::clamp(config.quality, AVIF_QUALITY_WORST, AVIF_QUALITY_BEST);
        encoder->qualityAlpha = std::clamp(config.alphaQuality, AVIF_QUALITY_WORST, AVIF_QUALITY_BEST);
    }

    avifRWData rawOutput = AVIF_DATA_EMPTY;
    res = avifEncoderWrite(encoder.get(), avifImg.get(), &rawOutput);
    if(res != AVIF_RESULT_OK)
    {
        avifRWDataFree(&rawOutput);
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("AVIF 编码失败：%1")
                .arg(QString::fromUtf8(avifResultToString(res))))
        );
    }

    QByteArray output(reinterpret_cast<const char*>(rawOutput.data), static_cast<qsizetype>(rawOutput.size));
    avifRWDataFree(&rawOutput);
    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
