#include "controllers/LanguageManager.hpp"

#include "controllers/ConverterController.hpp"
#include "models/ConversionSettings.hpp"
#include "models/TaskListModel.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QQmlApplicationEngine>
#include <QVariantMap>

namespace jh
{

// 构造语言管理器并监听设置对象的语言变更信号
LanguageManager::LanguageManager(ConversionSettings* settings, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
{
    if(m_settings != nullptr)
    {
        connect(m_settings, &ConversionSettings::languageChanged, this, &LanguageManager::applyLanguage);
    }
}

// 绑定 QML 引擎与业务对象，便于语言热切换时联动刷新
void LanguageManager::attachUiTargets(
    QQmlApplicationEngine* engine,
    TaskListModel* taskModel,
    ConverterController* controller)
{
    m_engine = engine;
    m_taskModel = taskModel;
    m_controller = controller;
}

// 将外部语言代码规范化到四语言之一（zh_CN / zh_TW / en_US / ja_JP）
QString LanguageManager::normalizeLanguage(const QString& languageCode)
{
    const QString trimmed = languageCode.trimmed();
    if(trimmed == QLatin1String("zh_TW") ||
       trimmed == QLatin1String("en_US") ||
       trimmed == QLatin1String("ja_JP"))
    {
        return trimmed;
    }

    return QStringLiteral("zh_CN");
}

// 返回供 QML 下拉选择器使用的语言列表
QVariantList LanguageManager::availableLanguages() const
{
    return {
        QVariantMap{
            {QStringLiteral("code"), QStringLiteral("zh_CN")},
            {QStringLiteral("label"), QStringLiteral("简体中文")},
            {QStringLiteral("shortLabel"), QStringLiteral("简")}
        },
        QVariantMap{
            {QStringLiteral("code"), QStringLiteral("zh_TW")},
            {QStringLiteral("label"), QStringLiteral("繁體中文")},
            {QStringLiteral("shortLabel"), QStringLiteral("繁")}
        },
        QVariantMap{
            {QStringLiteral("code"), QStringLiteral("en_US")},
            {QStringLiteral("label"), QStringLiteral("English")},
            {QStringLiteral("shortLabel"), QStringLiteral("EN")}
        },
        QVariantMap{
            {QStringLiteral("code"), QStringLiteral("ja_JP")},
            {QStringLiteral("label"), QStringLiteral("日本語")},
            {QStringLiteral("shortLabel"), QStringLiteral("日")}
        }
    };
}

// 切换并应用指定界面语言
void LanguageManager::setLanguage(const QString& languageCode)
{
    const QString normalized = normalizeLanguage(languageCode);
    if(m_settings != nullptr && m_settings->language() != normalized)
    {
        // 设置模型内部会发出 languageChanged 并触发 applyLanguage
        m_settings->setLanguage(normalized);
        return;
    }

    applyLanguage(normalized);
}

// 安装对应 .qm 翻译文件并触发界面即时重译
void LanguageManager::applyLanguage(const QString& languageCode)
{
    const QString normalized = normalizeLanguage(languageCode);

    // 移除旧翻译器
    if(m_translatorInstalled)
    {
        QCoreApplication::removeTranslator(&m_translator);
        m_translatorInstalled = false;
    }

    // 简体中文为源语言，无需加载额外 .qm 文件
    if(normalized != QLatin1String("zh_CN"))
    {
        const QString qmPath = QStringLiteral(":/i18n/JHImageConverter_%1.qm").arg(normalized);
        if(m_translator.load(qmPath))
        {
            QCoreApplication::installTranslator(&m_translator);
            m_translatorInstalled = true;
            qDebug() << "已加载界面语言包：" << qmPath;
        }
        else
        {
            qWarning() << "加载界面语言包失败，回退简体中文：" << qmPath;
        }
    }
    else
    {
        qDebug() << "已切换界面语言为简体中文（源语言）。";
    }

    m_currentLanguage = normalized;

    // 热刷新 QML 文本与 C++ 模型状态文本
    if(m_engine != nullptr)
    {
        m_engine->retranslate();
    }
    if(m_taskModel != nullptr)
    {
        m_taskModel->refreshTranslations();
    }
    if(m_controller != nullptr)
    {
        m_controller->refreshLanguage();
    }

    emit languageChanged(m_currentLanguage);
}

} // namespace jh
