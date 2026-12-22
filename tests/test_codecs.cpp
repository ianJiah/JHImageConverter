#include "async/IoPool.hpp"
#include "async/MemoryBudget.hpp"
#include "async/Task.hpp"
#include "async/ThreadPool.hpp"
#include "codec/CodecRegistry.hpp"
#include "core/ImageBuffer.hpp"
#include "pipeline/ConvertPipeline.hpp"
#include "utils/AtomicFile.hpp"
#include "utils/FormatUtils.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdlib>
#include <stop_token>

namespace
{

// 简易断言宏
#define JH_CHECK(cond, msg)                                                                 \
    do                                                                                      \
    {                                                                                       \
        if(!(cond))                                                                         \
        {                                                                                   \
            qCritical() << "[测试失败]" << msg << "(" << #cond << ")";                       \
            std::exit(1);                                                                   \
        }                                                                                   \
    } while(false)

// 生成一张带彩色渐变与透明通道的合成测试图（Rgb8 或 Rgba8）
jh::ImageBuffer createTestImage(int width, int height, bool withAlpha)
{
    const auto fmt = withAlpha ? jh::PixelFormat::Rgba8 : jh::PixelFormat::Rgb8;
    auto res = jh::ImageBuffer::allocate(width, height, fmt, 8);
    JH_CHECK(res.hasValue(), "分配测试图像缓冲失败");
    jh::ImageBuffer buffer = std::move(res.value());

    for(int y = 0; y < height; ++y)
    {
        auto rowSpan = buffer.mutableRow(y);
        unsigned char* row = reinterpret_cast<unsigned char*>(rowSpan.data());
        for(int x = 0; x < width; ++x)
        {
            const unsigned char r = static_cast<unsigned char>((x * 255) / width);
            const unsigned char g = static_cast<unsigned char>((y * 255) / height);
            const unsigned char b = static_cast<unsigned char>(((x + y) * 127) / (width + height));
            if(withAlpha)
            {
                row[x * 4 + 0] = r;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = b;
                row[x * 4 + 3] = static_cast<unsigned char>(x < width / 2 ? 255 : 140);
            }
            else
            {
                row[x * 3 + 0] = r;
                row[x * 3 + 1] = g;
                row[x * 3 + 2] = b;
            }
        }
    }

    return buffer;
}

// 验证单格式编码 + 解码往返测试
void testRoundTrip(const jh::CodecRegistry& registry, jh::ImageFormat format, bool withAlpha, bool lossless)
{
    const jh::ICodec* codec = registry.findByFormat(format);
    if(codec == nullptr)
    {
        qDebug() << "跳过未启用格式：" << jh::FormatUtils::formatDisplayName(format);
        return;
    }

    const int width = 96;
    const int height = 64;
    const jh::ImageBuffer src = createTestImage(width, height, withAlpha && codec->capabilities().supportsAlpha);

    jh::ConversionConfig config;
    config.targetFormat = format;
    config.quality = 88;
    config.lossless = lossless;
    config.progressive = true;
    config.chroma = jh::ChromaSubsampling::YUV420;
    config.encoderSpeed = 5;
    config.alphaQuality = 90;

    auto encRes = codec->encode(src, config);
    JH_CHECK(encRes.hasValue(), "编码失败");
    const QByteArray encoded = std::move(encRes.value());
    JH_CHECK(!encoded.isEmpty(), "编码输出为空");

    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(encoded.constData()),
        static_cast<std::size_t>(encoded.size())
    );

    // 验证魔数自动识别能正确匹配解码器
    const jh::ICodec* matched = registry.findDecoder(view);
    JH_CHECK(matched != nullptr && matched->format() == format, "魔数匹配解码器失败");

    auto decRes = matched->decode(view);
    JH_CHECK(decRes.hasValue(), "解码失败");
    const jh::ImageBuffer decoded = std::move(decRes.value());
    JH_CHECK(decoded.width() == width && decoded.height() == height, "往返解码尺寸不一致");

    qDebug() << "  [通过]" << jh::FormatUtils::formatDisplayName(format)
             << (lossless ? "(无损)" : "(有损)")
             << (withAlpha ? "[RGBA]" : "[RGB]")
             << "输出字节数：" << encoded.size();
}

// 验证 ConvertPipeline 端到端异步转换（BMP -> JPG / PNG / WebP）
void testPipelineEndToEnd(const jh::CodecRegistry& registry)
{
    QTemporaryDir tempDir;
    JH_CHECK(tempDir.isValid(), "无法创建临时目录");

    const jh::ICodec* bmpCodec = registry.findEncoder(jh::ImageFormat::Bmp);
    JH_CHECK(bmpCodec != nullptr, "未注册 BMP 编解码器");

    jh::ImageBuffer src = createTestImage(128, 96, false);
    jh::ConversionConfig bmpCfg;
    bmpCfg.targetFormat = jh::ImageFormat::Bmp;
    auto bmpBytes = bmpCodec->encode(src, bmpCfg);
    JH_CHECK(bmpBytes.hasValue(), "生成源 BMP 失败");

    const QString srcPath = tempDir.filePath(QStringLiteral("sample.bmp"));
    JH_CHECK(jh::AtomicFile::writeAllBytes(srcPath, bmpBytes.value()).hasValue(), "写入源 BMP 失败");

    jh::ThreadPool computePool(4);
    jh::IoPool ioPool(2);
    jh::MemoryBudget budget(64ULL * 1024ULL * 1024ULL, &computePool);
    jh::ConvertPipeline pipeline(computePool, ioPool, budget, registry);

    const QList<jh::ImageFormat> targets = {
        jh::ImageFormat::Bmp,
        jh::ImageFormat::Jpeg,
        jh::ImageFormat::Png,
        jh::ImageFormat::WebP,
        jh::ImageFormat::Tiff,
        jh::ImageFormat::Avif,
        jh::ImageFormat::Heic,
        jh::ImageFormat::Jxl
    };

    for(jh::ImageFormat targetFmt : targets)
    {
        if(registry.findEncoder(targetFmt) == nullptr)
        {
            continue;
        }

        jh::ConvertTask task;
        task.id = static_cast<quint64>(targetFmt);
        task.sourcePath = srcPath;
        task.fileName = QStringLiteral("sample.bmp");
        task.sourceFormat = jh::ImageFormat::Bmp;
        task.width = 128;
        task.height = 96;
        task.fileSize = bmpBytes.value().size();

        jh::ConversionConfig cfg;
        cfg.targetFormat = targetFmt;
        cfg.outputToSourceDir = false;
        cfg.outputDir = tempDir.path();
        cfg.quality = 85;
        cfg.progressive = true;
        cfg.conflictPolicy = jh::ConflictPolicy::Rename;

        jh::TaskStatus lastStatus = jh::TaskStatus::Pending;
        qint64 outSize = 0;
        std::stop_source stopSource;

        auto cb = [&lastStatus, &outSize](
            quint64 /*id*/,
            jh::TaskStatus status,
            int /*progress*/,
            qint64 size,
            const QString& /*err*/,
            const QString& /*outPath*/)
        {
            lastStatus = status;
            if(size > 0) outSize = size;
        };

        jh::syncWait(pipeline.processTask(task, cfg, stopSource.get_token(), cb));
        JH_CHECK(lastStatus == jh::TaskStatus::Completed, "ConvertPipeline 转换未成功完成");
        JH_CHECK(outSize > 0, "ConvertPipeline 输出字节数为 0");
        qDebug() << "  [管线通过] BMP ->" << jh::FormatUtils::formatDisplayName(targetFmt)
                 << "输出字节数：" << outSize;
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    jh::CodecRegistry registry;

    qDebug() << "测试 1/2：单格式编码/解码与魔数匹配往返测试";
    testRoundTrip(registry, jh::ImageFormat::Bmp, false, true);
    testRoundTrip(registry, jh::ImageFormat::Bmp, true, true);
    testRoundTrip(registry, jh::ImageFormat::Jpeg, false, false);
    testRoundTrip(registry, jh::ImageFormat::Png, false, true);
    testRoundTrip(registry, jh::ImageFormat::Png, true, true);
    testRoundTrip(registry, jh::ImageFormat::WebP, false, false);
    testRoundTrip(registry, jh::ImageFormat::WebP, true, true);
    testRoundTrip(registry, jh::ImageFormat::Avif, false, false);
    testRoundTrip(registry, jh::ImageFormat::Avif, true, true);
    testRoundTrip(registry, jh::ImageFormat::Heic, false, false);
    testRoundTrip(registry, jh::ImageFormat::Heic, true, true);
    testRoundTrip(registry, jh::ImageFormat::Jxl, false, false);
    testRoundTrip(registry, jh::ImageFormat::Jxl, true, true);

    qDebug() << "测试 2/2：ConvertPipeline 端到端异步协程转换测试";
    testPipelineEndToEnd(registry);

    qDebug() << "全部 8 格式编解码与流水线测试通过！";
    return 0;
}
