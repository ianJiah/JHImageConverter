#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// AVIF 编解码器（基于 libavif + libaom）：支持质量、速度、色度抽样、无损、位深、Alpha 质量与 ICC 透传
class AvifCodec final : public ICodec
{
public:
    // 返回格式枚举 AVIF
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Avif;
    }

    // 返回 AVIF 能力描述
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

    // 解码 AVIF 字节流为 64 字节对齐 ImageBuffer
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 按当前配置编码 ImageBuffer 为 AVIF 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
