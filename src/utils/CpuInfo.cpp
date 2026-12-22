#include "utils/CpuInfo.hpp"

#include <algorithm>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace jh::CpuInfo
{

namespace
{

constexpr std::size_t kMb = 1024ULL * 1024ULL;
constexpr std::size_t kDefaultBudgetBytes = 1024ULL * kMb; // 默认 1 GB
constexpr std::size_t kMinBudgetBytes = 512ULL * kMb;      // 下限 512 MB
constexpr std::size_t kMaxBudgetBytes = 2048ULL * kMb;     // 上限 2 GB

} // namespace

// 获取系统逻辑 CPU 核心数
int logicalCoreCount() noexcept
{
    const unsigned int count = std::thread::hardware_concurrency();
    return count > 0 ? static_cast<int>(count) : 4;
}

// 计算推荐的计算线程池工作线程数
int recommendedComputeThreads() noexcept
{
    const int cores = logicalCoreCount();
    // 至少保留 2 个计算线程；高核数机器预留 1 个核心给 UI/系统调度
    if(cores <= 2)
    {
        return cores;
    }

    return std::max(2, cores - 1);
}

// 计算推荐的 IO 线程池线程数（2~4 之间）
int recommendedIoThreads() noexcept
{
    const int cores = logicalCoreCount();
    return std::clamp(cores / 4, 2, 4);
}

// 获取系统物理内存总量（字节）
std::size_t totalPhysicalMemoryBytes() noexcept
{
#ifdef _WIN32
    MEMORYSTATUSEX statex{};
    statex.dwLength = sizeof(statex);
    if(GlobalMemoryStatusEx(&statex))
    {
        return static_cast<std::size_t>(statex.ullTotalPhys);
    }
#endif
    return 0;
}

// 计算推荐的默认内存背压预算上限（字节）
std::size_t recommendedMemoryBudgetBytes() noexcept
{
    const std::size_t total = totalPhysicalMemoryBytes();
    if(total == 0)
    {
        return kDefaultBudgetBytes;
    }

    // 取物理内存的 1/4，并钳制在 [512 MB, 2 GB] 区间内
    const std::size_t quarter = total / 4;
    return std::clamp(quarter, kMinBudgetBytes, kMaxBudgetBytes);
}

} // namespace jh::CpuInfo
