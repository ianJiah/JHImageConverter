#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// 自研零依赖 BMP 编解码器：直接对接 64 字节对齐 ImageBuffer，支持未压缩 24-bit BGR 与 32-bit BGRA 读写
class BmpCodec final : public ICodec
{
public:
    // 返回格式枚举 Bmp
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Bmp;
    }

    // 返回 BMP 能力描述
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

    // 解码未压缩 24-bit / 32-bit BMP 字节流为 ImageBuffer
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 将 ImageBuffer 编码为未压缩 24-bit 或 32-bit BMP 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
