#pragma once

#include "core/Types.hpp"

#include <QString>

#include <cstddef>
#include <span>

namespace jh::MagicSniffer
{

// 读取文件头魔数字节并识别真实图片格式，避免扩展名错误导致误判
ImageFormat detectFromFile(const QString& filePath);

// 基于内存中的文件头字节视图识别图片格式
ImageFormat detectFromBytes(std::span<const std::byte> header);

} // namespace jh::MagicSniffer
