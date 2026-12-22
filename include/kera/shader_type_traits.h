// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace kera
{
    enum class ShaderScalarType : uint8_t
    {
        Unknown,
        Float32,
        Float64,
        Int32,
        UInt32
    };

    // Logical dimensions only. Matrix storage order and padding depend on the host type.
    struct ShaderDataType
    {
        ShaderScalarType scalar = ShaderScalarType::Unknown;
        uint8_t rows = 1;
        uint8_t columns = 1;

        constexpr bool operator==(const ShaderDataType&) const = default;
    };

    template <typename T>
    struct ShaderTypeTraits
    {
        static constexpr ShaderDataType type{};
    };

    template <typename T>
    concept ShaderCompatibleType = ShaderTypeTraits<T>::type.scalar != ShaderScalarType::Unknown;

    namespace detail
    {
        template <typename T, size_t Rows, size_t Columns>
        consteval ShaderDataType arrayShaderType()
        {
            constexpr auto element = ShaderTypeTraits<T>::type;
            if constexpr (Rows <= 4 && Columns >= 2 && Columns <= 4 && element.rows == 1 && element.columns == 1 &&
                          ShaderCompatibleType<T>)
            {
                return {element.scalar, Rows, Columns};
            }
            return {};
        }
    }  // namespace detail

    template <typename T, size_t N>
    struct ShaderTypeTraits<T[N]>
    {
        static constexpr auto type = detail::arrayShaderType<T, 1, N>();
    };

    template <typename T, size_t Rows, size_t Columns>
    struct ShaderTypeTraits<T[Rows][Columns]>
    {
        static constexpr auto type = Rows >= 2 ? detail::arrayShaderType<T, Rows, Columns>() : ShaderDataType{};
    };
}  // namespace kera

// Declare at global scope before the first use of the host type in KERA_STRUCT.
#define KERA_SHADER_TYPE(HostType, Scalar, Rows, Columns)                                              \
    template <>                                                                                        \
    struct kera::ShaderTypeTraits<HostType>                                                            \
    {                                                                                                  \
        static constexpr ::kera::ShaderDataType type{::kera::ShaderScalarType::Scalar, Rows, Columns}; \
        static_assert(type.rows >= 1 && type.rows <= 4 && type.columns >= 1 && type.columns <= 4,      \
                      "Kera: Shader dimensions must be between 1 and 4.");                             \
    }

KERA_SHADER_TYPE(float, Float32, 1, 1);
KERA_SHADER_TYPE(double, Float64, 1, 1);
KERA_SHADER_TYPE(int32_t, Int32, 1, 1);
KERA_SHADER_TYPE(uint32_t, UInt32, 1, 1);
