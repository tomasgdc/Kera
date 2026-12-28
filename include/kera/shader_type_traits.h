// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace kera
{
    enum class EMatrixOrder : uint8_t
    {
        UNKNOWN,
        ROW_MAJOR,
        COLUMN_MAJOR
    };

    enum class EShaderScalarType : uint8_t
    {
        UNKNOWN = 0,
        FLOAT32 = 1,
        FLOAT64 = 2,
        INT32 = 3,
        UINT32 = 4
    };

    // Logical dimensions only. Matrix storage order and padding depend on the host type.
    struct ShaderDataType
    {
        EShaderScalarType scalar = EShaderScalarType::UNKNOWN;
        uint8_t rows = 1;
        uint8_t columns = 1;

        constexpr bool operator==(const ShaderDataType&) const = default;
    };

    template <typename T>
    struct ShaderTypeTraits
    {
        static constexpr ShaderDataType kType{};
    };

    template <typename T>
    concept ShaderCompatibleType = ShaderTypeTraits<T>::kType.scalar != EShaderScalarType::UNKNOWN;

    namespace detail
    {
        template <typename T, size_t Rows, size_t Columns>
        consteval ShaderDataType arrayShaderType()
        {
            constexpr auto kElement = ShaderTypeTraits<T>::kType;
            if constexpr (Rows <= 4 && Columns >= 2 && Columns <= 4 && kElement.rows == 1 && kElement.columns == 1 &&
                          ShaderCompatibleType<T>)
            {
                return {kElement.scalar, Rows, Columns};
            }
            return {};
        }
    }  // namespace detail

    template <typename T, size_t N>
    struct ShaderTypeTraits<T[N]>
    {
        static constexpr auto kType = detail::arrayShaderType<T, 1, N>();
    };

    template <typename T, size_t Rows, size_t Columns>
    struct ShaderTypeTraits<T[Rows][Columns]>
    {
        static constexpr auto kType = Rows >= 2 ? detail::arrayShaderType<T, Rows, Columns>() : ShaderDataType{};
    };
}  // namespace kera

// Declare at global scope before the first use of the host type in KERA_STRUCT.
#define KERA_SHADER_TYPE(HostType, Scalar, Rows, Columns)                                                \
    template <>                                                                                          \
    struct kera::ShaderTypeTraits<HostType>                                                              \
    {                                                                                                    \
        static constexpr ::kera::ShaderDataType kType{::kera::EShaderScalarType::Scalar, Rows, Columns}; \
        static_assert(kType.rows >= 1 && kType.rows <= 4 && kType.columns >= 1 && kType.columns <= 4,    \
                      "Kera: Shader dimensions must be between 1 and 4.");                               \
    }

KERA_SHADER_TYPE(float, FLOAT32, 1, 1);
KERA_SHADER_TYPE(double, FLOAT64, 1, 1);
KERA_SHADER_TYPE(int32_t, INT32, 1, 1);
KERA_SHADER_TYPE(uint32_t, UINT32, 1, 1);
