#include "codec/JpegCodec.hpp"

#include <turbojpeg.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace jh
{

namespace
{

// TurboJPEG 句柄 RAII 删除器
struct TjHandleDeleter
{
    void operator()(void* handle) const noexcept
    {
        if(handle != nullptr)
        {
            tj3Destroy(handle);
        }
    }
};

// TurboJPEG 输出缓冲 RAII 删除器
struct TjBufferDeleter
{
    void operator()(unsigned char* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            tj3Free(ptr);
        }
    }
};

using TjHandlePtr = std::unique_ptr<void, TjHandleDeleter>;
using TjBufferPtr = std::unique_ptr<unsigned char, TjBufferDeleter>;

// 将项目色度抽样枚举映射为 TurboJPEG 常量
int toTjSubsampling(ChromaSubsampling chroma) noexcept
{
    switch(chroma)
    {
    case ChromaSubsampling::YUV444:
        return TJSAMP_444;
    case ChromaSubsampling::YUV422:
        return TJSAMP_422;
    case ChromaSubsampling::YUV420:
    default:
        return TJSAMP_420;
    }
}

} // namespace

// 解码 JPEG 字节流为 64 字节对齐 ImageBuffer
Result<ImageBuffer> JpegCodec::decode(std::span<const std::byte> encodedBytes) const
{
    if(encodedBytes.empty())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("JPEG 输入数据为空。"))
        );
    }

    TjHandlePtr handle(tj3Init(TJINIT_DECOMPRESS));
    if(!handle)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("无法初始化 TurboJPEG 解码器。"))
        );
    }

    // 开启 ICC 配置文件标记保留（2 = 保存 ICC）
    tj3Set(handle.get(), TJPARAM_SAVEMARKERS, 2);

    const unsigned char* srcData = reinterpret_cast<const unsigned char*>(encodedBytes.data());
    const std::size_t srcSize = encodedBytes.size();

    if(tj3DecompressHeader(handle.get(), srcData, srcSize) != 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("读取 JPEG 图像头失败：%1")
                .arg(QString::fromUtf8(tj3GetErrorStr(handle.get()))))
        );
    }

    const int width = tj3Get(handle.get(), TJPARAM_JPEGWIDTH);
    const int height = tj3Get(handle.get(), TJPARAM_JPEGHEIGHT);
    const int colorSpace = tj3Get(handle.get(), TJPARAM_COLORSPACE);

    const bool isGray = (colorSpace == TJCS_GRAY);
    const PixelFormat dstFormat = isGray ? PixelFormat::Gray8 : PixelFormat::Rgb8;
    const int tjFormat = isGray ? TJPF_GRAY : TJPF_RGB;

    auto bufferResult = ImageBuffer::allocate(width, height, dstFormat, 8);
    if(!bufferResult)
    {
        return Result<ImageBuffer>::err(bufferResult.error());
    }

    ImageBuffer buffer = std::move(bufferResult.value());
    unsigned char* dstPtr = reinterpret_cast<unsigned char*>(buffer.mutableBytes().data());

    if(tj3Decompress8(
           handle.get(),
           srcData,
           srcSize,
           dstPtr,
           static_cast<int>(buffer.stride()),
           tjFormat) != 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::DecodeFailed, QStringLiteral("JPEG 解码失败：%1")
                .arg(QString::fromUtf8(tj3GetErrorStr(handle.get()))))
        );
    }

    // 提取 ICC 色彩配置文件（若有）
    unsigned char* rawIcc = nullptr;
    std::size_t iccSize = 0;
    if(tj3GetICCProfile(handle.get(), &rawIcc, &iccSize) == 0 && rawIcc != nullptr && iccSize > 0)
    {
        TjBufferPtr iccGuard(rawIcc);
        buffer.metadata().iccProfile.resize(iccSize);
        std::memcpy(buffer.metadata().iccProfile.data(), rawIcc, iccSize);
    }

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 按质量、色度抽样、渐进式等参数编码 ImageBuffer 为 JPEG 字节流
Result<QByteArray> JpegCodec::encode(
    const ImageBuffer& buffer,
    const ConversionConfig& config) const
{
    if(!buffer.isValid())
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待编码的图像缓冲无效。"))
        );
    }

    int tjFormat = TJPF_RGB;
    int subsampling = toTjSubsampling(config.chroma);
    std::vector<unsigned char> flattenedRgb;
    const unsigned char* srcPtr = reinterpret_cast<const unsigned char*>(buffer.bytes().data());
    int srcPitch = static_cast<int>(buffer.stride());

    switch(buffer.pixelFormat())
    {
    case PixelFormat::Gray8:
        tjFormat = TJPF_GRAY;
        subsampling = TJSAMP_GRAY;
        break;
    case PixelFormat::Rgb8:
        tjFormat = TJPF_RGB;
        break;
    case PixelFormat::Rgba8:
        {
            // 按纯白背景（#FFFFFF）执行 Alpha 合成，避免透明 PNG/WebP 转 JPG 时透明区域变黑或出现脏色
            const int width = buffer.width();
            const int height = buffer.height();
            const std::size_t rgbStride = static_cast<std::size_t>(width) * 3ULL;
            flattenedRgb.resize(rgbStride * static_cast<std::size_t>(height));

            for(int y = 0; y < height; ++y)
            {
                const auto srcSpan = buffer.row(y);
                const unsigned char* srcRow = reinterpret_cast<const unsigned char*>(srcSpan.data());
                unsigned char* dstRow = flattenedRgb.data() + static_cast<std::size_t>(y) * rgbStride;

                for(int x = 0; x < width; ++x)
                {
                    const unsigned int r = srcRow[x * 4 + 0];
                    const unsigned int g = srcRow[x * 4 + 1];
                    const unsigned int b = srcRow[x * 4 + 2];
                    const unsigned int a = srcRow[x * 4 + 3];
                    const unsigned int invA = 255u - a;

                    dstRow[x * 3 + 0] = static_cast<unsigned char>((r * a + 255u * invA + 127u) / 255u);
                    dstRow[x * 3 + 1] = static_cast<unsigned char>((g * a + 255u * invA + 127u) / 255u);
                    dstRow[x * 3 + 2] = static_cast<unsigned char>((b * a + 255u * invA + 127u) / 255u);
                }
            }

            tjFormat = TJPF_RGB;
            srcPtr = flattenedRgb.data();
            srcPitch = static_cast<int>(rgbStride);
            break;
        }
    default:
        return Result<QByteArray>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("JPEG 编码器当前仅支持 8-bit Gray/RGB/RGBA 输入。"))
        );
    }

    TjHandlePtr handle(tj3Init(TJINIT_COMPRESS));
    if(!handle)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("无法初始化 TurboJPEG 编码器。"))
        );
    }

    const int quality = std::clamp(config.quality, 1, 100);
    tj3Set(handle.get(), TJPARAM_QUALITY, quality);
    tj3Set(handle.get(), TJPARAM_SUBSAMP, subsampling);
    tj3Set(handle.get(), TJPARAM_PROGRESSIVE, config.progressive ? 1 : 0);

    // 若勾选保留 ICC 且源图像携带 ICC 数据，则写入 JPEG APP2 标记
    const auto& icc = buffer.metadata().iccProfile;
    if(config.keepIcc && !icc.empty())
    {
        tj3SetICCProfile(
            handle.get(),
            const_cast<unsigned char*>(reinterpret_cast<const unsigned char*>(icc.data())),
            icc.size()
        );
    }

    unsigned char* rawJpeg = nullptr;
    std::size_t jpegSize = 0;

    if(tj3Compress8(
           handle.get(),
           srcPtr,
           buffer.width(),
           srcPitch,
           buffer.height(),
           tjFormat,
           &rawJpeg,
           &jpegSize) != 0)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::EncodeFailed, QStringLiteral("JPEG 编码失败：%1")
                .arg(QString::fromUtf8(tj3GetErrorStr(handle.get()))))
        );
    }

    TjBufferPtr jpegGuard(rawJpeg);
    QByteArray output(reinterpret_cast<const char*>(rawJpeg), static_cast<qsizetype>(jpegSize));
    return Result<QByteArray>::ok(std::move(output));
}

} // namespace jh
