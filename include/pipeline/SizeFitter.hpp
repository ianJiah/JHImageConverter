#pragma once

#include "codec/ICodec.hpp"
#include "core/ImageBuffer.hpp"
#include "core/Result.hpp"
#include "core/Types.hpp"

#include <QByteArray>
#include <QSize>

#include <stop_token>

namespace jh
{

// 目标文件大小自适应拟合结果
struct SizeFitResult
{
    QByteArray encodedBytes;        // 最终编码字节流
    int finalQuality = 0;           // 最终采用的编码质量
    QSize finalSize;                // 最终输出的图像尺寸
    bool metLimit = true;           // 是否已满足目标体积上限
    bool adjusted = false;          // 是否为了达标而调整过质量或尺寸
};

// 目标文件大小拟合器（全内存迭代，避免多余写盘）：
// 超上限时先降质量再等比缩小；达标后在 [fits, tooLarge] 区间二分回升质量，尽量保留最高画质
class SizeFitter
{
public:
    static constexpr int kMinFittedQuality = 50;        // 允许缩放时的最低质量保底
    static constexpr int kMinKeptPixelsQuality = 10;    // 禁止缩放时的最低质量保底
    static constexpr int kMinFittedLongEdge = 640;      // 自动缩小尺寸时的长边保底（像素）
    static constexpr int kMaxBinarySearchSteps = 7;     // 质量回升二分查找最大轮数

    // 判断指定格式是否支持通过调整有损质量参数明显控制体积
    static bool isLossyQualityFormat(ImageFormat format) noexcept;

    // 在内存中反复编码拟合，尽量使输出字节数不超过 maxBytes
    static Result<SizeFitResult> fitToSize(
        const ICodec& encoder,
        const ImageBuffer& source,
        const ConversionConfig& baseConfig,
        qint64 maxBytes,
        bool keepPixels = false,
        std::stop_token stopToken = {}
    );
};

} // namespace jh
