#pragma once

#include "codec/ICodec.hpp"

namespace jh
{

// JPEG 编解码器（基于 libjpeg-turbo / TurboJPEG 3 API）：支持 SIMD 加速、渐进式编码与色度抽样控制
class JpegCodec final : public ICodec
{
public:
    // 返回格式枚举 Jpeg
    ImageFormat format() const noexcept override
    {
        return ImageFormat::Jpeg;
    }

    // 返回 JPEG 能力描述
    CodecCapabilities capabilities() const noexcept override
    {
        return CodecCapabilities{
            true,   // supportsDecode
            true,   // supportsEncode
            false,  // supportsLossless
            false,  // supportsAlpha
            false,  // supportsHighBitDepth
            1       // recommendedThreadSlots
        };
    }

    // 解码 JPEG 字节流为 64 字节对齐 ImageBuffer（同时提取 ICC 配置文件）
    Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const override;

    // 按质量、色度抽样、渐进式等参数编码 ImageBuffer 为 JPEG 字节流
    Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const override;
};

} // namespace jh
