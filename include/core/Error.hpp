#pragma once

#include <QString>

namespace jh
{

// 统一错误码枚举：覆盖 IO、解码、编码、色彩、缩放、元数据及取消场景
enum class ErrorCode
{
    None = 0,
    FileNotFound,
    FileOpenFailed,
    FileReadFailed,
    FileWriteFailed,
    UnsupportedFormat,
    DecodeFailed,
    EncodeFailed,
    ColorTransformFailed,
    ResizeFailed,
    MetadataFailed,
    OutOfMemory,
    InvalidArgument,
    Cancelled,
    NotImplemented
};

// 统一错误信息结构体：携带错误码与面向用户/日志的中文说明
struct Error
{
    ErrorCode code = ErrorCode::None;   // 错误分类码
    QString message;                    // 错误详细描述（中文）

    // 便捷判断是否存在错误
    bool hasError() const noexcept
    {
        return code != ErrorCode::None;
    }

    // 构造指定错误码与消息的 Error 实例
    static Error make(ErrorCode errorCode, QString errorMessage)
    {
        return Error{errorCode, std::move(errorMessage)};
    }
};

} // namespace jh
