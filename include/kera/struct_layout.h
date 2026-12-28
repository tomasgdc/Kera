// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/abi.h"
#include "kera/shader_type_traits.h"

#include <stddef.h>

namespace kera
{
    struct StructMember
    {
        const char* name;
        size_t offset;
        size_t size;
        ShaderDataType shader_type{};
        KeraUniformType uniform_type{};
    };

    template <typename T>
    struct StructTraits;

    template <typename T>
    concept RegisteredStruct = requires {
        typename StructTraits<T>::Type;
        StructTraits<T>::name;
        StructTraits<T>::size;
        StructTraits<T>::alignment;
        StructTraits<T>::members;
        StructTraits<T>::member_count;
    };

    namespace detail
    {
        template <RegisteredStruct T>
        struct UniformFields
        {
            KeraUniformField fields[StructTraits<T>::member_count]{};
            consteval UniformFields()
            {
                size_t i = 0;
                for (const auto& m : StructTraits<T>::members)
                {
                    size_t length = 0;
                    while (m.name[length])
                    {
                        ++length;
                    }
                    fields[i++] = {{m.name, length}, m.offset, m.size, m.uniform_type};
                }
            }
        };

        template <RegisteredStruct T>
        inline constexpr UniformFields<T> kUniformFields{};

        template <typename T>
        KeraUniformLayout uniformLayout() noexcept
        {
            if constexpr (RegisteredStruct<T>)
            {
                static constexpr KeraUniformTree kTree{{{}, 0, sizeof(T), KERA_UNIFORM_TREE, 0, 0},
                                                       kUniformFields<T>.fields,
                                                       StructTraits<T>::member_count};
                return {sizeof(T), &kTree.tag, 1};
            }
            return {sizeof(T), nullptr, 0};
        }

        template <typename T>
        struct ArrayTraits
        {
        };

        template <typename T, size_t N>
        struct ArrayTraits<T[N]>
        {
            using Element = T;
            static constexpr size_t count = N;
        };

        // Fixed contiguous containers with a type and extent (including standard arrays).
        template <template <typename, size_t> class Container, typename T, size_t N>
            requires(N > 0 && __is_aggregate(Container<T, N>) && sizeof(Container<T, N>) == N * sizeof(T)) &&
                    requires(Container<T, N>& value) {
                        value.data();
                        value.size();
                        value[0];
                    }
        struct ArrayTraits<Container<T, N>> : ArrayTraits<T[N]>
        {
        };

        template <typename T>
        struct MatrixStorage
        {
            static constexpr uint8_t order = 0;
            static constexpr size_t stride = 0;
        };

        template <typename T>
        consteval KeraUniformType uniformType();

        template <typename T>
        inline constexpr auto kUniformType = uniformType<T>();

        template <typename T>
        consteval KeraUniformType uniformType()
        {
            if constexpr (RegisteredStruct<T>)
            {
                return {.members = kUniformFields<T>.fields, .member_count = StructTraits<T>::member_count};
            }
            else if constexpr (requires { typename ArrayTraits<T>::Element; })
            {
                using Element = typename ArrayTraits<T>::Element;
                return {.element = &kUniformType<Element>, .count = ArrayTraits<T>::count, .stride = sizeof(Element)};
            }
            else
            {
                constexpr auto type = ShaderTypeTraits<T>::kType;
                return {.stride = MatrixStorage<T>::stride,
                        .scalar = static_cast<uint8_t>(type.scalar),
                        .rows = type.rows,
                        .columns = type.columns,
                        .matrix_order = MatrixStorage<T>::order};
            }
        }

        template <typename T>
        consteval StructMember makeStructMember(const char* name, size_t offset)
        {
            return {name, offset, sizeof(T), ShaderTypeTraits<T>::kType, kUniformType<T>};
        }

        template <typename T>
        consteval StructMember makeVectorMember(const char* name, size_t offset)
        {
            constexpr auto type = ShaderTypeTraits<T>::kType;
            static_assert(ShaderCompatibleType<T> && type.rows == 1 && type.columns > 1);
            return {name,
                    offset,
                    sizeof(T),
                    type,
                    {.scalar = static_cast<uint8_t>(type.scalar), .rows = 1, .columns = type.columns}};
        }

        template <size_t N>
        consteval bool uniqueMemberNames(const StructMember (&members)[N])
        {
            for (size_t i = 0; i < N; ++i)
            {
                for (size_t j = 0; j < i; ++j)
                {
                    const char* a = members[i].name;
                    const char* b = members[j].name;
                    while (*a && *a == *b)
                    {
                        ++a;
                        ++b;
                    }

                    if (*a == *b)
                    {
                        return false;
                    }
                }
            }
            return true;
        }
    }  // namespace detail
}  // namespace kera

#define KERA_MEMBER_AS(Member, ShaderName) \
    ::kera::detail::makeStructMember<decltype(Type::Member)>(ShaderName, offsetof(Type, Member))
#define KERA_MEMBER(Member) KERA_MEMBER_AS(Member, #Member)

// Interpret short raw scalar arrays as vectors instead of uniform arrays.
#define KERA_VECTOR_MEMBER(Member) \
    ::kera::detail::makeVectorMember<decltype(Type::Member)>(#Member, offsetof(Type, Member))

#define KERA_MATRIX_STORAGE(HostType, Order, Stride)                                        \
    template <>                                                                             \
    struct kera::detail::MatrixStorage<HostType>                                            \
    {                                                                                       \
        static constexpr uint8_t order = static_cast<uint8_t>(::kera::EMatrixOrder::Order); \
        static constexpr size_t stride = Stride;                                            \
    }

// Register once at global scope, after the complete type definition.
// Compiler traits keep this public header independent of the C++ standard library.
#define KERA_STRUCT(StructType, ...)                                                                       \
    template <>                                                                                            \
    struct kera::StructTraits<StructType>                                                                  \
    {                                                                                                      \
        using Type = StructType;                                                                           \
        static_assert(__is_standard_layout(Type), "Kera: Structure must have standard layout.");           \
        static_assert(__is_trivially_copyable(Type), "Kera: Structure must be trivially copyable.");       \
        static constexpr const char* name = #StructType;                                                   \
        static constexpr size_t size = sizeof(Type);                                                       \
        static constexpr size_t alignment = alignof(Type);                                                 \
        static constexpr ::kera::StructMember members[] = {__VA_ARGS__};                                   \
        static constexpr size_t member_count = sizeof(members) / sizeof(members[0]);                       \
        static_assert(::kera::detail::uniqueMemberNames(members), "Kera: Duplicate member registration."); \
    }
