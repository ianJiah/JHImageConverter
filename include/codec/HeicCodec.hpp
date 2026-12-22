#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// HEIC 编解码器（基于 libheif + libde265 + x265）：支持 HEIC 解码/编码、质量、无损、色度抽样与 ICC 透传
class HeicCodec final : public ICodec
{
public:
    // 返回格式枚举 HEIC
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Heic;
    }

    // 返回 HEIC 能力描述
    CodecCapabilities capabilities() const noexcept override
    {
        return CodecCapabilities{
            true,   // supportsDecode
            true,   // supportsEncode
            true,   // supportsLossless
            true,   // supportsAlpha
            false,  // supportsHighBitDepth
            2       // recommendedThreadSlots
        };
    }

    // 解码 HEIC 字节流为 64 字节对齐 ImageBuffer
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 按当前配置编码 ImageBuffer 为 HEIC 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
