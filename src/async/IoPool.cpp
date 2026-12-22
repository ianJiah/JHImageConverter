#include "async/IoPool.hpp"

#include "utils/CpuInfo.hpp"

#include <QDebug>

namespace jh
{

// 构造 IO 线程池，默认使用 2~4 个工作线程
IoPool::IoPool(int threadCount)
    : m_pool(threadCount > 0 ? threadCount : CpuInfo::recommendedIoThreads())
{
    qDebug() << "IO 线程池已初始化，线程数：" << m_pool.threadCount();
}

} // namespace jh
