// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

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
        template <typename T>
        consteval StructMember makeStructMember(const char* name, size_t offset)
        {
            return {name, offset, sizeof(T), ShaderTypeTraits<T>::kType};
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
