#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

namespace jh
{

// 异步缩略图提供器：通过后台线程池按需解码缩略图并配合 LRU 缓存，保证大列表滚动流畅
class ThumbnailProvider : public QQuickAsyncImageProvider
{
public:
    // 构造缩略图提供器并配置缓存上限与专用线程池
    ThumbnailProvider();

    // 响应 QML image://thumbnail/<encodedPath> 异步图像请求
    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

private:
    QThreadPool m_threadPool;           // 缩略图解码专用线程池
    QMutex m_cacheMutex;                // 保护 LRU 缓存的互斥锁
    QCache<QString, QImage> m_cache;    // 基于像素字节成本的 LRU 缩略图缓存
};

} // namespace jh
