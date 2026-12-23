#include "controllers/ConverterController.hpp"
#include "controllers/LanguageManager.hpp"
#include "controllers/SettingsStore.hpp"
#include "models/ConversionSettings.hpp"
#include "models/TaskListModel.hpp"
#include "providers/ThumbnailProvider.hpp"
#include "utils/AndroidStorage.hpp"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>

// 程序入口：初始化 Qt 6 应用、注册异步缩略图提供器与业务上下文对象并按平台加载桌面或移动主界面
int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral(APP_NAME));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setOrganizationName(QStringLiteral("JHStudio"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/ImageConverter/resources/icons/app_icon.svg")));

    // 解析启动参数（支持在桌面端通过 --mobile 预览移动端界面）
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("JHImageConverter 跨平台批量图片转换器"));
    const QCommandLineOption mobilePreviewOption(
        QStringLiteral("mobile"),
        QStringLiteral("强制使用移动端触摸界面布局（便于桌面端预览调试）")
    );
    parser.addOption(mobilePreviewOption);
    parser.process(app);

#ifdef Q_OS_ANDROID
    const bool useMobileUi = true;
    // 启动时预先检测并申请 Android 图片读取权限
    jh::AndroidStorage::requestStoragePermissions();
#else
    const bool useMobileUi = parser.isSet(mobilePreviewOption);
#endif

    // 统一使用跨平台 Basic 控件样式，确保薄荷绿主题外观一致
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // 配置平台适配的默认无衬线字体（Android 使用系统默认中文字体）
#ifdef Q_OS_WIN
    QFont defaultFont(QStringLiteral("Microsoft YaHei UI"));
    defaultFont.setPixelSize(13);
    app.setFont(defaultFont);
#else
    QFont defaultFont = app.font();
    defaultFont.setPixelSize(useMobileUi ? 14 : 13);
    app.setFont(defaultFont);
#endif

    // 构造核心数据模型、设置模型、持久化管理器、语言管理器与控制器
    jh::TaskListModel taskModel;
    jh::ConversionSettings conversionSettings;
    jh::LanguageManager languageManager(&conversionSettings);
    jh::SettingsStore settingsStore(&conversionSettings);
    settingsStore.load();

    // 在构造控制器与加载 QML 前应用已持久化的界面语言
    languageManager.applyLanguage(conversionSettings.language());

    jh::ConverterController converterController(&taskModel, &conversionSettings);

    // 注册 Android 系统分享热启动回调（通过 QueuedConnection 安全切回主线程）
    jh::AndroidStorage::setIncomingSharedHandler([&converterController]()
    {
        QMetaObject::invokeMethod(
            &converterController,
            &jh::ConverterController::importPendingSharedImages,
            Qt::QueuedConnection
        );
    });

    QQmlApplicationEngine engine;
    languageManager.attachUiTargets(&engine, &taskModel, &converterController);

    // 注册异步缩略图提供器（QML 中通过 image://thumbnail/<encodedPath> 访问）
    engine.addImageProvider(QStringLiteral("thumbnail"), new jh::ThumbnailProvider());

    // 注入核心业务对象与界面模式标记到 QML 根上下文
    engine.rootContext()->setContextProperty(QStringLiteral("taskModel"), &taskModel);
    engine.rootContext()->setContextProperty(QStringLiteral("conversionSettings"), &conversionSettings);
    engine.rootContext()->setContextProperty(QStringLiteral("converterController"), &converterController);
    engine.rootContext()->setContextProperty(QStringLiteral("languageManager"), &languageManager);
    engine.rootContext()->setContextProperty(QStringLiteral("isMobileUi"), useMobileUi);

    // 监听模块加载失败事件并输出清晰中文错误
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []()
        {
            qCritical() << "加载 QML 主界面失败，程序即将退出！";
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );

    const QString entryComponent = useMobileUi
        ? QStringLiteral("MobileMain")
        : QStringLiteral("Main");
    qDebug() << "启动" << APP_NAME << "版本" << APP_VERSION << "界面入口：" << entryComponent;
    engine.loadFromModule(QStringLiteral("ImageConverter"), entryComponent);

#ifdef Q_OS_ANDROID
    // 冷启动场景：界面加载就绪后自动拉取系统分享缓存的图片 URI
    QTimer::singleShot(150, &converterController, &jh::ConverterController::importPendingSharedImages);
#endif

    return app.exec();
}
