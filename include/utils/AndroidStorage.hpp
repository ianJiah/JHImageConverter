#pragma once

#include "core/Result.hpp"

#include <QList>
#include <QString>
#include <QUrl>

#include <cstddef>
#include <functional>
#include <span>

namespace jh::AndroidStorage
{

// 虚拟输出 URI 前缀：保存到 Android 相册 MediaStore（Pictures/JHImageConverter）
inline constexpr const char* kMediaStorePrefix = "mediastore://";

// 虚拟输出 URI 前缀：保存到 Android SAF 目录树（content://...）
inline constexpr const char* kSafOutputPrefix = "saf://";

// 判断路径是否为 Android content:// URI
bool isContentUri(const QString& path);

// 判断路径是否为虚拟输出 URI（mediastore:// 或 saf://）
bool isVirtualOutputUri(const QString& path);

// 解析 content:// URI 的人类可读文件名（非 Android 或失败时回退至路径末尾段）
QString resolveDisplayName(const QString& uriOrPath);

// 构造指向 Android 相册 Pictures/JHImageConverter 的虚拟输出 URI
QString makeMediaStoreOutputUri(const QString& fileName);

// 构造指向 Android SAF 目录树的虚拟输出 URI
QString makeSafOutputUri(const QString& treeUri, const QString& fileName);

// 按文件扩展名推断常见图片 MIME 类型
QString mimeTypeForFileName(const QString& fileName);

// 将字节数据写入 Android MediaStore 相册并返回真实 content:// URI（非 Android 返回不支持错误）
Result<QString> saveToMediaStore(
    const QString& fileName,
    const QString& mimeType,
    std::span<const std::byte> data
);

// 将字节数据写入 Android SAF 虚拟输出 URI 并返回真实 content:// URI（非 Android 返回不支持错误）
Result<QString> saveToSafOutput(
    const QString& safOutputUri,
    std::span<const std::byte> data
);

// 在 Android 上拉起系统分享面板分享图片（非 Android 返回 false）
bool shareFile(const QString& uriOrPath, const QString& mimeType = QString());

// 在 Android 上打开系统相册（非 Android 返回 false）
bool openGallery();

// 在 Android 上检查并请求必要的图片读取/保存权限（非 Android 直接返回 true）
bool requestStoragePermissions();

// 拉取并清空由系统分享（SEND / SEND_MULTIPLE）传入的待导入图片 URI 列表
QList<QUrl> takePendingSharedUrls();

// 注册热启动收到系统分享时的通知回调（同时在 Android 上完成 JNI 原生回调注册）
void setIncomingSharedHandler(std::function<void()> handler);

} // namespace jh::AndroidStorage
