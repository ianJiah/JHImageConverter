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

// 跨平台分配对齐内存（Windows 下兼容 MSVC 与 MinGW）
std::byte* allocateAligned(std::size_t size, std::size_t alignment) noexcept
{
#ifdef _WIN32
    return static_cast<std::byte*>(_aligned_malloc(size, alignment));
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

} // namespace jh
