#include "pipeline/SizeFitter.hpp"

#include "pipeline/ImageResizer.hpp"
#include "utils/FormatUtils.hpp"

#include <QDebug>

#include <algorithm>
#include <cmath>

namespace jh
{

namespace
{

// 复制一份像素缓冲（仅在需要为缩小尺寸做 8-bit 降采样时调用）
Result<ImageBuffer> cloneBuffer(const ImageBuffer& source)
{
    auto dstRes = ImageBuffer::allocate(source.width(), source.height(), source.pixelFormat(), source.bitDepth());
    if(!dstRes)
    {
        return dstRes;
    }

    ImageBuffer dst = std::move(dstRes.value());
    const std::size_t rowBytes = std::min(source.stride(), dst.stride());
    for(int y = 0; y < source.height(); ++y)
    {
        const auto srcSpan = source.row(y);
        auto dstSpan = dst.mutableRow(y);
        std::copy_n(srcSpan.data(), rowBytes, dstSpan.data());
    }
    dst.metadata() = source.metadata();
    return Result<ImageBuffer>::ok(std::move(dst));
}

// 统一将当前缓冲转为 8-bit 供 ImageResizer 缩小使用
Result<ImageBuffer> ensure8BitForResize(const ImageBuffer& source)
{
    auto copyRes = cloneBuffer(source);
    if(!copyRes)
    {
        return copyRes;
    }
    return ImageBuffer::to8Bit(std::move(copyRes.value()));
}

// 判断缓冲是否为 8-bit 像素格式
bool is8BitFormat(PixelFormat fmt) noexcept
{
    return fmt == PixelFormat::Gray8 || fmt == PixelFormat::Rgb8 || fmt == PixelFormat::Rgba8;
}

} // namespace

// 判断指定格式是否支持通过调整有损质量参数明显控制体积
bool SizeFitter::isLossyQualityFormat(ImageFormat format) noexcept
{
    switch(format)
    {
    case ImageFormat::Jpeg:
    case ImageFormat::WebP:
    case ImageFormat::Avif:
    case ImageFormat::Heic:
    case ImageFormat::Jxl:
        return true;
    case ImageFormat::Png:
    case ImageFormat::Tiff:
    case ImageFormat::Bmp:
    case ImageFormat::Unknown:
    default:
        return false;
    }
}

// 在内存中反复编码拟合，尽量使输出字节数不超过 maxBytes
Result<SizeFitResult> SizeFitter::fitToSize(
    const ICodec& encoder,
    const ImageBuffer& source,
    const ConversionConfig& baseConfig,
    qint64 maxBytes,
    bool keepPixels,
    std::stop_token stopToken)
{
    if(!source.isValid())
    {
        return Result<SizeFitResult>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待拟合体积的图像缓冲无效。"))
        );
    }

    ConversionConfig workCfg = baseConfig;
    const bool useLossyQuality = !workCfg.lossless && isLossyQualityFormat(encoder.format());

    // 先以原始配置完成首次编码
    auto firstRes = encoder.encode(source, workCfg);
    if(!firstRes)
    {
        return Result<SizeFitResult>::err(firstRes.error());
    }

    SizeFitResult best;
    best.encodedBytes = std::move(firstRes.value());
    best.finalQuality = workCfg.quality;
    best.finalSize = QSize(source.width(), source.height());
    best.metLimit = (maxBytes <= 0 || best.encodedBytes.size() <= maxBytes);
    best.adjusted = false;

    if(best.metLimit)
    {
        return Result<SizeFitResult>::ok(std::move(best));
    }

    // 仅在需要缩小像素时才持有可变缩放缓冲
    ImageBuffer scaledBuffer;
    const ImageBuffer* currentImage = &source;

    const int longEdgeFloor = std::min(kMinFittedLongEdge, std::max(source.width(), source.height()));
    const int minQuality = keepPixels ? kMinKeptPixelsQuality : kMinFittedQuality;
    int lastTooLargeQuality = 101;
    qint64 currentSize = best.encodedBytes.size();

    // 阶段 1 & 2：超上限时先以步长 -10 降质量，触底后按面积比等比缩小像素
    constexpr int kMaxIterations = 24;
    for(int iter = 0; iter < kMaxIterations && currentSize > maxBytes; ++iter)
    {
        if(stopToken.stop_requested())
        {
            break;
        }

        if(useLossyQuality && workCfg.quality > minQuality)
        {
            lastTooLargeQuality = workCfg.quality;
            workCfg.quality = std::max(minQuality, workCfg.quality - 10);
        }
        else if(keepPixels)
        {
            break;
        }
        else
        {
            const int curW = currentImage->width();
            const int curH = currentImage->height();
            const int curLong = std::max(curW, curH);
            if(curLong <= longEdgeFloor)
            {
                break;
            }

            // 文件体积大致与像素数成正比，乘 0.95 留出少许余量避免反复逼近
            const double rawScale = std::sqrt(static_cast<double>(maxBytes) / static_cast<double>(currentSize)) * 0.95;
            const double scale = std::max(std::clamp(rawScale, 0.3, 0.9),
                                          static_cast<double>(longEdgeFloor) / static_cast<double>(curLong));
            const int nextW = std::max(1, static_cast<int>(std::lround(curW * scale)));
            const int nextH = std::max(1, static_cast<int>(std::lround(curH * scale)));
            if(nextW == curW && nextH == curH)
            {
                break;
            }

            ImageBuffer resizeSrc;
            const ImageBuffer* resizeInput = currentImage;
            if(!is8BitFormat(currentImage->pixelFormat()))
            {
                auto converted = ensure8BitForResize(*currentImage);
                if(!converted)
                {
                    break;
                }
                resizeSrc = std::move(converted.value());
                resizeInput = &resizeSrc;
            }

            auto resizedRes = ImageResizer::resizeTo(*resizeInput, nextW, nextH, baseConfig.resampleFilter);
            if(!resizedRes)
            {
                break;
            }
            resizedRes.value().metadata() = currentImage->metadata();
            scaledBuffer = std::move(resizedRes.value());
            currentImage = &scaledBuffer;

            // 像素减少后，原本超上限的质量可能重新变得达标
            lastTooLargeQuality = 101;
        }

        auto encRes = encoder.encode(*currentImage, workCfg);
        if(!encRes)
        {
            break;
        }

        QByteArray candidate = std::move(encRes.value());
        currentSize = candidate.size();
        best.adjusted = true;

        if(currentSize <= maxBytes || currentSize < best.encodedBytes.size())
        {
            best.encodedBytes = std::move(candidate);
            best.finalQuality = workCfg.quality;
            best.finalSize = QSize(currentImage->width(), currentImage->height());
            best.metLimit = (currentSize <= maxBytes);
        }
    }

    // 阶段 3：若已达标且存在已知超限上界，在 (fits, tooLarge) 区间做最多 7 轮二分查找以尽量提高画质
    if(best.metLimit && useLossyQuality && lastTooLargeQuality <= 100 && best.finalQuality < lastTooLargeQuality - 1)
    {
        int fitsQuality = best.finalQuality;
        int overQuality = lastTooLargeQuality;

        for(int step = 0; step < kMaxBinarySearchSteps && (overQuality - fitsQuality) > 1; ++step)
        {
            if(stopToken.stop_requested())
            {
                break;
            }

            const int midQuality = (fitsQuality + overQuality) / 2;
            workCfg.quality = midQuality;
            auto encRes = encoder.encode(*currentImage, workCfg);
            if(!encRes)
            {
                break;
            }

            QByteArray candidate = std::move(encRes.value());
            if(candidate.size() > maxBytes)
            {
                overQuality = midQuality;
            }
            else
            {
                fitsQuality = midQuality;
                best.encodedBytes = std::move(candidate);
                best.finalQuality = midQuality;
                best.finalSize = QSize(currentImage->width(), currentImage->height());
            }
        }
    }

    qDebug() << "目标体积拟合完成：" << FormatUtils::formatDisplayName(encoder.format())
             << "上限：" << maxBytes << "B，最终：" << best.encodedBytes.size() << "B"
             << "质量：" << best.finalQuality
             << "尺寸：" << best.finalSize.width() << "×" << best.finalSize.height()
             << (best.metLimit ? "（已达标）" : "（未达标，保留最小结果）");

    return Result<SizeFitResult>::ok(std::move(best));
}

} // namespace jh
