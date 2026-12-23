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

    struct Transform
    {
        float data[12];
    };

    struct Scene
    {
        Transform transform;
        float exposure;
        uint32_t count;
        Position positions[3];
    };

    struct alignas(16) Vertex
    {
        unsigned char flags;
        Position position;
        float uv[2];
        float padding[2];
    };
}  // namespace layout_tests

KERA_SHADER_TYPE(layout_tests::Position, FLOAT32, 1, 3);
KERA_SHADER_TYPE(layout_tests::Transform, FLOAT32, 3, 4);
KERA_STRUCT(layout_tests::Vertex, KERA_MEMBER(position), KERA_MEMBER(flags), KERA_MEMBER(uv));
KERA_STRUCT(layout_tests::Scene, KERA_MEMBER(transform), KERA_MEMBER(exposure), KERA_MEMBER_AS(count, "lightCount"),
            KERA_MEMBER(positions));

using kera::EShaderScalarType;
using kera::ShaderCompatibleType;
using kera::ShaderDataType;
using kera::ShaderTypeTraits;

static_assert(ShaderCompatibleType<layout_tests::Position>);
static_assert(!ShaderCompatibleType<layout_tests::Scene>);
static_assert(!ShaderCompatibleType<bool>);
static_assert(!ShaderCompatibleType<float*>);
static_assert(!ShaderCompatibleType<float[5]>);
static_assert(!ShaderCompatibleType<float[2][3][4]>);
static_assert(!ShaderCompatibleType<layout_tests::Position[3]>);
static_assert(ShaderTypeTraits<double>::kType == ShaderDataType{EShaderScalarType::FLOAT64});
static_assert(ShaderTypeTraits<int32_t[4]>::kType == ShaderDataType{EShaderScalarType::INT32, 1, 4});
static_assert(ShaderTypeTraits<float[3][4]>::kType == ShaderDataType{EShaderScalarType::FLOAT32, 3, 4});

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
static_assert(VertexTraits::members[0].shader_type == ShaderDataType{EShaderScalarType::FLOAT32, 1, 3});
static_assert(VertexTraits::members[1].shader_type == ShaderDataType{});
static_assert(VertexTraits::members[2].shader_type == ShaderDataType{EShaderScalarType::FLOAT32, 1, 2});

TEST(KeraStructLayout, DeducesShaderTypesIndependentlyOfMemberSize)
{
    constexpr auto& kMembers = kera::StructTraits<layout_tests::Scene>::members;
    EXPECT_STREQ(kMembers[2].name, "lightCount");
    static_assert(kMembers[2].offset == offsetof(layout_tests::Scene, count));
    EXPECT_EQ(kMembers[0].shader_type, ShaderTypeTraits<float[3][4]>::kType);
    EXPECT_EQ(kMembers[1].size, kMembers[2].size);
    EXPECT_EQ(kMembers[1].shader_type.scalar, EShaderScalarType::FLOAT32);
    EXPECT_EQ(kMembers[2].shader_type.scalar, EShaderScalarType::UINT32);
    EXPECT_EQ(kMembers[3].shader_type.scalar, EShaderScalarType::UNKNOWN);
}

TEST(KeraStructLayout, PreservesQualifiedNameAndRegistrationOrder)
{
    EXPECT_STREQ(VertexTraits::name, "layout_tests::Vertex");
    EXPECT_STREQ(VertexTraits::members[0].name, "position");
    EXPECT_STREQ(VertexTraits::members[1].name, "flags");
    EXPECT_STREQ(VertexTraits::members[2].name, "uv");
}
