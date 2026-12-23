#pragma once

#include "core/Types.hpp"

#include <QSize>
#include <QString>
#include <QStringList>

namespace jh::FormatUtils
{

// 将格式枚举转换为界面展示的短名称（如 "JPG"、"WebP"）
QString formatDisplayName(ImageFormat format);

// 将格式枚举转换为标准输出文件扩展名（不含点号，如 "jpg"、"webp"）
QString formatExtension(ImageFormat format);

// 根据文件扩展名推断图片格式（不区分大小写，可带或不带前导点号）
ImageFormat formatFromExtension(const QString& extension);

// 获取所有支持的目标格式列表（按 UI 展示顺序）
QList<ImageFormat> supportedTargetFormats();

// 获取用于文件对话框与扩展名过滤器的扩展名列表（如 "*.jpg"）
QStringList supportedExtensionFilters();

// 将任务状态枚举转换为界面中文徽章文本
QString statusDisplayName(TaskStatus status);

// 将字节数格式化为易读体积字符串（如 "1.42 MB"、"845 KB"）
QString formatFileSize(qint64 bytes);

// 将像素尺寸格式化为分辨率文本（如 "1920 × 1080"），无效时返回 "—"
QString formatDimensions(int width, int height);

// 返回指定目标格式的单边最大允许像素数（0 表示无实用硬上限限制）
int maxSideForFormat(ImageFormat format) noexcept;

// 将尺寸按目标格式单边硬上限等比钳制（向下取整，确保结果绝不越界）
QSize clampToFormatMaxSide(int width, int height, ImageFormat format) noexcept;

} // namespace jh::FormatUtils
