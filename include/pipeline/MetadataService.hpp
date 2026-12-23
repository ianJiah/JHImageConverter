#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <QByteArray>

#include <cstddef>
#include <span>

namespace jh
{

// 元数据服务（基于 Exiv2）：按勾选策略在编码后的图像字节流中保留或剥离 EXIF / GPS / XMP 元数据
class MetadataService
{
public:
    // 从原始源字节流读取 EXIF / XMP 并按配置应用到目标编码字节流；stripThumbnail 为 true 时同时清除旧 EXIF 缩略图
    static QByteArray apply(
        std::span<const std::byte> sourceBytes,
        QByteArray targetBytes,
        const ConversionConfig& config,
        bool stripThumbnail = false
    );

    // 读取源图像字节流中的 EXIF Orientation 标签（1~8）；缺失、不支持或读取失败时返回 1
    static int readOrientation(std::span<const std::byte> sourceBytes) noexcept;

    // 判断当前构建是否已启用 Exiv2 支持
    static bool isExiv2Enabled() noexcept;
};

} // namespace jh
