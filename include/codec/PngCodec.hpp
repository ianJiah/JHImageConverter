#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// PNG 编解码器（基于 libpng + zlib-ng）：支持无损压缩、Alpha 透明通道、ICC 透传与压缩级别控制
class PngCodec final : public ICodec
{
public:
    // 返回格式枚举 Png
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Png;
    }

    // 返回 PNG 能力描述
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

    // 解码 PNG 字节流为 64 字节对齐 ImageBuffer（同时提取 iCCP 配置）
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 编码 ImageBuffer 为 PNG 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
