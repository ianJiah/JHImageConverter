#pragma once

#include "codec/ICodec.hpp"
#include "core/Types.hpp"

#include <QList>

#include <cstddef>
#include <memory>
#include <span>
#include <unordered_map>

namespace jh
{

// 编解码器注册表：集中管理所有可用格式编解码器，并支持基于文件魔数自动匹配解码器
class CodecRegistry
{
public:
    // 构造注册表并自动注册当前编译启用的全部编解码器
    CodecRegistry();

    // 注册一个编解码器实例（同格式重复注册时覆盖旧实例）
    void registerCodec(std::unique_ptr<ICodec> codec);

    // 根据格式查找编解码器（未注册返回 nullptr）
    const ICodec* findByFormat(ImageFormat format) const noexcept;

    // 根据原始文件字节魔数匹配支持解码的编解码器
    const ICodec* findDecoder(std::span<const std::byte> encodedBytes) const noexcept;

    // 查找支持编码到指定目标格式的编解码器
    const ICodec* findEncoder(ImageFormat format) const noexcept;

    // 返回所有已注册的编解码格式列表
    QList<ImageFormat> registeredFormats() const;

    // 获取支持的所有格式（内置 BMP + 编译启用的第三方格式）
    static CodecRegistry& createDefault();

private:
    std::unordered_map<int, std::unique_ptr<ICodec>> m_codecs; // ImageFormat -> 编解码器实例映射表
};

} // namespace jh
