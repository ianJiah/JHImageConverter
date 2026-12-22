#pragma once

#include "core/Error.hpp"

#include <cassert>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace jh
{

// 通用结果类型：在 C++20 下替代 C++23 的 std::expected，显式表达成功值或错误
template <typename T, typename E = Error>
class Result
{
public:
    // 构造成功结果（左值）
    static Result ok(const T& value)
    {
        return Result(value);
    }

    // 构造成功结果（右值）
    static Result ok(T&& value)
    {
        return Result(std::move(value));
    }

    // 构造失败结果（左值）
    static Result err(const E& error)
    {
        return Result(ErrorTag{}, error);
    }

    // 构造失败结果（右值）
    static Result err(E&& error)
    {
        return Result(ErrorTag{}, std::move(error));
    }

    // 是否为成功状态
    bool hasValue() const noexcept
    {
        return m_storage.index() == 0;
    }

    // 支持直接用于 if(result) 条件判断
    explicit operator bool() const noexcept
    {
        return hasValue();
    }

    // 获取成功值（左值引用），调用前须确认 hasValue() 为 true
    T& value() &
    {
        assert(hasValue() && "试图从失败的 Result 中读取 value()");
        return std::get<0>(m_storage);
    }

    // 获取成功值（常量左值引用），调用前须确认 hasValue() 为 true
    const T& value() const &
    {
        assert(hasValue() && "试图从失败的 Result 中读取 value()");
        return std::get<0>(m_storage);
    }

    // 获取成功值（右值引用），便于零拷贝转移大对象所有权
    T&& value() &&
    {
        assert(hasValue() && "试图从失败的 Result 中读取 value()");
        return std::get<0>(std::move(m_storage));
    }

    // 获取错误信息（左值引用），调用前须确认 hasValue() 为 false
    E& error() &
    {
        assert(!hasValue() && "试图从成功的 Result 中读取 error()");
        return std::get<1>(m_storage);
    }

    // 获取错误信息（常量左值引用），调用前须确认 hasValue() 为 false
    const E& error() const &
    {
        assert(!hasValue() && "试图从成功的 Result 中读取 error()");
        return std::get<1>(m_storage);
    }

    // 若成功则返回内部值，否则返回指定的默认值
    template <typename U>
    T valueOr(U&& fallback) const &
    {
        if(hasValue())
        {
            return std::get<0>(m_storage);
        }

        return static_cast<T>(std::forward<U>(fallback));
    }

private:
    // 内部标签类型，用于区分成功值与错误值构造函数（即使 T 与 E 同类型）
    struct ErrorTag
    {
    };

    explicit Result(const T& value)
        : m_storage(std::in_place_index<0>, value)
    {
    }

    explicit Result(T&& value)
        : m_storage(std::in_place_index<0>, std::move(value))
    {
    }

    Result(ErrorTag, const E& error)
        : m_storage(std::in_place_index<1>, error)
    {
    }

    Result(ErrorTag, E&& error)
        : m_storage(std::in_place_index<1>, std::move(error))
    {
    }

    std::variant<T, E> m_storage; // 底层变体存储：索引 0 为成功值，索引 1 为错误值
};

// void 特化版本：用于无返回值但可能失败的操作
template <typename E>
class Result<void, E>
{
public:
    // 构造成功结果
    static Result ok()
    {
        return Result();
    }

    // 构造失败结果（左值）
    static Result err(const E& error)
    {
        return Result(error);
    }

    // 构造失败结果（右值）
    static Result err(E&& error)
    {
        return Result(std::move(error));
    }

    // 是否为成功状态
    bool hasValue() const noexcept
    {
        return !m_error.has_value();
    }

    // 支持直接用于 if(result) 条件判断
    explicit operator bool() const noexcept
    {
        return hasValue();
    }

    // 获取错误信息（常量引用），调用前须确认 hasValue() 为 false
    const E& error() const &
    {
        assert(!hasValue() && "试图从成功的 Result<void> 中读取 error()");
        return *m_error;
    }

private:
    Result() = default;

    explicit Result(const E& error)
        : m_error(error)
    {
    }

    explicit Result(E&& error)
        : m_error(std::move(error))
    {
    }

    std::optional<E> m_error; // 为空表示成功，非空存储错误值
};

} // namespace jh
