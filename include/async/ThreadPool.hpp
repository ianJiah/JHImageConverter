#pragma once

#include <condition_variable>
#include <coroutine>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace jh
{

class ThreadPool;

// 动态并发槽位 RAII 守卫：析构时自动归还槽位并唤醒等待中的高并发/多线程编码协程
class SlotGuard
{
public:
    SlotGuard() noexcept = default;

    SlotGuard(ThreadPool* pool, int slotCount) noexcept
        : m_pool(pool)
        , m_slotCount(slotCount)
    {
    }

    SlotGuard(const SlotGuard&) = delete;
    SlotGuard& operator=(const SlotGuard&) = delete;

    SlotGuard(SlotGuard&& other) noexcept
        : m_pool(other.m_pool)
        , m_slotCount(other.m_slotCount)
    {
        other.m_pool = nullptr;
        other.m_slotCount = 0;
    }

    SlotGuard& operator=(SlotGuard&& other) noexcept;

    // 析构时归还持有的并发槽位
    ~SlotGuard();

    // 手动提前归还槽位
    void release();

    // 返回当前持有的槽位数量
    int count() const noexcept
    {
        return m_slotCount;
    }

    // 是否持有有效槽位
    explicit operator bool() const noexcept
    {
        return m_pool != nullptr && m_slotCount > 0;
    }

private:
    ThreadPool* m_pool = nullptr;   // 所属线程池指针
    int m_slotCount = 0;            // 占用的槽位数量
};

// 基于 std::jthread 的计算线程池：支持协程 schedule() 线程切换与动态并发槽位限流
class ThreadPool
{
public:
    // 构造计算线程池，默认按 CPU 逻辑核心数动态配置工作线程数与并发槽位上限
    explicit ThreadPool(int threadCount = 0);

    // 析构并优雅停止全部工作线程
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    // 提交普通回调任务到线程池队列
    void post(std::function<void()> job);

    // 将协程句柄投递到线程池中恢复执行
    void resume(std::coroutine_handle<> handle);

    // 协程等待器：co_await pool.schedule() 将当前协程切换到计算线程池执行
    auto schedule() noexcept
    {
        struct ScheduleAwaiter
        {
            ThreadPool* pool;

            bool await_ready() const noexcept
            {
                return false;
            }

            void await_suspend(std::coroutine_handle<> handle) const
            {
                pool->resume(handle);
            }

            void await_resume() const noexcept
            {
            }
        };

        return ScheduleAwaiter{this};
    }

    // 协程等待器：申请指定数量的动态并发槽位（AVIF/HEIC/JXL 可申请多槽位防线程超订）
    auto acquireSlots(int requestedSlots = 1) noexcept
    {
        struct SlotAwaiter
        {
            ThreadPool* pool;
            int requested;
            int granted = 0;

            bool await_ready() noexcept
            {
                return pool->tryAcquireSlots(requested, granted);
            }

            bool await_suspend(std::coroutine_handle<> handle)
            {
                return !pool->tryAcquireOrEnqueue(requested, granted, handle);
            }

            SlotGuard await_resume() const noexcept
            {
                return SlotGuard(pool, granted);
            }
        };

        return SlotAwaiter{this, requestedSlots};
    }

    // 主动停止线程池并等待所有线程退出（幂等）
    void shutdown();

    // 获取工作线程数量（同时也是总并发槽位数）
    int threadCount() const noexcept
    {
        return m_threadCount;
    }

    // 获取当前正在被占用的动态并发槽位数
    int usedSlots() const;

    // 获取当前队列中等待执行的任务数
    std::size_t pendingJobCount() const;

private:
    friend class SlotGuard;

    // 槽位等待者记录
    struct SlotWaiter
    {
        int requested = 1;                  // 请求的槽位数
        int* grantedOut = nullptr;          // 唤醒前写入实际授予的槽位数
        std::coroutine_handle<> handle{};   // 挂起的协程句柄
    };

    // 工作线程主循环
    void workerLoop(std::stop_token stopToken);

    // 规范化槽位请求数（钳制在 [1, m_threadCount]）
    int normalizeSlotRequest(int requested) const noexcept;

    // 非阻塞尝试申请槽位
    bool tryAcquireSlots(int requested, int& outGranted);

    // 尝试申请槽位，若不足则原子地将协程加入等待队列
    bool tryAcquireOrEnqueue(int requested, int& outGranted, std::coroutine_handle<> handle);

    // 归还槽位并按 FIFO 唤醒等待协程
    void releaseSlots(int count);

    int m_threadCount = 0;                      // 工作线程与总并发槽位数量
    std::vector<std::jthread> m_workers;        // 工作线程集合

    mutable std::mutex m_queueMutex;            // 保护任务队列的互斥锁
    std::condition_variable_any m_queueCv;      // 通知工作线程有新任务或停止信号
    std::deque<std::function<void()>> m_jobs;   // 待执行任务队列
    bool m_stopping = false;                    // 是否正在关闭

    mutable std::mutex m_slotMutex;             // 保护动态并发槽位状态的互斥锁
    int m_usedSlots = 0;                        // 当前已占用槽位数
    std::deque<SlotWaiter> m_slotWaiters;       // 等待槽位的协程队列（FIFO）
};

} // namespace jh
