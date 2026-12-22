#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// TIFF 编解码器（基于 libtiff）：支持无损 Deflate/无压缩读写、Alpha 通道与 ICC 配置文件透传
class TiffCodec final : public ICodec
{
public:
    // 返回格式枚举 Tiff
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Tiff;
    }

    // 返回 TIFF 能力描述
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

    // 解码 TIFF 字节流为 64 字节对齐 ImageBuffer（同时提取 ICC 配置）
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 编码 ImageBuffer 为 TIFF 字节流（支持 Deflate 无损压缩与 ICC 嵌入）
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
