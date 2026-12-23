#pragma once

#include "core/Types.hpp"

#include <QObject>
#include <QString>

namespace jh
{

// 转换设置模型：双向绑定 QML 设置面板并生成供后台流水线使用的不可变配置快照
class ConversionSettings : public QObject
{
    Q_OBJECT

    // 界面模式：false 为精简模式，true 为专业模式
    Q_PROPERTY(bool proMode READ proMode WRITE setProMode NOTIFY settingsChanged)

    // 界面语言代码（"zh_CN" / "zh_TW" / "en_US" / "ja_JP"）
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)

    // 目标输出格式
    Q_PROPERTY(int targetFormat READ targetFormat WRITE setTargetFormat NOTIFY settingsChanged)
    Q_PROPERTY(QString targetFormatName READ targetFormatName NOTIFY settingsChanged)

    // 编码参数
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY settingsChanged)
    Q_PROPERTY(int encoderSpeed READ encoderSpeed WRITE setEncoderSpeed NOTIFY settingsChanged)
    Q_PROPERTY(int chroma READ chroma WRITE setChroma NOTIFY settingsChanged)
    Q_PROPERTY(int bitDepth READ bitDepth WRITE setBitDepth NOTIFY settingsChanged)
    Q_PROPERTY(bool lossless READ lossless WRITE setLossless NOTIFY settingsChanged)
    Q_PROPERTY(bool progressive READ progressive WRITE setProgressive NOTIFY settingsChanged)
    Q_PROPERTY(int alphaQuality READ alphaQuality WRITE setAlphaQuality NOTIFY settingsChanged)
    Q_PROPERTY(int targetFileSizeKB READ targetFileSizeKB WRITE setTargetFileSizeKB NOTIFY settingsChanged)

    // 色彩管理参数
    Q_PROPERTY(int colorSpace READ colorSpace WRITE setColorSpace NOTIFY settingsChanged)
    Q_PROPERTY(int renderingIntent READ renderingIntent WRITE setRenderingIntent NOTIFY settingsChanged)
    Q_PROPERTY(bool blackPointCompensation READ blackPointCompensation WRITE setBlackPointCompensation NOTIFY settingsChanged)

    // 尺寸与重采样参数
    Q_PROPERTY(int resizeMode READ resizeMode WRITE setResizeMode NOTIFY settingsChanged)
    Q_PROPERTY(int targetWidth READ targetWidth WRITE setTargetWidth NOTIFY settingsChanged)
    Q_PROPERTY(int targetHeight READ targetHeight WRITE setTargetHeight NOTIFY settingsChanged)
    Q_PROPERTY(int scalePercent READ scalePercent WRITE setScalePercent NOTIFY settingsChanged)
    Q_PROPERTY(bool keepAspectRatio READ keepAspectRatio WRITE setKeepAspectRatio NOTIFY settingsChanged)
    Q_PROPERTY(int resampleFilter READ resampleFilter WRITE setResampleFilter NOTIFY settingsChanged)

    // 旋转与镜像翻转参数
    Q_PROPERTY(int rotationDegrees READ rotationDegrees WRITE setRotationDegrees NOTIFY settingsChanged)
    Q_PROPERTY(bool flipHorizontal READ flipHorizontal WRITE setFlipHorizontal NOTIFY settingsChanged)
    Q_PROPERTY(bool flipVertical READ flipVertical WRITE setFlipVertical NOTIFY settingsChanged)
    Q_PROPERTY(bool trimTransparentBorders READ trimTransparentBorders WRITE setTrimTransparentBorders NOTIFY settingsChanged)

    // 元数据控制参数
    Q_PROPERTY(bool keepExif READ keepExif WRITE setKeepExif NOTIFY settingsChanged)
    Q_PROPERTY(bool keepGps READ keepGps WRITE setKeepGps NOTIFY settingsChanged)
    Q_PROPERTY(bool keepIcc READ keepIcc WRITE setKeepIcc NOTIFY settingsChanged)
    Q_PROPERTY(bool keepXmp READ keepXmp WRITE setKeepXmp NOTIFY settingsChanged)

    // 输出控制参数
    Q_PROPERTY(bool outputToSourceDir READ outputToSourceDir WRITE setOutputToSourceDir NOTIFY settingsChanged)
    Q_PROPERTY(bool preserveFolderStructure READ preserveFolderStructure WRITE setPreserveFolderStructure NOTIFY settingsChanged)
    Q_PROPERTY(bool onlyIfSmaller READ onlyIfSmaller WRITE setOnlyIfSmaller NOTIFY settingsChanged)
    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY settingsChanged)
    Q_PROPERTY(int conflictPolicy READ conflictPolicy WRITE setConflictPolicy NOTIFY settingsChanged)

public:
    // 构造转换设置对象并载入推荐默认值
    explicit ConversionSettings(QObject* parent = nullptr);

    // 导出当前设置的不可变配置快照
    ConversionConfig currentConfig() const;

    // 恢复为默认推荐设置
    Q_INVOKABLE void resetDefaults();

    // 各属性读写器
    bool proMode() const { return m_proMode; }
    void setProMode(bool value);

    QString language() const { return m_language; }
    void setLanguage(const QString& value);

    int targetFormat() const { return static_cast<int>(m_config.targetFormat); }
    void setTargetFormat(int value);
    QString targetFormatName() const;

    int quality() const { return m_config.quality; }
    void setQuality(int value);

    int encoderSpeed() const { return m_config.encoderSpeed; }
    void setEncoderSpeed(int value);

    int chroma() const { return static_cast<int>(m_config.chroma); }
    void setChroma(int value);

    int bitDepth() const { return m_config.bitDepth; }
    void setBitDepth(int value);

    bool lossless() const { return m_config.lossless; }
    void setLossless(bool value);

    bool progressive() const { return m_config.progressive; }
    void setProgressive(bool value);

    int alphaQuality() const { return m_config.alphaQuality; }
    void setAlphaQuality(int value);

    int targetFileSizeKB() const { return m_config.targetFileSizeKB; }
    void setTargetFileSizeKB(int value);

    int colorSpace() const { return static_cast<int>(m_config.colorSpace); }
    void setColorSpace(int value);

    int renderingIntent() const { return static_cast<int>(m_config.renderingIntent); }
    void setRenderingIntent(int value);

    bool blackPointCompensation() const { return m_config.blackPointCompensation; }
    void setBlackPointCompensation(bool value);

    int resizeMode() const { return static_cast<int>(m_config.resizeMode); }
    void setResizeMode(int value);

    int targetWidth() const { return m_config.targetWidth; }
    void setTargetWidth(int value);

    int targetHeight() const { return m_config.targetHeight; }
    void setTargetHeight(int value);

    int scalePercent() const { return m_config.scalePercent; }
    void setScalePercent(int value);

    bool keepAspectRatio() const { return m_config.keepAspectRatio; }
    void setKeepAspectRatio(bool value);

    int resampleFilter() const { return static_cast<int>(m_config.resampleFilter); }
    void setResampleFilter(int value);

    int rotationDegrees() const { return m_config.rotationDegrees; }
    void setRotationDegrees(int value);

    bool flipHorizontal() const { return m_config.flipHorizontal; }
    void setFlipHorizontal(bool value);

    bool flipVertical() const { return m_config.flipVertical; }
    void setFlipVertical(bool value);

    bool trimTransparentBorders() const { return m_config.trimTransparentBorders; }
    void setTrimTransparentBorders(bool value);

    bool keepExif() const { return m_config.keepExif; }
    void setKeepExif(bool value);

    bool keepGps() const { return m_config.keepGps; }
    void setKeepGps(bool value);

    bool keepIcc() const { return m_config.keepIcc; }
    void setKeepIcc(bool value);

    bool keepXmp() const { return m_config.keepXmp; }
    void setKeepXmp(bool value);

    bool outputToSourceDir() const { return m_config.outputToSourceDir; }
    void setOutputToSourceDir(bool value);

    bool preserveFolderStructure() const { return m_config.preserveFolderStructure; }
    void setPreserveFolderStructure(bool value);

    bool onlyIfSmaller() const { return m_config.onlyIfSmaller; }
    void setOnlyIfSmaller(bool value);

    QString outputDir() const { return m_config.outputDir; }
    void setOutputDir(const QString& value);

    int conflictPolicy() const { return static_cast<int>(m_config.conflictPolicy); }
    void setConflictPolicy(int value);

signals:
    // 任意设置项变更时通知界面更新
    void settingsChanged();

    // 界面语言变更时通知语言管理器热切换翻译
    void languageChanged(const QString& language);

private:
    bool m_proMode = false;                     // 当前是否处于专业模式
    QString m_language = QStringLiteral("zh_CN"); // 当前界面语言代码
    ConversionConfig m_config;                  // 当前全部转换参数
};

} // namespace jh
