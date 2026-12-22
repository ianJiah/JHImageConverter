#pragma once

#include "core/ImageBuffer.hpp"
#include "core/Result.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace jh
{

// 色彩管理器（基于 Little CMS 2）：负责 ICC 色彩空间转换、渲染意图与黑点补偿（BPC）
class ColorManager
{
public:
    // 按配置对图像缓冲执行 ICC 色彩变换；KeepOriginal 时直接返回原缓冲
    static Result<ImageBuffer> transform(
        ImageBuffer source,
        const ConversionConfig& config
    );

    // 生成指定目标色彩空间的标准 ICC 配置文件原始字节（sRGB / Display P3 / Adobe RGB）
    static Result<std::vector<std::byte>> buildTargetProfileBytes(ColorSpaceTarget target);
};

} // namespace jh
