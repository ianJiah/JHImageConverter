#include "codec/CodecRegistry.hpp"

#include "codec/BmpCodec.hpp"
#include "utils/FormatUtils.hpp"
#include "utils/MagicSniffer.hpp"

#ifdef JH_ENABLE_JPEG
#include "codec/JpegCodec.hpp"
#endif

#ifdef JH_ENABLE_PNG
#include "codec/PngCodec.hpp"
#endif

#ifdef JH_ENABLE_WEBP
#include "codec/WebpCodec.hpp"
#endif

#ifdef JH_ENABLE_TIFF
#include "codec/TiffCodec.hpp"
#endif

#ifdef JH_ENABLE_AVIF
#include "codec/AvifCodec.hpp"
#endif

#ifdef JH_ENABLE_HEIC
#include "codec/HeicCodec.hpp"
#endif

#ifdef JH_ENABLE_JXL
#include "codec/JxlCodec.hpp"
#endif

#include <QDebug>

namespace jh
{

// 构造注册表并自动注册当前编译启用的全部编解码器
CodecRegistry::CodecRegistry()
{
    // 始终注册自研零依赖 BMP 编解码器
    registerCodec(std::make_unique<BmpCodec>());

#ifdef JH_ENABLE_JPEG
    registerCodec(std::make_unique<JpegCodec>());
#endif

#ifdef JH_ENABLE_PNG
    registerCodec(std::make_unique<PngCodec>());
#endif

#ifdef JH_ENABLE_WEBP
    registerCodec(std::make_unique<WebpCodec>());
#endif

#ifdef JH_ENABLE_TIFF
    registerCodec(std::make_unique<TiffCodec>());
#endif

#ifdef JH_ENABLE_AVIF
    registerCodec(std::make_unique<AvifCodec>());
#endif

#ifdef JH_ENABLE_HEIC
    registerCodec(std::make_unique<HeicCodec>());
#endif

#ifdef JH_ENABLE_JXL
    registerCodec(std::make_unique<JxlCodec>());
#endif

    QStringList names;
    for(ImageFormat fmt : registeredFormats())
    {
        names.append(FormatUtils::formatDisplayName(fmt));
    }
    qDebug() << "编解码器注册表初始化完成，可用格式：" << names.join(QStringLiteral(", "));
}

// 注册一个编解码器实例
void CodecRegistry::registerCodec(std::unique_ptr<ICodec> codec)
{
    if(!codec)
    {
        return;
    }

    m_codecs.insert_or_assign(static_cast<int>(codec->format()), std::move(codec));
}

// 根据格式查找编解码器
const ICodec* CodecRegistry::findByFormat(ImageFormat format) const noexcept
{
    auto it = m_codecs.find(static_cast<int>(format));
    if(it == m_codecs.end())
    {
        return nullptr;
    }

    return it->second.get();
}

// 根据原始文件字节魔数匹配支持解码的编解码器
const ICodec* CodecRegistry::findDecoder(std::span<const std::byte> encodedBytes) const noexcept
{
    const ImageFormat detected = MagicSniffer::detectFromBytes(encodedBytes);
    const ICodec* codec = findByFormat(detected);
    if(codec != nullptr && codec->capabilities().supportsDecode)
    {
        return codec;
    }

    return nullptr;
}

// 查找支持编码到指定目标格式的编解码器
const ICodec* CodecRegistry::findEncoder(ImageFormat format) const noexcept
{
    const ICodec* codec = findByFormat(format);
    if(codec != nullptr && codec->capabilities().supportsEncode)
    {
        return codec;
    }

    return nullptr;
}

// 返回所有已注册的编解码格式列表
QList<ImageFormat> CodecRegistry::registeredFormats() const
{
    QList<ImageFormat> list;
    list.reserve(static_cast<qsizetype>(m_codecs.size()));
    for(const auto& [formatKey, codec] : m_codecs)
    {
        (void)codec;
        list.append(static_cast<ImageFormat>(formatKey));
    }

    return list;
}

// 获取全局默认注册表实例
CodecRegistry& CodecRegistry::createDefault()
{
    static CodecRegistry instance;
    return instance;
}

} // namespace jh
