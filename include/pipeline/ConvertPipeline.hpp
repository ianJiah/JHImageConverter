#pragma once

#include "async/IoPool.hpp"
#include "async/MemoryBudget.hpp"
#include "async/Task.hpp"
#include "async/ThreadPool.hpp"
#include "codec/CodecRegistry.hpp"
#include "core/Types.hpp"
#include "pipeline/OutputReservation.hpp"

#include <QString>

#include <functional>
#include <stop_token>

namespace jh
{

// 单图转换结果通知回调
using TaskProgressCallback = std::function<void(
    quint64 taskId,
    TaskStatus status,
    int progress,
    qint64 outputSize,
    const QString& errorMessage,
    const QString& outputPath
)>;

// 单图协程转换流水线：串联内存背压、IO 异步读写、动态并发槽位与编解码器调用
class ConvertPipeline
{
public:
    // 构造转换流水线并注入共享线程池、IO 池、内存预算与编解码器注册表
    ConvertPipeline(
        ThreadPool& computePool,
        IoPool& ioPool,
        MemoryBudget& memoryBudget,
        const CodecRegistry& codecRegistry
    );

    // 执行单张图片的完整异步转换协程流程
    Task<void> processTask(
        ConvertTask task,
        ConversionConfig config,
        std::stop_token stopToken,
        TaskProgressCallback onUpdate
    ) const;

    // 根据源路径与输出设置计算最终目标路径；若遇跳过策略则返回空字符串
    static QString resolveOutputPath(
        const QString& sourcePath,
        const ConversionConfig& config,
        bool& outSkipped,
        const QString& relativePath = QString()
    );

    // 估算解码后图像驻留内存字节数（用于 MemoryBudget 背压申请）
    static std::size_t estimateMemoryBytes(const ConvertTask& task) noexcept;

    // 访问内部输出路径并发预留表（供测试校验并发无冲突与无泄漏）
    const OutputReservation& outputReservation() const noexcept
    {
        return m_outputReservation;
    }

private:
    ThreadPool& m_computePool;                  // 计算线程池
    IoPool& m_ioPool;                           // IO 线程池
    MemoryBudget& m_memoryBudget;               // 内存背压控制器
    const CodecRegistry& m_registry;            // 编解码器注册表
    mutable OutputReservation m_outputReservation; // 输出路径并发预留表
};

} // namespace jh
