#include "async/IoPool.hpp"
#include "async/MemoryBudget.hpp"
#include "async/Task.hpp"
#include "async/ThreadPool.hpp"
#include "utils/AtomicFile.hpp"
#include "utils/CpuInfo.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QTemporaryDir>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace
{

// 简易断言宏：失败时输出中文错误并直接退出
#define JH_CHECK(cond, msg)                                                                 \
    do                                                                                      \
    {                                                                                       \
        if(!(cond))                                                                         \
        {                                                                                   \
            qCritical() << "[测试失败]" << msg << "(" << #cond << ")";                       \
            std::exit(1);                                                                   \
        }                                                                                   \
    } while(false)

// 递归嵌套协程：验证对称转移在深层 co_await 下不发生栈溢出
jh::Task<int> deepChain(int depth)
{
    if(depth == 0)
    {
        co_return 0;
    }

    const int sub = co_await deepChain(depth - 1);
    co_return sub + 1;
}

// 会抛出异常的子协程
jh::Task<int> failingTask()
{
    throw std::runtime_error("模拟协程异常");
    co_return 0;
}

// 切换至线程池并返回当前线程是否不同于主线程
jh::Task<bool> checkWorkerThread(jh::ThreadPool* pool, std::thread::id mainThreadId)
{
    co_await pool->schedule();
    co_return std::this_thread::get_id() != mainThreadId;
}

// 并发计数器协程（使用具名函数避免 lambda 协程悬空捕获）
jh::Task<void> runCountJob(
    jh::ThreadPool* pool,
    std::atomic<int>* counter,
    std::mutex* doneMutex,
    std::condition_variable* doneCv,
    int totalJobs)
{
    co_await pool->schedule();
    if(++(*counter) == totalJobs)
    {
        std::lock_guard<std::mutex> lock(*doneMutex);
        doneCv->notify_one();
    }
}

// 动态并发槽位验证协程
jh::Task<void> runSlotJob(
    jh::ThreadPool* pool,
    int needSlots,
    std::atomic<int>* activeSlots,
    std::atomic<int>* peakSlots,
    std::atomic<int>* doneCount,
    std::mutex* doneMutex,
    std::condition_variable* doneCv,
    int totalJobs)
{
    jh::SlotGuard guard = co_await pool->acquireSlots(needSlots);
    co_await pool->schedule();

    const int current = activeSlots->fetch_add(guard.count()) + guard.count();
    int prevPeak = peakSlots->load();
    while(current > prevPeak && !peakSlots->compare_exchange_weak(prevPeak, current))
    {
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    activeSlots->fetch_sub(guard.count());
    guard.release();

    if(++(*doneCount) == totalJobs)
    {
        std::lock_guard<std::mutex> lock(*doneMutex);
        doneCv->notify_one();
    }
}

// 内存背压验证协程
jh::Task<void> runBudgetJob(
    jh::ThreadPool* pool,
    jh::MemoryBudget* budget,
    std::size_t requestBytes,
    std::atomic<int>* doneCount,
    std::mutex* doneMutex,
    std::condition_variable* doneCv,
    int totalJobs)
{
    jh::MemoryLease lease = co_await budget->acquire(requestBytes);
    co_await pool->schedule();
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    lease.release();

    if(++(*doneCount) == totalJobs)
    {
        std::lock_guard<std::mutex> lock(*doneMutex);
        doneCv->notify_one();
    }
}

// 超大单任务保底验证协程
jh::Task<bool> runHugeBudgetJob(jh::MemoryBudget* budget, std::size_t requestBytes)
{
    jh::MemoryLease lease = co_await budget->acquire(requestBytes);
    co_return static_cast<bool>(lease);
}

// IO 池与原子写入验证协程
jh::Task<bool> runAtomicIoJob(jh::IoPool* ioPool, QString targetPath, QByteArray payload)
{
    co_await ioPool->schedule();

    auto writeRes = jh::AtomicFile::writeAllBytes(targetPath, payload);
    if(!writeRes)
    {
        co_return false;
    }

    auto readRes = jh::AtomicFile::readAllBytes(targetPath);
    if(!readRes)
    {
        co_return false;
    }

    co_return readRes.value() == payload;
}

// 测试 Task 对称转移与异常传播
void testTaskBasics()
{
    qDebug() << "测试 1/5：Task<T> 深层对称转移与异常传播";
    constexpr int kDepth = 2000;
    const int result = jh::syncWait(deepChain(kDepth));
    JH_CHECK(result == kDepth, "深层嵌套协程返回值不正确");

    bool caught = false;
    try
    {
        (void)jh::syncWait(failingTask());
    }
    catch(const std::runtime_error&)
    {
        caught = true;
    }
    JH_CHECK(caught, "未能正确捕获子协程抛出的异常");
}

// 测试 ThreadPool 协程切换与并发计数
void testThreadPoolSchedule()
{
    qDebug() << "测试 2/5：ThreadPool schedule() 线程切换";
    jh::ThreadPool pool(4);
    const std::thread::id mainThreadId = std::this_thread::get_id();

    const bool ranOnWorker = jh::syncWait(checkWorkerThread(&pool, mainThreadId));
    JH_CHECK(ranOnWorker, "协程未切换到工作线程执行");

    constexpr int kTaskCount = 64;
    std::atomic<int> counter{0};
    std::mutex doneMutex;
    std::condition_variable doneCv;

    for(int i = 0; i < kTaskCount; ++i)
    {
        jh::spawn(runCountJob(&pool, &counter, &doneMutex, &doneCv, kTaskCount));
    }

    std::unique_lock<std::mutex> lock(doneMutex);
    const bool ok = doneCv.wait_for(lock, std::chrono::seconds(5), [&counter, kTaskCount]()
    {
        return counter.load() == kTaskCount;
    });
    JH_CHECK(ok, "批量并发协程未在超时内全部完成");
}

// 测试动态并发槽位限制（模拟 AVIF 多槽位与常规 1 槽位共存）
void testDynamicSlots()
{
    qDebug() << "测试 3/5：ThreadPool 动态并发槽位限流";
    constexpr int kMaxSlots = 4;
    jh::ThreadPool pool(kMaxSlots);

    std::atomic<int> activeSlots{0};
    std::atomic<int> peakSlots{0};
    std::atomic<int> doneCount{0};
    std::mutex doneMutex;
    std::condition_variable doneCv;

    constexpr int kJobs = 12;
    for(int i = 0; i < kJobs; ++i)
    {
        // 每 3 个任务模拟一个需要 3 槽位的重型编码任务（AVIF/HEIC/JXL）
        const int needSlots = (i % 3 == 0) ? 3 : 1;
        jh::spawn(runSlotJob(&pool, needSlots, &activeSlots, &peakSlots, &doneCount, &doneMutex, &doneCv, kJobs));
    }

    std::unique_lock<std::mutex> lock(doneMutex);
    const bool ok = doneCv.wait_for(lock, std::chrono::seconds(10), [&doneCount, kJobs]()
    {
        return doneCount.load() == kJobs;
    });
    JH_CHECK(ok, "动态槽位任务未在超时内全部完成");
    JH_CHECK(peakSlots.load() <= kMaxSlots, "动态并发槽位峰值超过上限");
    JH_CHECK(pool.usedSlots() == 0, "任务完成后存在未释放的并发槽位");
}

// 测试 MemoryBudget 异步内存背压与超大单图防死锁
void testMemoryBudget()
{
    qDebug() << "测试 4/5：MemoryBudget 异步内存背压与防死锁";
    jh::ThreadPool pool(4);
    constexpr std::size_t kBudget = 100;
    jh::MemoryBudget budget(kBudget, &pool);

    std::atomic<int> doneCount{0};
    std::mutex doneMutex;
    std::condition_variable doneCv;

    constexpr int kJobs = 10;
    for(int i = 0; i < kJobs; ++i)
    {
        jh::spawn(runBudgetJob(&pool, &budget, 40, &doneCount, &doneMutex, &doneCv, kJobs));
    }

    {
        std::unique_lock<std::mutex> lock(doneMutex);
        const bool ok = doneCv.wait_for(lock, std::chrono::seconds(10), [&doneCount, kJobs]()
        {
            return doneCount.load() == kJobs;
        });
        JH_CHECK(ok, "背压任务未在超时内全部完成");
    }

    JH_CHECK(budget.peakUsedBytes() <= kBudget, "内存背压峰值超过预算上限");
    JH_CHECK(budget.usedBytes() == 0, "任务完成后存在未归还的内存配额");

    // 测试单张超过总上限的超大任务仍可在空闲时正常获得配额执行
    JH_CHECK(jh::syncWait(runHugeBudgetJob(&budget, kBudget * 2)), "超大单任务在空闲状态下未获保底放行");
    JH_CHECK(budget.usedBytes() == 0, "超大单任务完成后未归还配额");
}

// 测试 IoPool 与 AtomicFile 原子写入/读取
void testIoPoolAndAtomicFile()
{
    qDebug() << "测试 5/5：IoPool 异步调度与 AtomicFile 原子读写";
    QTemporaryDir tempDir;
    JH_CHECK(tempDir.isValid(), "无法创建临时测试目录");

    jh::IoPool ioPool(2);
    const QString targetPath = tempDir.filePath(QStringLiteral("atomic_test.bin"));
    const QByteArray payload = QByteArrayLiteral("JHImageConverter M2 异步 IO 原子写入测试数据");

    JH_CHECK(jh::syncWait(runAtomicIoJob(&ioPool, targetPath, payload)), "AtomicFile 原子写入或读回内容不匹配");
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    qDebug() << "开始运行 M2 异步引擎自检，CPU 核心数：" << jh::CpuInfo::logicalCoreCount()
             << "推荐计算线程：" << jh::CpuInfo::recommendedComputeThreads()
             << "推荐 IO 线程：" << jh::CpuInfo::recommendedIoThreads()
             << "推荐内存预算（MB）：" << (jh::CpuInfo::recommendedMemoryBudgetBytes() / (1024ULL * 1024ULL));

    testTaskBasics();
    testThreadPoolSchedule();
    testDynamicSlots();
    testMemoryBudget();
    testIoPoolAndAtomicFile();

    qDebug() << "全部 M2 异步引擎测试通过！";
    return 0;
}
