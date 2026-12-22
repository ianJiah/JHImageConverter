#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// JPEG XL 编解码器（基于 libjxl）：支持质量/无损、速度档位、Alpha、高位深与 ICC 透传
class JxlCodec final : public ICodec
{
public:
    // 返回格式枚举 JXL
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Jxl;
    }

    // 返回 JXL 能力描述
    CodecCapabilities capabilities() const noexcept override
    {
        return CodecCapabilities{
            true,   // supportsDecode
            true,   // supportsEncode
            true,   // supportsLossless
            true,   // supportsAlpha
            true,   // supportsHighBitDepth
            2       // recommendedThreadSlots
        };
    }

    // 解码 JXL 字节流为 64 字节对齐 ImageBuffer
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 按当前配置编码 ImageBuffer 为 JXL 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
