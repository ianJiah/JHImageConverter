#include "async/ThreadPool.hpp"

#include "utils/CpuInfo.hpp"

#include <QDebug>

#include <algorithm>
#include <vector>

namespace jh
{

// 移动赋值：先归还旧槽位，再接管新槽位
SlotGuard& SlotGuard::operator=(SlotGuard&& other) noexcept
{
    if(this == &other)
    {
        return *this;
    }

    release();
    m_pool = other.m_pool;
    m_slotCount = other.m_slotCount;
    other.m_pool = nullptr;
    other.m_slotCount = 0;
    return *this;
}

// 析构时归还持有的并发槽位
SlotGuard::~SlotGuard()
{
    release();
}

// 手动提前归还槽位
void SlotGuard::release()
{
    if(m_pool != nullptr && m_slotCount > 0)
    {
        ThreadPool* pool = m_pool;
        const int count = m_slotCount;
        m_pool = nullptr;
        m_slotCount = 0;
        pool->releaseSlots(count);
    }
}

// 构造计算线程池
ThreadPool::ThreadPool(int threadCount)
    : m_threadCount(threadCount > 0 ? threadCount : CpuInfo::recommendedComputeThreads())
{
    m_workers.reserve(static_cast<std::size_t>(m_threadCount));
    for(int i = 0; i < m_threadCount; ++i)
    {
        m_workers.emplace_back([this](std::stop_token stopToken)
        {
            workerLoop(stopToken);
        });
    }

    qDebug() << "计算线程池已启动，工作线程与并发槽位数：" << m_threadCount;
}

// 析构并优雅停止全部工作线程
ThreadPool::~ThreadPool()
{
    shutdown();
}

// 提交普通回调任务到线程池队列
void ThreadPool::post(std::function<void()> job)
{
    if(!job)
    {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        if(m_stopping)
        {
            return;
        }
        m_jobs.emplace_back(std::move(job));
    }

    m_queueCv.notify_one();
}

// 将协程句柄投递到线程池中恢复执行
void ThreadPool::resume(std::coroutine_handle<> handle)
{
    if(!handle)
    {
        return;
    }

    post([handle]() mutable
    {
        handle.resume();
    });
}

// 主动停止线程池并等待所有线程退出
void ThreadPool::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        if(m_stopping)
        {
            return;
        }
        m_stopping = true;
    }

    for(auto& worker : m_workers)
    {
        worker.request_stop();
    }

    m_queueCv.notify_all();
    m_workers.clear();
}

// 获取当前正在被占用的动态并发槽位数
int ThreadPool::usedSlots() const
{
    std::lock_guard<std::mutex> lock(m_slotMutex);
    return m_usedSlots;
}

// 获取当前队列中等待执行的任务数
std::size_t ThreadPool::pendingJobCount() const
{
    std::lock_guard<std::mutex> lock(m_queueMutex);
    return m_jobs.size();
}

// 工作线程主循环
void ThreadPool::workerLoop(std::stop_token stopToken)
{
    while(true)
    {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(m_queueMutex);
            m_queueCv.wait(lock, stopToken, [this]()
            {
                return m_stopping || !m_jobs.empty();
            });

            if(m_jobs.empty())
            {
                if(m_stopping || stopToken.stop_requested())
                {
                    return;
                }
                continue;
            }

            job = std::move(m_jobs.front());
            m_jobs.pop_front();
        }

        if(job)
        {
            job();
        }
    }
}

// 规范化槽位请求数（钳制在 [1, m_threadCount]）
int ThreadPool::normalizeSlotRequest(int requested) const noexcept
{
    return std::clamp(requested, 1, std::max(1, m_threadCount));
}

// 非阻塞尝试申请槽位
bool ThreadPool::tryAcquireSlots(int requested, int& outGranted)
{
    const int need = normalizeSlotRequest(requested);
    std::lock_guard<std::mutex> lock(m_slotMutex);

    // FIFO 公平性：若已有等待者且队首无法满足，则不插队
    if(m_slotWaiters.empty() && m_usedSlots + need <= m_threadCount)
    {
        m_usedSlots += need;
        outGranted = need;
        return true;
    }

    return false;
}

// 尝试申请槽位，若不足则原子地将协程加入等待队列
bool ThreadPool::tryAcquireOrEnqueue(int requested, int& outGranted, std::coroutine_handle<> handle)
{
    const int need = normalizeSlotRequest(requested);
    std::lock_guard<std::mutex> lock(m_slotMutex);

    if(m_slotWaiters.empty() && m_usedSlots + need <= m_threadCount)
    {
        m_usedSlots += need;
        outGranted = need;
        return true;
    }

    m_slotWaiters.push_back(SlotWaiter{need, &outGranted, handle});
    return false;
}

// 归还槽位并按 FIFO 唤醒等待协程
void ThreadPool::releaseSlots(int count)
{
    std::vector<std::coroutine_handle<>> readyHandles;

    {
        std::lock_guard<std::mutex> lock(m_slotMutex);
        m_usedSlots = std::max(0, m_usedSlots - count);

        // 按 FIFO 顺序逐个尝试唤醒队首等待者，避免大槽位任务被小任务长期饿死
        while(!m_slotWaiters.empty())
        {
            const SlotWaiter& front = m_slotWaiters.front();
            if(m_usedSlots + front.requested > m_threadCount)
            {
                break;
            }

            m_usedSlots += front.requested;
            if(front.grantedOut != nullptr)
            {
                *front.grantedOut = front.requested;
            }
            readyHandles.push_back(front.handle);
            m_slotWaiters.pop_front();
        }
    }

    // 锁外恢复协程（投递回计算线程池），避免锁重入与死锁
    for(std::coroutine_handle<> handle : readyHandles)
    {
        resume(handle);
    }
}

} // namespace jh
