#pragma once

#include <QMetaType>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace jh
{

// 支持的图像文件格式枚举
enum class ImageFormat
{
    Unknown = 0,
    Jpeg,
    Png,
    WebP,
    Avif,
    Heic,
    Jxl,
    Tiff,
    Bmp
};

// 像素排布格式枚举（供编解码器与流水线阶段统一约定）
enum class PixelFormat
{
    Unknown = 0,
    Gray8,
    Gray16,
    Rgb8,
    Rgba8,
    Rgb16,
    Rgba16,
    RgbF32,
    RgbaF32
};

// 色度抽样枚举
enum class ChromaSubsampling
{
    YUV420 = 0,
    YUV422,
    YUV444
};

// ICC 渲染意图枚举（对应 Little CMS 2 标准意图）
enum class RenderingIntent
{
    Perceptual = 0,
    RelativeColorimetric,
    Saturation,
    AbsoluteColorimetric
};

// 目标色彩空间枚举
enum class ColorSpaceTarget
{
    KeepOriginal = 0,
    SRGB,
    DisplayP3,
    AdobeRGB,
    Grayscale
};

// 缩放模式枚举
enum class ResizeMode
{
    None = 0,
    Exact,
    FitBox,
    LongEdge,
    Percentage
};

// 重采样插值算法枚举
enum class ResampleFilter
{
    Lanczos3 = 0,
    Bicubic,
    Bilinear,
    Nearest,
    Lanczos2,
    MitchellNetravali,
    Area,
    Spline36
};

// 文件重名处理策略枚举
enum class ConflictPolicy
{
    Rename = 0,
    Overwrite,
    Skip
};

// 单个转换任务的状态枚举
enum class TaskStatus
{
    Pending = 0,
    Queued,
    Processing,
    Completed,
    Failed,
    Skipped,
    Cancelled
};

// 图像元数据原始字节块集合（ICC / EXIF / XMP）
struct ImageMetadata
{
    std::vector<std::byte> iccProfile;  // ICC 色彩配置文件原始字节
    std::vector<std::byte> exifData;    // EXIF 元数据原始字节
    std::vector<std::byte> xmpData;     // XMP 元数据原始字节
};

// 转换参数快照：发起批量任务时从 ConversionSettings 拷贝一份不可变配置传入流水线
struct ConversionConfig
{
    ImageFormat targetFormat = ImageFormat::WebP;           // 目标输出格式
    int quality = 82;                                       // 主质量（1~100）
    int encoderSpeed = 4;                                   // 编码速度档位（0~9，数值越大越快）
    ChromaSubsampling chroma = ChromaSubsampling::YUV420;   // 色度抽样模式
    int bitDepth = 8;                                       // 输出位深（8 / 10 / 12）
    bool lossless = false;                                  // 是否启用无损模式
    bool progressive = true;                                // 是否启用渐进式编码（JPEG 等）
    int alphaQuality = 90;                                  // Alpha 通道质量（1~100）
    int targetFileSizeKB = 0;                               // 目标文件体积上限（KB，0 表示不限制）

    ColorSpaceTarget colorSpace = ColorSpaceTarget::SRGB;   // 目标色彩空间
    RenderingIntent renderingIntent = RenderingIntent::Perceptual; // 渲染意图
    bool blackPointCompensation = true;                     // 是否开启黑点补偿（BPC）

    ResizeMode resizeMode = ResizeMode::None;               // 缩放模式
    int targetWidth = 0;                                    // 目标宽度（像素）
    int targetHeight = 0;                                   // 目标高度（像素）
    int scalePercent = 100;                                 // 缩放百分比（10~400）
    bool keepAspectRatio = true;                            // 是否锁定宽高比
    ResampleFilter resampleFilter = ResampleFilter::Lanczos3; // 重采样算法

    int rotationDegrees = 0;                                // 顺时针旋转角度（0 / 90 / 180 / 270）
    bool flipHorizontal = false;                            // 是否水平镜像翻转
    bool flipVertical = false;                              // 是否垂直镜像翻转
    bool trimTransparentBorders = false;                    // 是否自动裁剪四周完全透明的边缘像素

    bool keepExif = true;                                   // 是否保留 EXIF 信息
    bool keepGps = false;                                   // 是否保留 GPS 位置信息
    bool keepIcc = true;                                    // 是否保留 ICC 色彩配置
    bool keepXmp = false;                                   // 是否保留 XMP 元数据

    QString outputDir;                                      // 自定义输出目录（为空表示源文件同级目录）
    bool outputToSourceDir = true;                          // 是否输出到源文件同级目录
    bool preserveFolderStructure = false;                   // 自定义输出目录时是否保留原文件夹层级结构
    bool onlyIfSmaller = false;                             // 同格式无像素修改时，仅在输出体积更小时保存
    ConflictPolicy conflictPolicy = ConflictPolicy::Rename; // 文件名冲突策略
};

// 单个图片转换任务数据结构
struct ConvertTask
{
    quint64 id = 0;                                 // 全局唯一任务编号
    QString sourcePath;                             // 源文件绝对路径
    QString relativePath;                           // 相对于导入根目录的路径（用于保留子目录结构）
    QString fileName;                               // 文件名（含扩展名）
    QString outputPath;                             // 目标输出文件路径（执行时确定）
    ImageFormat sourceFormat = ImageFormat::Unknown;// 源图片格式（优先由魔数识别）
    ImageFormat targetFormat = ImageFormat::Unknown;// 实际转换的目标格式（未开始转换时为 Unknown）
    int width = 0;                                  // 源图片宽度（像素）
    int height = 0;                                 // 源图片高度（像素）
    qint64 fileSize = 0;                            // 源文件大小（字节）
    qint64 outputSize = 0;                          // 输出文件大小（字节，完成后更新）
    TaskStatus status = TaskStatus::Pending;        // 当前任务状态
    int progress = 0;                               // 进度百分比（0~100）
    QString errorMessage;                           // 失败或跳过原因（中文）
};

} // namespace jh

Q_DECLARE_METATYPE(jh::ImageFormat)
Q_DECLARE_METATYPE(jh::TaskStatus)
Q_DECLARE_METATYPE(jh::ConvertTask)
