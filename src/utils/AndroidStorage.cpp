#include "utils/AndroidStorage.hpp"

#include <QDebug>
#include <QFileInfo>
#include <QUrl>

#include <mutex>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qnativeinterface.h>
#endif

namespace jh::AndroidStorage
{

namespace
{

// Java 桥接工具类全限定名
#ifdef Q_OS_ANDROID
constexpr const char* kBridgeClass = "com/jhstudio/imageconverter/StorageBridge";
constexpr const char* kMainActivityClass = "com/jhstudio/imageconverter/MainActivity";
#endif

// 分享热启动回调保护锁与函数对象
std::mutex g_sharedHandlerMutex;
std::function<void()> g_sharedHandler;

#ifdef Q_OS_ANDROID
// JNI 原生回调：由 MainActivity.onNewIntent 触发，转交 C++ 侧回调
void JNICALL onNativeSharedImagesReceived(JNIEnv* /*env*/, jclass /*clazz*/)
{
    std::function<void()> handler;
    {
        std::lock_guard<std::mutex> lock(g_sharedHandlerMutex);
        handler = g_sharedHandler;
    }

    if(handler)
    {
        handler();
    }
}

// 将 nativeOnSharedImagesReceived 注册到 Java 层 MainActivity
void registerMainActivityNatives()
{
    static bool registered = false;
    if(registered)
    {
        return;
    }

    QJniEnvironment env;
    jclass activityClass = env.findClass(kMainActivityClass);
    if(activityClass == nullptr)
    {
        qWarning() << "未找到 Android MainActivity 类，无法注册分享热启动回调。";
        env.checkAndClearExceptions();
        return;
    }

    const JNINativeMethod methods[] = {
        {"nativeOnSharedImagesReceived", "()V", reinterpret_cast<void*>(&onNativeSharedImagesReceived)}
    };

    const jint ret = env->RegisterNatives(activityClass, methods, 1);
    env->DeleteLocalRef(activityClass);
    if(ret == JNI_OK)
    {
        registered = true;
        qDebug() << "已成功注册 Android 系统分享热启动 JNI 回调。";
    }
    else
    {
        qWarning() << "注册 Android 分享 JNI 回调失败，错误码：" << ret;
        env.checkAndClearExceptions();
    }
}
#endif

// 从 URL 或路径提取基础文件名回退值
QString fallbackFileName(const QString& uriOrPath)
{
    const QUrl url(uriOrPath);
    const QString decoded = url.isValid() ? url.path() : uriOrPath;
    const QString name = QFileInfo(decoded).fileName();
    return name.isEmpty() ? QStringLiteral("image") : name;
}

} // namespace

// 判断路径是否为 Android content:// URI
bool isContentUri(const QString& path)
{
    return path.startsWith(QLatin1String("content://"), Qt::CaseInsensitive);
}

// 判断路径是否为虚拟输出 URI（mediastore:// 或 saf://）
bool isVirtualOutputUri(const QString& path)
{
    return path.startsWith(QLatin1String(kMediaStorePrefix), Qt::CaseInsensitive) ||
           path.startsWith(QLatin1String(kSafOutputPrefix), Qt::CaseInsensitive);
}

// 解析 content:// URI 的人类可读文件名
QString resolveDisplayName(const QString& uriOrPath)
{
    if(!isContentUri(uriOrPath))
    {
        return QFileInfo(uriOrPath).fileName();
    }

#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(context.isValid())
    {
        const QJniObject jUri = QJniObject::fromString(uriOrPath);
        const QJniObject result = QJniObject::callStaticObjectMethod(
            kBridgeClass,
            "getDisplayName",
            "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
            context.object(),
            jUri.object<jstring>()
        );
        if(result.isValid())
        {
            const QString name = result.toString();
            if(!name.isEmpty())
            {
                return name;
            }
        }
    }
#endif

    return fallbackFileName(uriOrPath);
}

// 构造指向 Android 相册 Pictures/JHImageConverter 的虚拟输出 URI
QString makeMediaStoreOutputUri(const QString& fileName)
{
    return QStringLiteral("%1%2").arg(QLatin1String(kMediaStorePrefix), fileName);
}

// 构造指向 Android SAF 目录树的虚拟输出 URI
QString makeSafOutputUri(const QString& treeUri, const QString& fileName)
{
    const QString encodedTree = QString::fromLatin1(QUrl::toPercentEncoding(treeUri));
    return QStringLiteral("%1%2|%3").arg(QLatin1String(kSafOutputPrefix), encodedTree, fileName);
}

// 按文件扩展名推断常见图片 MIME 类型
QString mimeTypeForFileName(const QString& fileName)
{
    const QString ext = QFileInfo(fileName).suffix().toLower();
    if(ext == QLatin1String("jpg") || ext == QLatin1String("jpeg"))
    {
        return QStringLiteral("image/jpeg");
    }
    if(ext == QLatin1String("png"))
    {
        return QStringLiteral("image/png");
    }
    if(ext == QLatin1String("webp"))
    {
        return QStringLiteral("image/webp");
    }
    if(ext == QLatin1String("avif"))
    {
        return QStringLiteral("image/avif");
    }
    if(ext == QLatin1String("heic") || ext == QLatin1String("heif"))
    {
        return QStringLiteral("image/heic");
    }
    if(ext == QLatin1String("jxl"))
    {
        return QStringLiteral("image/jxl");
    }
    if(ext == QLatin1String("tif") || ext == QLatin1String("tiff"))
    {
        return QStringLiteral("image/tiff");
    }
    if(ext == QLatin1String("bmp"))
    {
        return QStringLiteral("image/bmp");
    }
    return QStringLiteral("image/*");
}

// 将字节数据写入 Android MediaStore 相册并返回真实 content:// URI
Result<QString> saveToMediaStore(
    const QString& fileName,
    const QString& mimeType,
    std::span<const std::byte> data)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(!context.isValid())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("无法获取 Android 应用上下文。"))
        );
    }

    QJniEnvironment env;
    jbyteArray byteArray = env->NewByteArray(static_cast<jsize>(data.size()));
    if(byteArray == nullptr)
    {
        return Result<QString>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("分配 Android 输出缓冲失败。"))
        );
    }

    if(!data.empty())
    {
        env->SetByteArrayRegion(
            byteArray,
            0,
            static_cast<jsize>(data.size()),
            reinterpret_cast<const jbyte*>(data.data())
        );
    }

    const QJniObject jName = QJniObject::fromString(fileName);
    const QJniObject jMime = QJniObject::fromString(mimeType.isEmpty() ? mimeTypeForFileName(fileName) : mimeType);
    const QJniObject result = QJniObject::callStaticObjectMethod(
        kBridgeClass,
        "saveToGallery",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;[B)Ljava/lang/String;",
        context.object(),
        jName.object<jstring>(),
        jMime.object<jstring>(),
        byteArray
    );
    env->DeleteLocalRef(byteArray);

    if(!result.isValid())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("写入 Android 相册失败：%1").arg(fileName))
        );
    }

    const QString savedUri = result.toString();
    if(savedUri.isEmpty())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("Android 相册返回空 URI：%1").arg(fileName))
        );
    }

    qDebug() << "已保存到 Android 相册：" << fileName << "->" << savedUri;
    return Result<QString>::ok(savedUri);
#else
    Q_UNUSED(fileName)
    Q_UNUSED(mimeType)
    Q_UNUSED(data)
    return Result<QString>::err(
        Error::make(ErrorCode::NotImplemented, QStringLiteral("当前平台不支持写入 Android 相册。"))
    );
#endif
}

// 将字节数据写入 Android SAF 虚拟输出 URI 并返回真实 content:// URI
Result<QString> saveToSafOutput(
    const QString& safOutputUri,
    std::span<const std::byte> data)
{
    const QString prefix = QLatin1String(kSafOutputPrefix);
    if(!safOutputUri.startsWith(prefix, Qt::CaseInsensitive))
    {
        return Result<QString>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("无效的 SAF 输出地址：%1").arg(safOutputUri))
        );
    }

    const QString payload = safOutputUri.mid(prefix.size());
    const int sepIndex = payload.indexOf(QLatin1Char('|'));
    if(sepIndex <= 0 || sepIndex >= payload.size() - 1)
    {
        return Result<QString>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("SAF 输出地址格式错误：%1").arg(safOutputUri))
        );
    }

    const QString treeUri = QUrl::fromPercentEncoding(payload.left(sepIndex).toUtf8());
    const QString fileName = payload.mid(sepIndex + 1);
    const QString mimeType = mimeTypeForFileName(fileName);

#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(!context.isValid())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("无法获取 Android 应用上下文。"))
        );
    }

    QJniEnvironment env;
    jbyteArray byteArray = env->NewByteArray(static_cast<jsize>(data.size()));
    if(byteArray == nullptr)
    {
        return Result<QString>::err(
            Error::make(ErrorCode::OutOfMemory, QStringLiteral("分配 Android 输出缓冲失败。"))
        );
    }

    if(!data.empty())
    {
        env->SetByteArrayRegion(
            byteArray,
            0,
            static_cast<jsize>(data.size()),
            reinterpret_cast<const jbyte*>(data.data())
        );
    }

    const QJniObject jTree = QJniObject::fromString(treeUri);
    const QJniObject jName = QJniObject::fromString(fileName);
    const QJniObject jMime = QJniObject::fromString(mimeType);
    const QJniObject result = QJniObject::callStaticObjectMethod(
        kBridgeClass,
        "saveToTreeUri",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[B)Ljava/lang/String;",
        context.object(),
        jTree.object<jstring>(),
        jName.object<jstring>(),
        jMime.object<jstring>(),
        byteArray
    );
    env->DeleteLocalRef(byteArray);

    if(!result.isValid())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("写入 Android 目录失败：%1").arg(fileName))
        );
    }

    const QString savedUri = result.toString();
    if(savedUri.isEmpty())
    {
        return Result<QString>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("Android SAF 返回空 URI：%1").arg(fileName))
        );
    }

    qDebug() << "已保存到 Android SAF 目录：" << fileName << "->" << savedUri;
    return Result<QString>::ok(savedUri);
#else
    Q_UNUSED(treeUri)
    Q_UNUSED(fileName)
    Q_UNUSED(mimeType)
    Q_UNUSED(data)
    return Result<QString>::err(
        Error::make(ErrorCode::NotImplemented, QStringLiteral("当前平台不支持写入 Android SAF 目录。"))
    );
#endif
}

// 在 Android 上拉起系统分享面板分享图片
bool shareFile(const QString& uriOrPath, const QString& mimeType)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(!context.isValid() || uriOrPath.isEmpty())
    {
        return false;
    }

    const QJniObject jUri = QJniObject::fromString(uriOrPath);
    const QString resolvedMime = mimeType.isEmpty() ? mimeTypeForFileName(resolveDisplayName(uriOrPath)) : mimeType;
    const QJniObject jMime = QJniObject::fromString(resolvedMime);
    return QJniObject::callStaticMethod<jboolean>(
        kBridgeClass,
        "shareImage",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z",
        context.object(),
        jUri.object<jstring>(),
        jMime.object<jstring>()
    ) == JNI_TRUE;
#else
    Q_UNUSED(uriOrPath)
    Q_UNUSED(mimeType)
    return false;
#endif
}

// 在 Android 上打开系统相册
bool openGallery()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(!context.isValid())
    {
        return false;
    }

    return QJniObject::callStaticMethod<jboolean>(
        kBridgeClass,
        "openGallery",
        "(Landroid/content/Context;)Z",
        context.object()
    ) == JNI_TRUE;
#else
    return false;
#endif
}

// 在 Android 上检查并请求必要的图片读取/保存权限
bool requestStoragePermissions()
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if(!context.isValid())
    {
        return false;
    }

    return QJniObject::callStaticMethod<jboolean>(
        kBridgeClass,
        "requestStoragePermissions",
        "(Landroid/content/Context;)Z",
        context.object()
    ) == JNI_TRUE;
#else
    return true;
#endif
}

// 拉取并清空由系统分享（SEND / SEND_MULTIPLE）传入的待导入图片 URI 列表
QList<QUrl> takePendingSharedUrls()
{
    QList<QUrl> urls;
#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    const QJniObject arrayObj = QJniObject::callStaticObjectMethod(
        kMainActivityClass,
        "consumePendingSharedUris",
        "()[Ljava/lang/String;"
    );
    if(!arrayObj.isValid())
    {
        env.checkAndClearExceptions();
        return urls;
    }

    auto jArray = arrayObj.object<jobjectArray>();
    const jsize count = env->GetArrayLength(jArray);
    urls.reserve(count);

    for(jsize i = 0; i < count; ++i)
    {
        jobject elem = env->GetObjectArrayElement(jArray, i);
        if(elem == nullptr)
        {
            continue;
        }
        const QString uriStr = QJniObject(elem).toString().trimmed();
        env->DeleteLocalRef(elem);
        if(!uriStr.isEmpty())
        {
            const QUrl url(uriStr);
            if(url.isValid())
            {
                urls.append(url);
            }
        }
    }
#endif
    return urls;
}

// 注册热启动收到系统分享时的通知回调
void setIncomingSharedHandler(std::function<void()> handler)
{
    {
        std::lock_guard<std::mutex> lock(g_sharedHandlerMutex);
        g_sharedHandler = std::move(handler);
    }
#ifdef Q_OS_ANDROID
    registerMainActivityNatives();
#endif
}

} // namespace jh::AndroidStorage
