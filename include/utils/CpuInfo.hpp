#pragma once

#include <cstddef>

namespace jh::CpuInfo
{

// 获取系统逻辑 CPU 核心数（至少返回 1）
int logicalCoreCount() noexcept;

// 计算推荐的计算线程池工作线程数（保留适当余量保证 UI 响应）
int recommendedComputeThreads() noexcept;

// 计算推荐的 IO 线程池线程数（2~4 之间）
int recommendedIoThreads() noexcept;

// 获取系统物理内存总量（字节），探测失败时返回 0
std::size_t totalPhysicalMemoryBytes() noexcept;

// 计算推荐的默认内存背压预算上限（字节，通常限制在 512 MB ~ 2 GB）
std::size_t recommendedMemoryBudgetBytes() noexcept;

} // namespace jh::CpuInfo
