#pragma once

#include "async/ThreadPool.hpp"

namespace jh
{

// 独立 IO 线程池：专门处理磁盘读取、文件夹扫描与原子文件写入，与 CPU 密集型计算池解耦
class IoPool
{
public:
    // 构造 IO 线程池，默认使用 2~4 个工作线程
    explicit IoPool(int threadCount = 0);

    // 析构并停止全部 IO 线程
    ~IoPool() = default;

    IoPool(const IoPool&) = delete;
    IoPool& operator=(const IoPool&) = delete;

    // 提交普通 IO 回调任务
    void post(std::function<void()> job)
    {
        m_pool.post(std::move(job));
    }

    // 协程等待器：co_await ioPool.schedule() 将当前协程切换到 IO 线程池执行
    auto schedule() noexcept
    {
        return m_pool.schedule();
    }

    // 主动关闭 IO 线程池
    void shutdown()
    {
        m_pool.shutdown();
    }

    // 获取 IO 线程数量
    int threadCount() const noexcept
    {
        return m_pool.threadCount();
    }

    // 获取待执行 IO 任务数量
    std::size_t pendingJobCount() const
    {
        return m_pool.pendingJobCount();
    }

private:
    ThreadPool m_pool; // 底层工作线程池实例
};

} // namespace jh
