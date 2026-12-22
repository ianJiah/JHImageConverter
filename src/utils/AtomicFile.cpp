#include "utils/AtomicFile.hpp"

#include "utils/AndroidStorage.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace jh::AtomicFile
{

// 读取文件全部字节到 QByteArray 中（支持本地路径与 Android content:// URI）
Result<QByteArray> readAllBytes(const QString& filePath)
{
    const bool isContent = AndroidStorage::isContentUri(filePath);
    if(!isContent)
    {
        QFileInfo info(filePath);
        if(!info.exists() || !info.isFile())
        {
            return Result<QByteArray>::err(
                Error::make(ErrorCode::FileNotFound, QStringLiteral("源文件不存在：%1").arg(filePath))
            );
        }
    }

    QFile file(filePath);
    if(!file.open(QIODevice::ReadOnly))
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::FileOpenFailed, QStringLiteral("无法打开文件：%1（%2）")
                .arg(filePath, file.errorString()))
        );
    }

    QByteArray content = file.readAll();
    if(file.error() != QFileDevice::NoError)
    {
        return Result<QByteArray>::err(
            Error::make(ErrorCode::FileReadFailed, QStringLiteral("读取文件失败：%1（%2）")
                .arg(filePath, file.errorString()))
        );
    }

    return Result<QByteArray>::ok(std::move(content));
}

// 以原子方式写入文件：先写入同目录临时文件并刷新落盘，再原子替换目标路径
Result<void> writeAllBytes(const QString& targetPath, std::span<const std::byte> data)
{
    if(targetPath.isEmpty())
    {
        return Result<void>::err(
            Error::make(ErrorCode::InvalidArgument, QStringLiteral("目标输出路径不能为空。"))
        );
    }

    // 确保父目录存在
    const QFileInfo targetInfo(targetPath);
    const QDir parentDir = targetInfo.dir();
    if(!parentDir.exists() && !parentDir.mkpath(QStringLiteral(".")))
    {
        return Result<void>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("无法创建输出目录：%1").arg(parentDir.absolutePath()))
        );
    }

    // 使用 QSaveFile 实现跨平台临时文件写入 + 原子 commit 替换
    QSaveFile saveFile(targetPath);
    saveFile.setDirectWriteFallback(false);

    if(!saveFile.open(QIODevice::WriteOnly))
    {
        return Result<void>::err(
            Error::make(ErrorCode::FileOpenFailed, QStringLiteral("无法创建临时文件：%1（%2）")
                .arg(targetPath, saveFile.errorString()))
        );
    }

    if(!data.empty())
    {
        const qint64 expected = static_cast<qint64>(data.size());
        const qint64 written = saveFile.write(reinterpret_cast<const char*>(data.data()), expected);
        if(written != expected)
        {
            saveFile.cancelWriting();
            return Result<void>::err(
                Error::make(ErrorCode::FileWriteFailed, QStringLiteral("写入文件不完整：%1（%2）")
                    .arg(targetPath, saveFile.errorString()))
            );
        }
    }

    if(!saveFile.commit())
    {
        qWarning() << "原子提交输出文件失败：" << targetPath << saveFile.errorString();
        return Result<void>::err(
            Error::make(ErrorCode::FileWriteFailed, QStringLiteral("原子替换目标文件失败：%1（%2）")
                .arg(targetPath, saveFile.errorString()))
        );
    }

    return Result<void>::ok();
}

// 便捷重载：以原子方式将 QByteArray 写入目标文件
Result<void> writeAllBytes(const QString& targetPath, const QByteArray& data)
{
    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(data.constData()),
        static_cast<std::size_t>(data.size())
    );
    return writeAllBytes(targetPath, view);
}

// 写入目标输出（兼容本地文件路径、Android MediaStore 与 SAF 虚拟 URI），返回实际保存路径/URI
Result<QString> writeOutput(const QString& targetPath, std::span<const std::byte> data)
{
    if(targetPath.startsWith(QLatin1String(AndroidStorage::kMediaStorePrefix), Qt::CaseInsensitive))
    {
        const QString fileName = targetPath.mid(QString::fromLatin1(AndroidStorage::kMediaStorePrefix).size());
        return AndroidStorage::saveToMediaStore(
            fileName,
            AndroidStorage::mimeTypeForFileName(fileName),
            data
        );
    }

    if(targetPath.startsWith(QLatin1String(AndroidStorage::kSafOutputPrefix), Qt::CaseInsensitive))
    {
        return AndroidStorage::saveToSafOutput(targetPath, data);
    }

    auto res = writeAllBytes(targetPath, data);
    if(!res)
    {
        return Result<QString>::err(res.error());
    }

    return Result<QString>::ok(targetPath);
}

// 便捷重载：写入 QByteArray 输出并返回实际保存路径/URI
Result<QString> writeOutput(const QString& targetPath, const QByteArray& data)
{
    const std::span<const std::byte> view(
        reinterpret_cast<const std::byte*>(data.constData()),
        static_cast<std::size_t>(data.size())
    );
    return writeOutput(targetPath, view);
}

} // namespace jh::AtomicFile
