#include "pipeline/OutputReservation.hpp"

#include "utils/AndroidStorage.hpp"
#include "utils/FormatUtils.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace jh
{

// 构造有效输出路径租约
OutputLease::OutputLease(
    OutputReservation* owner,
    QString path,
    QString key,
    bool ownNewFile,
    bool isVirtual,
    QStringList createdDirs) noexcept
    : m_owner(owner)
    , m_path(std::move(path))
    , m_key(std::move(key))
    , m_ownNewFile(ownNewFile)
    , m_isVirtual(isVirtual)
    , m_finished(false)
    , m_createdDirs(std::move(createdDirs))
{
}

// 移动构造
OutputLease::OutputLease(OutputLease&& other) noexcept
    : m_owner(other.m_owner)
    , m_path(std::move(other.m_path))
    , m_key(std::move(other.m_key))
    , m_ownNewFile(other.m_ownNewFile)
    , m_isVirtual(other.m_isVirtual)
    , m_finished(other.m_finished)
    , m_createdDirs(std::move(other.m_createdDirs))
{
    other.m_owner = nullptr;
    other.m_path.clear();
    other.m_key.clear();
    other.m_ownNewFile = false;
    other.m_isVirtual = false;
    other.m_finished = true;
    other.m_createdDirs.clear();
}

// 移动赋值
OutputLease& OutputLease::operator=(OutputLease&& other) noexcept
{
    if(this == &other)
    {
        return *this;
    }

    rollback();

    m_owner = other.m_owner;
    m_path = std::move(other.m_path);
    m_key = std::move(other.m_key);
    m_ownNewFile = other.m_ownNewFile;
    m_isVirtual = other.m_isVirtual;
    m_finished = other.m_finished;
    m_createdDirs = std::move(other.m_createdDirs);

    other.m_owner = nullptr;
    other.m_path.clear();
    other.m_key.clear();
    other.m_ownNewFile = false;
    other.m_isVirtual = false;
    other.m_finished = true;
    other.m_createdDirs.clear();

    return *this;
}

// 析构时自动回滚未提交的输出租约
OutputLease::~OutputLease()
{
    rollback();
}

// 标记输出已成功原子落盘并释放内存预留
void OutputLease::commit()
{
    if(m_finished)
    {
        return;
    }

    m_finished = true;
    if(m_owner != nullptr && !m_isVirtual && !m_key.isEmpty())
    {
        m_owner->commitLease(m_path, m_key);
    }
    m_owner = nullptr;
    m_createdDirs.clear();
}

// 回滚未完成输出：删除独占半成品、释放预留并回收空目录
void OutputLease::rollback()
{
    if(m_finished)
    {
        return;
    }

    m_finished = true;
    if(m_owner != nullptr && !m_isVirtual && !m_key.isEmpty())
    {
        m_owner->rollbackLease(m_path, m_key, m_ownNewFile);
    }
    m_owner = nullptr;
    m_createdDirs.clear();
}

// 将路径规范化为大小写不敏感的唯一键（防止 Windows / 跨平台大小写挂载冲突）
QString OutputReservation::normalizeKey(const QString& path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    return QDir::cleanPath(absolute).toLower();
}

// 确保目录存在，并记录本次新建的每一级目录（从深到浅顺序）
QStringList OutputReservation::ensureDirectoryWithTracking(const QString& dirPath, bool& outOk)
{
    outOk = false;
    QStringList created;
    const QString cleanTarget = QDir::cleanPath(QFileInfo(dirPath).absoluteFilePath());
    if(cleanTarget.isEmpty())
    {
        return created;
    }

    if(QDir(cleanTarget).exists())
    {
        outOk = true;
        return created;
    }

    // 自底向上查找第一个尚未存在的父目录，记录需要新建的层级
    QStringList missingDirs;
    QString cursor = cleanTarget;
    while(!cursor.isEmpty() && !QDir(cursor).exists())
    {
        missingDirs.append(cursor);
        const QString parent = QDir::cleanPath(QFileInfo(cursor).absolutePath());
        if(parent == cursor || parent.isEmpty())
        {
            break;
        }
        cursor = parent;
    }

    // 调用 mkpath 一次性创建完整路径
    if(!QDir().mkpath(cleanTarget))
    {
        qWarning() << "创建输出目录失败：" << cleanTarget;
        return created;
    }

    // missingDirs 本身即为从最深层到最浅层的顺序
    created = std::move(missingDirs);
    outOk = true;
    return created;
}

// 无锁纯路径解析（支持自定义存在性检测回调以统一并发预留与静态计算）
QString OutputReservation::resolveCandidate(
    const QString& sourcePath,
    const ConversionConfig& config,
    bool& outSkipped,
    const QString& relativePath,
    const std::function<bool(const QString&)>& existsCheck)
{
    outSkipped = false;

    const QString ext = FormatUtils::formatExtension(config.targetFormat);
    if(ext.isEmpty())
    {
        return QString();
    }

    auto exists = [&existsCheck](const QString& path) -> bool
    {
        return existsCheck ? existsCheck(path) : QFileInfo::exists(path);
    };

    // Android content:// 输入或 SAF 目录树输出：生成对应的虚拟输出 URI
    const bool sourceIsContent = AndroidStorage::isContentUri(sourcePath);
    const bool outputIsContent = !config.outputToSourceDir && AndroidStorage::isContentUri(config.outputDir);
    if(sourceIsContent || outputIsContent)
    {
        const QString displayName = AndroidStorage::resolveDisplayName(sourcePath);
        QString baseName = QFileInfo(displayName).completeBaseName();
        if(baseName.isEmpty())
        {
            baseName = QStringLiteral("converted");
        }
        const QString outputFileName = QStringLiteral("%1.%2").arg(baseName, ext);

        if(outputIsContent)
        {
            return AndroidStorage::makeSafOutputUri(config.outputDir, outputFileName);
        }

        if(!config.outputToSourceDir && !config.outputDir.isEmpty())
        {
            const QDir dir(config.outputDir);
            QString candidate = dir.filePath(outputFileName);
            if(!exists(candidate))
            {
                return candidate;
            }
            if(config.conflictPolicy == ConflictPolicy::Skip)
            {
                outSkipped = true;
                return QString();
            }
            if(config.conflictPolicy == ConflictPolicy::Overwrite)
            {
                return candidate;
            }
            for(int index = 1; index < 10000; ++index)
            {
                candidate = dir.filePath(QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(ext));
                if(!exists(candidate))
                {
                    return candidate;
                }
            }
            return QString();
        }

#ifdef Q_OS_ANDROID
        return AndroidStorage::makeMediaStoreOutputUri(outputFileName);
#else
        return QString();
#endif
    }

    const QFileInfo srcInfo(sourcePath);

    QString baseDir = (!config.outputToSourceDir && !config.outputDir.isEmpty())
        ? config.outputDir
        : srcInfo.absolutePath();

    // 在自定义输出目录下按需保留导入文件夹的子目录层级
    if(!config.outputToSourceDir &&
       !config.outputDir.isEmpty() &&
       config.preserveFolderStructure &&
       !relativePath.isEmpty())
    {
        const QString subDir = QFileInfo(relativePath).path();
        if(!subDir.isEmpty() && subDir != QStringLiteral(".") && !subDir.startsWith(QStringLiteral("..")))
        {
            baseDir = QDir(config.outputDir).filePath(subDir);
        }
    }

    const QDir dir(baseDir);
    const QString baseName = srcInfo.completeBaseName();
    QString candidate = dir.filePath(QStringLiteral("%1.%2").arg(baseName, ext));

    const bool sameAsSource = (normalizeKey(candidate) == normalizeKey(srcInfo.absoluteFilePath()));

    if(!exists(candidate) && !sameAsSource)
    {
        return candidate;
    }

    // 存在冲突：按用户策略处理（源文件本身绝不原地覆盖）
    if(config.conflictPolicy == ConflictPolicy::Skip && !sameAsSource)
    {
        outSkipped = true;
        return QString();
    }

    if(config.conflictPolicy == ConflictPolicy::Overwrite && !sameAsSource)
    {
        return candidate;
    }

    // 默认自动重命名（也用于防止同格式转换原地覆盖原图）
    for(int index = 1; index < 10000; ++index)
    {
        candidate = dir.filePath(QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(ext));
        if(!exists(candidate) && normalizeKey(candidate) != normalizeKey(srcInfo.absoluteFilePath()))
        {
            return candidate;
        }
    }

    return QString();
}

// 在互斥锁保护下原子解析并预留目标输出路径
OutputLease OutputReservation::allocate(
    const QString& sourcePath,
    const ConversionConfig& config,
    bool& outSkipped,
    const QString& relativePath)
{
    outSkipped = false;

    std::lock_guard<std::mutex> lock(m_mutex);

    const auto existsOrReserved = [this](const QString& candidate) -> bool
    {
        if(AndroidStorage::isContentUri(candidate))
        {
            return false;
        }
        if(QFileInfo::exists(candidate))
        {
            return true;
        }
        return m_reserved.contains(normalizeKey(candidate));
    };

    const QString candidate = resolveCandidate(sourcePath, config, outSkipped, relativePath, existsOrReserved);
    if(candidate.isEmpty() || outSkipped)
    {
        return OutputLease{};
    }

    // Android content:// 虚拟 URI 不进入本地目录创建和回滚逻辑
    if(AndroidStorage::isContentUri(candidate))
    {
        return OutputLease(this, candidate, QString(), false, true, {});
    }

    const QString key = normalizeKey(candidate);
    const bool existedOnDisk = QFileInfo::exists(candidate);

    bool ownNewFile = false;
    auto it = m_reserved.find(key);
    if(it != m_reserved.end())
    {
        // Overwrite 策略下多个任务命中同一路径：增加引用计数并标记为共享，避免失败时误删对方输出
        ++it->holders;
        it->shared = true;
        ownNewFile = false;
    }
    else
    {
        m_reserved.insert(key, Entry{1, false});
        ownNewFile = !existedOnDisk;
    }

    // 确保父目录存在并登记本表新建的目录层级
    const QString parentDir = QFileInfo(candidate).absolutePath();
    bool dirOk = false;
    QStringList createdDirs = ensureDirectoryWithTracking(parentDir, dirOk);
    if(!dirOk)
    {
        // 目录创建失败时立即归还刚写入的预留记录
        auto rollbackIt = m_reserved.find(key);
        if(rollbackIt != m_reserved.end())
        {
            if(--rollbackIt->holders <= 0)
            {
                m_reserved.erase(rollbackIt);
            }
        }
        return OutputLease{};
    }

    for(const QString& dir : createdDirs)
    {
        m_madeDirs.insert(normalizeKey(dir));
    }

    return OutputLease(this, candidate, key, ownNewFile, false, std::move(createdDirs));
}

// 查询当前仍在预留中的路径数量
std::size_t OutputReservation::reservedCount() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<std::size_t>(m_reserved.size());
}

// 查询指定路径当前是否处于预留状态
bool OutputReservation::isReserved(const QString& path) const
{
    if(path.isEmpty() || AndroidStorage::isContentUri(path))
    {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    return m_reserved.contains(normalizeKey(path));
}

// 查询当前仍由本表追踪的新建目录数量
std::size_t OutputReservation::trackedDirectoryCount() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<std::size_t>(m_madeDirs.size());
}

// 判断当前是否还有任何预留路径位于指定目录（或其子目录）下
bool OutputReservation::hasReservationInDirLocked(const QString& dirKey) const
{
    const QString prefix = dirKey.endsWith(QLatin1Char('/')) ? dirKey : (dirKey + QLatin1Char('/'));
    for(auto it = m_reserved.cbegin(); it != m_reserved.cend(); ++it)
    {
        if(it.key().startsWith(prefix))
        {
            return true;
        }
    }
    return false;
}

// 沿指定目录向上清理所有由本表新建且已为空、无在途预留的目录
void OutputReservation::cleanupEmptyDirsLocked(const QString& startDir)
{
    QString cursor = QDir::cleanPath(QFileInfo(startDir).absoluteFilePath());
    while(!cursor.isEmpty())
    {
        const QString dirKey = normalizeKey(cursor);
        if(!m_madeDirs.contains(dirKey))
        {
            break;
        }

        if(hasReservationInDirLocked(dirKey))
        {
            break;
        }

        QDir qdir(cursor);
        if(!qdir.exists())
        {
            m_madeDirs.remove(dirKey);
        }
        else if(qdir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty())
        {
            if(QDir().rmdir(cursor))
            {
                qDebug() << "已回收失败任务留下的空输出目录：" << cursor;
                m_madeDirs.remove(dirKey);
            }
            else
            {
                break;
            }
        }
        else
        {
            break;
        }

        const QString parent = QDir::cleanPath(QFileInfo(cursor).absolutePath());
        if(parent == cursor || parent.isEmpty())
        {
            break;
        }
        cursor = parent;
    }
}

// 提交已落盘路径：释放预留计数并取消对已使用目录链的空目录回收标记
void OutputReservation::commitLease(const QString& path, const QString& key)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    auto it = m_reserved.find(key);
    if(it != m_reserved.end())
    {
        if(--it->holders <= 0)
        {
            m_reserved.erase(it);
        }
    }

    // 该目录链已成功写入正式文件，归用户所有，不再追踪回收
    QString cursor = QDir::cleanPath(QFileInfo(path).absolutePath());
    while(!cursor.isEmpty())
    {
        const QString dirKey = normalizeKey(cursor);
        if(!m_madeDirs.remove(dirKey))
        {
            break;
        }

        const QString parent = QDir::cleanPath(QFileInfo(cursor).absolutePath());
        if(parent == cursor || parent.isEmpty())
        {
            break;
        }
        cursor = parent;
    }
}

// 回滚未完成路径：按需删除独占半成品、释放引用计数并回收空目录
void OutputReservation::rollbackLease(
    const QString& path,
    const QString& key,
    bool ownNewFile)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    bool shared = false;
    auto it = m_reserved.find(key);
    if(it != m_reserved.end())
    {
        shared = it->shared;
    }

    // 仅删除本任务独占的新路径半成品，绝不误删用户原有文件或共享 Overwrite 目标
    if(ownNewFile && !shared && !path.isEmpty() && QFileInfo::exists(path))
    {
        if(QFile::remove(path))
        {
            qDebug() << "已清理未完成的输出文件：" << path;
        }
        else
        {
            qWarning() << "清理未完成的输出文件失败：" << path;
        }
    }

    if(it != m_reserved.end())
    {
        if(--it->holders <= 0)
        {
            m_reserved.erase(it);
        }
    }

    if(!path.isEmpty())
    {
        cleanupEmptyDirsLocked(QFileInfo(path).absolutePath());
    }
}

} // namespace jh
