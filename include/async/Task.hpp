#pragma once

#include <QDebug>

#include <cassert>
#include <condition_variable>
#include <coroutine>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace jh
{

namespace detail
{

// 协程结束时的对称转移等待器：直接切换回父协程，避免深层 co_await 栈溢出
struct FinalAwaiter
{
    bool await_ready() const noexcept
    {
        return false;
    }

    template <typename PromiseType>
    std::coroutine_handle<> await_suspend(std::coroutine_handle<PromiseType> handle) const noexcept
    {
        auto continuation = handle.promise().continuation();
        return continuation ? continuation : std::noop_coroutine();
    }

    void await_resume() const noexcept
    {
    }
};

// Task<T> 与 Task<void> 共用的 promise 基类
class TaskPromiseBase
{
public:
    // 惰性启动：创建后挂起，直到被 co_await 或 syncWait 驱动
    std::suspend_always initial_suspend() const noexcept
    {
        return {};
    }

    // 结束时对称转移回调用者协程
    FinalAwaiter final_suspend() const noexcept
    {
        return {};
    }

    // 捕获未处理异常，在 await_resume 时重新抛出
    void unhandled_exception() noexcept
    {
        m_exception = std::current_exception();
    }

    // 设置等待当前协程结果的父协程句柄
    void setContinuation(std::coroutine_handle<> handle) noexcept
    {
        m_continuation = handle;
    }

    // 获取父协程句柄
    std::coroutine_handle<> continuation() const noexcept
    {
        return m_continuation;
    }

    // 若存在捕获的异常则重新抛出
    void rethrowIfException() const
    {
        if(m_exception)
        {
            std::rethrow_exception(m_exception);
        }
    }

private:
    std::coroutine_handle<> m_continuation{};   // 父协程句柄
    std::exception_ptr m_exception;             // 协程体内抛出的异常指针
};

} // namespace detail

// C++20 通用惰性协程任务类型（支持任意返回类型 T 与 void 特化）
template <typename T = void>
class Task
{
public:
    // 返回非 void 值对应的 promise 类型
    struct promise_type final : detail::TaskPromiseBase
    {
        // 构造关联的 Task 对象
        Task get_return_object() noexcept
        {
            return Task(std::coroutine_handle<promise_type>::from_promise(*this));
        }

        // 保存返回值
        template <typename U>
        void return_value(U&& value) noexcept(std::is_nothrow_constructible_v<std::optional<T>, U&&>)
        {
            m_value.emplace(std::forward<U>(value));
        }

        // 移动取出返回值并重新抛出异常（若有）
        T result()
        {
            rethrowIfException();
            assert(m_value.has_value() && "协程未正常返回值！");
            return std::move(*m_value);
        }

    private:
        std::optional<T> m_value; // 存储协程返回值
    };

    using HandleType = std::coroutine_handle<promise_type>;

    // 构造空任务
    Task() noexcept = default;

    // 从协程句柄接管所有权
    explicit Task(HandleType handle) noexcept
        : m_handle(handle)
    {
    }

    // 禁止拷贝，仅支持移动语义
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    // 移动构造
    Task(Task&& other) noexcept
        : m_handle(std::exchange(other.m_handle, nullptr))
    {
    }

    // 移动赋值
    Task& operator=(Task&& other) noexcept
    {
        if(this == &other)
        {
            return *this;
        }

        if(m_handle)
        {
            m_handle.destroy();
        }
        m_handle = std::exchange(other.m_handle, nullptr);
        return *this;
    }

    // 析构时释放协程帧
    ~Task()
    {
        if(m_handle)
        {
            m_handle.destroy();
        }
    }

    // 是否持有有效协程句柄
    bool isValid() const noexcept
    {
        return static_cast<bool>(m_handle);
    }

    // 移交底层协程句柄所有权（供调度器或 syncWait 使用）
    HandleType release() noexcept
    {
        return std::exchange(m_handle, nullptr);
    }

    // 支持直接 co_await Task<T>
    auto operator co_await() && noexcept
    {
        struct Awaiter
        {
            HandleType handle;

            bool await_ready() const noexcept
            {
                return !handle || handle.done();
            }

            std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept
            {
                handle.promise().setContinuation(caller);
                return handle; // 对称转移至子协程
            }

            T await_resume()
            {
                return handle.promise().result();
            }
        };

        return Awaiter{m_handle};
    }

private:
    HandleType m_handle{}; // 底层协程句柄
};

// void 特化版本：用于无返回值的异步协程任务
template <>
class Task<void>
{
public:
    // void 任务对应的 promise 类型
    struct promise_type final : detail::TaskPromiseBase
    {
        // 构造关联的 Task<void> 对象
        Task get_return_object() noexcept
        {
            return Task(std::coroutine_handle<promise_type>::from_promise(*this));
        }

        // 无返回值结束
        void return_void() const noexcept
        {
        }

        // 结束时检查并重新抛出异常（若有）
        void result() const
        {
            rethrowIfException();
        }
    };

    using HandleType = std::coroutine_handle<promise_type>;

    Task() noexcept = default;

    explicit Task(HandleType handle) noexcept
        : m_handle(handle)
    {
    }

    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    Task(Task&& other) noexcept
        : m_handle(std::exchange(other.m_handle, nullptr))
    {
    }

    Task& operator=(Task&& other) noexcept
    {
        if(this == &other)
        {
            return *this;
        }

        if(m_handle)
        {
            m_handle.destroy();
        }
        m_handle = std::exchange(other.m_handle, nullptr);
        return *this;
    }

    ~Task()
    {
        if(m_handle)
        {
            m_handle.destroy();
        }
    }

    bool isValid() const noexcept
    {
        return static_cast<bool>(m_handle);
    }

    HandleType release() noexcept
    {
        return std::exchange(m_handle, nullptr);
    }

    // 支持直接 co_await Task<void>
    auto operator co_await() && noexcept
    {
        struct Awaiter
        {
            HandleType handle;

            bool await_ready() const noexcept
            {
                return !handle || handle.done();
            }

            std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept
            {
                handle.promise().setContinuation(caller);
                return handle; // 对称转移至子协程
            }

            void await_resume() const
            {
                handle.promise().result();
            }
        };

        return Awaiter{m_handle};
    }

private:
    HandleType m_handle{}; // 底层协程句柄
};

// 顶层分离协程：用于从普通函数发起异步 Task<void>，结束后自动销毁自身协程帧
struct DetachedTask
{
    struct promise_type
    {
        // 返回分离任务句柄
        DetachedTask get_return_object() noexcept
        {
            return {};
        }

        // 立即启动执行
        std::suspend_never initial_suspend() const noexcept
        {
            return {};
        }

        // 执行完毕后自动销毁协程帧，避免内存泄漏
        std::suspend_never final_suspend() const noexcept
        {
            return {};
        }

        void return_void() const noexcept
        {
        }

        // 捕获顶层未处理异常并记录中文错误日志，避免进程意外 terminate
        void unhandled_exception() noexcept
        {
            try
            {
                std::rethrow_exception(std::current_exception());
            }
            catch(const std::exception& ex)
            {
                qWarning() << "后台异步协程发生未捕获异常：" << ex.what();
            }
            catch(...)
            {
                qWarning() << "后台异步协程发生未知未捕获异常！";
            }
        }
    };
};

// 从普通函数火发即忘地启动一个顶层 Task<void> 协程
inline DetachedTask spawn(Task<void> task)
{
    co_await std::move(task);
}

// 同步等待辅助命名协程（返回非 void 值）
template <typename T, typename SyncState>
DetachedTask syncWaitRunner(Task<T> innerTask, std::shared_ptr<SyncState> shared)
{
    try
    {
        shared->value.emplace(co_await std::move(innerTask));
    }
    catch(...)
    {
        shared->exception = std::current_exception();
    }

    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        shared->done = true;
    }
    shared->cv.notify_one();
}

// 同步等待辅助命名协程（void 特化）
template <typename SyncState>
DetachedTask syncWaitVoidRunner(Task<void> innerTask, std::shared_ptr<SyncState> shared)
{
    try
    {
        co_await std::move(innerTask);
    }
    catch(...)
    {
        shared->exception = std::current_exception();
    }

    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        shared->done = true;
    }
    shared->cv.notify_one();
}

// 同步阻塞等待一个协程完成（仅用于单元测试或退出同步，严禁在 Qt 主线程调用）
template <typename T>
T syncWait(Task<T> task)
{
    struct SyncState
    {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::optional<T> value;
        std::exception_ptr exception;
    };

    auto state = std::make_shared<SyncState>();
    syncWaitRunner(std::move(task), state);

    std::unique_lock<std::mutex> lock(state->mutex);
    state->cv.wait(lock, [&state]()
    {
        return state->done;
    });

    if(state->exception)
    {
        std::rethrow_exception(state->exception);
    }

    return std::move(*state->value);
}

// syncWait 的 void 特化版本
inline void syncWait(Task<void> task)
{
    struct SyncState
    {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::exception_ptr exception;
    };

    auto state = std::make_shared<SyncState>();
    syncWaitVoidRunner(std::move(task), state);

    std::unique_lock<std::mutex> lock(state->mutex);
    state->cv.wait(lock, [&state]()
    {
        return state->done;
    });

    if(state->exception)
    {
        std::rethrow_exception(state->exception);
    }
}

} // namespace jh
