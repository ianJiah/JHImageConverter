#include "providers/ThumbnailProvider.hpp"

#include "codec/CodecRegistry.hpp"
#include "core/ImageBuffer.hpp"
#include "utils/AtomicFile.hpp"

#include <QImageReader>
#include <QMutexLocker>
#include <QRunnable>
#include <QUrl>

#include <algorithm>
#include <cstring>
#include <memory>

namespace jh
{

namespace
{

// 默认缩略图最大边长（像素）
constexpr int kDefaultThumbSize = 112;

// 缩略图缓存总字节上限（32 MB）
constexpr int kMaxCacheBytes = 32 * 1024 * 1024;

// 使用内置编解码注册表回退解码 Qt 无法读取的格式（如 AVIF / HEIC / JXL）
QImage decodeViaCodecFallback(const QString& filePath)
{
    auto readRes = AtomicFile::readAllBytes(filePath);
    if(!readRes)
    {
        return QImage();
    }

    const QByteArray& rawBytes = readRes.value();
    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(rawBytes.constData()),
        static_cast<std::size_t>(rawBytes.size())
    );

    const ICodec* decoder = CodecRegistry::createDefault().findDecoder(view);
    if(decoder == nullptr)
    {
        return QImage();
    }

    auto decodeRes = decoder->decode(view);
    if(!decodeRes)
    {
        return QImage();
    }

    auto downRes = ImageBuffer::to8Bit(std::move(decodeRes.value()));
    if(!downRes)
    {
        return QImage();
    }

    const ImageBuffer& buffer = downRes.value();
    QImage::Format qFmt = QImage::Format_Invalid;
    std::size_t rowBytes = 0;

    switch(buffer.pixelFormat())
    {
    case PixelFormat::Gray8:
        qFmt = QImage::Format_Grayscale8;
        rowBytes = static_cast<std::size_t>(buffer.width());
        break;
    case PixelFormat::Rgb8:
        qFmt = QImage::Format_RGB888;
        rowBytes = static_cast<std::size_t>(buffer.width()) * 3ULL;
        break;
    case PixelFormat::Rgba8:
        qFmt = QImage::Format_RGBA8888;
        rowBytes = static_cast<std::size_t>(buffer.width()) * 4ULL;
        break;
    default:
        return QImage();
    }

    QImage image(buffer.width(), buffer.height(), qFmt);
    if(image.isNull())
    {
        return QImage();
    }

    for(int y = 0; y < buffer.height(); ++y)
    {
        std::memcpy(image.scanLine(y), buffer.row(y).data(), rowBytes);
    }

    return image;
}

// 异步缩略图响应对象：封装解码结果并在完成后通知 QML 渲染线程
class ThumbnailResponse : public QQuickImageResponse
{
public:
    // 返回加载完成的纹理工厂
    QQuickTextureFactory* textureFactory() const override
    {
        if(m_image.isNull())
        {
            return nullptr;
        }

        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    // 返回失败原因（如有）
    QString errorString() const override
    {
        return m_error;
    }

    // 由工作线程回填结果并触发 finished 信号
    void complete(QImage image, QString error = QString())
    {
        m_image = std::move(image);
        m_error = std::move(error);
        emit finished();
    }

private:
    QImage m_image;     // 解码并缩放后的缩略图
    QString m_error;    // 错误描述
};

// 异步缩略图解码任务
class ThumbnailTask : public QRunnable
{
public:
    ThumbnailTask(
        ThumbnailResponse* response,
        QString filePath,
        QString cacheKey,
        QSize targetSize,
        QMutex* cacheMutex,
        QCache<QString, QImage>* cache)
        : m_response(response)
        , m_filePath(std::move(filePath))
        , m_cacheKey(std::move(cacheKey))
        , m_targetSize(targetSize)
        , m_cacheMutex(cacheMutex)
        , m_cache(cache)
    {
    }

    // 在后台线程执行缩略图读取、等比缩放与缓存写入
    void run() override
    {
        QImageReader reader(m_filePath);
        reader.setAutoTransform(true);

        // 优先让解码器按目标尺寸缩放解码，显著降低大图内存峰值
        const QSize sourceSize = reader.size();
        if(sourceSize.isValid())
        {
            const QSize scaled = sourceSize.scaled(m_targetSize, Qt::KeepAspectRatio);
            reader.setScaledSize(scaled);
        }

        QImage image = reader.read();
        if(image.isNull())
        {
            // 若系统未安装对应 Qt 图像插件（如 AVIF/HEIC/JXL），回退至内置编解码器解码
            image = decodeViaCodecFallback(m_filePath);
        }
        if(image.isNull())
        {
            m_response->complete(QImage(), reader.errorString());
            return;
        }

        // 若读取器未支持缩放解码，则在此补做一次平滑缩放
        if(image.width() > m_targetSize.width() || image.height() > m_targetSize.height())
        {
            image = image.scaled(m_targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }

        // 写入 LRU 缓存
        {
            QMutexLocker locker(m_cacheMutex);
            const int cost = std::max(1, static_cast<int>(image.sizeInBytes()));
            m_cache->insert(m_cacheKey, new QImage(image), cost);
        }

        m_response->complete(std::move(image));
    }

private:
    ThumbnailResponse* m_response = nullptr;    // 目标响应对象（由 QML 引擎管理生命周期）
    QString m_filePath;                         // 源图片本地路径
    QString m_cacheKey;                         // 缓存键（路径 + 尺寸）
    QSize m_targetSize;                         // 目标缩略图尺寸
    QMutex* m_cacheMutex = nullptr;             // 缓存互斥锁
    QCache<QString, QImage>* m_cache = nullptr; // 共享 LRU 缓存
};

} // namespace

// 构造缩略图提供器并配置缓存上限与专用线程池
ThumbnailProvider::ThumbnailProvider()
    : m_cache(kMaxCacheBytes)
{
    m_threadPool.setMaxThreadCount(4);
}

// 响应 QML 异步缩略图请求
QQuickImageResponse* ThumbnailProvider::requestImageResponse(const QString& id, const QSize& requestedSize)
{
    auto* response = new ThumbnailResponse();

    // 还原 URL 编码后的本地路径
    const QString filePath = QUrl::fromPercentEncoding(id.toUtf8());
    const int width = requestedSize.width() > 0 ? requestedSize.width() : kDefaultThumbSize;
    const int height = requestedSize.height() > 0 ? requestedSize.height() : kDefaultThumbSize;
    const QSize targetSize(width, height);
    const QString cacheKey = QStringLiteral("%1|%2x%3").arg(filePath).arg(width).arg(height);

    // 命中缓存则直接返回，避免重复磁盘 IO
    {
        QMutexLocker locker(&m_cacheMutex);
        if(const QImage* cached = m_cache.object(cacheKey))
        {
            QImage copy = *cached;
            locker.unlock();
            QMetaObject::invokeMethod(response, [response, copy = std::move(copy)]() mutable
            {
                response->complete(std::move(copy));
            }, Qt::QueuedConnection);
            return response;
        }
    }

    // 缓存未命中，派发到缩略图线程池异步解码
    m_threadPool.start(new ThumbnailTask(
        response,
        filePath,
        cacheKey,
        targetSize,
        &m_cacheMutex,
        &m_cache
    ));

    return response;
}

} // namespace jh
