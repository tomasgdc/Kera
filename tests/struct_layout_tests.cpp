// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/renderer/reflection_contracts.h"
#include "kera/struct_layout.h"

#include <gtest/gtest.h>

#include <array>
#include <span>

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
KERA_MATRIX_STORAGE(layout_tests::Transform, ROW_MAJOR, 16);
KERA_STRUCT(layout_tests::Vertex,
    KERA_MEMBER(position),
    KERA_MEMBER(flags),
    KERA_MEMBER(uv)
);
KERA_STRUCT(layout_tests::Scene,
    KERA_MEMBER(transform),
    KERA_MEMBER(exposure),
    KERA_MEMBER_AS(count, "lightCount"),
    KERA_MEMBER(positions)
);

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

namespace layout_tests
{
    struct Light
    {
        float color[4];
    };
    struct Grid
    {
        std::array<Light, 3> lights[2];
    };
    struct Lighting
    {
        Grid grid;
        Transform transform;
    };
}
KERA_STRUCT(layout_tests::Light,
    KERA_VECTOR_MEMBER(color)
);
KERA_STRUCT(layout_tests::Grid,
    KERA_MEMBER(lights)
);

KERA_STRUCT(layout_tests::Lighting,
    KERA_MEMBER(grid),
    KERA_MEMBER(transform)
);

static_assert(kera::detail::kUniformType<float[4]>.count == 4);
static_assert(kera::detail::kUniformType<std::array<float, 4>>.stride == sizeof(float));
static_assert(kera::detail::kUniformType<std::span<float, 2>>.element == nullptr);
static_assert(kera::detail::kUniformType<std::array<float, 0>>.element == nullptr);

TEST(KeraStructLayout, RecursiveUniformContracts)
{
    constexpr const char* kJson = R"({
    "parameters":[{"name":"scene","type":{"kind":"constantBuffer",
    "elementVarLayout":{"binding":{"kind":"uniform","size":144}},
    "elementType":{"kind":"struct","fields":[
    {"name":"grid","binding":{"kind":"uniform","offset":0,"size":96},
    "type":{"kind":"struct","fields":[
    {"name":"lights","binding":{"kind":"uniform","offset":0,"size":96,"elementStride":48},
    "type":{"kind":"array","elementCount":2,"elementType":{"kind":"array","elementCount":3,"uniformStride":16,
    "elementType":{"kind":"struct","fields":[
    {"name":"color","binding":{"kind":"uniform","offset":0,"size":16},
    "type":{"kind":"vector","elementCount":4,"elementType":{"kind":"scalar","scalarType":"float32"}}}
    ]}}}}]}},
    {"name":"transform","binding":{"kind":"uniform","offset":96,"size":48,"elementStride":16},
    "type":{"kind":"matrix","rowCount":3,"columnCount":4,"matrixLayout":"rowMajor",
    "elementType":{"kind":"scalar","scalarType":"float32"}}}
    ]}}}]})";
    kera::SlangReflectionMetadata reflection;
    ASSERT_TRUE(kera::parseSlangReflectionMetadata(kJson, reflection));
    auto validate = [&]
    {
        return kera::validateUniformLayout(&reflection, "scene", kera::detail::uniformLayout<layout_tests::Lighting>());
    };
    ASSERT_TRUE(validate().ok());
    auto& fields = reflection.bindings.at(0).uniform_members;
    auto& lights = fields.at(0).members.at(0);
    lights.dimensions.at(0).count = 3;
    lights.dimensions.at(1).stride = 32;
    lights.members.at(0).dimensions.push_back({4, 4});
    fields.at(1).matrix_order = kera::EMatrixOrder::COLUMN_MAJOR;
    fields.at(1).matrix_stride = 12;
    const auto report = validate();
    ASSERT_EQ(report.issues.size(), 5u);
    EXPECT_EQ(report.issues[0].name, "scene.grid.lights");
    EXPECT_EQ(report.issues[1].name, "scene.grid.lights[]");
    EXPECT_EQ(report.issues[2].name, "scene.grid.lights[][].color");
    EXPECT_EQ(report.issues[3].name, "scene.transform");
    EXPECT_NE(report.issues[4].message.find("order"), std::string::npos);
}
