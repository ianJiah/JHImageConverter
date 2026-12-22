#pragma once

#include "core/ImageBuffer.hpp"
#include "core/Result.hpp"
#include "core/Types.hpp"

#include <QSize>

namespace jh
{

// 高质量图像重采样器：支持 4 种缩放模式与两遍可分离卷积（Lanczos3 / Bicubic / Bilinear / Nearest）
class ImageResizer
{
public:
    // 根据源图像尺寸与配置计算目标像素尺寸（无需缩放时返回原尺寸）
    static QSize calculateTargetSize(
        int srcWidth,
        int srcHeight,
        const ConversionConfig& config
    ) noexcept;

    // 执行图像重采样；若目标尺寸与源尺寸一致则直接通过移动返回原缓冲
    static Result<ImageBuffer> resize(
        ImageBuffer source,
        const ConversionConfig& config
    );

    // 按显式目标宽高与指定插值算法重采样
    static Result<ImageBuffer> resizeTo(
        const ImageBuffer& source,
        int targetWidth,
        int targetHeight,
        ResampleFilter filter
    );
};

} // namespace jh
