#pragma once

#include "core/ImageBuffer.hpp"
#include "core/Result.hpp"
#include "core/Types.hpp"

#include <QByteArray>

#include <cstddef>
#include <span>

namespace jh
{

// 编解码器能力描述：声明格式是否支持无损、透明通道、高位深与推荐并发线程槽位
struct CodecCapabilities
{
    bool supportsDecode = false;        // 是否支持解码
    bool supportsEncode = false;        // 是否支持编码
    bool supportsLossless = false;      // 是否支持无损输出
    bool supportsAlpha = false;         // 是否支持 Alpha 透明通道
    bool supportsHighBitDepth = false;  // 是否支持 10/12/16-bit 高位深
    int recommendedThreadSlots = 1;     // 单任务推荐占用的动态并发槽位数
};

// 统一图像编解码器抽象接口
class ICodec
{
public:
    virtual ~ICodec() = default;

    // 返回该编解码器对应的图像格式枚举
    virtual ImageFormat format() const noexcept = 0;

    // 返回该编解码器的能力描述
    virtual CodecCapabilities capabilities() const noexcept = 0;

    // 将压缩字节流解码为 64 字节对齐的 ImageBuffer
    virtual Result<ImageBuffer> decode(std::span<const std::byte> encodedBytes) const = 0;

    // 将 ImageBuffer 按配置编码为目标格式字节流
    virtual Result<QByteArray> encode(
        const ImageBuffer& buffer,
        const ConversionConfig& config
    ) const = 0;
};

} // namespace jh
