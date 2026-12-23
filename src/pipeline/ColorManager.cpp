#include "pipeline/ColorManager.hpp"

#include <lcms2.h>

#include <memory>

namespace jh
{

namespace
{

// Little CMS 2 Profile RAII 删除器
struct CmsProfileDeleter
{
    void operator()(void* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            cmsCloseProfile(static_cast<cmsHPROFILE>(ptr));
        }
    }
};

// Little CMS 2 Transform RAII 删除器
struct CmsTransformDeleter
{
    void operator()(void* ptr) const noexcept
    {
        if(ptr != nullptr)
        {
            cmsDeleteTransform(static_cast<cmsHTRANSFORM>(ptr));
        }
    }
};

using CmsProfilePtr = std::unique_ptr<void, CmsProfileDeleter>;
using CmsTransformPtr = std::unique_ptr<void, CmsTransformDeleter>;

// 将项目渲染意图映射为 Little CMS 2 常量
cmsUInt32Number toCmsIntent(RenderingIntent intent) noexcept
{
    switch(intent)
    {
    case RenderingIntent::RelativeColorimetric:
        return INTENT_RELATIVE_COLORIMETRIC;
    case RenderingIntent::Saturation:
        return INTENT_SATURATION;
    case RenderingIntent::AbsoluteColorimetric:
        return INTENT_ABSOLUTE_COLORIMETRIC;
    case RenderingIntent::Perceptual:
    default:
        return INTENT_PERCEPTUAL;
    }
}

// 创建标准 sRGB 传递函数曲线（与 IEC 61966-2-1 一致）
cmsToneCurve* createSrgbToneCurve()
{
    cmsFloat64Number params[5] = {2.4, 1.0 / 1.055, 0.055 / 1.055, 1.0 / 12.92, 0.04045};
    return cmsBuildParametricToneCurve(nullptr, 4, params);
}

// 创建目标色彩空间对应的 cmsHPROFILE
CmsProfilePtr createTargetProfile(ColorSpaceTarget target)
{
    const cmsCIExyY d65White = {0.3127, 0.3290, 1.0};

    switch(target)
    {
    case ColorSpaceTarget::DisplayP3:
        {
            const cmsCIExyYTRIPLE p3Primaries = {
                {0.6800, 0.3200, 1.0}, // R
                {0.2650, 0.6900, 1.0}, // G
                {0.1500, 0.0600, 1.0}  // B
            };
            cmsToneCurve* curve = createSrgbToneCurve();
            cmsToneCurve* curves[3] = {curve, curve, curve};
            cmsHPROFILE profile = cmsCreateRGBProfile(&d65White, &p3Primaries, curves);
            cmsFreeToneCurve(curve);
            return CmsProfilePtr(profile);
        }
    case ColorSpaceTarget::AdobeRGB:
        {
            const cmsCIExyYTRIPLE adobePrimaries = {
                {0.6400, 0.3300, 1.0}, // R
                {0.2100, 0.7100, 1.0}, // G
                {0.1500, 0.0600, 1.0}  // B
            };
            cmsToneCurve* curve = cmsBuildGamma(nullptr, 2.19921875); // Adobe RGB 563/256 ≈ 2.2
            cmsToneCurve* curves[3] = {curve, curve, curve};
            cmsHPROFILE profile = cmsCreateRGBProfile(&d65White, &adobePrimaries, curves);
            cmsFreeToneCurve(curve);
            return CmsProfilePtr(profile);
        }
    case ColorSpaceTarget::Grayscale:
        {
            const cmsCIExyY d65 = {0.3127, 0.3290, 1.0};
            cmsToneCurve* curve = createSrgbToneCurve();
            cmsHPROFILE profile = cmsCreateGrayProfile(&d65, curve);
            cmsFreeToneCurve(curve);
            return CmsProfilePtr(profile);
        }
    case ColorSpaceTarget::SRGB:
    default:
        return CmsProfilePtr(cmsCreate_sRGBProfile());
    }
}

// 将 cmsHPROFILE 序列化为原始 ICC 字节数组
std::vector<std::byte> serializeProfile(cmsHPROFILE profile)
{
    if(profile == nullptr)
    {
        return {};
    }

    cmsUInt32Number size = 0;
    if(!cmsSaveProfileToMem(profile, nullptr, &size) || size == 0)
    {
        return {};
    }

    std::vector<std::byte> bytes(size);
    if(!cmsSaveProfileToMem(profile, bytes.data(), &size))
    {
        return {};
    }

    bytes.resize(size);
    return bytes;
}

// 按像素通道类型安全打开源 ICC 配置文件：若嵌入配置色彩空间与实际缓冲通道不匹配则回退默认标准配置
CmsProfilePtr openMatchingSourceProfile(const std::vector<std::byte>& srcIcc, bool expectGray)
{
    const cmsColorSpaceSignature expectedSpace = expectGray ? cmsSigGrayData : cmsSigRgbData;

    if(!srcIcc.empty())
    {
        CmsProfilePtr embedded(cmsOpenProfileFromMem(srcIcc.data(), static_cast<cmsUInt32Number>(srcIcc.size())));
        if(embedded && cmsGetColorSpace(static_cast<cmsHPROFILE>(embedded.get())) == expectedSpace)
        {
            return embedded;
        }
    }

    return expectGray
        ? createTargetProfile(ColorSpaceTarget::Grayscale)
        : CmsProfilePtr(cmsCreate_sRGBProfile());
}

} // namespace

// 按配置对图像缓冲执行 ICC 色彩变换
Result<ImageBuffer> ColorManager::transform(ImageBuffer source, const ConversionConfig& config)
{
    if(!source.isValid())
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("待执行色彩转换的图像缓冲无效。"))
        );
    }

    // 选择保持原样时直接跳过转换
    if(config.colorSpace == ColorSpaceTarget::KeepOriginal)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    // 目标为灰度色彩空间：支持 RGB/RGBA（8/16-bit）精确转为灰度图
    if(config.colorSpace == ColorSpaceTarget::Grayscale)
    {
        const PixelFormat srcFmt = source.pixelFormat();
        if(srcFmt == PixelFormat::Gray8 || srcFmt == PixelFormat::Gray16)
        {
            return Result<ImageBuffer>::ok(std::move(source));
        }

        cmsUInt32Number srcCmsFmt = 0;
        cmsUInt32Number dstCmsFmt = 0;
        PixelFormat dstFmt = PixelFormat::Unknown;
        int dstBitDepth = 8;

        switch(srcFmt)
        {
        case PixelFormat::Rgb8:
            srcCmsFmt = TYPE_RGB_8;
            dstCmsFmt = TYPE_GRAY_8;
            dstFmt = PixelFormat::Gray8;
            dstBitDepth = 8;
            break;
        case PixelFormat::Rgba8:
            srcCmsFmt = TYPE_RGBA_8;
            dstCmsFmt = TYPE_GRAY_8;
            dstFmt = PixelFormat::Gray8;
            dstBitDepth = 8;
            break;
        case PixelFormat::Rgb16:
            srcCmsFmt = TYPE_RGB_16;
            dstCmsFmt = TYPE_GRAY_16;
            dstFmt = PixelFormat::Gray16;
            dstBitDepth = 16;
            break;
        case PixelFormat::Rgba16:
            srcCmsFmt = TYPE_RGBA_16;
            dstCmsFmt = TYPE_GRAY_16;
            dstFmt = PixelFormat::Gray16;
            dstBitDepth = 16;
            break;
        default:
            return Result<ImageBuffer>::ok(std::move(source));
        }

        CmsProfilePtr srcProfile = openMatchingSourceProfile(source.metadata().iccProfile, false);
        CmsProfilePtr dstProfile = createTargetProfile(ColorSpaceTarget::Grayscale);
        if(!srcProfile || !dstProfile)
        {
            return Result<ImageBuffer>::err(
                Error::make(ErrorCode::ColorTransformFailed, QStringLiteral("无法创建灰度 ICC 色彩配置文件。"))
            );
        }

        cmsUInt32Number flags = 0;
        if(config.blackPointCompensation)
        {
            flags |= cmsFLAGS_BLACKPOINTCOMPENSATION;
        }

        CmsTransformPtr xform(cmsCreateTransform(
            static_cast<cmsHPROFILE>(srcProfile.get()),
            srcCmsFmt,
            static_cast<cmsHPROFILE>(dstProfile.get()),
            dstCmsFmt,
            toCmsIntent(config.renderingIntent),
            flags
        ));

        if(!xform)
        {
            return Result<ImageBuffer>::err(
                Error::make(ErrorCode::ColorTransformFailed, QStringLiteral("创建灰度色彩转换管线失败。"))
            );
        }

        auto dstRes = ImageBuffer::allocate(source.width(), source.height(), dstFmt, dstBitDepth);
        if(!dstRes)
        {
            return dstRes;
        }

        ImageBuffer dst = std::move(dstRes.value());
        const int height = source.height();
        const cmsUInt32Number width = static_cast<cmsUInt32Number>(source.width());
        for(int y = 0; y < height; ++y)
        {
            cmsDoTransform(
                static_cast<cmsHTRANSFORM>(xform.get()),
                source.row(y).data(),
                dst.mutableRow(y).data(),
                width
            );
        }

        dst.metadata() = std::move(source.metadata());
        dst.metadata().iccProfile = serializeProfile(static_cast<cmsHPROFILE>(dstProfile.get()));
        return Result<ImageBuffer>::ok(std::move(dst));
    }

    // 灰度图像若无嵌入 ICC 则跳过 RGB 色彩空间变换
    if((source.pixelFormat() == PixelFormat::Gray8 || source.pixelFormat() == PixelFormat::Gray16) &&
       source.metadata().iccProfile.empty())
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    // 若源图像未携带 ICC 且目标即为 sRGB，无需重复做恒等转换
    if(source.metadata().iccProfile.empty() && config.colorSpace == ColorSpaceTarget::SRGB)
    {
        return Result<ImageBuffer>::ok(std::move(source));
    }

    cmsUInt32Number cmsFormat = 0;
    bool hasAlpha = false;
    switch(source.pixelFormat())
    {
    case PixelFormat::Rgb8:
        cmsFormat = TYPE_RGB_8;
        break;
    case PixelFormat::Rgba8:
        cmsFormat = TYPE_RGBA_8;
        hasAlpha = true;
        break;
    case PixelFormat::Rgb16:
        cmsFormat = TYPE_RGB_16;
        break;
    case PixelFormat::Rgba16:
        cmsFormat = TYPE_RGBA_16;
        hasAlpha = true;
        break;
    default:
        // 其他像素格式暂保持原样
        return Result<ImageBuffer>::ok(std::move(source));
    }

    // 构造源配置文件（优先使用与像素通道匹配的嵌入 ICC，否则回退 sRGB）
    CmsProfilePtr srcProfile = openMatchingSourceProfile(source.metadata().iccProfile, false);
    CmsProfilePtr dstProfile = createTargetProfile(config.colorSpace);
    if(!srcProfile || !dstProfile)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::ColorTransformFailed, QStringLiteral("无法创建 ICC 色彩配置文件。"))
        );
    }

    cmsUInt32Number flags = 0;
    if(config.blackPointCompensation)
    {
        flags |= cmsFLAGS_BLACKPOINTCOMPENSATION;
    }
    if(hasAlpha)
    {
        flags |= cmsFLAGS_COPY_ALPHA;
    }

    CmsTransformPtr xform(cmsCreateTransform(
        static_cast<cmsHPROFILE>(srcProfile.get()),
        cmsFormat,
        static_cast<cmsHPROFILE>(dstProfile.get()),
        cmsFormat,
        toCmsIntent(config.renderingIntent),
        flags
    ));

    if(!xform)
    {
        return Result<ImageBuffer>::err(
            Error::make(ErrorCode::ColorTransformFailed, QStringLiteral("创建 Little CMS 2 色彩转换管线失败。"))
        );
    }

    // 按行原地转换（避免额外分配第二份全图像素内存）
    const int height = source.height();
    const cmsUInt32Number width = static_cast<cmsUInt32Number>(source.width());
    for(int y = 0; y < height; ++y)
    {
        auto rowSpan = source.mutableRow(y);
        cmsDoTransform(
            static_cast<cmsHTRANSFORM>(xform.get()),
            rowSpan.data(),
            rowSpan.data(),
            width
        );
    }

    // 更新元数据中的 ICC 配置为目标配置文件
    source.metadata().iccProfile = serializeProfile(static_cast<cmsHPROFILE>(dstProfile.get()));
    return Result<ImageBuffer>::ok(std::move(source));
}

// 生成指定目标色彩空间的标准 ICC 配置文件原始字节
Result<std::vector<std::byte>> ColorManager::buildTargetProfileBytes(ColorSpaceTarget target)
{
    if(target == ColorSpaceTarget::KeepOriginal)
    {
        return Result<std::vector<std::byte>>::ok({});
    }

    CmsProfilePtr profile = createTargetProfile(target);
    if(!profile)
    {
        return Result<std::vector<std::byte>>::err(
            Error::make(ErrorCode::ColorTransformFailed, QStringLiteral("生成目标 ICC 配置文件失败。"))
        );
    }

    return Result<std::vector<std::byte>>::ok(serializeProfile(static_cast<cmsHPROFILE>(profile.get())));
}

} // namespace jh
