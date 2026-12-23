#include "models/ConversionSettings.hpp"

#include "utils/FormatUtils.hpp"

#include <QDebug>

#include <algorithm>

namespace jh
{

// 构造转换设置对象并载入推荐默认值
ConversionSettings::ConversionSettings(QObject* parent)
    : QObject(parent)
{
}

// 导出当前设置的不可变配置快照
ConversionConfig ConversionSettings::currentConfig() const
{
    return m_config;
}

// 恢复为默认推荐设置
void ConversionSettings::resetDefaults()
{
    m_config = ConversionConfig{};
    emit settingsChanged();
    qDebug() << "转换参数已恢复默认设置。";
}

// 切换精简 / 专业模式
void ConversionSettings::setProMode(bool value)
{
    if(m_proMode == value)
    {
        return;
    }

    m_proMode = value;
    emit settingsChanged();
}

// 设置界面语言代码（zh_CN / zh_TW / en_US / ja_JP）
void ConversionSettings::setLanguage(const QString& value)
{
    QString normalized = value.trimmed();
    if(normalized != QLatin1String("zh_CN") &&
       normalized != QLatin1String("zh_TW") &&
       normalized != QLatin1String("en_US") &&
       normalized != QLatin1String("ja_JP"))
    {
        normalized = QStringLiteral("zh_CN");
    }

    if(m_language == normalized)
    {
        return;
    }

    m_language = normalized;
    emit languageChanged(m_language);
    emit settingsChanged();
}

// 设置目标输出格式
void ConversionSettings::setTargetFormat(int value)
{
    const auto format = static_cast<ImageFormat>(value);
    if(m_config.targetFormat == format)
    {
        return;
    }

    m_config.targetFormat = format;
    emit settingsChanged();
}

// 获取目标输出格式展示名称
QString ConversionSettings::targetFormatName() const
{
    return FormatUtils::formatDisplayName(m_config.targetFormat);
}

// 设置主质量（1~100）
void ConversionSettings::setQuality(int value)
{
    const int clamped = std::clamp(value, 1, 100);
    if(m_config.quality == clamped)
    {
        return;
    }

    m_config.quality = clamped;
    emit settingsChanged();
}

// 设置编码速度档位（0~9）
void ConversionSettings::setEncoderSpeed(int value)
{
    const int clamped = std::clamp(value, 0, 9);
    if(m_config.encoderSpeed == clamped)
    {
        return;
    }

    m_config.encoderSpeed = clamped;
    emit settingsChanged();
}

// 设置色度抽样模式
void ConversionSettings::setChroma(int value)
{
    const auto mode = static_cast<ChromaSubsampling>(value);
    if(m_config.chroma == mode)
    {
        return;
    }

    m_config.chroma = mode;
    emit settingsChanged();
}

// 设置输出位深
void ConversionSettings::setBitDepth(int value)
{
    if(m_config.bitDepth == value)
    {
        return;
    }

    m_config.bitDepth = value;
    emit settingsChanged();
}

// 设置是否启用无损编码
void ConversionSettings::setLossless(bool value)
{
    if(m_config.lossless == value)
    {
        return;
    }

    m_config.lossless = value;
    emit settingsChanged();
}

// 设置是否启用渐进式编码
void ConversionSettings::setProgressive(bool value)
{
    if(m_config.progressive == value)
    {
        return;
    }

    m_config.progressive = value;
    emit settingsChanged();
}

// 设置 Alpha 通道质量（1~100）
void ConversionSettings::setAlphaQuality(int value)
{
    const int clamped = std::clamp(value, 1, 100);
    if(m_config.alphaQuality == clamped)
    {
        return;
    }

    m_config.alphaQuality = clamped;
    emit settingsChanged();
}

// 设置目标文件体积上限（KB，0 表示不限制）
void ConversionSettings::setTargetFileSizeKB(int value)
{
    const int clamped = std::max(0, value);
    if(m_config.targetFileSizeKB == clamped)
    {
        return;
    }

    m_config.targetFileSizeKB = clamped;
    emit settingsChanged();
}

// 设置目标色彩空间
void ConversionSettings::setColorSpace(int value)
{
    const auto target = static_cast<ColorSpaceTarget>(value);
    if(m_config.colorSpace == target)
    {
        return;
    }

    m_config.colorSpace = target;
    emit settingsChanged();
}

// 设置 ICC 渲染意图
void ConversionSettings::setRenderingIntent(int value)
{
    const auto intent = static_cast<RenderingIntent>(value);
    if(m_config.renderingIntent == intent)
    {
        return;
    }

    m_config.renderingIntent = intent;
    emit settingsChanged();
}

// 设置黑点补偿开关
void ConversionSettings::setBlackPointCompensation(bool value)
{
    if(m_config.blackPointCompensation == value)
    {
        return;
    }

    m_config.blackPointCompensation = value;
    emit settingsChanged();
}

// 设置缩放模式
void ConversionSettings::setResizeMode(int value)
{
    const auto mode = static_cast<ResizeMode>(value);
    if(m_config.resizeMode == mode)
    {
        return;
    }

    m_config.resizeMode = mode;
    emit settingsChanged();
}

// 设置目标宽度
void ConversionSettings::setTargetWidth(int value)
{
    const int clamped = std::max(0, value);
    if(m_config.targetWidth == clamped)
    {
        return;
    }

    m_config.targetWidth = clamped;
    emit settingsChanged();
}

// 设置目标高度
void ConversionSettings::setTargetHeight(int value)
{
    const int clamped = std::max(0, value);
    if(m_config.targetHeight == clamped)
    {
        return;
    }

    m_config.targetHeight = clamped;
    emit settingsChanged();
}

// 设置缩放百分比
void ConversionSettings::setScalePercent(int value)
{
    const int clamped = std::clamp(value, 10, 400);
    if(m_config.scalePercent == clamped)
    {
        return;
    }

    m_config.scalePercent = clamped;
    emit settingsChanged();
}

// 设置宽高比锁定开关
void ConversionSettings::setKeepAspectRatio(bool value)
{
    if(m_config.keepAspectRatio == value)
    {
        return;
    }

    m_config.keepAspectRatio = value;
    emit settingsChanged();
}

// 设置重采样插值算法
void ConversionSettings::setResampleFilter(int value)
{
    const auto filter = static_cast<ResampleFilter>(value);
    if(m_config.resampleFilter == filter)
    {
        return;
    }

    m_config.resampleFilter = filter;
    emit settingsChanged();
}

// 设置顺时针旋转角度（仅接受 0 / 90 / 180 / 270）
void ConversionSettings::setRotationDegrees(int value)
{
    int norm = ((value % 360) + 360) % 360;
    if(norm != 0 && norm != 90 && norm != 180 && norm != 270)
    {
        norm = 0;
    }

    if(m_config.rotationDegrees == norm)
    {
        return;
    }

    m_config.rotationDegrees = norm;
    emit settingsChanged();
}

// 设置是否水平镜像翻转
void ConversionSettings::setFlipHorizontal(bool value)
{
    if(m_config.flipHorizontal == value)
    {
        return;
    }

    m_config.flipHorizontal = value;
    emit settingsChanged();
}

// 设置是否垂直镜像翻转
void ConversionSettings::setFlipVertical(bool value)
{
    if(m_config.flipVertical == value)
    {
        return;
    }

    m_config.flipVertical = value;
    emit settingsChanged();
}

// 设置是否自动裁剪四周完全透明的边缘像素
void ConversionSettings::setTrimTransparentBorders(bool value)
{
    if(m_config.trimTransparentBorders == value)
    {
        return;
    }

    m_config.trimTransparentBorders = value;
    emit settingsChanged();
}

// 设置是否保留 EXIF
void ConversionSettings::setKeepExif(bool value)
{
    if(m_config.keepExif == value)
    {
        return;
    }

    m_config.keepExif = value;
    emit settingsChanged();
}

// 设置是否保留 GPS
void ConversionSettings::setKeepGps(bool value)
{
    if(m_config.keepGps == value)
    {
        return;
    }

    m_config.keepGps = value;
    emit settingsChanged();
}

// 设置是否保留 ICC
void ConversionSettings::setKeepIcc(bool value)
{
    if(m_config.keepIcc == value)
    {
        return;
    }

    m_config.keepIcc = value;
    emit settingsChanged();
}

// 设置是否保留 XMP
void ConversionSettings::setKeepXmp(bool value)
{
    if(m_config.keepXmp == value)
    {
        return;
    }

    m_config.keepXmp = value;
    emit settingsChanged();
}

// 设置是否输出至源文件目录
void ConversionSettings::setOutputToSourceDir(bool value)
{
    if(m_config.outputToSourceDir == value)
    {
        return;
    }

    m_config.outputToSourceDir = value;
    emit settingsChanged();
}

// 设置自定义输出目录时是否保留原文件夹层级结构
void ConversionSettings::setPreserveFolderStructure(bool value)
{
    if(m_config.preserveFolderStructure == value)
    {
        return;
    }

    m_config.preserveFolderStructure = value;
    emit settingsChanged();
}

// 设置同格式无像素修改时是否仅在输出体积更小时保存
void ConversionSettings::setOnlyIfSmaller(bool value)
{
    if(m_config.onlyIfSmaller == value)
    {
        return;
    }

    m_config.onlyIfSmaller = value;
    emit settingsChanged();
}

// 设置自定义输出目录
void ConversionSettings::setOutputDir(const QString& value)
{
    if(m_config.outputDir == value)
    {
        return;
    }

    m_config.outputDir = value;
    emit settingsChanged();
}

// 设置文件名冲突策略
void ConversionSettings::setConflictPolicy(int value)
{
    const auto policy = static_cast<ConflictPolicy>(value);
    if(m_config.conflictPolicy == policy)
    {
        return;
    }

    m_config.conflictPolicy = policy;
    emit settingsChanged();
}

} // namespace jh
