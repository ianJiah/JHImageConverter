#include "controllers/SettingsStore.hpp"

#include "utils/AtomicFile.hpp"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace jh
{

// 构造设置持久化对象并绑定到 ConversionSettings
SettingsStore::SettingsStore(ConversionSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    m_saveTimer.setInterval(400);
    m_saveTimer.setSingleShot(true);
    connect(&m_saveTimer, &QTimer::timeout, this, &SettingsStore::saveNow);

    if(m_settings != nullptr)
    {
        connect(m_settings, &ConversionSettings::settingsChanged, this, &SettingsStore::scheduleSave);
    }
}

// 析构前若存在未落盘的更改则立即保存
SettingsStore::~SettingsStore()
{
    if(m_saveTimer.isActive())
    {
        m_saveTimer.stop();
        saveNow();
    }
}

// 获取配置文件绝对路径
QString SettingsStore::configFilePath() const
{
    const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(baseDir).filePath(QStringLiteral("settings.json"));
}

// 从本地配置文件加载设置
void SettingsStore::load()
{
    if(m_settings == nullptr)
    {
        return;
    }

    const QString path = configFilePath();
    if(!QFileInfo::exists(path))
    {
        qDebug() << "未发现历史配置文件，使用默认推荐参数。";
        return;
    }

    auto readRes = AtomicFile::readAllBytes(path);
    if(!readRes)
    {
        qWarning() << "读取配置文件失败，使用默认值：" << readRes.error().message;
        return;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(readRes.value(), &parseError);
    if(parseError.error != QJsonParseError::NoError || !doc.isObject())
    {
        qWarning() << "配置文件 JSON 解析失败，使用默认值：" << parseError.errorString();
        return;
    }

    const QJsonObject obj = doc.object();
    m_isLoading = true;

    if(obj.contains(QStringLiteral("proMode"))) m_settings->setProMode(obj.value(QStringLiteral("proMode")).toBool());
    if(obj.contains(QStringLiteral("language"))) m_settings->setLanguage(obj.value(QStringLiteral("language")).toString());
    if(obj.contains(QStringLiteral("targetFormat"))) m_settings->setTargetFormat(obj.value(QStringLiteral("targetFormat")).toInt());
    if(obj.contains(QStringLiteral("quality"))) m_settings->setQuality(obj.value(QStringLiteral("quality")).toInt());
    if(obj.contains(QStringLiteral("encoderSpeed"))) m_settings->setEncoderSpeed(obj.value(QStringLiteral("encoderSpeed")).toInt());
    if(obj.contains(QStringLiteral("chroma"))) m_settings->setChroma(obj.value(QStringLiteral("chroma")).toInt());
    if(obj.contains(QStringLiteral("bitDepth"))) m_settings->setBitDepth(obj.value(QStringLiteral("bitDepth")).toInt());
    if(obj.contains(QStringLiteral("lossless"))) m_settings->setLossless(obj.value(QStringLiteral("lossless")).toBool());
    if(obj.contains(QStringLiteral("progressive"))) m_settings->setProgressive(obj.value(QStringLiteral("progressive")).toBool());
    if(obj.contains(QStringLiteral("alphaQuality"))) m_settings->setAlphaQuality(obj.value(QStringLiteral("alphaQuality")).toInt());
    if(obj.contains(QStringLiteral("targetFileSizeKB"))) m_settings->setTargetFileSizeKB(obj.value(QStringLiteral("targetFileSizeKB")).toInt());

    if(obj.contains(QStringLiteral("colorSpace"))) m_settings->setColorSpace(obj.value(QStringLiteral("colorSpace")).toInt());
    if(obj.contains(QStringLiteral("renderingIntent"))) m_settings->setRenderingIntent(obj.value(QStringLiteral("renderingIntent")).toInt());
    if(obj.contains(QStringLiteral("blackPointCompensation"))) m_settings->setBlackPointCompensation(obj.value(QStringLiteral("blackPointCompensation")).toBool());

    if(obj.contains(QStringLiteral("resizeMode"))) m_settings->setResizeMode(obj.value(QStringLiteral("resizeMode")).toInt());
    if(obj.contains(QStringLiteral("targetWidth"))) m_settings->setTargetWidth(obj.value(QStringLiteral("targetWidth")).toInt());
    if(obj.contains(QStringLiteral("targetHeight"))) m_settings->setTargetHeight(obj.value(QStringLiteral("targetHeight")).toInt());
    if(obj.contains(QStringLiteral("scalePercent"))) m_settings->setScalePercent(obj.value(QStringLiteral("scalePercent")).toInt());
    if(obj.contains(QStringLiteral("keepAspectRatio"))) m_settings->setKeepAspectRatio(obj.value(QStringLiteral("keepAspectRatio")).toBool());
    if(obj.contains(QStringLiteral("resampleFilter"))) m_settings->setResampleFilter(obj.value(QStringLiteral("resampleFilter")).toInt());

    if(obj.contains(QStringLiteral("rotationDegrees"))) m_settings->setRotationDegrees(obj.value(QStringLiteral("rotationDegrees")).toInt());
    if(obj.contains(QStringLiteral("flipHorizontal"))) m_settings->setFlipHorizontal(obj.value(QStringLiteral("flipHorizontal")).toBool());
    if(obj.contains(QStringLiteral("flipVertical"))) m_settings->setFlipVertical(obj.value(QStringLiteral("flipVertical")).toBool());
    if(obj.contains(QStringLiteral("trimTransparentBorders"))) m_settings->setTrimTransparentBorders(obj.value(QStringLiteral("trimTransparentBorders")).toBool());

    if(obj.contains(QStringLiteral("keepExif"))) m_settings->setKeepExif(obj.value(QStringLiteral("keepExif")).toBool());
    if(obj.contains(QStringLiteral("keepGps"))) m_settings->setKeepGps(obj.value(QStringLiteral("keepGps")).toBool());
    if(obj.contains(QStringLiteral("keepIcc"))) m_settings->setKeepIcc(obj.value(QStringLiteral("keepIcc")).toBool());
    if(obj.contains(QStringLiteral("keepXmp"))) m_settings->setKeepXmp(obj.value(QStringLiteral("keepXmp")).toBool());

    if(obj.contains(QStringLiteral("outputToSourceDir"))) m_settings->setOutputToSourceDir(obj.value(QStringLiteral("outputToSourceDir")).toBool());
    if(obj.contains(QStringLiteral("preserveFolderStructure"))) m_settings->setPreserveFolderStructure(obj.value(QStringLiteral("preserveFolderStructure")).toBool());
    if(obj.contains(QStringLiteral("onlyIfSmaller"))) m_settings->setOnlyIfSmaller(obj.value(QStringLiteral("onlyIfSmaller")).toBool());
    if(obj.contains(QStringLiteral("outputDir"))) m_settings->setOutputDir(obj.value(QStringLiteral("outputDir")).toString());
    if(obj.contains(QStringLiteral("conflictPolicy"))) m_settings->setConflictPolicy(obj.value(QStringLiteral("conflictPolicy")).toInt());

    m_isLoading = false;
    qDebug() << "已从本地配置恢复用户设置：" << path;
}

// 立即将当前设置写入配置文件
void SettingsStore::saveNow() const
{
    if(m_settings == nullptr)
    {
        return;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("proMode"), m_settings->proMode());
    obj.insert(QStringLiteral("language"), m_settings->language());
    obj.insert(QStringLiteral("targetFormat"), m_settings->targetFormat());
    obj.insert(QStringLiteral("quality"), m_settings->quality());
    obj.insert(QStringLiteral("encoderSpeed"), m_settings->encoderSpeed());
    obj.insert(QStringLiteral("chroma"), m_settings->chroma());
    obj.insert(QStringLiteral("bitDepth"), m_settings->bitDepth());
    obj.insert(QStringLiteral("lossless"), m_settings->lossless());
    obj.insert(QStringLiteral("progressive"), m_settings->progressive());
    obj.insert(QStringLiteral("alphaQuality"), m_settings->alphaQuality());
    obj.insert(QStringLiteral("targetFileSizeKB"), m_settings->targetFileSizeKB());

    obj.insert(QStringLiteral("colorSpace"), m_settings->colorSpace());
    obj.insert(QStringLiteral("renderingIntent"), m_settings->renderingIntent());
    obj.insert(QStringLiteral("blackPointCompensation"), m_settings->blackPointCompensation());

    obj.insert(QStringLiteral("resizeMode"), m_settings->resizeMode());
    obj.insert(QStringLiteral("targetWidth"), m_settings->targetWidth());
    obj.insert(QStringLiteral("targetHeight"), m_settings->targetHeight());
    obj.insert(QStringLiteral("scalePercent"), m_settings->scalePercent());
    obj.insert(QStringLiteral("keepAspectRatio"), m_settings->keepAspectRatio());
    obj.insert(QStringLiteral("resampleFilter"), m_settings->resampleFilter());

    obj.insert(QStringLiteral("rotationDegrees"), m_settings->rotationDegrees());
    obj.insert(QStringLiteral("flipHorizontal"), m_settings->flipHorizontal());
    obj.insert(QStringLiteral("flipVertical"), m_settings->flipVertical());
    obj.insert(QStringLiteral("trimTransparentBorders"), m_settings->trimTransparentBorders());

    obj.insert(QStringLiteral("keepExif"), m_settings->keepExif());
    obj.insert(QStringLiteral("keepGps"), m_settings->keepGps());
    obj.insert(QStringLiteral("keepIcc"), m_settings->keepIcc());
    obj.insert(QStringLiteral("keepXmp"), m_settings->keepXmp());

    obj.insert(QStringLiteral("outputToSourceDir"), m_settings->outputToSourceDir());
    obj.insert(QStringLiteral("preserveFolderStructure"), m_settings->preserveFolderStructure());
    obj.insert(QStringLiteral("onlyIfSmaller"), m_settings->onlyIfSmaller());
    obj.insert(QStringLiteral("outputDir"), m_settings->outputDir());
    obj.insert(QStringLiteral("conflictPolicy"), m_settings->conflictPolicy());

    const QByteArray json = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    auto writeRes = AtomicFile::writeAllBytes(configFilePath(), json);
    if(!writeRes)
    {
        qWarning() << "保存配置文件失败：" << writeRes.error().message;
    }
}

// 监听设置变更，启动 400ms 防抖定时器
void SettingsStore::scheduleSave()
{
    if(m_isLoading)
    {
        return;
    }

    m_saveTimer.start();
}

} // namespace jh
