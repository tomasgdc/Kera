// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/kera.h"

#include <gtest/gtest.h>

namespace layout_tests
{
    struct Position
    {
        float xyz[3];
    };

    struct alignas(16) Vertex
    {
        unsigned char flags;
        Position position;
        float uv[2];
        float padding[2];
    };
}  // namespace layout_tests

KERA_STRUCT(layout_tests::Vertex, KERA_MEMBER(position), KERA_MEMBER(flags), KERA_MEMBER(uv));

using VertexTraits = kera::StructTraits<layout_tests::Vertex>;
static_assert(kera::RegisteredStruct<layout_tests::Vertex>);
static_assert(!kera::RegisteredStruct<layout_tests::Position>);
static_assert(!kera::RegisteredStruct<int>);
static_assert(VertexTraits::member_count == 3);
static_assert(VertexTraits::size == sizeof(layout_tests::Vertex));
static_assert(VertexTraits::alignment == 16);
static_assert(VertexTraits::members[0].offset == offsetof(layout_tests::Vertex, position));
static_assert(VertexTraits::members[0].size == sizeof(layout_tests::Position));
static_assert(VertexTraits::members[1].offset == 0);
static_assert(VertexTraits::members[1].size == 1);
static_assert(VertexTraits::members[2].offset == offsetof(layout_tests::Vertex, uv));
static_assert(VertexTraits::members[2].size == 2 * sizeof(float));

TEST(KeraStructLayout, PreservesQualifiedNameAndRegistrationOrder)
{
    EXPECT_STREQ(VertexTraits::name, "layout_tests::Vertex");
    EXPECT_STREQ(VertexTraits::members[0].name, "position");
    EXPECT_STREQ(VertexTraits::members[1].name, "flags");
    EXPECT_STREQ(VertexTraits::members[2].name, "uv");
}
