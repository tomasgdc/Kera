// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/error_codes.h"

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <new>

namespace kera
{
    enum class EErrorCode
    {
        NONE = KERA_ERROR_NONE,
        INVALID_STATE = KERA_ERROR_INVALID_STATE,
        INVALID_ARGUMENT = KERA_ERROR_INVALID_ARGUMENT,
        INVALID_HANDLE = KERA_ERROR_INVALID_HANDLE,
        SHADER_COMPILATION_FAILED = KERA_ERROR_SHADER_COMPILATION_FAILED,
        VERTEX_LAYOUT_MISMATCH = KERA_ERROR_VERTEX_LAYOUT_MISMATCH,
        BACKEND_FAILURE = KERA_ERROR_BACKEND_FAILURE,
        UNSUPPORTED = KERA_ERROR_UNSUPPORTED,
        OUT_OF_MEMORY = KERA_ERROR_OUT_OF_MEMORY,
        DEVICE_LOST = KERA_ERROR_DEVICE_LOST,
        SWAPCHAIN_OUT_OF_DATE = KERA_ERROR_SWAPCHAIN_OUT_OF_DATE,
        REFLECTION_MISSING = KERA_ERROR_REFLECTION_MISSING,
        VALIDATION_FAILED = KERA_ERROR_VALIDATION_FAILED,
        RESOURCE_IN_USE = KERA_ERROR_RESOURCE_IN_USE,
    };

    using ErrorCode = EErrorCode;

    class Error
    {
    public:
        Error(ErrorCode code, const char* message, size_t length) noexcept : m_code(code)
        {
            const size_t count = length < sizeof(m_message) ? length : sizeof(m_message) - 1;
            if (count)
            {
                memcpy(m_message, message, count);
            }
            m_message[count] = '\0';
        }

        Error(ErrorCode code, const char* message) noexcept : Error(code, message, strlen(message)) {}

        ErrorCode code() const noexcept
        {
            return m_code;
        }
        const char* message() const noexcept
        {
            return m_message;
        }

    private:
        ErrorCode m_code;
        char m_message[512]{};
    };

    /// Move-only, like an owning resource. Check the result before accessing its active member.
    template <typename T>
    class [[nodiscard]] Result
    {
    public:
        static Result success(T value)
        {
            return Result(static_cast<T&&>(value));
        }
        static Result failure(Error error) noexcept
        {
            return Result(error);
        }
        static Result failure(ErrorCode code, const char* message) noexcept
        {
            return failure(Error(code, message));
        }

        Result(Result&& other) noexcept(noexcept(T(static_cast<T&&>(other.m_value)))) : m_ok(other.m_ok)
        {
            if (m_ok)
            {
                ::new (static_cast<void*>(&m_value)) T(static_cast<T&&>(other.m_value));
            }
            else
            {
                ::new (static_cast<void*>(&m_error)) Error(other.m_error);
            }
        }

        ~Result()
        {
            if (m_ok)
            {
                m_value.~T();
            }
            else
            {
                m_error.~Error();
            }
        }

        explicit operator bool() const noexcept
        {
            return m_ok;
        }

        T& operator*() & noexcept
        {
            return value();
        }

        const T& operator*() const& noexcept
        {
            return value();
        }

        T&& operator*() && noexcept
        {
            return static_cast<T&&>(value());
        }

        const T&& operator*() const&& noexcept
        {
            return static_cast<const T&&>(value());
        }

        T* operator->() noexcept
        {
            return __builtin_addressof(value());
        }

        const T* operator->() const noexcept
        {
            return __builtin_addressof(value());
        }

        T& value() & noexcept
        {
            assert(m_ok);
            return m_value;
        }

        const T& value() const& noexcept
        {
            assert(m_ok);
            return m_value;
        }

        T&& value() && noexcept
        {
            assert(m_ok);
            return static_cast<T&&>(m_value);
        }

        const Error& error() const noexcept
        {
            assert(!m_ok);
            return m_error;
        }

    private:
        explicit Result(T&& value) : m_value(static_cast<T&&>(value)), m_ok(true) {}
        explicit Result(const Error& error) noexcept : m_error(error), m_ok(false) {}

        union
        {
            T m_value;
            Error m_error;
        };
        bool m_ok;
    };

    template <>
    class [[nodiscard]] Result<void>
    {
    public:
        static Result success() noexcept
        {
            return Result();
        }
        static Result failure(Error error) noexcept
        {
            return Result(error);
        }
        static Result failure(ErrorCode code, const char* message) noexcept
        {
            return failure(Error(code, message));
        }
        explicit operator bool() const noexcept
        {
            return m_ok;
        }
        const Error& error() const noexcept
        {
            assert(!m_ok);
            return m_error;
        }

    private:
        Result() noexcept = default;
        explicit Result(const Error& error) noexcept : m_error(error), m_ok(false) {}
        Error m_error{ErrorCode::INVALID_STATE, ""};
        bool m_ok = true;
    };
}  // namespace kera
