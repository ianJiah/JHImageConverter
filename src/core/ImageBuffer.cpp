#include "core/ImageBuffer.hpp"

#include <QDebug>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace jh
{

namespace
{

// 将数值向上对齐到指定对齐边界的整数倍
std::size_t alignUp(std::size_t value, std::size_t alignment) noexcept
{
    return (value + alignment - 1) & ~(alignment - 1);
}

// 跨平台分配对齐内存（Windows 用 _aligned_malloc，Android 用 posix_memalign 兼容全 API 级别）
std::byte* allocateAligned(std::size_t size, std::size_t alignment) noexcept
{
#ifdef _WIN32
    return static_cast<std::byte*>(_aligned_malloc(size, alignment));
#elif defined(__ANDROID__)
    void* ptr = nullptr;
    if(posix_memalign(&ptr, alignment, size) != 0)
    {
        return nullptr;
    }
    return static_cast<std::byte*>(ptr);
#else
    return static_cast<std::byte*>(std::aligned_alloc(alignment, size));
#endif
}

// 跨平台释放对齐内存
void freeAligned(std::byte* ptr) noexcept
{
    if(ptr == nullptr)
    {
        return;
    }

#ifdef _WIN32
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

} // namespace

// 析构并释放对齐内存
ImageBuffer::~ImageBuffer() noexcept
{
    reset();
}

// 移动构造函数
ImageBuffer::ImageBuffer(ImageBuffer&& other) noexcept
    : m_data(other.m_data)
    , m_byteSize(other.m_byteSize)
    , m_stride(other.m_stride)
    , m_width(other.m_width)
    , m_height(other.m_height)
    , m_bitDepth(other.m_bitDepth)
    , m_pixelFormat(other.m_pixelFormat)
    , m_metadata(std::move(other.m_metadata))
{
    // 清空源对象状态，避免重复释放
    other.m_data = nullptr;
    other.m_byteSize = 0;
    other.m_stride = 0;
    other.m_width = 0;
    other.m_height = 0;
    other.m_bitDepth = 8;
    other.m_pixelFormat = PixelFormat::Unknown;
}

// 移动赋值运算符
ImageBuffer& ImageBuffer::operator=(ImageBuffer&& other) noexcept
{
    if(this == &other)
    {
        return *this;
    }

    reset();

    m_data = other.m_data;
    m_byteSize = other.m_byteSize;
    m_stride = other.m_stride;
    m_width = other.m_width;
    m_height = other.m_height;
    m_bitDepth = other.m_bitDepth;
    m_pixelFormat = other.m_pixelFormat;
    m_metadata = std::move(other.m_metadata);

    other.m_data = nullptr;
    other.m_byteSize = 0;
    other.m_stride = 0;
    other.m_width = 0;
    other.m_height = 0;
    other.m_bitDepth = 8;
    other.m_pixelFormat = PixelFormat::Unknown;

    return *this;
}

// 静态工厂：分配指定宽高、像素排布与位深的 64 字节对齐缓冲区
Result<ImageBuffer> ImageBuffer::allocate(int width, int height, PixelFormat format, int bitDepth)
{
    // 参数有效性校验
    if(width <= 0 || height <= 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("图像宽高必须为正整数。"))
        );
    }

    const std::size_t bpp = bytesPerPixel(format);
    if(bpp == 0)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("不支持的像素排布格式。"))
        );
    }

    // 计算对齐后的行步长与总字节数，并防止乘法溢出
    const std::size_t rawStride = static_cast<std::size_t>(width) * bpp;
    const std::size_t alignedStride = alignUp(rawStride, kAlignment);
    const std::size_t rowCount = static_cast<std::size_t>(height);

    if(alignedStride > std::numeric_limits<std::size_t>::max() / rowCount)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("请求的图像缓冲区大小发生溢出。"))
        );
    }

    const std::size_t totalBytes = alignUp(alignedStride * rowCount, kAlignment);
    std::byte* memory = allocateAligned(totalBytes, kAlignment);
    if(memory == nullptr)
    {
        qWarning() << "申请 64 字节对齐图像缓冲失败，请求字节数：" << totalBytes;
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("内存不足，无法分配图像像素缓冲。"))
        );
    }

    // 将未使用的对齐填充区清零，保证结果确定性
    std::memset(memory, 0, totalBytes);

    ImageBuffer buffer;
    buffer.m_data = memory;
    buffer.m_byteSize = totalBytes;
    buffer.m_stride = alignedStride;
    buffer.m_width = width;
    buffer.m_height = height;
    buffer.m_bitDepth = bitDepth;
    buffer.m_pixelFormat = format;

    return Result<ImageBuffer>::ok(std::move(buffer));
}

// 释放当前缓冲区并重置元数据
void ImageBuffer::reset() noexcept
{
    freeAligned(m_data);
    m_data = nullptr;
    m_byteSize = 0;
    m_stride = 0;
    m_width = 0;
    m_height = 0;
    m_bitDepth = 8;
    m_pixelFormat = PixelFormat::Unknown;
    m_metadata = ImageMetadata{};
}

// 计算指定像素格式的每像素字节数
std::size_t ImageBuffer::bytesPerPixel(PixelFormat format) noexcept
{
    switch(format)
    {
    case PixelFormat::Gray8:
        return 1;
    case PixelFormat::Gray16:
        return 2;
    case PixelFormat::Rgb8:
        return 3;
    case PixelFormat::Rgba8:
        return 4;
    case PixelFormat::Rgb16:
        return 6;
    case PixelFormat::Rgba16:
        return 8;
    case PixelFormat::RgbF32:
        return 12;
    case PixelFormat::RgbaF32:
        return 16;
    case PixelFormat::Unknown:
    default:
        return 0;
    }
}

// 将 16-bit 图像缓冲安全降采样为 8-bit（若已为 8-bit 则直接移动返回，零拷贝）
Result<ImageBuffer> ImageBuffer::to8Bit(ImageBuffer source)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待转换位深的图像缓冲无效。"))
        );
    }

    PixelFormat dstFormat = PixelFormat::Unknown;
    int channels = 0;

    switch(source.pixelFormat())
    {
    case PixelFormat::Gray8:
    case PixelFormat::Rgb8:
    case PixelFormat::Rgba8:
        return Result<ImageBuffer>::ok(std::move(source));
    case PixelFormat::Gray16:
        dstFormat = PixelFormat::Gray8;
        channels = 1;
        break;
    case PixelFormat::Rgb16:
        dstFormat = PixelFormat::Rgb8;
        channels = 3;
        break;
    case PixelFormat::Rgba16:
        dstFormat = PixelFormat::Rgba8;
        channels = 4;
        break;
    default:
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::UnsupportedFormat, QStringLiteral("当前像素格式不支持自动降采样为 8-bit。"))
        );
    }

    auto dstRes = ImageBuffer::allocate(source.width(), source.height(), dstFormat, 8);
    if(!dstRes)
    {
        return dstRes;
    }

    ImageBuffer dst = std::move(dstRes.value());
    const int width = source.width();
    const int height = source.height();
    const std::size_t sampleCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);

    for(int y = 0; y < height; ++y)
    {
        const auto srcSpan = source.row(y);
        auto dstSpan = dst.mutableRow(y);
        const std::uint16_t* srcRow = reinterpret_cast<const std::uint16_t*>(srcSpan.data());
        unsigned char* dstRow = reinterpret_cast<unsigned char*>(dstSpan.data());

        for(std::size_t i = 0; i < sampleCount; ++i)
        {
            // 四舍五入将 [0, 65535] 映射至 [0, 255]（257 * 255 = 65535）
            dstRow[i] = static_cast<unsigned char>((static_cast<std::uint32_t>(srcRow[i]) + 128u) / 257u);
        }
    }

    dst.metadata() = std::move(source.metadata());
    return Result<ImageBuffer>::ok(std::move(dst));
}

// 按 EXIF Orientation 标签（1~8）旋转或翻转图像像素（1 或非法值直接移动返回）
Result<ImageBuffer> ImageBuffer::applyExifOrientation(ImageBuffer source, int orientation)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待执行方向校正的图像缓冲无效。"))
        );
    }

    if(orientation <= 1 || orientation > 8)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const std::size_t bpp = bytesPerPixel(source.pixelFormat());
    if(bpp == 0)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const int srcW = source.width();
    const int srcH = source.height();
    const bool swapsAxes = (orientation >= 5 && orientation <= 8);
    const int dstW = swapsAxes ? srcH : srcW;
    const int dstH = swapsAxes ? srcW : srcH;

    auto dstRes = ImageBuffer::allocate(dstW, dstH, source.pixelFormat(), source.bitDepth());
    if(!dstRes)
    {
        return dstRes;
    }

    ImageBuffer dst = std::move(dstRes.value());

    for(int sy = 0; sy < srcH; ++sy)
    {
        const auto srcSpan = source.row(sy);
        const std::byte* srcRow = srcSpan.data();

        for(int sx = 0; sx < srcW; ++sx)
        {
            int dx = sx;
            int dy = sy;

            switch(orientation)
            {
            case 2: // 水平翻转
                dx = srcW - 1 - sx;
                dy = sy;
                break;
            case 3: // 旋转 180°
                dx = srcW - 1 - sx;
                dy = srcH - 1 - sy;
                break;
            case 4: // 垂直翻转
                dx = sx;
                dy = srcH - 1 - sy;
                break;
            case 5: // 转置（沿主对角线翻转）
                dx = sy;
                dy = sx;
                break;
            case 6: // 顺时针旋转 90°
                dx = srcH - 1 - sy;
                dy = sx;
                break;
            case 7: // 反对角线转置
                dx = srcH - 1 - sy;
                dy = srcW - 1 - sx;
                break;
            case 8: // 逆时针旋转 90°（顺时针 270°）
                dx = sy;
                dy = srcW - 1 - sx;
                break;
            default:
                break;
            }

            std::byte* dstPixel = dst.mutableRow(dy).data() + static_cast<std::size_t>(dx) * bpp;
            const std::byte* srcPixel = srcRow + static_cast<std::size_t>(sx) * bpp;
            std::memcpy(dstPixel, srcPixel, bpp);
        }
    }

    dst.metadata() = std::move(source.metadata());
    return Result<ImageBuffer>::ok(std::move(dst));
}

// 按用户指定顺时针角度（0/90/180/270）与水平/垂直翻转变换图像像素（先旋转后翻转）
Result<ImageBuffer> ImageBuffer::applyUserTransform(
    ImageBuffer source,
    int rotationDegrees,
    bool flipHorizontal,
    bool flipVertical)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待执行几何变换的图像缓冲无效。"))
        );
    }

    // 规范化角度到 {0, 90, 180, 270}
    int normDeg = ((rotationDegrees % 360) + 360) % 360;
    if(normDeg != 0 && normDeg != 90 && normDeg != 180 && normDeg != 270)
    {
        normDeg = 0;
    }

    if(normDeg == 0 && !flipHorizontal && !flipVertical)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const std::size_t bpp = bytesPerPixel(source.pixelFormat());
    if(bpp == 0)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const int srcW = source.width();
    const int srcH = source.height();
    const bool swapsAxes = (normDeg == 90 || normDeg == 270);
    const int dstW = swapsAxes ? srcH : srcW;
    const int dstH = swapsAxes ? srcW : srcH;

    auto dstRes = ImageBuffer::allocate(dstW, dstH, source.pixelFormat(), source.bitDepth());
    if(!dstRes)
    {
        return dstRes;
    }

    ImageBuffer dst = std::move(dstRes.value());

    for(int sy = 0; sy < srcH; ++sy)
    {
        const std::byte* srcRow = source.row(sy).data();
        for(int sx = 0; sx < srcW; ++sx)
        {
            int dx = sx;
            int dy = sy;

            // 先执行顺时针旋转
            switch(normDeg)
            {
            case 90:
                dx = srcH - 1 - sy;
                dy = sx;
                break;
            case 180:
                dx = srcW - 1 - sx;
                dy = srcH - 1 - sy;
                break;
            case 270:
                dx = sy;
                dy = srcW - 1 - sx;
                break;
            default:
                break;
            }

            // 再执行水平 / 垂直翻转
            if(flipHorizontal)
            {
                dx = dstW - 1 - dx;
            }
            if(flipVertical)
            {
                dy = dstH - 1 - dy;
            }

            std::byte* dstPixel = dst.mutableRow(dy).data() + static_cast<std::size_t>(dx) * bpp;
            const std::byte* srcPixel = srcRow + static_cast<std::size_t>(sx) * bpp;
            std::memcpy(dstPixel, srcPixel, bpp);
        }
    }

    dst.metadata() = std::move(source.metadata());
    return Result<ImageBuffer>::ok(std::move(dst));
}

// 裁剪四周完全透明（alpha == 0）的边界像素；无 Alpha、全透明或无需裁剪时直接移动返回
Result<ImageBuffer> ImageBuffer::trimTransparentBorders(ImageBuffer source)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待裁剪透明边缘的图像缓冲无效。"))
        );
    }

    const PixelFormat fmt = source.pixelFormat();
    if(fmt != PixelFormat::Rgba8 && fmt != PixelFormat::Rgba16 && fmt != PixelFormat::RgbaF32)
    {
        // 无透明通道格式直接零拷贝移动返回
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const int width = source.width();
    const int height = source.height();
    int left = width;
    int top = height;
    int right = -1;
    int bottom = -1;

    // 扫描全部像素，求非完全透明像素的最小包围盒
    for(int y = 0; y < height; ++y)
    {
        const std::byte* rowData = source.row(y).data();
        for(int x = 0; x < width; ++x)
        {
            bool opaqueOrSemi = false;
            if(fmt == PixelFormat::Rgba8)
            {
                const auto* px = reinterpret_cast<const unsigned char*>(rowData) + static_cast<std::size_t>(x) * 4u;
                opaqueOrSemi = (px[3] != 0);
            }
            else if(fmt == PixelFormat::Rgba16)
            {
                const auto* px = reinterpret_cast<const std::uint16_t*>(rowData) + static_cast<std::size_t>(x) * 4u;
                opaqueOrSemi = (px[3] != 0);
            }
            else
            {
                const auto* px = reinterpret_cast<const float*>(rowData) + static_cast<std::size_t>(x) * 4u;
                opaqueOrSemi = (px[3] > 0.0f);
            }

            if(!opaqueOrSemi)
            {
                continue;
            }

            if(x < left)
            {
                left = x;
            }
            if(x > right)
            {
                right = x;
            }
            if(y < top)
            {
                top = y;
            }
            if(y > bottom)
            {
                bottom = y;
            }
        }
    }

    // 全图完全透明或四周本就无透明留白时，直接零拷贝返回原缓冲
    if(right < 0 || (left == 0 && top == 0 && right == width - 1 && bottom == height - 1))
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    const int dstW = right - left + 1;
    const int dstH = bottom - top + 1;
    const std::size_t bpp = bytesPerPixel(fmt);

    auto dstRes = ImageBuffer::allocate(dstW, dstH, fmt, source.bitDepth());
    if(!dstRes)
    {
        return dstRes;
    }

    ImageBuffer dst = std::move(dstRes.value());
    const std::size_t copyBytes = static_cast<std::size_t>(dstW) * bpp;
    const std::size_t srcOffset = static_cast<std::size_t>(left) * bpp;

    for(int y = 0; y < dstH; ++y)
    {
        const std::byte* srcRow = source.row(top + y).data() + srcOffset;
        std::byte* dstRow = dst.mutableRow(y).data();
        std::memcpy(dstRow, srcRow, copyBytes);
    }

    dst.metadata() = std::move(source.metadata());
    return Result<ImageBuffer>::ok(std::move(dst));
}

} // namespace jh
