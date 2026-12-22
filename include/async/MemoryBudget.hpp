#pragma once

#include <coroutine>
#include <cstddef>
#include <deque>
#include <mutex>

namespace jh
{

class MemoryBudget;
class ThreadPool;

// 内存配额 RAII 租约：析构时自动归还占用的内存预算并按 FIFO 唤醒等待协程
class MemoryLease
{
public:
    MemoryLease() noexcept = default;

    MemoryLease(MemoryBudget* budget, std::size_t reservedBytes) noexcept
        : m_budget(budget)
        , m_reservedBytes(reservedBytes)
    {
    }

    MemoryLease(const MemoryLease&) = delete;
    MemoryLease& operator=(const MemoryLease&) = delete;

    MemoryLease(MemoryLease&& other) noexcept
        : m_budget(other.m_budget)
        , m_reservedBytes(other.m_reservedBytes)
    {
        other.m_budget = nullptr;
        other.m_reservedBytes = 0;
    }

    MemoryLease& operator=(MemoryLease&& other) noexcept;

    // 析构时释放持有的内存配额
    ~MemoryLease();

    // 手动提前归还内存配额
    void release();

    // 返回当前租约持有的字节数
    std::size_t bytes() const noexcept
    {
        return m_reservedBytes;
    }

    // 是否持有有效租约
    explicit operator bool() const noexcept
    {
        return m_budget != nullptr;
    }

private:
    MemoryBudget* m_budget = nullptr;   // 所属预算控制器
    std::size_t m_reservedBytes = 0;    // 当前占用的预算字节数
};

// 异步内存背压控制器：限制同时驻留在内存中的图像解压字节总量，防止批量转换高分辨率图片触发 OOM
class MemoryBudget
{
public:
    // 构造内存背压控制器；limitBytes 为 0 时自动按系统物理内存计算默认值
    explicit MemoryBudget(std::size_t limitBytes = 0, ThreadPool* resumePool = nullptr);

    MemoryBudget(const MemoryBudget&) = delete;
    MemoryBudget& operator=(const MemoryBudget&) = delete;

    // 协程等待器：异步申请指定字节数配额，配额不足时挂起协程而非阻塞工作线程
    auto acquire(std::size_t requestedBytes) noexcept
    {
        struct BudgetAwaiter
        {
            MemoryBudget* budget;
            std::size_t requested;

            bool await_ready() noexcept
            {
                return budget->tryAcquire(requested);
            }

            bool await_suspend(std::coroutine_handle<> handle)
            {
                return !budget->tryAcquireOrEnqueue(requested, handle);
            }

            MemoryLease await_resume() const noexcept
            {
                return MemoryLease(budget, requested);
            }
        };

        return BudgetAwaiter{this, requestedBytes};
    }

    // 绑定用于恢复挂起协程的目标线程池（可选）
    void setResumePool(ThreadPool* pool) noexcept
    {
        m_resumePool = pool;
    }

    // 获取预算上限（字节）
    std::size_t limitBytes() const noexcept
    {
        return m_limitBytes;
    }

    // 获取当前已占用预算（字节）
    std::size_t usedBytes() const;

    // 获取历史峰值占用（字节，便于性能监测与测试验证）
    std::size_t peakUsedBytes() const;

    // 获取当前排队等待内存配额的协程数量
    std::size_t waiterCount() const;

private:
    friend class MemoryLease;

    // 等待内存配额的协程记录
    struct Waiter
    {
        std::size_t requestedBytes = 0;     // 请求的字节数
        std::coroutine_handle<> handle{};   // 挂起的协程句柄
    };

    // 判断当前剩余预算是否允许分配（支持单任务超过上限时的防死锁保底）
    bool canGrantLocked(std::size_t requestedBytes) const noexcept;

    // 非阻塞尝试申请预算
    bool tryAcquire(std::size_t requestedBytes);

    // 尝试申请预算，不足则原子入队挂起
    bool tryAcquireOrEnqueue(std::size_t requestedBytes, std::coroutine_handle<> handle);

    // 释放预算并唤醒后续等待协程
    void release(std::size_t bytes);

    std::size_t m_limitBytes = 0;           // 总内存预算上限（字节）
    ThreadPool* m_resumePool = nullptr;     // 恢复等待协程的可选线程池

    mutable std::mutex m_mutex;             // 保护配额统计与等待队列
    std::size_t m_usedBytes = 0;            // 当前已占用字节数
    std::size_t m_peakUsedBytes = 0;        // 历史峰值占用字节数
    std::deque<Waiter> m_waiters;           // 等待队列（FIFO）
};

} // namespace jh
