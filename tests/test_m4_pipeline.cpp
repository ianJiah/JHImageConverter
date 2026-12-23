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
#include "utils/AtomicFile.hpp"

#ifdef JH_ENABLE_EXIV2
#include <exiv2/exiv2.hpp>
#endif

#include <QCoreApplication>
#include <QDebug>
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

    qDebug() << "全部 M4 高级处理与新格式测试通过！";
    return 0;
}
