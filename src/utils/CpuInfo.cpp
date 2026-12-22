#include "utils/CpuInfo.hpp"

#include <algorithm>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__) || defined(__ANDROID__)
#include <cstdio>
#include <cstring>
#endif

namespace jh::CpuInfo
{

namespace
{

constexpr std::size_t kMb = 1024ULL * 1024ULL;
#ifdef __ANDROID__
// 移动端采用更保守的内存背压预算，避免高分辨率连转触发 LMK/OOM
constexpr std::size_t kDefaultBudgetBytes = 256ULL * kMb;  // 默认 256 MB
constexpr std::size_t kMinBudgetBytes = 128ULL * kMb;      // 下限 128 MB
constexpr std::size_t kMaxBudgetBytes = 512ULL * kMb;      // 上限 512 MB
#else
constexpr std::size_t kDefaultBudgetBytes = 1024ULL * kMb; // 默认 1 GB
constexpr std::size_t kMinBudgetBytes = 512ULL * kMb;      // 下限 512 MB
constexpr std::size_t kMaxBudgetBytes = 2048ULL * kMb;     // 上限 2 GB
#endif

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
#ifdef __ANDROID__
    // 移动端保留更多大核/UI 余量，避免发热降频和界面卡顿
    return std::clamp(cores / 2, 2, 4);
#else
    // 至少保留 2 个计算线程；高核数机器预留 1 个核心给 UI/系统调度
    if(cores <= 2)
    {
        return cores;
    }

    return std::max(2, cores - 1);
#endif
}

// 计算推荐的 IO 线程池线程数（2~4 之间）
int recommendedIoThreads() noexcept
{
#ifdef __ANDROID__
    return 2;
#else
    const int cores = logicalCoreCount();
    return std::clamp(cores / 4, 2, 4);
#endif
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
#elif defined(__linux__) || defined(__ANDROID__)
    // 解析 /proc/meminfo 中的 MemTotal 行（单位：kB）
    std::FILE* fp = std::fopen("/proc/meminfo", "r");
    if(fp != nullptr)
    {
        char line[256]{};
        std::size_t totalKb = 0;
        while(std::fgets(line, sizeof(line), fp) != nullptr)
        {
            if(std::strncmp(line, "MemTotal:", 9) == 0)
            {
                unsigned long long value = 0;
                if(std::sscanf(line + 9, " %llu", &value) == 1)
                {
                    totalKb = static_cast<std::size_t>(value);
                }
                break;
            }
        }
        std::fclose(fp);
        if(totalKb > 0)
        {
            return totalKb * 1024ULL;
        }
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

#ifdef __ANDROID__
    // 移动端取物理内存的 1/12，并钳制在 [128 MB, 512 MB] 区间内
    const std::size_t budget = total / 12;
    return std::clamp(budget, kMinBudgetBytes, kMaxBudgetBytes);
#else
    // 桌面端取物理内存的 1/4，并钳制在 [512 MB, 2 GB] 区间内
    const std::size_t quarter = total / 4;
    return std::clamp(quarter, kMinBudgetBytes, kMaxBudgetBytes);
#endif
}

} // namespace jh::CpuInfo
