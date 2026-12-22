#pragma once

#include "core/Result.hpp"

#include <QByteArray>
#include <QString>

#include <cstddef>
#include <span>

namespace jh::AtomicFile
{

// 读取文件全部字节到 QByteArray 中
Result<QByteArray> readAllBytes(const QString& filePath);

// 以原子方式写入文件：先写入同目录临时文件并刷新落盘，再原子替换目标路径
Result<void> writeAllBytes(const QString& targetPath, std::span<const std::byte> data);

// 便捷重载：以原子方式将 QByteArray 写入目标文件
Result<void> writeAllBytes(const QString& targetPath, const QByteArray& data);

} // namespace jh::AtomicFile
