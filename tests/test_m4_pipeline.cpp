#include "async/IoPool.hpp"
#include "async/MemoryBudget.hpp"
#include "async/Task.hpp"
#include "async/ThreadPool.hpp"
#include "codec/CodecRegistry.hpp"
#include "core/ImageBuffer.hpp"
#include "pipeline/ColorManager.hpp"
#include "pipeline/ConvertPipeline.hpp"
#include "pipeline/ImageResizer.hpp"
#include "pipeline/MetadataService.hpp"
#include "pipeline/OutputReservation.hpp"
#include "pipeline/SizeFitter.hpp"
#include "utils/AtomicFile.hpp"
#include "utils/FormatUtils.hpp"

#ifdef JH_ENABLE_EXIV2
#include <exiv2/exiv2.hpp>
#endif

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>

#include <cstdlib>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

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

// 生成合成 RGB/RGBA 渐变测试图像
jh::ImageBuffer createSampleBuffer(int width, int height, bool withAlpha)
{
    auto alloc = jh::ImageBuffer::allocate(
        width,
        height,
        withAlpha ? jh::PixelFormat::Rgba8 : jh::PixelFormat::Rgb8,
        8
    );
    JH_CHECK(alloc.hasValue(), "分配测试图像缓冲失败");
    jh::ImageBuffer buf = std::move(alloc.value());

    for(int y = 0; y < height; ++y)
    {
        auto span = buf.mutableRow(y);
        unsigned char* row = reinterpret_cast<unsigned char*>(span.data());
        for(int x = 0; x < width; ++x)
        {
            const unsigned char r = static_cast<unsigned char>((x * 255) / width);
            const unsigned char g = static_cast<unsigned char>((y * 255) / height);
            const unsigned char b = static_cast<unsigned char>(128);
            if(withAlpha)
            {
                row[x * 4 + 0] = r;
                row[x * 4 + 1] = g;
                row[x * 4 + 2] = b;
                row[x * 4 + 3] = static_cast<unsigned char>(x < width / 2 ? 255 : 100);
            }
            else
            {
                row[x * 3 + 0] = r;
                row[x * 3 + 1] = g;
                row[x * 3 + 2] = b;
            }
        }
    }

    return buf;
}

// 测试 Little CMS 2 色彩空间转换（sRGB -> Display P3 -> Adobe RGB）与 Alpha 保留
void testColorManager()
{
    qDebug() << "测试 1/4：ColorManager (lcms2) ICC 转换与 Alpha 保留";
    jh::ImageBuffer img = createSampleBuffer(64, 48, true);
    const unsigned char origAlphaRight = std::to_integer<unsigned char>(img.row(10)[50 * 4 + 3]);

    jh::ConversionConfig p3Cfg;
    p3Cfg.colorSpace = jh::ColorSpaceTarget::DisplayP3;
    p3Cfg.renderingIntent = jh::RenderingIntent::Perceptual;
    p3Cfg.blackPointCompensation = true;

    auto p3Res = jh::ColorManager::transform(std::move(img), p3Cfg);
    JH_CHECK(p3Res.hasValue(), "sRGB -> Display P3 色彩转换失败");
    jh::ImageBuffer p3Img = std::move(p3Res.value());
    JH_CHECK(!p3Img.metadata().iccProfile.empty(), "未生成 Display P3 ICC 配置字节");
    const unsigned char afterAlphaRight = std::to_integer<unsigned char>(p3Img.row(10)[50 * 4 + 3]);
    JH_CHECK(origAlphaRight == afterAlphaRight, "色彩转换破坏了 Alpha 通道");

    jh::ConversionConfig adobeCfg;
    adobeCfg.colorSpace = jh::ColorSpaceTarget::AdobeRGB;
    adobeCfg.renderingIntent = jh::RenderingIntent::RelativeColorimetric;
    auto adobeRes = jh::ColorManager::transform(std::move(p3Img), adobeCfg);
    JH_CHECK(adobeRes.hasValue(), "Display P3 -> Adobe RGB 色彩转换失败");
    JH_CHECK(!adobeRes.value().metadata().iccProfile.empty(), "未生成 Adobe RGB ICC 配置字节");
}

// 测试 ImageResizer 四种缩放模式与四种插值算法
void testImageResizer()
{
    qDebug() << "测试 2/4：ImageResizer 缩放模式与 Lanczos3/Bicubic/Bilinear/Nearest";
    jh::ConversionConfig cfg;
    cfg.resizeMode = jh::ResizeMode::LongEdge;
    cfg.targetWidth = 100;
    const QSize s1 = jh::ImageResizer::calculateTargetSize(200, 100, cfg);
    JH_CHECK(s1 == QSize(100, 50), "LongEdge 缩放尺寸计算错误");

    cfg.resizeMode = jh::ResizeMode::Percentage;
    cfg.scalePercent = 50;
    const QSize s2 = jh::ImageResizer::calculateTargetSize(200, 100, cfg);
    JH_CHECK(s2 == QSize(100, 50), "Percentage 缩放尺寸计算错误");

    cfg.resizeMode = jh::ResizeMode::FitBox;
    cfg.targetWidth = 80;
    cfg.targetHeight = 80;
    const QSize s3 = jh::ImageResizer::calculateTargetSize(200, 100, cfg);
    JH_CHECK(s3 == QSize(80, 40), "FitBox 缩放尺寸计算错误");

    const jh::ResampleFilter filters[] = {
        jh::ResampleFilter::Lanczos3,
        jh::ResampleFilter::Bicubic,
        jh::ResampleFilter::Bilinear,
        jh::ResampleFilter::Nearest
    };

    for(jh::ResampleFilter filter : filters)
    {
        jh::ImageBuffer src = createSampleBuffer(120, 80, true);
        auto res = jh::ImageResizer::resizeTo(src, 60, 40, filter);
        JH_CHECK(res.hasValue(), "重采样执行失败");
        JH_CHECK(res.value().width() == 60 && res.value().height() == 40, "重采样输出尺寸不正确");
    }
}

// 测试 TIFF 编解码与 ICC 透传
void testTiffCodec(const jh::CodecRegistry& registry)
{
    qDebug() << "测试 3/4：TiffCodec 编解码往返与 ICC 透传";
    const jh::ICodec* tiff = registry.findByFormat(jh::ImageFormat::Tiff);
    if(tiff == nullptr)
    {
        qDebug() << "跳过：未启用 libtiff";
        return;
    }

    jh::ImageBuffer src = createSampleBuffer(80, 60, true);
    auto iccRes = jh::ColorManager::buildTargetProfileBytes(jh::ColorSpaceTarget::DisplayP3);
    JH_CHECK(iccRes.hasValue(), "生成 Display P3 ICC 失败");
    src.metadata().iccProfile = std::move(iccRes.value());

    jh::ConversionConfig cfg;
    cfg.targetFormat = jh::ImageFormat::Tiff;
    cfg.keepIcc = true;

    auto encRes = tiff->encode(src, cfg);
    JH_CHECK(encRes.hasValue(), "TIFF 编码失败");
    const QByteArray bytes = std::move(encRes.value());
    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(bytes.constData()),
        static_cast<std::size_t>(bytes.size())
    );

    const jh::ICodec* matched = registry.findDecoder(view);
    JH_CHECK(matched != nullptr && matched->format() == jh::ImageFormat::Tiff, "TIFF 魔数识别失败");

    auto decRes = matched->decode(view);
    JH_CHECK(decRes.hasValue(), "TIFF 解码失败");
    JH_CHECK(decRes.value().width() == 80 && decRes.value().height() == 60, "TIFF 解码尺寸不一致");
    JH_CHECK(decRes.value().pixelFormat() == jh::PixelFormat::Rgba8, "TIFF 未保留 Alpha 通道");
    JH_CHECK(!decRes.value().metadata().iccProfile.empty(), "TIFF 未透传 ICC 配置文件");
    qDebug() << "  [通过] TIFF RGBA+ICC 往返，字节数：" << bytes.size();
}

// 测试 Exiv2 元数据迁移与 GPS 精准剥离
void testMetadataService(const jh::CodecRegistry& registry)
{
    qDebug() << "测试 4/4：MetadataService (Exiv2) EXIF 保留与 GPS 剥离";
    if(!jh::MetadataService::isExiv2Enabled())
    {
        qDebug() << "跳过：未启用 Exiv2";
        return;
    }

#ifdef JH_ENABLE_EXIV2
    const jh::ICodec* jpg = registry.findByFormat(jh::ImageFormat::Jpeg);
    JH_CHECK(jpg != nullptr, "需要 JPEG 编解码器以验证 Exiv2");

    jh::ImageBuffer img = createSampleBuffer(64, 48, false);
    jh::ConversionConfig jpgCfg;
    jpgCfg.targetFormat = jh::ImageFormat::Jpeg;
    jpgCfg.quality = 85;
    auto baseJpgRes = jpg->encode(img, jpgCfg);
    JH_CHECK(baseJpgRes.hasValue(), "生成测试 JPEG 失败");
    const QByteArray cleanTargetJpg = baseJpgRes.value();
    QByteArray srcJpg = cleanTargetJpg;

    // 向源 JPEG 写入模拟相机型号 EXIF 与 GPS 坐标
    {
        auto exivImg = Exiv2::ImageFactory::open(
            reinterpret_cast<const Exiv2::byte*>(srcJpg.constData()),
            static_cast<std::size_t>(srcJpg.size())
        );
        exivImg->readMetadata();
        Exiv2::ExifData exif;
        exif["Exif.Image.Make"] = "JHCamera";
        exif["Exif.GPSInfo.GPSLatitudeRef"] = "N";
        exivImg->setExifData(exif);
        exivImg->writeMetadata();
        auto& io = exivImg->io();
        io.open();
        io.seek(0, Exiv2::BasicIo::beg);
        const Exiv2::DataBuf buf = io.read(io.size());
        io.close();
        srcJpg = QByteArray(reinterpret_cast<const char*>(buf.c_data()), static_cast<qsizetype>(buf.size()));
    }

    // 勾选保留 EXIF 但剥离 GPS
    jh::ConversionConfig metaCfg;
    metaCfg.keepExif = true;
    metaCfg.keepGps = false;
    metaCfg.keepXmp = false;

    const std::span<const std::byte> srcView(
        reinterpret_cast<const std::byte*>(srcJpg.constData()),
        static_cast<std::size_t>(srcJpg.size())
    );
    QByteArray outJpg = jh::MetadataService::apply(srcView, cleanTargetJpg, metaCfg);

    auto verifyImg = Exiv2::ImageFactory::open(
        reinterpret_cast<const Exiv2::byte*>(outJpg.constData()),
        static_cast<std::size_t>(outJpg.size())
    );
    verifyImg->readMetadata();
    const auto& outExif = verifyImg->exifData();
    JH_CHECK(outExif.findKey(Exiv2::ExifKey("Exif.Image.Make")) != outExif.end(), "未能保留 EXIF 相机信息");
    JH_CHECK(outExif.findKey(Exiv2::ExifKey("Exif.GPSInfo.GPSLatitudeRef")) == outExif.end(), "未能剥离 GPS 隐私信息");
    qDebug() << "  [通过] Exiv2 EXIF 保留 + GPS 精准剥离验证通过！";
#endif
}

// 测试 16-bit 降采样、EXIF 方向旋转与透明图转 JPG 白底合成
void testBatchOneFixes(const jh::CodecRegistry& registry)
{
    qDebug() << "测试 5/5：16-bit 安全降采样、EXIF Orientation 像素旋转与透明转 JPG 白底合成";

    // 1. 验证 Rgb16 -> Rgb8 四舍五入降采样与元数据保留
    auto buf16Res = jh::ImageBuffer::allocate(2, 1, jh::PixelFormat::Rgb16, 16);
    JH_CHECK(buf16Res.hasValue(), "分配 Rgb16 缓冲失败");
    jh::ImageBuffer buf16 = std::move(buf16Res.value());
    auto* p16 = reinterpret_cast<std::uint16_t*>(buf16.mutableRow(0).data());
    p16[0] = 0;     p16[1] = 32896; p16[2] = 65535;
    p16[3] = 25700; p16[4] = 51400; p16[5] = 257;
    buf16.metadata().iccProfile = {std::byte{1}, std::byte{2}, std::byte{3}};

    auto downRes = jh::ImageBuffer::to8Bit(std::move(buf16));
    JH_CHECK(downRes.hasValue(), "Rgb16 降采样为 Rgb8 失败");
    const jh::ImageBuffer& buf8 = downRes.value();
    JH_CHECK(buf8.pixelFormat() == jh::PixelFormat::Rgb8 && buf8.bitDepth() == 8, "降采样后格式或位深不正确");
    const auto* p8 = reinterpret_cast<const unsigned char*>(buf8.row(0).data());
    JH_CHECK(p8[0] == 0 && p8[1] == 128 && p8[2] == 255, "16-bit 降采样边界值计算错误");
    JH_CHECK(p8[3] == 100 && p8[4] == 200 && p8[5] == 1, "16-bit 降采样中值计算错误");
    JH_CHECK(buf8.metadata().iccProfile.size() == 3, "降采样未保留元数据 ICC");

    // 2. 验证 EXIF Orientation=6（顺时针 90°）与 Orientation=8（逆时针 90°）
    // 构造 2x1 图像：左像素红 (255,0,0)，右像素蓝 (0,0,255)
    auto makeOrientImg = []()
    {
        auto r = jh::ImageBuffer::allocate(2, 1, jh::PixelFormat::Rgb8, 8);
        JH_CHECK(r.hasValue(), "分配方向测试图失败");
        auto* row = reinterpret_cast<unsigned char*>(r.value().mutableRow(0).data());
        row[0] = 255; row[1] = 0; row[2] = 0;
        row[3] = 0;   row[4] = 0; row[5] = 255;
        return std::move(r.value());
    };

    auto rot6Res = jh::ImageBuffer::applyExifOrientation(makeOrientImg(), 6);
    JH_CHECK(rot6Res.hasValue(), "Orientation=6 旋转失败");
    JH_CHECK(rot6Res.value().width() == 1 && rot6Res.value().height() == 2, "Orientation=6 尺寸未交换");
    JH_CHECK(std::to_integer<unsigned char>(rot6Res.value().row(0)[0]) == 255, "Orientation=6 顶部像素应为红色");
    JH_CHECK(std::to_integer<unsigned char>(rot6Res.value().row(1)[2]) == 255, "Orientation=6 底部像素应为蓝色");

    auto rot8Res = jh::ImageBuffer::applyExifOrientation(makeOrientImg(), 8);
    JH_CHECK(rot8Res.hasValue(), "Orientation=8 旋转失败");
    JH_CHECK(rot8Res.value().width() == 1 && rot8Res.value().height() == 2, "Orientation=8 尺寸未交换");
    JH_CHECK(std::to_integer<unsigned char>(rot8Res.value().row(0)[2]) == 255, "Orientation=8 顶部像素应为蓝色");
    JH_CHECK(std::to_integer<unsigned char>(rot8Res.value().row(1)[0]) == 255, "Orientation=8 底部像素应为红色");

    // 3. 验证透明 RGBA 图像转 JPEG 默认合成纯白背景
    const jh::ICodec* jpg = registry.findByFormat(jh::ImageFormat::Jpeg);
    if(jpg != nullptr)
    {
        auto alphaRes = jh::ImageBuffer::allocate(16, 16, jh::PixelFormat::Rgba8, 8);
        JH_CHECK(alphaRes.hasValue(), "分配透明测试图失败");
        jh::ImageBuffer alphaImg = std::move(alphaRes.value());
        for(int y = 0; y < 16; ++y)
        {
            auto* row = reinterpret_cast<unsigned char*>(alphaImg.mutableRow(y).data());
            for(int x = 0; x < 16; ++x)
            {
                // 全部为完全透明的纯黑色像素：若未合成白底则会解码为黑底
                row[x * 4 + 0] = 0;
                row[x * 4 + 1] = 0;
                row[x * 4 + 2] = 0;
                row[x * 4 + 3] = 0;
            }
        }

        jh::ConversionConfig jpgCfg;
        jpgCfg.targetFormat = jh::ImageFormat::Jpeg;
        jpgCfg.quality = 95;
        auto encRes = jpg->encode(alphaImg, jpgCfg);
        JH_CHECK(encRes.hasValue(), "透明图编码为 JPEG 失败");

        const QByteArray bytes = encRes.value();
        const std::span<const std::byte> view(
            reinterpret_cast<const std::byte*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size())
        );
        auto decRes = jpg->decode(view);
        JH_CHECK(decRes.hasValue(), "解码白底合成 JPEG 失败");
        const auto* px = reinterpret_cast<const unsigned char*>(decRes.value().row(8).data());
        JH_CHECK(px[8 * 3 + 0] >= 250 && px[8 * 3 + 1] >= 250 && px[8 * 3 + 2] >= 250,
            "透明像素转 JPEG 未合成白色背景");

#ifdef JH_ENABLE_EXIV2
        // 4. 验证 readOrientation 能正确读取 Exif.Image.Orientation=6
        QByteArray orientedJpg = bytes;
        {
            auto exivImg = Exiv2::ImageFactory::open(
                reinterpret_cast<const Exiv2::byte*>(orientedJpg.constData()),
                static_cast<std::size_t>(orientedJpg.size())
            );
            exivImg->readMetadata();
            Exiv2::ExifData exif;
            exif["Exif.Image.Orientation"] = uint16_t(6);
            exivImg->setExifData(exif);
            exivImg->writeMetadata();
            auto& io = exivImg->io();
            io.open();
            io.seek(0, Exiv2::BasicIo::beg);
            const Exiv2::DataBuf buf = io.read(io.size());
            io.close();
            orientedJpg = QByteArray(reinterpret_cast<const char*>(buf.c_data()), static_cast<qsizetype>(buf.size()));
        }
        const std::span<const std::byte> orientView(
            reinterpret_cast<const std::byte*>(orientedJpg.constData()),
            static_cast<std::size_t>(orientedJpg.size())
        );
        JH_CHECK(jh::MetadataService::readOrientation(orientView) == 6, "未能正确读取 EXIF Orientation=6");
#endif
    }

    qDebug() << "  [通过] 16-bit 降采样、EXIF 方向旋转、白底合成全部验证通过！";
}

// 测试第二批功能：保留原目录结构与 WebP ICC 读写
void testBatchTwoFeatures(const jh::CodecRegistry& registry)
{
    qDebug() << "测试 6/6：保留原目录结构与 WebP ICC 读写";

    // 1. 验证自定义输出目录下 preserveFolderStructure=true/false 的路径解析
    jh::ConversionConfig pathCfg;
    pathCfg.targetFormat = jh::ImageFormat::WebP;
    pathCfg.outputToSourceDir = false;
    pathCfg.outputDir = QStringLiteral("F:/out");
    pathCfg.preserveFolderStructure = true;
    bool skipped = false;
    const QString nestedPath = jh::ConvertPipeline::resolveOutputPath(
        QStringLiteral("F:/src/2025/trip/photo.jpg"),
        pathCfg,
        skipped,
        QStringLiteral("2025/trip/photo.jpg")
    );
    JH_CHECK(!skipped, "新输出路径不应被跳过");
    JH_CHECK(nestedPath.endsWith(QStringLiteral("/2025/trip/photo.webp")), "未正确保留子目录层级");

    pathCfg.preserveFolderStructure = false;
    const QString flatPath = jh::ConvertPipeline::resolveOutputPath(
        QStringLiteral("F:/src/2025/trip/photo.jpg"),
        pathCfg,
        skipped,
        QStringLiteral("2025/trip/photo.jpg")
    );
    JH_CHECK(flatPath == QStringLiteral("F:/out/photo.webp"), "关闭保留层级后应平铺到输出目录");

#ifdef JH_ENABLE_WEBPMUX
    // 2. 验证 WebP ICCP 配置文件写入与读取往返
    const jh::ICodec* webp = registry.findByFormat(jh::ImageFormat::WebP);
    if(webp != nullptr)
    {
        jh::ImageBuffer src = createSampleBuffer(32, 24, false);
        auto iccRes = jh::ColorManager::buildTargetProfileBytes(jh::ColorSpaceTarget::DisplayP3);
        JH_CHECK(iccRes.hasValue(), "生成 Display P3 ICC 失败");
        src.metadata().iccProfile = std::move(iccRes.value());

        jh::ConversionConfig webpCfg;
        webpCfg.targetFormat = jh::ImageFormat::WebP;
        webpCfg.quality = 85;
        webpCfg.keepIcc = true;

        auto encRes = webp->encode(src, webpCfg);
        JH_CHECK(encRes.hasValue(), "带 ICC 编码 WebP 失败");
        const QByteArray bytes = encRes.value();
        const std::span<const std::byte> view(
            reinterpret_cast<const std::byte*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size())
        );

        auto decRes = webp->decode(view);
        JH_CHECK(decRes.hasValue(), "解码带 ICC 的 WebP 失败");
        JH_CHECK(!decRes.value().metadata().iccProfile.empty(), "WebP 未能读取内嵌 ICCP 配置文件");
    }
#else
    (void)registry;
#endif

    qDebug() << "  [通过] 保留原目录结构与 WebP ICC 读写验证通过！";
}

// 测试 v0.4.0 新增能力：RGB 转灰度图、用户旋转/翻转、Lanczos2/Mitchell-Netravali/Area/Spline36 插值算法
void testV040ImageProcessing(const jh::CodecRegistry& registry)
{
    qDebug() << "[7] 测试灰度转换、旋转翻转与新增插值算法...";

    // 1. RGB8 色彩到灰度亮度顺序校验（白 > 绿 > 红 > 蓝 > 黑）
    auto rgbRes = jh::ImageBuffer::allocate(5, 1, jh::PixelFormat::Rgb8, 8);
    JH_CHECK(rgbRes.hasValue(), "分配灰度测试 RGB 缓冲失败");
    jh::ImageBuffer rgb = std::move(rgbRes.value());
    unsigned char* row = reinterpret_cast<unsigned char*>(rgb.mutableRow(0).data());
    const unsigned char colors[5][3] = {
        {255, 255, 255}, // 白
        {0, 255, 0},     // 绿
        {255, 0, 0},     // 红
        {0, 0, 255},     // 蓝
        {0, 0, 0}        // 黑
    };
    for(int i = 0; i < 5; ++i)
    {
        row[i * 3 + 0] = colors[i][0];
        row[i * 3 + 1] = colors[i][1];
        row[i * 3 + 2] = colors[i][2];
    }

    jh::ConversionConfig grayCfg;
    grayCfg.colorSpace = jh::ColorSpaceTarget::Grayscale;
    auto grayRes = jh::ColorManager::transform(std::move(rgb), grayCfg);
    JH_CHECK(grayRes.hasValue(), "RGB8 转灰度图失败");
    const jh::ImageBuffer& gray = grayRes.value();
    JH_CHECK(gray.pixelFormat() == jh::PixelFormat::Gray8, "灰度输出像素格式应为 Gray8");
    JH_CHECK(!gray.metadata().iccProfile.empty(), "灰度转换应生成灰度 ICC 配置");
    const unsigned char* g = reinterpret_cast<const unsigned char*>(gray.row(0).data());
    JH_CHECK(g[0] > g[1] && g[1] > g[2] && g[2] > g[3] && g[3] >= g[4], "灰度亮度顺序异常（应满足 白 > 绿 > 红 > 蓝 > 黑）");

    // 2. 验证 RGBA8 -> Gray8 与 16-bit RGB -> Gray16
    jh::ImageBuffer rgbaSrc = createSampleBuffer(16, 12, true);
    auto rgbaGray = jh::ColorManager::transform(std::move(rgbaSrc), grayCfg);
    JH_CHECK(rgbaGray.hasValue() && rgbaGray.value().pixelFormat() == jh::PixelFormat::Gray8, "RGBA8 转灰度失败");

    auto rgb16Res = jh::ImageBuffer::allocate(8, 6, jh::PixelFormat::Rgb16, 16);
    JH_CHECK(rgb16Res.hasValue(), "分配 16-bit RGB 缓冲失败");
    auto gray16Res = jh::ColorManager::transform(std::move(rgb16Res.value()), grayCfg);
    JH_CHECK(gray16Res.hasValue() && gray16Res.value().pixelFormat() == jh::PixelFormat::Gray16, "Rgb16 转 Gray16 失败");

    // 3. 验证所有已注册编码器均能正常编码 Gray8 输出
    const jh::ImageFormat allFormats[] = {
        jh::ImageFormat::Bmp,
        jh::ImageFormat::Jpeg,
        jh::ImageFormat::Png,
        jh::ImageFormat::WebP,
        jh::ImageFormat::Tiff,
        jh::ImageFormat::Avif,
        jh::ImageFormat::Heic,
        jh::ImageFormat::Jxl
    };
    jh::ImageBuffer grayImg = createSampleBuffer(32, 24, false);
    auto g32 = jh::ColorManager::transform(std::move(grayImg), grayCfg);
    JH_CHECK(g32.hasValue(), "构造 32x24 灰度图失败");
    for(jh::ImageFormat fmt : allFormats)
    {
        const jh::ICodec* codec = registry.findEncoder(fmt);
        if(codec == nullptr)
        {
            continue;
        }
        jh::ConversionConfig encCfg;
        encCfg.targetFormat = fmt;
        encCfg.quality = 80;
        encCfg.encoderSpeed = 8;
        auto encRes = codec->encode(g32.value(), encCfg);
        JH_CHECK(encRes.hasValue() && !encRes.value().isEmpty(), "编码器无法导出 Gray8 图像");
    }

    // 4. 验证用户旋转（90 / 180 / 270）与水平 / 垂直翻转
    auto markRes = jh::ImageBuffer::allocate(3, 2, jh::PixelFormat::Rgb8, 8);
    JH_CHECK(markRes.hasValue(), "分配旋转测试缓冲失败");
    jh::ImageBuffer mark = std::move(markRes.value());
    // 顶行红、绿、蓝；底行青、品、黄
    auto setPx = [](jh::ImageBuffer& b, int x, int y, unsigned char r, unsigned char gr, unsigned char bl)
    {
        unsigned char* p = reinterpret_cast<unsigned char*>(b.mutableRow(y).data()) + x * 3;
        p[0] = r; p[1] = gr; p[2] = bl;
    };
    auto getR = [](const jh::ImageBuffer& b, int x, int y) -> unsigned char
    {
        return reinterpret_cast<const unsigned char*>(b.row(y).data())[x * 3];
    };
    setPx(mark, 0, 0, 10, 0, 0);
    setPx(mark, 2, 0, 30, 0, 0);
    setPx(mark, 0, 1, 40, 0, 0);
    setPx(mark, 2, 1, 60, 0, 0);

    auto r90 = jh::ImageBuffer::applyUserTransform(std::move(mark), 90, false, false);
    JH_CHECK(r90.hasValue() && r90.value().width() == 2 && r90.value().height() == 3, "旋转 90° 尺寸交换失败");
    JH_CHECK(getR(r90.value(), 1, 0) == 10 && getR(r90.value(), 0, 2) == 60, "旋转 90° 像素映射错误");

    auto r270 = jh::ImageBuffer::applyUserTransform(std::move(r90.value()), 270, false, false);
    JH_CHECK(r270.hasValue() && r270.value().width() == 3 && r270.value().height() == 2, "旋转 270° 还原尺寸失败");
    JH_CHECK(getR(r270.value(), 0, 0) == 10 && getR(r270.value(), 2, 1) == 60, "旋转 90°+270° 未还原像素");

    auto fh = jh::ImageBuffer::applyUserTransform(std::move(r270.value()), 0, true, false);
    JH_CHECK(fh.hasValue() && getR(fh.value(), 0, 0) == 30 && getR(fh.value(), 2, 0) == 10, "水平翻转像素映射错误");

    auto fv = jh::ImageBuffer::applyUserTransform(std::move(fh.value()), 0, false, true);
    JH_CHECK(fv.hasValue() && getR(fv.value(), 0, 0) == 60 && getR(fv.value(), 2, 1) == 10, "垂直翻转像素映射错误");

    // 5. 验证新增著名插值算法：Lanczos2 / Mitchell-Netravali / Area / Spline36
    const jh::ImageBuffer sample = createSampleBuffer(64, 48, true);
    const jh::ResampleFilter newFilters[] = {
        jh::ResampleFilter::Lanczos2,
        jh::ResampleFilter::MitchellNetravali,
        jh::ResampleFilter::Area,
        jh::ResampleFilter::Spline36
    };
    for(jh::ResampleFilter f : newFilters)
    {
        auto downRes = jh::ImageResizer::resizeTo(sample, 24, 18, f);
        JH_CHECK(downRes.hasValue() && downRes.value().width() == 24 && downRes.value().height() == 18, "新增插值算法缩小失败");
        auto upRes = jh::ImageResizer::resizeTo(sample, 96, 72, f);
        JH_CHECK(upRes.hasValue() && upRes.value().width() == 96 && upRes.value().height() == 72, "新增插值算法放大失败");
    }

    // 6. 回归测试：携带灰度 ICC 配置的 RGB8/RGBA8 缓冲（如 TIFF/WebP 灰度图解码后）再次转灰度或转 sRGB 不应失败
    jh::ImageBuffer rgbWithGrayIcc = createSampleBuffer(16, 12, false);
    auto grayIccRes = jh::ColorManager::buildTargetProfileBytes(jh::ColorSpaceTarget::Grayscale);
    JH_CHECK(grayIccRes.hasValue() && !grayIccRes.value().empty(), "生成灰度 ICC 失败");
    rgbWithGrayIcc.metadata().iccProfile = grayIccRes.value();
    auto reGrayRes = jh::ColorManager::transform(std::move(rgbWithGrayIcc), grayCfg);
    JH_CHECK(reGrayRes.hasValue() && reGrayRes.value().pixelFormat() == jh::PixelFormat::Gray8,
             "携带灰度 ICC 的 RGB8 缓冲再次转灰度失败");

    jh::ImageBuffer rgbaWithGrayIcc = createSampleBuffer(16, 12, true);
    rgbaWithGrayIcc.metadata().iccProfile = grayIccRes.value();
    jh::ConversionConfig srgbCfg;
    srgbCfg.colorSpace = jh::ColorSpaceTarget::SRGB;
    auto reSrgbRes = jh::ColorManager::transform(std::move(rgbaWithGrayIcc), srgbCfg);
    JH_CHECK(reSrgbRes.hasValue() && reSrgbRes.value().pixelFormat() == jh::PixelFormat::Rgba8,
             "携带灰度 ICC 的 RGBA8 缓冲转 sRGB 失败");

    // 7. 灰度 TIFF / WebP 往返解码后再转灰度回归测试
    const jh::ImageFormat roundTripFmts[] = { jh::ImageFormat::Tiff, jh::ImageFormat::WebP };
    for(jh::ImageFormat rtFmt : roundTripFmts)
    {
        const jh::ICodec* rtCodec = registry.findEncoder(rtFmt);
        if(rtCodec == nullptr)
        {
            continue;
        }
        jh::ConversionConfig encCfg;
        encCfg.targetFormat = rtFmt;
        encCfg.quality = 85;
        encCfg.keepIcc = true;
        auto encRes = rtCodec->encode(g32.value(), encCfg);
        JH_CHECK(encRes.hasValue(), "编码灰度往返图像失败");
        const QByteArray bytes = encRes.value();
        auto decRes = rtCodec->decode({
            reinterpret_cast<const std::byte*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size())
        });
        JH_CHECK(decRes.hasValue(), "解码灰度往返图像失败");
        auto secondGray = jh::ColorManager::transform(std::move(decRes.value()), grayCfg);
        JH_CHECK(secondGray.hasValue() && secondGray.value().pixelFormat() == jh::PixelFormat::Gray8,
                 "灰度 TIFF/WebP 再次转灰度失败");
    }

    qDebug() << "  [通过] 灰度转换、旋转翻转与新增插值算法全部验证通过！";
}

// 测试第三批功能：输出路径并发预留表、格式最大边长钳制、透明边缘裁剪
void testBatchThreeFeatures(const jh::CodecRegistry& registry)
{
    qDebug() << "[8] 测试输出路径并发预留表、格式最大边长钳制与透明边缘裁剪...";

    // 1. 输出路径并发预留表：多线程竞态、回滚清理、共享空目录回收与 Overwrite 保护
    {
        QTemporaryDir tempDir;
        JH_CHECK(tempDir.isValid(), "无法创建并发预留测试临时目录");

        jh::OutputReservation reservation;
        jh::ConversionConfig cfg;
        cfg.targetFormat = jh::ImageFormat::WebP;
        cfg.outputToSourceDir = false;
        cfg.outputDir = tempDir.filePath(QStringLiteral("out"));
        cfg.conflictPolicy = jh::ConflictPolicy::Rename;

        // 1a. 同名异扩展名并发分配，必须得到互不冲突的路径
        bool skipA = false;
        bool skipB = false;
        jh::OutputLease leaseA = reservation.allocate(tempDir.filePath(QStringLiteral("dir1/same.png")), cfg, skipA);
        jh::OutputLease leaseB = reservation.allocate(tempDir.filePath(QStringLiteral("dir2/same.jpg")), cfg, skipB);
        JH_CHECK(!skipA && !skipB && leaseA && leaseB, "并发预留不应失败或跳过");
        JH_CHECK(leaseA.path() != leaseB.path(), "同名异源并发分配必须获得不同输出路径");
        JH_CHECK(reservation.reservedCount() == 2, "预留表当前应持有 2 条记录");

        // 1b. 模拟 leaseA 写出半成品后失败回滚，文件被删除但 leaseB 仍在同一目录下所以目录不被删除
        JH_CHECK(jh::AtomicFile::writeAllBytes(leaseA.path(), QByteArray("partial")).hasValue(), "写入模拟半成品失败");
        JH_CHECK(QFileInfo::exists(leaseA.path()), "半成品文件应存在");
        leaseA.rollback();
        JH_CHECK(!QFileInfo::exists(leaseA.path()), "回滚后应清理独占半成品文件");
        JH_CHECK(QDir(cfg.outputDir).exists(), "同目录仍有在途租约时不应删除目录");
        JH_CHECK(reservation.reservedCount() == 1, "回滚后应剩余 1 条预留");

        // 1c. leaseB 也回滚，此时新建目录彻底变空，应被自动回收
        leaseB.rollback();
        JH_CHECK(reservation.reservedCount() == 0, "全部回滚后预留表应为空");
        JH_CHECK(!QDir(cfg.outputDir).exists(), "全部租约失败且目录为空时应自动回收新建目录");
        JH_CHECK(reservation.trackedDirectoryCount() == 0, "目录回收后不应残留追踪记录");

        // 1d. Overwrite 模式下原本已存在的文件在回滚时绝不能被误删
        const QString existingFile = tempDir.filePath(QStringLiteral("existing.webp"));
        JH_CHECK(jh::AtomicFile::writeAllBytes(existingFile, QByteArray("keep-me")).hasValue(), "创建已有文件失败");
        jh::ConversionConfig overwriteCfg = cfg;
        overwriteCfg.outputDir = tempDir.path();
        overwriteCfg.conflictPolicy = jh::ConflictPolicy::Overwrite;
        bool skipOw = false;
        jh::OutputLease leaseOw = reservation.allocate(tempDir.filePath(QStringLiteral("existing.png")), overwriteCfg, skipOw);
        JH_CHECK(!skipOw && leaseOw && leaseOw.path() == existingFile, "Overwrite 应命中已有文件");
        leaseOw.rollback();
        JH_CHECK(QFileInfo::exists(existingFile), "Overwrite 原有文件在回滚时绝不能被删除");
        JH_CHECK(reservation.reservedCount() == 0, "Overwrite 回滚后应释放预留");

        // 1e. 8 线程并发抢占同一输出名，必须全部唯一且无泄漏
        const QString raceDir = tempDir.filePath(QStringLiteral("race"));
        jh::ConversionConfig raceCfg = cfg;
        raceCfg.outputDir = raceDir;
        std::mutex collectMutex;
        QSet<QString> allocatedPaths;
        std::vector<jh::OutputLease> raceLeases;
        std::vector<std::thread> threads;
        threads.reserve(8);
        for(int i = 0; i < 8; ++i)
        {
            threads.emplace_back([&, i]()
            {
                bool s = false;
                jh::OutputLease lease = reservation.allocate(
                    tempDir.filePath(QStringLiteral("src_%1/dup.png").arg(i)),
                    raceCfg,
                    s
                );
                std::lock_guard<std::mutex> lock(collectMutex);
                JH_CHECK(!s && lease, "并发抢占应全部成功分配");
                allocatedPaths.insert(lease.path());
                raceLeases.push_back(std::move(lease));
            });
        }
        for(auto& t : threads)
        {
            t.join();
        }
        JH_CHECK(allocatedPaths.size() == 8, "8 线程并发分配的输出路径必须全部唯一");
        JH_CHECK(reservation.reservedCount() == 8, "8 线程持有期间预留计数应为 8");

        // 模拟全部成功落盘并 commit
        for(auto& lease : raceLeases)
        {
            JH_CHECK(jh::AtomicFile::writeAllBytes(lease.path(), QByteArray("ok")).hasValue(), "写入并发输出失败");
            lease.commit();
        }
        JH_CHECK(reservation.reservedCount() == 0, "全部提交后预留表应归零");
        JH_CHECK(reservation.trackedDirectoryCount() == 0, "全部提交后目录追踪集合应归零");

        // 1f. 多级子目录新建与失败整体回收
        jh::ConversionConfig nestedCfg = cfg;
        nestedCfg.outputDir = tempDir.filePath(QStringLiteral("nested_root"));
        nestedCfg.preserveFolderStructure = true;
        bool skipNested = false;
        jh::OutputLease nestedLease = reservation.allocate(
            tempDir.filePath(QStringLiteral("a/b/photo.png")),
            nestedCfg,
            skipNested,
            QStringLiteral("a/b/photo.png")
        );
        JH_CHECK(!skipNested && nestedLease, "多级目录预留失败");
        JH_CHECK(QDir(tempDir.filePath(QStringLiteral("nested_root/a/b"))).exists(), "应自动创建多级子目录");
        nestedLease.rollback();
        JH_CHECK(!QDir(tempDir.filePath(QStringLiteral("nested_root"))).exists(), "失败回滚后应逐级回收空目录");
    }

    // 2. 格式最大边长钳制校验
    {
        JH_CHECK(jh::FormatUtils::maxSideForFormat(jh::ImageFormat::WebP) == 16383, "WebP 最大边长应为 16383");
        JH_CHECK(jh::FormatUtils::maxSideForFormat(jh::ImageFormat::Jpeg) == 65500, "JPEG 最大边长应为 65500");
        JH_CHECK(jh::FormatUtils::maxSideForFormat(jh::ImageFormat::Avif) == 16384, "AVIF 最大边长应为 16384");
        JH_CHECK(jh::FormatUtils::maxSideForFormat(jh::ImageFormat::Heic) == 16384, "HEIC 最大边长应为 16384");
        JH_CHECK(jh::FormatUtils::maxSideForFormat(jh::ImageFormat::Png) == 0, "PNG 不应限制实用边长");

        const QSize webpClamped = jh::FormatUtils::clampToFormatMaxSide(20000, 4000, jh::ImageFormat::WebP);
        JH_CHECK(webpClamped == QSize(16383, 3276), "WebP 超限尺寸钳制结果错误");

        const QSize avifClamped = jh::FormatUtils::clampToFormatMaxSide(2000, 20000, jh::ImageFormat::Avif);
        JH_CHECK(avifClamped == QSize(1638, 16384), "AVIF 超限尺寸钳制结果错误");

        const QSize jpgClamped = jh::FormatUtils::clampToFormatMaxSide(70000, 7000, jh::ImageFormat::Jpeg);
        JH_CHECK(jpgClamped == QSize(65500, 6550), "JPEG 超限尺寸钳制结果错误");

        const QSize untouched = jh::FormatUtils::clampToFormatMaxSide(1920, 1080, jh::ImageFormat::WebP);
        JH_CHECK(untouched == QSize(1920, 1080), "未超限尺寸不应被修改");
    }

    // 3. 透明边缘裁剪校验（Rgba8 / Rgba16 / 全透明 / 无留白 / Rgb8）
    {
        // 3a. Rgba8: 20x16 图像，仅在 [5..12] x [3..9] 区域有非透明像素（宽 8，高 7）
        auto rgbaRes = jh::ImageBuffer::allocate(20, 16, jh::PixelFormat::Rgba8, 8);
        JH_CHECK(rgbaRes.hasValue(), "分配 Rgba8 裁剪测试图失败");
        jh::ImageBuffer rgba = std::move(rgbaRes.value());
        for(int y = 0; y < 16; ++y)
        {
            unsigned char* row = reinterpret_cast<unsigned char*>(rgba.mutableRow(y).data());
            for(int x = 0; x < 20; ++x)
            {
                // 四周填充“纯白但完全透明”的像素，验证不会误留也不会受 RGB 值干扰
                row[x * 4 + 0] = 255;
                row[x * 4 + 1] = 255;
                row[x * 4 + 2] = 255;
                row[x * 4 + 3] = 0;
            }
        }
        for(int y = 3; y <= 9; ++y)
        {
            unsigned char* row = reinterpret_cast<unsigned char*>(rgba.mutableRow(y).data());
            for(int x = 5; x <= 12; ++x)
            {
                row[x * 4 + 0] = 20;
                row[x * 4 + 1] = 180;
                row[x * 4 + 2] = 120;
                row[x * 4 + 3] = 255;
            }
        }
        rgba.metadata().iccProfile = {std::byte{0xAA}, std::byte{0xBB}};

        auto trimmedRes = jh::ImageBuffer::trimTransparentBorders(std::move(rgba));
        JH_CHECK(trimmedRes.hasValue(), "Rgba8 透明边缘裁剪失败");
        const jh::ImageBuffer& trimmed = trimmedRes.value();
        JH_CHECK(trimmed.width() == 8 && trimmed.height() == 7, "Rgba8 裁剪后包围盒尺寸错误");
        JH_CHECK(trimmed.metadata().iccProfile.size() == 2, "裁剪后应保留元数据 ICC");
        const unsigned char* cornerPx = reinterpret_cast<const unsigned char*>(trimmed.row(0).data());
        JH_CHECK(cornerPx[0] == 20 && cornerPx[1] == 180 && cornerPx[2] == 120 && cornerPx[3] == 255,
                 "裁剪后左上角像素内容不正确");

        // 3b. Rgba16: 10x8 图像，仅 [2..5] x [1..4] 非透明（宽 4，高 4）
        auto rgba16Res = jh::ImageBuffer::allocate(10, 8, jh::PixelFormat::Rgba16, 16);
        JH_CHECK(rgba16Res.hasValue(), "分配 Rgba16 裁剪测试图失败");
        jh::ImageBuffer rgba16 = std::move(rgba16Res.value());
        for(int y = 1; y <= 4; ++y)
        {
            auto* row = reinterpret_cast<std::uint16_t*>(rgba16.mutableRow(y).data());
            for(int x = 2; x <= 5; ++x)
            {
                row[x * 4 + 0] = 10000;
                row[x * 4 + 1] = 30000;
                row[x * 4 + 2] = 50000;
                row[x * 4 + 3] = 65535;
            }
        }
        auto trim16Res = jh::ImageBuffer::trimTransparentBorders(std::move(rgba16));
        JH_CHECK(trim16Res.hasValue() && trim16Res.value().width() == 4 && trim16Res.value().height() == 4,
                 "Rgba16 透明边缘裁剪尺寸错误");

        // 3c. 全图完全透明应保持原尺寸
        auto allTransRes = jh::ImageBuffer::allocate(12, 10, jh::PixelFormat::Rgba8, 8);
        JH_CHECK(allTransRes.hasValue(), "分配全透明测试图失败");
        auto allTransTrim = jh::ImageBuffer::trimTransparentBorders(std::move(allTransRes.value()));
        JH_CHECK(allTransTrim.hasValue() && allTransTrim.value().width() == 12 && allTransTrim.value().height() == 10,
                 "全透明图像裁剪后应保持原尺寸");

        // 3d. 无透明通道 Rgb8 直接保留原图
        jh::ImageBuffer rgbSample = createSampleBuffer(15, 11, false);
        auto rgbTrim = jh::ImageBuffer::trimTransparentBorders(std::move(rgbSample));
        JH_CHECK(rgbTrim.hasValue() && rgbTrim.value().width() == 15 && rgbTrim.value().height() == 11,
                 "RGB 无透明通道裁剪后应保持原尺寸");

        // 3e. ConvertPipeline 端到端验证：带透明边缘的 PNG 开启裁剪后转 PNG
        const jh::ICodec* pngCodec = registry.findByFormat(jh::ImageFormat::Png);
        if(pngCodec != nullptr)
        {
            QTemporaryDir pipeDir;
            JH_CHECK(pipeDir.isValid(), "无法创建裁剪流水线测试目录");

            auto srcRes = jh::ImageBuffer::allocate(32, 24, jh::PixelFormat::Rgba8, 8);
            JH_CHECK(srcRes.hasValue(), "分配端到端裁剪测试图失败");
            jh::ImageBuffer srcImg = std::move(srcRes.value());
            for(int y = 6; y < 18; ++y)
            {
                unsigned char* row = reinterpret_cast<unsigned char*>(srcImg.mutableRow(y).data());
                for(int x = 8; x < 24; ++x)
                {
                    row[x * 4 + 0] = 60;
                    row[x * 4 + 1] = 200;
                    row[x * 4 + 2] = 150;
                    row[x * 4 + 3] = 255;
                }
            }

            jh::ConversionConfig encCfg;
            encCfg.targetFormat = jh::ImageFormat::Png;
            auto encodedSrc = pngCodec->encode(srcImg, encCfg);
            JH_CHECK(encodedSrc.hasValue(), "编码源 PNG 失败");
            const QString srcPath = pipeDir.filePath(QStringLiteral("padded.png"));
            JH_CHECK(jh::AtomicFile::writeAllBytes(srcPath, encodedSrc.value()).hasValue(), "写入源 PNG 失败");

            jh::ThreadPool computePool(2);
            jh::IoPool ioPool(1);
            jh::MemoryBudget budget(32ULL * 1024ULL * 1024ULL, &computePool);
            jh::ConvertPipeline pipeline(computePool, ioPool, budget, registry);

            jh::ConvertTask task;
            task.id = 9001;
            task.sourcePath = srcPath;
            task.fileName = QStringLiteral("padded.png");
            task.sourceFormat = jh::ImageFormat::Png;
            task.width = 32;
            task.height = 24;
            task.fileSize = encodedSrc.value().size();

            jh::ConversionConfig pipeCfg;
            pipeCfg.targetFormat = jh::ImageFormat::Png;
            pipeCfg.outputToSourceDir = false;
            pipeCfg.outputDir = pipeDir.filePath(QStringLiteral("trimmed"));
            pipeCfg.trimTransparentBorders = true;

            jh::TaskStatus lastStatus = jh::TaskStatus::Pending;
            QString outPath;
            std::stop_source stopSrc;
            jh::syncWait(pipeline.processTask(
                task,
                pipeCfg,
                stopSrc.get_token(),
                [&](quint64, jh::TaskStatus status, int, qint64, const QString&, const QString& resolved)
                {
                    lastStatus = status;
                    if(!resolved.isEmpty())
                    {
                        outPath = resolved;
                    }
                }
            ));

            JH_CHECK(lastStatus == jh::TaskStatus::Completed && !outPath.isEmpty(), "裁剪端到端转换失败");
            JH_CHECK(pipeline.outputReservation().reservedCount() == 0, "流水线完成后预留表应归零");
            auto outBytes = jh::AtomicFile::readAllBytes(outPath);
            JH_CHECK(outBytes.hasValue(), "读取裁剪输出 PNG 失败");
            auto outImg = pngCodec->decode({
                reinterpret_cast<const std::byte*>(outBytes.value().constData()),
                static_cast<std::size_t>(outBytes.value().size())
            });
            JH_CHECK(outImg.hasValue() && outImg.value().width() == 16 && outImg.value().height() == 12,
                     "端到端裁剪后 PNG 尺寸应为 16x12");
        }
    }

    qDebug() << "  [通过] 输出路径并发预留表、格式最大边长钳制与透明边缘裁剪全部验证通过！";
}

// 生成带确定性高频纹理的测试图，便于验证有损质量与目标体积拟合
jh::ImageBuffer createTexturedSample(int width, int height)
{
    auto alloc = jh::ImageBuffer::allocate(width, height, jh::PixelFormat::Rgb8, 8);
    JH_CHECK(alloc.hasValue(), "分配高频纹理测试图失败");
    jh::ImageBuffer buf = std::move(alloc.value());

    std::uint32_t seed = 0x12345678u;
    auto nextByte = [&seed]() -> unsigned char
    {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<unsigned char>((seed >> 16) & 0xFFu);
    };

    for(int y = 0; y < height; ++y)
    {
        unsigned char* row = reinterpret_cast<unsigned char*>(buf.mutableRow(y).data());
        for(int x = 0; x < width; ++x)
        {
            row[x * 3 + 0] = static_cast<unsigned char>((x * 255 / width + nextByte()) / 2);
            row[x * 3 + 1] = static_cast<unsigned char>((y * 255 / height + nextByte()) / 2);
            row[x * 3 + 2] = nextByte();
        }
    }
    return buf;
}

// 测试第四批功能：EXIF 内嵌旧缩略图清理、SizeFitter 目标体积拟合与 OnlyIfSmaller 体积保护
void testBatchFourFeatures(const jh::CodecRegistry& registry)
{
    qDebug() << "[9] 测试 EXIF 缩略图清理、SizeFitter 目标体积拟合与 OnlyIfSmaller 体积保护...";

    const jh::ICodec* jpgCodec = registry.findByFormat(jh::ImageFormat::Jpeg);
    if(jpgCodec == nullptr)
    {
        qDebug() << "跳过：未启用 JPEG 编解码器";
        return;
    }

    // 1. 验证 SizeFitter 内存内自适应拟合
    {
        jh::ImageBuffer noisy = createTexturedSample(320, 240);
        jh::ConversionConfig baseCfg;
        baseCfg.targetFormat = jh::ImageFormat::Jpeg;
        baseCfg.quality = 95;

        auto rawHighRes = jpgCodec->encode(noisy, baseCfg);
        JH_CHECK(rawHighRes.hasValue(), "生成高画质 JPEG 基准失败");
        const qint64 highSize = rawHighRes.value().size();
        JH_CHECK(highSize > 20000, "高频纹理高画质 JPEG 体积应足够大以便验证拟合");

        // 1a. 目标上限已高于原始大小：不应做任何调整
        auto alreadyOk = jh::SizeFitter::fitToSize(*jpgCodec, noisy, baseCfg, highSize + 1024);
        JH_CHECK(alreadyOk.hasValue() && alreadyOk.value().metLimit && !alreadyOk.value().adjusted,
                 "未超限时不应触发体积拟合调整");

        // 1b. 目标上限设为高画质体积的 50%：应通过降质量 + 二分回升达标
        const qint64 targetLimit = highSize / 2;
        auto fitRes = jh::SizeFitter::fitToSize(*jpgCodec, noisy, baseCfg, targetLimit, false);
        JH_CHECK(fitRes.hasValue(), "SizeFitter 拟合执行失败");
        JH_CHECK(fitRes.value().adjusted, "超限时应标记为已调整");
        JH_CHECK(fitRes.value().metLimit && fitRes.value().encodedBytes.size() <= targetLimit,
                 "SizeFitter 未能在目标上限内完成拟合");
        JH_CHECK(fitRes.value().finalQuality < 95, "达标后质量应低于原始 95");
        qDebug() << "  [拟合通过] 基准:" << highSize << "B, 上限:" << targetLimit
                 << "B, 结果:" << fitRes.value().encodedBytes.size()
                 << "B, 质量:" << fitRes.value().finalQuality;

        // 1c. 极端小上限 + keepPixels=true：保持原始尺寸且返回最小可用结果
        auto tinyRes = jh::SizeFitter::fitToSize(*jpgCodec, noisy, baseCfg, 500, true);
        JH_CHECK(tinyRes.hasValue(), "极端上限 keepPixels 拟合应安全返回");
        JH_CHECK(tinyRes.value().finalSize == QSize(320, 240), "keepPixels=true 不应缩小图像尺寸");
        JH_CHECK(tinyRes.value().encodedBytes.size() < highSize, "极端上限仍应尽可能缩小输出体积");
    }

#ifdef JH_ENABLE_EXIV2
    // 2. 验证几何变换后清除 EXIF 内嵌旧缩略图
    if(jh::MetadataService::isExiv2Enabled())
    {
        jh::ImageBuffer img = createSampleBuffer(64, 48, false);
        jh::ConversionConfig jpgCfg;
        jpgCfg.targetFormat = jh::ImageFormat::Jpeg;
        jpgCfg.quality = 85;
        auto baseRes = jpgCodec->encode(img, jpgCfg);
        JH_CHECK(baseRes.hasValue(), "生成测试 JPEG 失败");
        const QByteArray cleanTarget = baseRes.value();
        QByteArray srcWithThumb = cleanTarget;

        // 向源 JPEG 注入普通 EXIF Make 以及内嵌 JPEG 缩略图
        {
            auto exivImg = Exiv2::ImageFactory::open(
                reinterpret_cast<const Exiv2::byte*>(srcWithThumb.constData()),
                static_cast<std::size_t>(srcWithThumb.size())
            );
            exivImg->readMetadata();
            Exiv2::ExifData exif;
            exif["Exif.Image.Make"] = "JHThumbCam";
            Exiv2::ExifThumb thumbSetter(exif);
            thumbSetter.setJpegThumbnail(
                reinterpret_cast<const Exiv2::byte*>(cleanTarget.constData()),
                static_cast<std::size_t>(cleanTarget.size())
            );
            exivImg->setExifData(exif);
            exivImg->writeMetadata();
            auto& io = exivImg->io();
            io.open();
            io.seek(0, Exiv2::BasicIo::beg);
            const Exiv2::DataBuf buf = io.read(io.size());
            io.close();
            srcWithThumb = QByteArray(reinterpret_cast<const char*>(buf.c_data()), static_cast<qsizetype>(buf.size()));
        }

        jh::ConversionConfig metaCfg;
        metaCfg.keepExif = true;
        metaCfg.keepGps = false;
        metaCfg.keepXmp = false;
        const std::span<const std::byte> srcView(
            reinterpret_cast<const std::byte*>(srcWithThumb.constData()),
            static_cast<std::size_t>(srcWithThumb.size())
        );

        // stripThumbnail = false：应保留缩略图
        QByteArray keptOut = jh::MetadataService::apply(srcView, cleanTarget, metaCfg, false);
        {
            auto verify = Exiv2::ImageFactory::open(
                reinterpret_cast<const Exiv2::byte*>(keptOut.constData()),
                static_cast<std::size_t>(keptOut.size())
            );
            verify->readMetadata();
            Exiv2::ExifThumbC thumb(verify->exifData());
            JH_CHECK(!thumb.copy().empty(), "未要求清理缩略图时应保留原有 EXIF 缩略图");
        }

        // stripThumbnail = true：应移除缩略图并保留相机信息 Make
        QByteArray strippedOut = jh::MetadataService::apply(srcView, cleanTarget, metaCfg, true);
        {
            auto verify = Exiv2::ImageFactory::open(
                reinterpret_cast<const Exiv2::byte*>(strippedOut.constData()),
                static_cast<std::size_t>(strippedOut.size())
            );
            verify->readMetadata();
            const auto& outExif = verify->exifData();
            JH_CHECK(outExif.findKey(Exiv2::ExifKey("Exif.Image.Make")) != outExif.end(),
                     "清理缩略图时不应误删普通 EXIF Make 字段");
            Exiv2::ExifThumbC thumb(outExif);
            JH_CHECK(thumb.copy().empty(), "stripThumbnail=true 时应彻底清除旧 EXIF 内嵌缩略图");
        }
    }
#endif

    // 3. 验证 ConvertPipeline 端到端 OnlyIfSmaller 保护
    {
        QTemporaryDir tempDir;
        JH_CHECK(tempDir.isValid(), "无法创建 OnlyIfSmaller 测试目录");

        jh::ImageBuffer noisy = createTexturedSample(160, 120);
        jh::ConversionConfig lowCfg;
        lowCfg.targetFormat = jh::ImageFormat::Jpeg;
        lowCfg.quality = 45;
        auto lowBytesRes = jpgCodec->encode(noisy, lowCfg);
        JH_CHECK(lowBytesRes.hasValue(), "生成低质量 JPEG 源文件失败");
        const QString srcPath = tempDir.filePath(QStringLiteral("small_source.jpg"));
        JH_CHECK(jh::AtomicFile::writeAllBytes(srcPath, lowBytesRes.value()).hasValue(), "写入源 JPEG 失败");

        jh::ThreadPool computePool(2);
        jh::IoPool ioPool(1);
        jh::MemoryBudget budget(32ULL * 1024ULL * 1024ULL, &computePool);
        jh::ConvertPipeline pipeline(computePool, ioPool, budget, registry);

        jh::ConvertTask task;
        task.id = 9101;
        task.sourcePath = srcPath;
        task.fileName = QStringLiteral("small_source.jpg");
        task.sourceFormat = jh::ImageFormat::Jpeg;
        task.width = 160;
        task.height = 120;
        task.fileSize = lowBytesRes.value().size();

        // 同格式 + 未改像素/色彩 + 提高质量到 98 + onlyIfSmaller=true -> 应跳过
        jh::ConversionConfig pipeCfg;
        pipeCfg.targetFormat = jh::ImageFormat::Jpeg;
        pipeCfg.colorSpace = jh::ColorSpaceTarget::KeepOriginal;
        pipeCfg.quality = 98;
        pipeCfg.keepExif = false;
        pipeCfg.keepXmp = false;
        pipeCfg.onlyIfSmaller = true;
        pipeCfg.outputToSourceDir = false;
        pipeCfg.outputDir = tempDir.filePath(QStringLiteral("out_smaller"));

        jh::TaskStatus lastStatus = jh::TaskStatus::Pending;
        QString lastMsg;
        std::stop_source stopSrc;
        jh::syncWait(pipeline.processTask(
            task,
            pipeCfg,
            stopSrc.get_token(),
            [&](quint64, jh::TaskStatus status, int, qint64, const QString& msg, const QString&)
            {
                lastStatus = status;
                lastMsg = msg;
            }
        ));
        JH_CHECK(lastStatus == jh::TaskStatus::Skipped, "同格式输出体积未变小时应跳过保存");
        JH_CHECK(pipeline.outputReservation().reservedCount() == 0, "跳过后预留表应归零");
        JH_CHECK(!QDir(pipeCfg.outputDir).exists(), "跳过后新建的空输出目录应自动回收");

        // 启用旋转后即便体积变大也不应跳过
        pipeCfg.rotationDegrees = 90;
        jh::TaskStatus rotatedStatus = jh::TaskStatus::Pending;
        jh::syncWait(pipeline.processTask(
            task,
            pipeCfg,
            stopSrc.get_token(),
            [&](quint64, jh::TaskStatus status, int, qint64, const QString&, const QString&)
            {
                rotatedStatus = status;
            }
        ));
        JH_CHECK(rotatedStatus == jh::TaskStatus::Completed, "存在旋转修改时不应被 OnlyIfSmaller 跳过");
    }

    qDebug() << "  [通过] EXIF 缩略图清理、SizeFitter 目标体积拟合与 OnlyIfSmaller 保护全部验证通过！";
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    jh::CodecRegistry registry;

    testColorManager();
    testImageResizer();
    testTiffCodec(registry);
    testMetadataService(registry);
    testBatchOneFixes(registry);
    testBatchTwoFeatures(registry);
    testV040ImageProcessing(registry);
    testBatchThreeFeatures(registry);
    testBatchFourFeatures(registry);

    qDebug() << "全部 M4 高级处理与新格式测试通过！";
    return 0;
}
