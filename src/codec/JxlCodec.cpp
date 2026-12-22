#include "codec/JxlCodec.hpp"

#include <jxl/decode_cxx.h>
#include <jxl/encode_cxx.h>
#include <jxl/resizable_parallel_runner_cxx.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace jh
{

// 解码 JXL 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> JxlCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("JXL 输入数据为空。"))
        );
    }

    auto dec = JxlDecoderMake(nullptr);
    if(!dec)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法创建 JXL 解码器。"))
        );
    }

    auto runner = JxlResizableParallelRunnerMake(nullptr);
    if(runner)
    {
        JxlResizableParallelRunnerSetThreads(runner.get(), 2);
        JxlDecoderSetParallelRunner(dec.get(), JxlResizableParallelRunner, runner.get());
    }

    if(JxlDecoderSubscribeEvents(
        dec.get(),
        JXL_DEC_BASIC_INFO | JXL_DEC_COLOR_ENCODING | JXL_DEC_FULL_IMAGE) != JXL_DEC_SUCCESS)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("订阅 JXL 解码事件失败。"))
        );
    }

    if(JxlDecoderSetInput(
        dec.get(),
        reinterpret_cast<const uint8_t*>(encodedBytes.data()),
        encodedBytes.size()) != JXL_DEC_SUCCESS)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("设置 JXL 解码输入缓冲失败。"))
        );
    }
    JxlDecoderCloseInput(dec.get());

    JxlBasicInfo info{};
    JxlPixelFormat pixelFormat{};
    std::vector<uint8_t> iccProfile;
    std::vector<uint8_t> packedPixels;
    bool hasInfo = false;
    bool hasAlpha = false;
    int bitDepth = 8;

    while(true)
    {
        const JxlDecoderStatus status = JxlDecoderProcessInput(dec.get());
        if(status == JXL_DEC_ERROR)
        {
            return Result<ImageBuffer>::err(
                Error::make(ErrorCode::DecodeFailed, QStringLiteral("JXL 解码过程中发生错误。"))
            );
        }
        if(status == JXL_DEC_NEED_MORE_INPUT)
        {
            return Result<ImageBuffer>::err(
                Error::make(ErrorCode::DecodeFailed, QStringLiteral("JXL 输入数据不完整。"))
            );
        }
        if(status == JXL_DEC_BASIC_INFO)
        {
            if(JxlDecoderGetBasicInfo(dec.get(), &info) != JXL_DEC_SUCCESS)
            {
                return Result<ImageBuffer>::err(
                    Error::make(ErrorCode::DecodeFailed, QStringLiteral("读取 JXL 基本信息失败。"))
                );
            }
            hasInfo = true;
            hasAlpha = (info.alpha_bits > 0);
            bitDepth = (info.bits_per_sample > 8) ? 16 : 8;
            if(runner)
            {
                const size_t threads = JxlResizableParallelRunnerSuggestThreads(info.xsize, info.ysize);
                JxlResizableParallelRunnerSetThreads(runner.get(), std::min<size_t>(threads, 2));
            }
            pixelFormat.num_channels = hasAlpha ? 4 : 3;
            pixelFormat.data_type = (bitDepth == 16) ? JXL_TYPE_UINT16 : JXL_TYPE_UINT8;
            pixelFormat.endianness = JXL_NATIVE_ENDIAN;
            pixelFormat.align = 0;
        }
        else if(status == JXL_DEC_COLOR_ENCODING)
        {
            size_t iccSize = 0;
            if(JxlDecoderGetICCProfileSize(dec.get(), JXL_COLOR_PROFILE_TARGET_DATA, &iccSize) == JXL_DEC_SUCCESS && iccSize > 0)
            {
                iccProfile.resize(iccSize);
                if(JxlDecoderGetColorAsICCProfile(
                    dec.get(),
                    JXL_COLOR_PROFILE_TARGET_DATA,
                    iccProfile.data(),
                    iccSize) != JXL_DEC_SUCCESS)
                {
                    iccProfile.clear();
                }
            }
        }
        else if(status == JXL_DEC_NEED_IMAGE_OUT_BUFFER)
        {
            size_t outSize = 0;
            if(JxlDecoderImageOutBufferSize(dec.get(), &pixelFormat, &outSize) != JXL_DEC_SUCCESS)
            {
                return Result<ImageBuffer>::err(
                    Error::make(ErrorCode::DecodeFailed, QStringLiteral("计算 JXL 解码输出缓冲大小失败。"))
                );
            }
            packedPixels.resize(outSize);
            if(JxlDecoderSetImageOutBuffer(dec.get(), &pixelFormat, packedPixels.data(), packedPixels.size()) != JXL_DEC_SUCCESS)
            {
                return Result<ImageBuffer>::err(
                    Error::make(ErrorCode::DecodeFailed, QStringLiteral("设置 JXL 解码输出缓冲失败。"))
                );
            }
        }
        else if(status == JXL_DEC_FULL_IMAGE)
        {
            // 已拿到完整图像帧，继续退出循环完成拷贝
            break;
        }
        else if(status == JXL_DEC_SUCCESS)
        {
            break;
        }
    }

    if(!hasInfo || packedPixels.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("未能从 JXL 文件解码出有效像素数据。"))
        );
    }

    const PixelFormat dstFormat = hasAlpha
        ? (bitDepth == 16 ? PixelFormat::Rgba16 : PixelFormat::Rgba8)
        : (bitDepth == 16 ? PixelFormat::Rgb16 : PixelFormat::Rgb8);

    auto bufferResult = ImageBuffer::allocate(
        static_cast<int>(info.xsize),
        static_cast<int>(info.ysize),
        dstFormat,
        bitDepth
    );
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());
    const std::size_t bytesPerChannel = (bitDepth == 16) ? 2ULL : 1ULL;
    const std::size_t rowBytes = static_cast<std::size_t>(info.xsize) * pixelFormat.num_channels * bytesPerChannel;
    for(int y = 0; y < static_cast<int>(info.ysize); ++y)
    {
        auto dstRow = buffer.mutableRow(y);
        std::memcpy(dstRow.data(), packedPixels.data() + static_cast<std::size_t>(y) * rowBytes, rowBytes);
    }

    if(!iccProfile.empty())
    {
        auto& icc = buffer.metadata().iccProfile;
        icc.resize(iccProfile.size());
        std::memcpy(icc.data(), iccProfile.data(), iccProfile.size());
    }

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 按当前配置编码 ImageBuffer 为 JXL 字节流
Result<QByteArray> JxlCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    uint32_t channels = 0;
    JxlDataType dataType = JXL_TYPE_UINT8;
    uint32_t bitsPerSample = 8;
    bool hasAlpha = false;
    bool isGray = false;

    switch(buffer.pixelFormat())
    {
    case PixelFormat::Rgb8:
        channels = 3;
        dataType = JXL_TYPE_UINT8;
        bitsPerSample = 8;
        break;
    case PixelFormat::Rgba8:
        channels = 4;
        dataType = JXL_TYPE_UINT8;
        bitsPerSample = 8;
        hasAlpha = true;
        break;
    case PixelFormat::Gray8:
        channels = 1;
        dataType = JXL_TYPE_UINT8;
        bitsPerSample = 8;
        isGray = true;
        break;
    case PixelFormat::Rgb16:
        channels = 3;
        dataType = JXL_TYPE_UINT16;
        bitsPerSample = 16;
        break;
    case PixelFormat::Rgba16:
        channels = 4;
        dataType = JXL_TYPE_UINT16;
        bitsPerSample = 16;
        hasAlpha = true;
        break;
    case PixelFormat::Gray16:
        channels = 1;
        dataType = JXL_TYPE_UINT16;
        bitsPerSample = 16;
        isGray = true;
        break;
    default:
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("JXL 编码器暂不支持当前像素格式。"))
        );
    }

    auto enc = JxlEncoderMake(nullptr);
    if(!enc)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("无法创建 JXL 编码器。"))
        );
    }

    auto runner = JxlResizableParallelRunnerMake(nullptr);
    if(runner)
    {
        const size_t threads = JxlResizableParallelRunnerSuggestThreads(
            static_cast<uint64_t>(buffer.width()),
            static_cast<uint64_t>(buffer.height())
        );
        JxlResizableParallelRunnerSetThreads(runner.get(), std::min<size_t>(threads, 2));
        JxlEncoderSetParallelRunner(enc.get(), JxlResizableParallelRunner, runner.get());
    }

    JxlBasicInfo basicInfo{};
    JxlEncoderInitBasicInfo(&basicInfo);
    basicInfo.xsize = static_cast<uint32_t>(buffer.width());
    basicInfo.ysize = static_cast<uint32_t>(buffer.height());
    basicInfo.bits_per_sample = bitsPerSample;
    basicInfo.uses_original_profile = config.lossless ? JXL_TRUE : JXL_FALSE;
    basicInfo.num_color_channels = isGray ? 1 : 3;
    if(hasAlpha)
    {
        basicInfo.num_extra_channels = 1;
        basicInfo.alpha_bits = bitsPerSample;
    }

    if(JxlEncoderSetBasicInfo(enc.get(), &basicInfo) != JXL_ENC_SUCCESS)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("设置 JXL 基本信息失败。"))
        );
    }

    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        if(JxlEncoderSetICCProfile(
            enc.get(),
            reinterpret_cast<const uint8_t*>(icc.data()),
            icc.size()) != JXL_ENC_SUCCESS)
        {
            return Result<QByteArray>::err(
                Error::make(ErrorCode::EncodeFailed, QStringLiteral("写入 JXL ICC 配置失败。"))
            );
        }
    }
    else
    {
        JxlColorEncoding colorEncoding{};
        JxlColorEncodingSetToSRGB(&colorEncoding, isGray ? JXL_TRUE : JXL_FALSE);
        JxlEncoderSetColorEncoding(enc.get(), &colorEncoding);
    }

    JxlEncoderFrameSettings* frameSettings = JxlEncoderFrameSettingsCreate(enc.get(), nullptr);
    if(frameSettings == nullptr)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("创建 JXL 帧参数失败。"))
        );
    }

    // 将 UI 速度档位（0 最慢 ~ 9 最快）映射至 libjxl effort（9 最慢 ~ 1 最快）
    const int64_t effort = std::clamp<int64_t>(9 - ((config.encoderSpeed * 8) / 9), 1, 9);
    JxlEncoderFrameSettingsSetOption(frameSettings, JXL_ENC_FRAME_SETTING_EFFORT, effort);

    if(config.lossless)
    {
        JxlEncoderSetFrameLossless(frameSettings, JXL_TRUE);
        JxlEncoderSetFrameDistance(frameSettings, 0.0f);
    }
    else
    {
        JxlEncoderSetFrameLossless(frameSettings, JXL_FALSE);
        const float distance = JxlEncoderDistanceFromQuality(static_cast<float>(std::clamp(config.quality, 1, 100)));
        JxlEncoderSetFrameDistance(frameSettings, distance);
    }

    // 打包为紧凑行像素缓冲，确保与 align=0 的 JxlPixelFormat 完全一致
    const std::size_t bytesPerChannel = (bitsPerSample == 16) ? 2ULL : 1ULL;
    const std::size_t rowBytes = static_cast<std::size_t>(buffer.width()) * channels * bytesPerChannel;
    std::vector<uint8_t> packed(rowBytes * static_cast<std::size_t>(buffer.height()));
    for(int y = 0; y < buffer.height(); ++y)
    {
        const auto srcRow = buffer.row(y);
        std::memcpy(packed.data() + static_cast<std::size_t>(y) * rowBytes, srcRow.data(), rowBytes);
    }

    JxlPixelFormat pixelFormat{};
    pixelFormat.num_channels = channels;
    pixelFormat.data_type = dataType;
    pixelFormat.endianness = JXL_NATIVE_ENDIAN;
    pixelFormat.align = 0;

    if(JxlEncoderAddImageFrame(frameSettings, &pixelFormat, packed.data(), packed.size()) != JXL_ENC_SUCCESS)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("向 JXL 编码器提交像素帧失败。"))
        );
    }
    JxlEncoderCloseInput(enc.get());

    QByteArray output;
    std::vector<uint8_t> chunk(64 * 1024);
    JxlEncoderStatus status = JXL_ENC_NEED_MORE_OUTPUT;
    while(status == JXL_ENC_NEED_MORE_OUTPUT)
    {
        uint8_t* nextOut = chunk.data();
        size_t availOut = chunk.size();
        status = JxlEncoderProcessOutput(enc.get(), &nextOut, &availOut);
        if(status == JXL_ENC_ERROR)
        {
            return Result<QByteArray>::err(
                Error::make(ErrorCode::EncodeFailed, QStringLiteral("JXL 编码输出失败。"))
            );
        }

        const size_t written = chunk.size() - availOut;
        if(written > 0)
        {
            output.append(reinterpret_cast<const char*>(chunk.data()), static_cast<qsizetype>(written));
        }
    }

    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
