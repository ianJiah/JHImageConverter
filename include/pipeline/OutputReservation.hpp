#pragma once

#include "core/Types.hpp"

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>
#include <mutex>

namespace jh
{

class OutputReservation;

// 输出路径 RAII 租约：持有并发预留槽位，成功后 commit() 释放，失败或取消时自动回滚半成品并回收空目录
class OutputLease
{
public:
    // 默认构造空租约
    OutputLease() noexcept = default;

    // 构造有效租约（由 OutputReservation::allocate 创建）
    OutputLease(
        OutputReservation* owner,
        QString path,
        QString key,
        bool ownNewFile,
        bool isVirtual,
        QStringList createdDirs
    ) noexcept;

    OutputLease(const OutputLease&) = delete;
    OutputLease& operator=(const OutputLease&) = delete;

    // 移动构造
    OutputLease(OutputLease&& other) noexcept;

    // 移动赋值
    OutputLease& operator=(OutputLease&& other) noexcept;

    // 析构时若尚未提交，则自动回滚预留与半成品文件
    ~OutputLease();

    // 标记输出已成功原子落盘并释放内存预留
    void commit();

    // 手动触发回滚：删除独占半成品、释放预留并尝试清理空目录
    void rollback();

    // 获取分配到的最终输出路径
    const QString& path() const noexcept
    {
        return m_path;
    }

    // 是否持有有效输出路径
    bool isValid() const noexcept
    {
        return !m_path.isEmpty();
    }

    explicit operator bool() const noexcept
    {
        return isValid();
    }

private:
    OutputReservation* m_owner = nullptr;   // 所属预留表（虚拟 URI 时为空）
    QString m_path;                         // 最终输出路径或 URI
    QString m_key;                          // 归一化预留键
    bool m_ownNewFile = false;              // 是否为本任务独占的新文件（Overwrite 原有文件时为 false）
    bool m_isVirtual = false;               // 是否为 Android content:// 虚拟 URI
    bool m_finished = false;                // 是否已 commit 或 rollback
    QStringList m_createdDirs;              // 本次分配实际新建的目录列表（由深到浅排序）
};

// 输出路径并发预留表：保证多线程批量转换时绝不将两个不同源文件分配到同一目标路径
class OutputReservation
{
public:
    // 构造空的输出路径预留表
    OutputReservation() = default;

    OutputReservation(const OutputReservation&) = delete;
    OutputReservation& operator=(const OutputReservation&) = delete;

    // 在互斥锁保护下解析并预留目标输出路径；遇 Skip 策略时 outSkipped 为 true 并返回空租约
    OutputLease allocate(
        const QString& sourcePath,
        const ConversionConfig& config,
        bool& outSkipped,
        const QString& relativePath = QString()
    );

    // 无锁纯路径解析（保留给无需预留的静态查询与测试）
    static QString resolveCandidate(
        const QString& sourcePath,
        const ConversionConfig& config,
        bool& outSkipped,
        const QString& relativePath = QString(),
        const std::function<bool(const QString&)>& existsCheck = nullptr
    );

    // 查询当前仍在预留中的路径数量（便于单元测试验证无泄漏）
    std::size_t reservedCount() const;

    // 查询指定路径当前是否处于预留状态
    bool isReserved(const QString& path) const;

    // 查询当前仍由本表追踪的新建目录数量
    std::size_t trackedDirectoryCount() const;

private:
    friend class OutputLease;

    // 单条路径预留记录
    struct Entry
    {
        int holders = 1;    // 当前持有该路径的在途任务数
        bool shared = false; // 是否曾被多个在途任务同时预留（用于 Overwrite 保护）
    };

    // 将路径规范化为大小写不敏感的唯一键
    static QString normalizeKey(const QString& path);

    // 确保目录存在，并返回本次实际新建的目录列表（从最深层到最浅层）
    static QStringList ensureDirectoryWithTracking(const QString& dirPath, bool& outOk);

    // 判断当前是否还有任何预留路径位于指定目录下
    bool hasReservationInDirLocked(const QString& dirKey) const;

    // 沿指定目录向上清理所有由本表新建且已为空、无在途预留的目录
    void cleanupEmptyDirsLocked(const QString& startDir);

    // 提交已落盘路径：释放预留引用计数并解除对已使用目录链的回收追踪
    void commitLease(const QString& path, const QString& key);

    // 回滚未完成路径：按需删除独占半成品、释放引用计数并回收空目录
    void rollbackLease(const QString& path, const QString& key, bool ownNewFile);

    mutable std::mutex m_mutex;             // 保护预留表与新建目录集合
    QHash<QString, Entry> m_reserved;       // 归一化路径 -> 预留记录
    QSet<QString> m_madeDirs;               // 由本表新建、允许在失败且为空时清理的目录键
};

} // namespace jh
