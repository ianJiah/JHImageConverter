#pragma once

#include <QObject>
#include <QString>
#include <QTranslator>
#include <QVariantList>

class QQmlApplicationEngine;

namespace jh
{

class ConversionSettings;
class TaskListModel;
class ConverterController;

// 多语言国际化管理器：支持简体中文、繁体中文、英文与日文的运行时热切换
class LanguageManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentLanguage READ currentLanguage WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QVariantList availableLanguages READ availableLanguages CONSTANT)

public:
    // 构造语言管理器并关联设置对象
    explicit LanguageManager(
        ConversionSettings* settings,
        QObject* parent = nullptr
    );

    // 绑定 QML 引擎与业务对象，用于切换语言时即时触发界面重译
    void attachUiTargets(
        QQmlApplicationEngine* engine,
        TaskListModel* taskModel,
        ConverterController* controller
    );

    // 获取当前界面语言代码
    QString currentLanguage() const { return m_currentLanguage; }

    // 切换并立即应用指定语言（同时写回 ConversionSettings 持久化）
    Q_INVOKABLE void setLanguage(const QString& languageCode);

    // 仅应用语言翻译文件（启动加载或外部设置变更时调用）
    void applyLanguage(const QString& languageCode);

    // 获取可选语言列表（含 code / label / shortLabel）
    QVariantList availableLanguages() const;

signals:
    // 当前界面语言变更完成后发出
    void languageChanged(const QString& languageCode);

private:
    // 将语言代码规范化为受支持的四语言之一
    static QString normalizeLanguage(const QString& languageCode);

    ConversionSettings* m_settings = nullptr;     // 设置模型引用
    QQmlApplicationEngine* m_engine = nullptr;    // QML 引擎引用（用于 retranslate）
    TaskListModel* m_taskModel = nullptr;         // 任务列表模型引用
    ConverterController* m_controller = nullptr;  // 转换控制器引用
    QTranslator m_translator;                     // 当前已安装的 Qt 翻译器
    bool m_translatorInstalled = false;           // 翻译器是否已安装到 QCoreApplication
    QString m_currentLanguage = QStringLiteral("zh_CN"); // 当前生效语言代码
};

} // namespace jh
