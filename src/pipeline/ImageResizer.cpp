#include "pipeline/ImageResizer.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace jh
{

namespace
{

// 单个目标坐标对应的可分离滤波器采样贡献表
struct TapWeights
{
    int start = 0;                  // 起始源像素索引
    std::vector<float> weights;     // 归一化后的权重列表
};

// Sinc 函数
double sinc(double x) noexcept
{
    if(std::abs(x) < 1e-8)
    {
        return 1.0;
    }

    const double px = std::numbers::pi * x;
    return std::sin(px) / px;
}

// Lanczos3 核函数（半径 3）
double kernelLanczos3(double x) noexcept
{
    const double ax = std::abs(x);
    if(ax >= 3.0)
    {
        return 0.0;
    }

    return sinc(ax) * sinc(ax / 3.0);
}

// Catmull-Rom 双三次核函数（半径 2）
double kernelBicubic(double x) noexcept
{
    const double ax = std::abs(x);
    if(ax >= 2.0)
    {
        return 0.0;
    }

    constexpr double a = -0.5;
    if(ax <= 1.0)
    {
        return (a + 2.0) * ax * ax * ax - (a + 3.0) * ax * ax + 1.0;
    }

    return a * ax * ax * ax - 5.0 * a * ax * ax + 8.0 * a * ax - 4.0 * a;
}

// 双线性核函数（半径 1）
double kernelBilinear(double x) noexcept
{
    const double ax = std::abs(x);
    return ax < 1.0 ? (1.0 - ax) : 0.0;
}

// Lanczos2 核函数（半径 2，锐度与振铃控制均衡）
double kernelLanczos2(double x) noexcept
{
    const double ax = std::abs(x);
    if(ax >= 2.0)
    {
        return 0.0;
    }

    return sinc(ax) * sinc(ax / 2.0);
}

// Mitchell-Netravali 双三次核函数（B=1/3, C=1/3，摄影缩小金标准）
double kernelMitchellNetravali(double x) noexcept
{
    const double ax = std::abs(x);
    if(ax >= 2.0)
    {
        return 0.0;
    }

    constexpr double B = 1.0 / 3.0;
    constexpr double C = 1.0 / 3.0;
    const double ax2 = ax * ax;
    const double ax3 = ax2 * ax;

    if(ax < 1.0)
    {
        return ((12.0 - 9.0 * B - 6.0 * C) * ax3 +
                (-18.0 + 12.0 * B + 6.0 * C) * ax2 +
                (6.0 - 2.0 * B)) / 6.0;
    }

    return ((-B - 6.0 * C) * ax3 +
            (6.0 * B + 30.0 * C) * ax2 +
            (-12.0 * B - 48.0 * C) * ax +
            (8.0 * B + 24.0 * C)) / 6.0;
}

// Spline36 高精度样条核函数（半径 3，广泛用于 Avisynth / VapourSynth / zimg）
double kernelSpline36(double x) noexcept
{
    const double ax = std::abs(x);
    if(ax < 1.0)
    {
        return ((13.0 / 11.0 * ax - 453.0 / 209.0) * ax - 3.0 / 209.0) * ax + 1.0;
    }
    if(ax < 2.0)
    {
        return ((-6.0 / 11.0 * (ax - 1.0) + 270.0 / 209.0) * (ax - 1.0) - 156.0 / 209.0) * (ax - 1.0);
    }
    if(ax < 3.0)
    {
        return ((1.0 / 11.0 * (ax - 2.0) - 45.0 / 209.0) * (ax - 2.0) + 26.0 / 209.0) * (ax - 2.0);
    }

    return 0.0;
}

// 像素区域平均（Box / Area）核函数（半径 0.5，适合无锯齿缩小）
double kernelArea(double x) noexcept
{
    const double ax = std::abs(x);
    return ax <= 0.5 ? 1.0 : 0.0;
}

// 获取插值核函数的支撑半径
double filterRadius(ResampleFilter filter) noexcept
{
    switch(filter)
    {
    case ResampleFilter::Lanczos3:
    case ResampleFilter::Spline36:
        return 3.0;
    case ResampleFilter::Lanczos2:
    case ResampleFilter::MitchellNetravali:
    case ResampleFilter::Bicubic:
        return 2.0;
    case ResampleFilter::Bilinear:
        return 1.0;
    case ResampleFilter::Area:
        return 0.5;
    case ResampleFilter::Nearest:
    default:
        return 0.0;
    }
}

// 计算插值核权重
double evalKernel(ResampleFilter filter, double x) noexcept
{
    switch(filter)
    {
    case ResampleFilter::Lanczos3:
        return kernelLanczos3(x);
    case ResampleFilter::Lanczos2:
        return kernelLanczos2(x);
    case ResampleFilter::MitchellNetravali:
        return kernelMitchellNetravali(x);
    case ResampleFilter::Spline36:
        return kernelSpline36(x);
    case ResampleFilter::Bicubic:
        return kernelBicubic(x);
    case ResampleFilter::Bilinear:
        return kernelBilinear(x);
    case ResampleFilter::Area:
        return kernelArea(x);
    case ResampleFilter::Nearest:
    default:
        return 1.0;
    }
}

// 预计算一维缩放权重表（缩小时自动拉宽核支撑范围以抑制锯齿混叠）
std::vector<TapWeights> buildWeightTable(int srcLen, int dstLen, ResampleFilter filter)
{
    std::vector<TapWeights> table(static_cast<std::size_t>(dstLen));
    const double scale = static_cast<double>(srcLen) / static_cast<double>(dstLen);
    const double supportScale = std::max(1.0, scale);
    const double radius = filterRadius(filter) * supportScale;

    for(int i = 0; i < dstLen; ++i)
    {
        const double center = (static_cast<double>(i) + 0.5) * scale - 0.5;
        const int left = std::max(0, static_cast<int>(std::floor(center - radius)));
        const int right = std::min(srcLen - 1, static_cast<int>(std::ceil(center + radius)));

        TapWeights taps;
        taps.start = left;
        taps.weights.reserve(static_cast<std::size_t>(right - left + 1));

        double sum = 0.0;
        if(filter == ResampleFilter::Area)
        {
            // 按像素区间与目标覆盖窗口 [winLeft, winRight] 的真实重叠长度计算权重
            const double winLeft = static_cast<double>(i) * scale;
            const double winRight = static_cast<double>(i + 1) * scale;
            const int areaLeft = std::max(0, static_cast<int>(std::floor(winLeft)));
            const int areaRight = std::min(srcLen - 1, static_cast<int>(std::ceil(winRight)) - 1);
            taps.start = areaLeft;
            taps.weights.clear();
            taps.weights.reserve(static_cast<std::size_t>(std::max(1, areaRight - areaLeft + 1)));

            for(int j = areaLeft; j <= areaRight; ++j)
            {
                const double overlap = std::max(0.0, std::min(winRight, static_cast<double>(j + 1)) - std::max(winLeft, static_cast<double>(j)));
                taps.weights.push_back(static_cast<float>(overlap));
                sum += overlap;
            }
        }
        else
        {
            for(int j = left; j <= right; ++j)
            {
                const double w = evalKernel(filter, (static_cast<double>(j) - center) / supportScale);
                taps.weights.push_back(static_cast<float>(w));
                sum += w;
            }
        }

        if(std::abs(sum) > 1e-8)
        {
            const float inv = static_cast<float>(1.0 / sum);
            for(float& w : taps.weights)
            {
                w *= inv;
            }
        }
        else
        {
            taps.start = std::clamp(static_cast<int>(std::lround(center)), 0, srcLen - 1);
            taps.weights.assign(1, 1.0f);
        }

        table[static_cast<std::size_t>(i)] = std::move(taps);
    }

    return table;
}

// 最近邻快速重采样
void resizeNearest(const ImageBuffer& src, ImageBuffer& dst, int channels)
{
    const int srcW = src.width();
    const int srcH = src.height();
    const int dstW = dst.width();
    const int dstH = dst.height();

    for(int y = 0; y < dstH; ++y)
    {
        const int sy = std::min(srcH - 1, (y * srcH) / dstH);
        const auto srcSpan = src.row(sy);
        auto dstSpan = dst.mutableRow(y);
        const unsigned char* srcRow = reinterpret_cast<const unsigned char*>(srcSpan.data());
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstSpan.data());

        for(int x = 0; x < dstW; ++x)
        {
            const int sx = std::min(srcW - 1, (x * srcW) / dstW);
            for(int c = 0; c < channels; ++c)
            {
                dstRow[x * channels + c] = srcRow[sx * channels + c];
            }
        }
    }
}

// 将浮点值钳制到 [0, 255] 并四舍五入为字节
unsigned char clampToByte(float v) noexcept
{
    return static_cast<unsigned char>(std::clamp(v + 0.5f, 0.0f, 255.0f));
}

} // namespace

// 根据源图像尺寸与配置计算目标像素尺寸
QSize ImageResizer::calculateTargetSize(
    int srcWidth,
    int srcHeight,
    const ConversionConfig& config) noexcept
{
    if(srcWidth <= 0 || srcHeight <= 0 || config.resizeMode == ResizeMode::None)
    {
        return QSize(srcWidth, srcHeight);
    }

    const double aspect = static_cast<double>(srcWidth) / static_cast<double>(srcHeight);

    switch(config.resizeMode)
    {
    case ResizeMode::Exact:
        {
            int dstW = config.targetWidth;
            int dstH = config.targetHeight;

            if(dstW <= 0 && dstH <= 0)
            {
                return QSize(srcWidth, srcHeight);
            }

            if(config.keepAspectRatio)
            {
                if(dstW > 0 && dstH <= 0)
                {
                    dstH = std::max(1, static_cast<int>(std::lround(dstW / aspect)));
                }
                else if(dstH > 0 && dstW <= 0)
                {
                    dstW = std::max(1, static_cast<int>(std::lround(dstH * aspect)));
                }
                else
                {
                    // 同时填写宽高且锁定比例时，按宽为基准等比框内适应
                    const double scale = std::min(
                        static_cast<double>(dstW) / static_cast<double>(srcWidth),
                        static_cast<double>(dstH) / static_cast<double>(srcHeight)
                    );
                    dstW = std::max(1, static_cast<int>(std::lround(srcWidth * scale)));
                    dstH = std::max(1, static_cast<int>(std::lround(srcHeight * scale)));
                }
            }
            else
            {
                if(dstW <= 0) dstW = srcWidth;
                if(dstH <= 0) dstH = srcHeight;
            }

            return QSize(std::clamp(dstW, 1, 32768), std::clamp(dstH, 1, 32768));
        }
    case ResizeMode::FitBox:
        {
            if(config.targetWidth <= 0 && config.targetHeight <= 0)
            {
                return QSize(srcWidth, srcHeight);
            }

            const double maxW = config.targetWidth > 0 ? static_cast<double>(config.targetWidth) : static_cast<double>(srcWidth);
            const double maxH = config.targetHeight > 0 ? static_cast<double>(config.targetHeight) : static_cast<double>(srcHeight);
            const double scale = std::min(maxW / static_cast<double>(srcWidth), maxH / static_cast<double>(srcHeight));

            const int dstW = std::max(1, static_cast<int>(std::lround(srcWidth * scale)));
            const int dstH = std::max(1, static_cast<int>(std::lround(srcHeight * scale)));
            return QSize(dstW, dstH);
        }
    case ResizeMode::LongEdge:
        {
            const int maxEdge = config.targetWidth;
            if(maxEdge <= 0)
            {
                return QSize(srcWidth, srcHeight);
            }

            const int curLong = std::max(srcWidth, srcHeight);
            if(curLong <= maxEdge)
            {
                return QSize(srcWidth, srcHeight);
            }

            const double scale = static_cast<double>(maxEdge) / static_cast<double>(curLong);
            const int dstW = std::max(1, static_cast<int>(std::lround(srcWidth * scale)));
            const int dstH = std::max(1, static_cast<int>(std::lround(srcHeight * scale)));
            return QSize(dstW, dstH);
        }
    case ResizeMode::Percentage:
        {
            const int percent = std::clamp(config.scalePercent, 10, 400);
            if(percent == 100)
            {
                return QSize(srcWidth, srcHeight);
            }

            const double scale = static_cast<double>(percent) / 100.0;
            const int dstW = std::max(1, static_cast<int>(std::lround(srcWidth * scale)));
            const int dstH = std::max(1, static_cast<int>(std::lround(srcHeight * scale)));
            return QSize(dstW, dstH);
        }
    case ResizeMode::None:
    default:
        return QSize(srcWidth, srcHeight);
    }
}

// 执行图像重采样；若尺寸不变则直接移动返回原缓冲
Result<ImageBuffer> ImageResizer::resize(ImageBuffer source, const ConversionConfig& config)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待缩放的图像缓冲无效。"))
        );
    }

    const QSize target = calculateTargetSize(source.width(), source.height(), config);
    if(target.width() == source.width() && target.height() == source.height())
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    auto resized = resizeTo(source, target.width(), target.height(), config.resampleFilter);
    if(!resized)
    {
        return resized;
    }

    // 保留原图像元数据
    resized.value().metadata() = std::move(source.metadata());
    return resized;
}

// 按显式目标宽高与指定插值算法执行两遍可分离重采样
Result<ImageBuffer> ImageResizer::resizeTo(
    const ImageBuffer& source,
    int targetWidth,
    int targetHeight,
    ResampleFilter filter)
{
    if(!source.isValid() || targetWidth <= 0 || targetHeight <= 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("重采样参数无效。"))
        );
    }

    const PixelFormat fmt = source.pixelFormat();
    int channels = 0;
    bool hasAlpha = false;
    switch(fmt)
    {
    case PixelFormat::Gray8:
        channels = 1;
        break;
    case PixelFormat::Rgb8:
        channels = 3;
        break;
    case PixelFormat::Rgba8:
        channels = 4;
        hasAlpha = true;
        break;
    default:
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::ResizeFailed, QStringLiteral("重采样器当前仅支持 8-bit Gray/RGB/RGBA 格式。"))
        );
    }

    auto dstRes = ImageBuffer::allocate(targetWidth, targetHeight, fmt, source.bitDepth());
    if(!dstRes)
    {
        return dstRes;
    }
    ImageBuffer dst = std::move(dstRes.value());

    if(filter == ResampleFilter::Nearest)
    {
        resizeNearest(source, dst, channels);
        return Result<ImageBuffer>::ok(std::move(dst));
    }

    const int srcW = source.width();
    const int srcH = source.height();

    const std::vector<TapWeights> xWeights = buildWeightTable(srcW, targetWidth, filter);
    const std::vector<TapWeights> yWeights = buildWeightTable(srcH, targetHeight, filter);

    // 临时缓冲：水平重采样后的浮点行数据（RGBA 图像采用预乘 Alpha 防止半透明边缘发黑）
    std::vector<float> temp(static_cast<std::size_t>(srcH) * static_cast<std::size_t>(targetWidth) * channels);

    // 第一遍：水平方向重采样
    for(int y = 0; y < srcH; ++y)
    {
        const auto srcSpan = source.row(y);
        const unsigned char* srcRow = reinterpret_cast<const unsigned char*>(srcSpan.data());
        float* tempRow = temp.data() + static_cast<std::size_t>(y) * targetWidth * channels;

        for(int x = 0; x < targetWidth; ++x)
        {
            const TapWeights& taps = xWeights[static_cast<std::size_t>(x)];
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};

            for(std::size_t k = 0; k < taps.weights.size(); ++k)
            {
                const float w = taps.weights[k];
                const int sx = taps.start + static_cast<int>(k);
                const unsigned char* px = srcRow + sx * channels;

                if(hasAlpha)
                {
                    const float a = static_cast<float>(px[3]) / 255.0f;
                    acc[0] += static_cast<float>(px[0]) * a * w;
                    acc[1] += static_cast<float>(px[1]) * a * w;
                    acc[2] += static_cast<float>(px[2]) * a * w;
                    acc[3] += static_cast<float>(px[3]) * w;
                }
                else
                {
                    for(int c = 0; c < channels; ++c)
                    {
                        acc[c] += static_cast<float>(px[c]) * w;
                    }
                }
            }

            float* outPx = tempRow + x * channels;
            for(int c = 0; c < channels; ++c)
            {
                outPx[c] = acc[c];
            }
        }
    }

    // 第二遍：垂直方向重采样并写回目标 64 字节对齐 ImageBuffer
    for(int y = 0; y < targetHeight; ++y)
    {
        const TapWeights& taps = yWeights[static_cast<std::size_t>(y)];
        auto dstSpan = dst.mutableRow(y);
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstSpan.data());

        for(int x = 0; x < targetWidth; ++x)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};

            for(std::size_t k = 0; k < taps.weights.size(); ++k)
            {
                const float w = taps.weights[k];
                const int sy = taps.start + static_cast<int>(k);
                const float* px = temp.data() + (static_cast<std::size_t>(sy) * targetWidth + x) * channels;
                for(int c = 0; c < channels; ++c)
                {
                    acc[c] += px[c] * w;
                }
            }

            unsigned char* outPx = dstRow + x * channels;
            if(hasAlpha)
            {
                const float alpha = std::clamp(acc[3], 0.0f, 255.0f);
                if(alpha > 0.5f)
                {
                    const float invA = 255.0f / alpha;
                    outPx[0] = clampToByte(acc[0] * invA);
                    outPx[1] = clampToByte(acc[1] * invA);
                    outPx[2] = clampToByte(acc[2] * invA);
                }
                else
                {
                    outPx[0] = 0;
                    outPx[1] = 0;
                    outPx[2] = 0;
                }
                outPx[3] = clampToByte(alpha);
            }
            else
            {
                for(int c = 0; c < channels; ++c)
                {
                    outPx[c] = clampToByte(acc[c]);
                }
            }
        }
    }

    return Result<ImageBuffer>::ok(std::move(dst));
}

} // namespace jh
