#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// WebP 编解码器（基于 libwebp）：原生映射质量、编码速度、无损模式与 Alpha 通道质量
class WebpCodec final : public ICodec
{
public:
    // 返回格式枚举 WebP
    ImageFormat format() const noexcept override
    {
        return ImageFormat::WebP;
    }

    // 返回 WebP 能力描述
    CodecCapabilities capabilities() const noexcept override
    {
        return CodecCapabilities{
            true,   // supportsDecode
            true,   // supportsEncode
            true,   // supportsLossless
            true,   // supportsAlpha
            false,  // supportsHighBitDepth
            1       // recommendedThreadSlots
        };
    }

    // 解码 WebP 字节流为 64 字节对齐 ImageBuffer
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 按质量、无损、速度档位与 Alpha 质量编码 ImageBuffer 为 WebP 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
