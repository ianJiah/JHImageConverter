#include "async/MemoryBudget.hpp"

#include "async/ThreadPool.hpp"
#include "utils/CpuInfo.hpp"

#include <QDebug>

#include <algorithm>
#include <vector>

namespace jh
{

// 移动赋值：先归还旧配额，再接管新配额
MemoryLease& MemoryLease::operator=(MemoryLease&& other) noexcept
{
    if(this == &other)
    {
        return *this;
    }

    release();
    m_budget = other.m_budget;
    m_reservedBytes = other.m_reservedBytes;
    other.m_budget = nullptr;
    other.m_reservedBytes = 0;
    return *this;
}

// 析构时释放持有的内存配额
MemoryLease::~MemoryLease()
{
    release();
}

// 手动提前归还内存配额
void MemoryLease::release()
{
    if(m_budget != nullptr)
    {
        MemoryBudget* budget = m_budget;
        const std::size_t bytes = m_reservedBytes;
        m_budget = nullptr;
        m_reservedBytes = 0;
        budget->release(bytes);
    }
}

// 构造内存背压控制器
MemoryBudget::MemoryBudget(std::size_t limitBytes, ThreadPool* resumePool)
    : m_limitBytes(limitBytes > 0 ? limitBytes : CpuInfo::recommendedMemoryBudgetBytes())
    , m_resumePool(resumePool)
{
    qDebug() << "内存背压控制器已初始化，预算上限（MB）：" << (m_limitBytes / (1024ULL * 1024ULL));
}

// 获取当前已占用预算
std::size_t MemoryBudget::usedBytes() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_usedBytes;
}

// 获取历史峰值占用
std::size_t MemoryBudget::peakUsedBytes() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_peakUsedBytes;
}

// 获取当前等待队列长度
std::size_t MemoryBudget::waiterCount() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_waiters.size();
}

// 判断当前剩余预算是否允许分配（支持单任务超过总上限时的防死锁保底）
bool MemoryBudget::canGrantLocked(std::size_t requestedBytes) const noexcept
{
    if(requestedBytes == 0)
    {
        return true;
    }

    // 超大单图保底：若当前无任何其他任务占用内存，允许独占执行以避免永久死锁
    if(requestedBytes >= m_limitBytes)
    {
        return m_usedBytes == 0;
    }

    return m_usedBytes <= m_limitBytes - requestedBytes;
}

// 非阻塞尝试申请预算
bool MemoryBudget::tryAcquire(std::size_t requestedBytes)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if(m_waiters.empty() && canGrantLocked(requestedBytes))
    {
        m_usedBytes += requestedBytes;
        m_peakUsedBytes = std::max(m_peakUsedBytes, m_usedBytes);
        return true;
    }

    return false;
}

// 尝试申请预算，不足则原子入队挂起
bool MemoryBudget::tryAcquireOrEnqueue(std::size_t requestedBytes, std::coroutine_handle<> handle)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if(m_waiters.empty() && canGrantLocked(requestedBytes))
    {
        m_usedBytes += requestedBytes;
        m_peakUsedBytes = std::max(m_peakUsedBytes, m_usedBytes);
        return true;
    }

    m_waiters.push_back(Waiter{requestedBytes, handle});
    return false;
}

// 释放预算并唤醒后续等待协程
void MemoryBudget::release(std::size_t bytes)
{
    std::vector<std::coroutine_handle<>> readyHandles;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_usedBytes = m_usedBytes > bytes ? (m_usedBytes - bytes) : 0;

        // 按 FIFO 顺序尝试唤醒队首等待者
        while(!m_waiters.empty())
        {
            const Waiter& front = m_waiters.front();
            if(!canGrantLocked(front.requestedBytes))
            {
                break;
            }

            m_usedBytes += front.requestedBytes;
            m_peakUsedBytes = std::max(m_peakUsedBytes, m_usedBytes);
            readyHandles.push_back(front.handle);
            m_waiters.pop_front();
        }
    }

    // 锁外恢复协程，若绑定了线程池则投递回线程池执行
    for(std::coroutine_handle<> handle : readyHandles)
    {
        if(m_resumePool != nullptr)
        {
            m_resumePool->resume(handle);
        }
        else
        {
            handle.resume();
        }
    }
}

} // namespace jh
