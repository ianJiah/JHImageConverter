#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <span>

namespace jh
{

// 64 字节对齐的统一图像像素缓冲：满足 AVX2 / AVX-512 SIMD 指令对齐要求，仅支持移动语义避免大内存拷贝
class ImageBuffer
{
public:
    static constexpr std::size_t kAlignment = 64; // 像素缓冲区字节对齐粒度

    // 默认构造空缓冲区
    ImageBuffer() noexcept = default;

    // 析构并释放对齐内存
    ~ImageBuffer() noexcept;

    // 禁止拷贝构造与拷贝赋值，强制通过 std::move 转移像素缓冲所有权
    ImageBuffer(const ImageBuffer&) = delete;
    ImageBuffer& operator=(const ImageBuffer&) = delete;

    // 移动构造
    ImageBuffer(ImageBuffer&& other) noexcept;

    // 移动赋值
    ImageBuffer& operator=(ImageBuffer&& other) noexcept;

    // 静态工厂：分配指定宽高、像素排布与位深的 64 字节对齐缓冲区
    static Result<ImageBuffer> allocate(int width, int height, PixelFormat format, int bitDepth = 8);

    // 释放当前缓冲区并重置元数据
    void reset() noexcept;

    // 是否持有有效像素内存
    bool isValid() const noexcept
    {
        return m_data != nullptr && m_width > 0 && m_height > 0;
    }

    // 获取图像宽度（像素）
    int width() const noexcept
    {
        return m_width;
    }

    // 获取图像高度（像素）
    int height() const noexcept
    {
        return m_height;
    }

    // 获取单行字节步长（已按 64 字节对齐）
    std::size_t stride() const noexcept
    {
        return m_stride;
    }

    // 获取像素排布格式
    PixelFormat pixelFormat() const noexcept
    {
        return m_pixelFormat;
    }

    // 获取每通道位深
    int bitDepth() const noexcept
    {
        return m_bitDepth;
    }

    // 获取分配的总字节数
    std::size_t byteSize() const noexcept
    {
        return m_byteSize;
    }

    // 获取只读像素视图
    std::span<const std::byte> bytes() const noexcept
    {
        return {m_data, m_byteSize};
    }

    // 获取可写像素视图
    std::span<std::byte> mutableBytes() noexcept
    {
        return {m_data, m_byteSize};
    }

    // 获取指定行的只读字节视图
    std::span<const std::byte> row(int y) const noexcept
    {
        return {m_data + static_cast<std::size_t>(y) * m_stride, m_stride};
    }

    // 获取指定行的可写字节视图
    std::span<std::byte> mutableRow(int y) noexcept
    {
        return {m_data + static_cast<std::size_t>(y) * m_stride, m_stride};
    }

    // 访问元数据（只读）
    const ImageMetadata& metadata() const noexcept
    {
        return m_metadata;
    }

    // 访问元数据（可写）
    ImageMetadata& metadata() noexcept
    {
        return m_metadata;
    }

    // 计算指定像素格式的每像素字节数
    static std::size_t bytesPerPixel(PixelFormat format) noexcept;

    // 将 16-bit 图像缓冲安全降采样为 8-bit（若已为 8-bit 则直接移动返回，零拷贝）
    static Result<ImageBuffer> to8Bit(ImageBuffer source);

    // 按 EXIF Orientation 标签（1~8）旋转或翻转图像像素（1 或非法值直接移动返回）
    static Result<ImageBuffer> applyExifOrientation(ImageBuffer source, int orientation);

    // 按用户指定顺时针角度（0/90/180/270）与水平/垂直翻转变换图像像素（先旋转后翻转）
    static Result<ImageBuffer> applyUserTransform(
        ImageBuffer source,
        int rotationDegrees,
        bool flipHorizontal,
        bool flipVertical
    );

    // 裁剪四周完全透明（alpha == 0）的边界像素；无 Alpha、全透明或无需裁剪时直接移动返回
    static Result<ImageBuffer> trimTransparentBorders(ImageBuffer source);

private:
    std::byte* m_data = nullptr;                        // 64 字节对齐像素内存首地址
    std::size_t m_byteSize = 0;                         // 实际分配的总字节数
    std::size_t m_stride = 0;                           // 单行字节步长
    int m_width = 0;                                    // 图像宽度（像素）
    int m_height = 0;                                   // 图像高度（像素）
    int m_bitDepth = 8;                                 // 每通道位深
    PixelFormat m_pixelFormat = PixelFormat::Unknown;   // 像素排布格式
    ImageMetadata m_metadata;                           // 随图像流转的元数据块
};

} // namespace jh
