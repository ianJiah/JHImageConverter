#include "controllers/ConverterController.hpp"
#include "controllers/SettingsStore.hpp"
#include "models/ConversionSettings.hpp"
#include "models/TaskListModel.hpp"
#include "providers/ThumbnailProvider.hpp"

#include <QDebug>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

// 程序入口：初始化 Qt 6 应用、注册异步缩略图提供器与业务上下文对象并加载 QML 主界面
int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral(APP_NAME));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setOrganizationName(QStringLiteral("JHStudio"));
    app.setWindowIcon(QIcon(QStringLiteral(":/qt/qml/ImageConverter/resources/icons/app_icon.svg")));

    // 统一使用跨平台 Basic 控件样式，确保薄荷绿主题外观一致
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // 配置全局默认无衬线中文字体
    QFont defaultFont(QStringLiteral("Microsoft YaHei UI"));
    defaultFont.setPixelSize(13);
    app.setFont(defaultFont);

    // 构造核心数据模型、设置模型、持久化管理器与控制器
    jh::TaskListModel taskModel;
    jh::ConversionSettings conversionSettings;
    jh::SettingsStore settingsStore(&conversionSettings);
    settingsStore.load();

    jh::ConverterController converterController(&taskModel, &conversionSettings);

    QQmlApplicationEngine engine;

    // 注册异步缩略图提供器（QML 中通过 image://thumbnail/<encodedPath> 访问）
    engine.addImageProvider(QStringLiteral("thumbnail"), new jh::ThumbnailProvider());

    // 注入核心业务对象到 QML 根上下文
    engine.rootContext()->setContextProperty(QStringLiteral("taskModel"), &taskModel);
    engine.rootContext()->setContextProperty(QStringLiteral("conversionSettings"), &conversionSettings);
    engine.rootContext()->setContextProperty(QStringLiteral("converterController"), &converterController);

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

    qDebug() << "启动" << APP_NAME << "版本" << APP_VERSION;
    engine.loadFromModule(QStringLiteral("ImageConverter"), QStringLiteral("Main"));

    return app.exec();
}
