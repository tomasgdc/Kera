// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/renderer/api.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace
{
#if defined(_CPPUNWIND) || defined(__EXCEPTIONS)
#error "Kera tests must compile with C++ exceptions disabled."
#endif

#if defined(_MSC_VER) && defined(_HAS_EXCEPTIONS) && (_HAS_EXCEPTIONS == 0)
    static_assert(_HAS_EXCEPTIONS == 0, "Kera MSVC builds must compile the STL with exceptions disabled.");
#endif

    static_assert(std::is_standard_layout_v<KeraStringView>);
    static_assert(std::is_standard_layout_v<KeraByteView>);
    static_assert(std::is_standard_layout_v<KeraHandle>);
    static_assert(std::is_standard_layout_v<KeraRendererApiV1>);
    static_assert(sizeof(KeraStringView) == sizeof(const char*) + sizeof(size_t));
    static_assert(KERA_RENDERER_ABI_VERSION == 1u);
    static_assert(offsetof(KeraRendererApiV1, abi_version) == 0u);
    static_assert(offsetof(KeraRendererApiV1, struct_size) == sizeof(uint32_t));
    static_assert(offsetof(KeraRendererApiV1, create_renderer) >= sizeof(uint32_t) * 2u);

    struct PublicVertex
    {
        float position[3];
        float color[3];
    };

    struct MixedVertex
    {
        float uv[2];
        float padding[2];
        float tint[4];
    };

    struct InstanceTransform
    {
        float model[4][4];
    };

    struct UnsupportedVertex
    {
        uint32_t id;
    };
}  // namespace

KERA_STRUCT(PublicVertex,
    KERA_VECTOR_MEMBER(position),
    KERA_VECTOR_MEMBER(color)
);
KERA_STRUCT(MixedVertex,
    KERA_MEMBER(tint),
    KERA_MEMBER(uv)
);
KERA_STRUCT(InstanceTransform,
    KERA_MEMBER_AS(model, "model_matrix")
);
KERA_STRUCT(UnsupportedVertex,
    KERA_MEMBER(id)
);

static_assert(!kera::VertexStruct<int>);
static_assert(!kera::VertexStruct<UnsupportedVertex>);
static_assert(kera::vertexLayout<PublicVertex>().fields[0].format == KERA_VERTEX_FORMAT_FLOAT3);

TEST(KeraRendererPublicApi, GeneratesVertexLayoutFromRegisteredFields)
{
    constexpr auto kLayout = kera::vertexLayout<MixedVertex>(3, KERA_VERTEX_INPUT_RATE_INSTANCE);
    ASSERT_EQ(kLayout.binding_count, 1u);
    EXPECT_EQ(kLayout.bindings[0].stride, sizeof(MixedVertex));
    EXPECT_EQ(kLayout.bindings[0].binding, 3u);
    EXPECT_EQ(kLayout.bindings[0].input_rate, KERA_VERTEX_INPUT_RATE_INSTANCE);
    ASSERT_EQ(kLayout.field_count, 2u);
    EXPECT_EQ(kLayout.fields[0].binding, 3u);
    EXPECT_EQ(kLayout.fields[0].format, KERA_VERTEX_FORMAT_FLOAT4);
    EXPECT_EQ(kLayout.fields[0].offset, offsetof(MixedVertex, tint));
    EXPECT_STREQ(kLayout.fields[0].field_name.data, "tint");
    EXPECT_EQ(kLayout.fields[1].format, KERA_VERTEX_FORMAT_FLOAT2);
    EXPECT_EQ(kLayout.fields[1].offset, offsetof(MixedVertex, uv));
}

TEST(KeraRendererPublicApi, ComposesRegisteredVertexAndInstanceStreams)
{
    constexpr auto kLayout = kera::VertexInputLayoutBuilder{}
                                 .vertex<PublicVertex>("vertex")
                                 .vertex<MixedVertex>()
                                 .instance<InstanceTransform>("instance")
                                 .layout();
    ASSERT_TRUE(kLayout);
    ASSERT_EQ(kLayout.binding_count, 3u);
    EXPECT_EQ(kLayout.bindings[1].input_rate, KERA_VERTEX_INPUT_RATE_VERTEX);
    EXPECT_EQ(kLayout.bindings[2].input_rate, KERA_VERTEX_INPUT_RATE_INSTANCE);
    EXPECT_EQ(kLayout.bindings[2].stride, sizeof(InstanceTransform));
    ASSERT_EQ(kLayout.field_count, 5u);
    EXPECT_STREQ(kLayout.fields[0].parameter_name.data, "vertex");
    EXPECT_STREQ(kLayout.fields[4].parameter_name.data, "instance");
    EXPECT_STREQ(kLayout.fields[4].field_name.data, "model_matrix");
    EXPECT_EQ(kLayout.fields[4].binding, 2u);
    EXPECT_EQ(kLayout.fields[4].format, KERA_VERTEX_FORMAT_FLOAT4X4);
}

TEST(KeraRendererPublicApi, SelectsFieldsWithoutRepacking)
{
    using Error = kera::VertexInputLayout::Error;
    constexpr auto kLayout = kera::vertexLayout<MixedVertex>(3);
    constexpr auto kSubset = kLayout.only("tint");
    ASSERT_TRUE(kSubset);
    EXPECT_EQ(kSubset.field_count, 1u);
    EXPECT_EQ(kSubset.fields[0].offset, offsetof(MixedVertex, tint));
    EXPECT_EQ(kSubset.bindings[0].stride, sizeof(MixedVertex));
    EXPECT_EQ(kLayout.only("uv", "tint").fields[0].binding, 3u);
    EXPECT_EQ(kLayout.only("missing").error, Error::UNKNOWN_FIELD);
    EXPECT_EQ(kLayout.only("uv", "uv").error, Error::DUPLICATE_FIELD);
}

TEST(KeraRendererPublicApi, RejectsOverflowWithoutPublishingPartialLayouts)
{
    using Layout = kera::VertexInputLayout;
    kera::VertexInputLayoutBuilder bindings;
    for (uint32_t i = 0; i < Layout::kMaxBindings; ++i) bindings.vertexBinding<PublicVertex>(i);
    ASSERT_TRUE(bindings.layout());
    EXPECT_EQ(bindings.vertex<PublicVertex>().layout().error, Layout::Error::BINDING_CAPACITY);

    kera::VertexInputLayoutBuilder fields;
    for (size_t i = 0; i < Layout::kMaxFields; ++i) fields.field("position", 0, 0, KERA_VERTEX_FORMAT_FLOAT3);
    ASSERT_TRUE(fields.layout());
    const auto overflow = fields.instance<InstanceTransform>().layout();
    EXPECT_EQ(overflow.error, Layout::Error::FIELD_CAPACITY);
    EXPECT_EQ(overflow.view().field_count, 0u);
}

TEST(KeraRendererPublicApi, RejectsOutOfBoundsCountsInManualVertexLayouts)
{
    using Layout = kera::VertexInputLayout;
    const Layout too_many_bindings{.binding_count = Layout::kMaxBindings + 1};
    const Layout too_many_fields{.field_count = Layout::kMaxFields + 1};

    EXPECT_FALSE(too_many_bindings);
    EXPECT_FALSE(too_many_fields.only("position"));
    const auto binding_report = too_many_bindings.validationReport();
    ASSERT_EQ(binding_report.issue_count, 1u);
    EXPECT_STREQ(binding_report.issues[0].message.data, "Vertex binding capacity exceeded.");
    const auto field_report = too_many_fields.validationReport();
    ASSERT_EQ(field_report.issue_count, 1u);
    EXPECT_STREQ(field_report.issues[0].message.data, "Vertex field capacity exceeded.");
    EXPECT_EQ(too_many_bindings.view().bindings[0].stride, 0u);
    EXPECT_EQ(too_many_fields.view().field_count, 0u);
}

TEST(KeraRendererPublicApi, FailedSelectionNeverReachesAnInputlessPipeline)
{
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.validate_vertex_input_layout =
        +[](const KeraRenderer* renderer, KeraShaderProgramHandle, KeraVertexInputLayout layout)
    {
        EXPECT_EQ(layout.binding_count, 0u);
        ++*reinterpret_cast<int*>(const_cast<KeraRenderer*>(renderer));
        return KeraRendererValidationReport{};
    };
    api.create_graphics_pipeline = +[](KeraRenderer* renderer, const KeraGraphicsPipelineCreateDesc*)
    {
        ++*reinterpret_cast<int*>(renderer);
        return KeraGraphicsPipelineHandle{1, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    const auto failed = kera::vertexLayout<PublicVertex>().only("missing");
    const auto report = renderer.validateVertexInputLayout({}, failed);
    ASSERT_EQ(report.issue_count, 1u);
    EXPECT_STREQ(report.issues[0].message.data, "Unknown vertex field selection.");
    EXPECT_FALSE(renderer.createGraphicsPipeline({.vertex_input = failed}).isValid());
    EXPECT_EQ(calls, 0);
    ASSERT_EQ(failed.view().binding_count, 1u);
    EXPECT_EQ(failed.view().bindings[0].stride, 0u);
    EXPECT_EQ(renderer.validateVertexInputLayout({}, {}).issue_count, 0u);
    const auto mismatch = renderer.createPipeline({.shader_program = {1, 1}, .vertex_input = failed});
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error().code(), kera::ErrorCode::VERTEX_LAYOUT_MISMATCH);
    EXPECT_STREQ(mismatch.error().message(), "Unknown vertex field selection.");
    EXPECT_TRUE(renderer.createGraphicsPipeline({}).isValid());
    EXPECT_EQ(calls, 2);
    auto created = renderer.createPipeline({.shader_program = {1, 1}});
    ASSERT_TRUE(created);
    EXPECT_TRUE(created.value().isValid());
    EXPECT_EQ(calls, 3);
}

static_assert(kera::IndexElement<uint16_t> && kera::IndexElement<uint32_t>);
static_assert(!kera::IndexElement<int32_t> && !kera::IndexElement<uint8_t>);
static_assert(!kera::BufferElement<float*>);

TEST(KeraRendererPublicApi, TypedGeometryBuffersUploadAndCleanUpOnFailure)
{
    struct State
    {
        KeraBufferDesc desc{};
        int allocations = 0;
        int releases = 0;
        bool upload = true;
        KeraIndexFormat format{};
    } state;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_buffer = +[](KeraRenderer* renderer, const KeraBufferDesc* desc)
    {
        auto& mock = *reinterpret_cast<State*>(renderer);
        mock.desc = *desc;
        return KeraBufferHandle{++mock.allocations, 1};
    };
    api.upload_buffer = +[](KeraRenderer* renderer, KeraBufferHandle, const void* data, size_t size, size_t offset)
    {
        auto& mock = *reinterpret_cast<State*>(renderer);
        EXPECT_NE(data, nullptr);
        EXPECT_EQ(size, mock.desc.size);
        EXPECT_EQ(offset, 0u);
        return static_cast<int>(mock.upload);
    };
    api.destroy_buffer = +[](KeraRenderer* renderer, KeraBufferHandle handle)
    {
        auto& mock = *reinterpret_cast<State*>(renderer);
        EXPECT_EQ(handle.index, mock.allocations);
        ++mock.releases;
        return 1;
    };
    api.bind_index_buffer = +[](KeraRenderer* renderer, KeraFrameHandle, KeraBufferHandle, KeraIndexFormat format,
                                size_t) { reinterpret_cast<State*>(renderer)->format = format; };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&state), &api);
    const PublicVertex vertices[3]{};
    EXPECT_FALSE(renderer.createVertexBuffer(vertices, 0).isValid());
    EXPECT_FALSE(renderer.createVertexBuffer(vertices, SIZE_MAX).isValid());
    EXPECT_FALSE(renderer.createIndexBuffer<uint16_t>(nullptr, 3).isValid());
    EXPECT_EQ(state.allocations, 0);

    const auto vertex = renderer.createVertexBuffer(vertices, kera::stringView("Triangle vertices"));
    EXPECT_STREQ(state.desc.debug_name.data, "Triangle vertices");
    EXPECT_EQ(vertex.count, 3u);
    EXPECT_EQ(state.desc.size, sizeof(vertices));
    EXPECT_EQ(state.desc.usage, KERA_BUFFER_USAGE_VERTEX);
    EXPECT_EQ(state.desc.memory_access, KERA_MEMORY_ACCESS_CPU_WRITE);
    EXPECT_TRUE(renderer.destroyBuffer(vertex));
    const auto small = renderer.createIndexBuffer(std::array<uint16_t, 3>{0, 1, 2}, kera::stringView("Indices"));
    EXPECT_STREQ(state.desc.debug_name.data, "Indices");
    renderer.bindIndexBuffer({}, small);
    EXPECT_EQ(state.format, static_cast<KeraIndexFormat>(kera::EIndexFormat::U_INT16));
    EXPECT_EQ(state.desc.usage, KERA_BUFFER_USAGE_INDEX);
    EXPECT_TRUE(renderer.destroyBuffer(small));

    const uint32_t data[] = {0, 1, 2};
    const auto large = renderer.createIndexBuffer(data);
    renderer.bindIndexBuffer({}, large);
    EXPECT_EQ(state.format, static_cast<KeraIndexFormat>(kera::EIndexFormat::U_INT32));
    EXPECT_TRUE(renderer.destroyBuffer(large));

    state.upload = false;
    EXPECT_FALSE(renderer.createVertexBuffer(vertices).isValid());
    EXPECT_EQ(state.releases, 4);
}

TEST(KeraRendererPublicApi, TypedUniformBuffersUseElementSizeAndSlotCount)
{
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_uniform_ring_buffer = +[](KeraRenderer*, size_t size, uint32_t slots)
    {
        EXPECT_EQ(size, sizeof(PublicVertex));
        EXPECT_EQ(slots, 4u);
        return KeraBufferHandle{1, 1};
    };
    api.upload_uniform_ring_buffer = +[](KeraRenderer*, KeraBufferHandle, KeraFrameHandle, const void*, size_t size)
    {
        EXPECT_EQ(size, sizeof(PublicVertex));
        return 1;
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&api), &api);
    EXPECT_FALSE(renderer.createUniformBuffer<PublicVertex>(0).isValid());
    const auto buffer = renderer.createUniformBuffer<PublicVertex>(4);
    EXPECT_EQ(buffer.count, 4u);
    EXPECT_TRUE(renderer.uploadUniformBuffer(buffer, {}, PublicVertex{}));
}

TEST(KeraRendererPublicApi, TypedUniformValidationPrecedesDescriptorWrites)
{
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.validate_uniform_layout =
        +[](const KeraRenderer*, KeraShaderProgramHandle, KeraStringView, KeraUniformLayout layout)
    {
        EXPECT_EQ(layout.size, sizeof(PublicVertex));
        EXPECT_EQ(layout.member_count, 1u);
        EXPECT_EQ(layout.members->scalar, KERA_UNIFORM_TREE);
        const auto& tree = *reinterpret_cast<const KeraUniformTree*>(layout.members);
        EXPECT_EQ(tree.count, 2u);
        EXPECT_STREQ(tree.fields[1].name.data, "color");
        EXPECT_EQ(tree.fields[1].offset, offsetof(PublicVertex, color));
        EXPECT_EQ(tree.fields[1].type.columns, 3u);
        return KeraRendererValidationReport{};
    };
    api.validate_descriptor_uniform_layout =
        +[](const KeraRenderer*, KeraDescriptorSetHandle, KeraStringView, KeraUniformLayout layout)
    {
        static constexpr KeraRendererValidationIssue kIssue{{"mismatch", 8}, {}, 0, 0};
        return layout.member_count ? KeraRendererValidationReport{&kIssue, 1} : KeraRendererValidationReport{};
    };
    api.update_descriptor_buffer =
        +[](KeraRenderer* renderer, KeraDescriptorSetHandle, KeraStringView, KeraBufferHandle, size_t, size_t)
    {
        ++*reinterpret_cast<int*>(renderer);
        return 1;
    };
    int writes = 0;
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&writes), &api);
    EXPECT_EQ(renderer.validateUniformLayout<PublicVertex>({}, "params").issue_count, 0u);
    auto writer = renderer.updateDescriptors({});
    writer.uniform("params", kera::UniformBuffer<PublicVertex>{});
    EXPECT_FALSE(writer);
    EXPECT_EQ(writer.validationReport().issue_count, 1u);
    EXPECT_EQ(writes, 0);
    EXPECT_TRUE(renderer.updateDescriptors({}).uniform("params", kera::UniformBuffer<float>{}));
    EXPECT_EQ(writes, 1);
    api.struct_size = KERA_RENDERER_API_V1_SIZE_THROUGH(destroy_gpu_timings);
    EXPECT_EQ(renderer.validateUniformLayout<PublicVertex>({}, "params").issue_count, 1u);
    EXPECT_TRUE(renderer.updateDescriptors({}).uniform<PublicVertex>("params", KeraBufferHandle{}));
    EXPECT_EQ(writes, 2);
}

TEST(KeraRendererPublicApi, BufferDescriptorsAndFunctionTableAreAbiStable)
{
    const KeraStringView debug_name{
        "Public Buffer",
        sizeof("Public Buffer") - 1,
    };

    const KeraBufferDesc buffer_desc{
        256,
        KERA_BUFFER_USAGE_UNIFORM,
        KERA_MEMORY_ACCESS_CPU_WRITE,
        debug_name,
    };
    EXPECT_EQ(buffer_desc.size, 256u);
    EXPECT_EQ(buffer_desc.debug_name.data, debug_name.data);
    EXPECT_EQ(buffer_desc.debug_name.size, debug_name.size);

    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(KeraRendererApiV1);
    EXPECT_EQ(api.abi_version, 1u);
    EXPECT_EQ(api.struct_size, sizeof(KeraRendererApiV1));
    ASSERT_NE(keraGetRendererApiV1(), nullptr);
    EXPECT_EQ(keraGetRendererApiV1()->abi_version, KERA_RENDERER_ABI_VERSION);
    EXPECT_NE(keraGetRendererApiV1()->validate_vertex_input_layout, nullptr);
}

TEST(KeraRendererPublicApi, VertexInputLayoutBuilderOnlyPackagesFields)
{
    const kera::VertexInputLayout layout =
        kera::VertexInputLayoutBuilder{}
            .vertexBinding<PublicVertex>(0)
            .field(KERA_VERTEX_FIELD(PublicVertex, position, 0, KERA_VERTEX_FORMAT_FLOAT3))
            .field(KERA_VERTEX_FIELD(PublicVertex, color, 0, KERA_VERTEX_FORMAT_FLOAT3))
            .layout();

    ASSERT_EQ(layout.binding_count, 1u);
    EXPECT_EQ(layout.bindings[0].binding, 0u);
    EXPECT_EQ(layout.bindings[0].stride, sizeof(PublicVertex));
    ASSERT_EQ(layout.field_count, 2u);
    EXPECT_EQ(layout.fields[0].field_name.size, sizeof("position") - 1u);
    EXPECT_EQ(layout.fields[0].binding, 0u);
    EXPECT_EQ(layout.fields[1].offset, offsetof(PublicVertex, color));
}

TEST(KeraRendererPublicApi, AttachmentsAreCoreTableMembers)
{
    const KeraRendererApiV1* api = keraGetRendererApiV1();

    ASSERT_NE(api, nullptr);
    EXPECT_EQ(api->abi_version, KERA_RENDERER_ABI_VERSION);
    EXPECT_EQ(api->struct_size, sizeof(KeraRendererApiV1));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, get_attachment_capabilities));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, validate_attachment_texture_desc));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, validate_attachment_rendering_desc));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, validate_attachment_graphics_pipeline_desc));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, create_attachment_texture));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, create_attachment_graphics_pipeline));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, begin_attachment_rendering));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, end_attachment_rendering));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, resolve_attachment_texture));
    EXPECT_LE(KERA_RENDERER_API_V1_SIZE_THROUGH(resolve_attachment_texture), api->struct_size);

    KeraRendererApiV1 truncated = *api;
    truncated.struct_size = KERA_RENDERER_API_V1_SIZE_THROUGH(end_attachment_rendering);
    EXPECT_FALSE(KERA_RENDERER_API_HAS_MEMBER(&truncated, resolve_attachment_texture));
    truncated.struct_size = api->struct_size;
    truncated.resolve_attachment_texture = nullptr;
    EXPECT_FALSE(KERA_RENDERER_API_HAS_MEMBER(&truncated, resolve_attachment_texture));
}

TEST(KeraRendererPublicApi, GltfSceneLoaderAppendsToTheCoreTable)
{
    const KeraRendererApiV1* api = keraGetRendererApiV1();
    ASSERT_NE(api, nullptr);
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, load_gltf_scene));
    EXPECT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, destroy_gltf_scene));

    KeraRendererApiV1 truncated = *api;
    truncated.struct_size = KERA_RENDERER_API_V1_SIZE_THROUGH(resolve_attachment_texture);
    EXPECT_FALSE(KERA_RENDERER_API_HAS_MEMBER(&truncated, load_gltf_scene));
}

TEST(KeraRendererPublicApi, AttachmentRendererHelpersRejectUnavailableCoreTable)
{
    kera::Renderer renderer;
    KeraAttachmentError error{};
    const KeraAttachmentTextureDesc texture_desc{
        .struct_size = sizeof(KeraAttachmentTextureDesc),
    };
    const KeraAttachmentRenderingDesc rendering_desc{
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
    };
    const KeraAttachmentGraphicsPipelineDesc pipeline_desc{
        .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
    };

    EXPECT_FALSE(renderer.supportsAttachmentRendering());
    EXPECT_FALSE(renderer.supportsAttachmentResolve());
    EXPECT_EQ(renderer.getAttachmentCapabilities().max_color_attachments, 0u);
    EXPECT_FALSE(renderer.validateAttachmentTextureDesc(texture_desc, &error));
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_UNSUPPORTED);
    EXPECT_EQ(std::string_view(error.message.data, error.message.size), "Core attachment rendering is unavailable.");
    EXPECT_FALSE(renderer.validateAttachmentRenderingDesc(rendering_desc, &error));
    EXPECT_FALSE(renderer.validateAttachmentGraphicsPipelineDesc(pipeline_desc, &error));
    EXPECT_FALSE(renderer.createAttachmentTexture(texture_desc, &error).isValid());
    EXPECT_FALSE(renderer.createAttachmentGraphicsPipeline(pipeline_desc, &error).isValid());
    EXPECT_FALSE(renderer.beginAttachmentRendering({}, rendering_desc, &error));
    EXPECT_FALSE(renderer.endAttachmentRendering({}, &error));
    EXPECT_FALSE(renderer.resolveAttachmentTexture({}, {}, {}, &error));
}

TEST(KeraRendererPublicApi, AttachmentRendererHelpersRespectTruncatedCoreTable)
{
    const KeraRendererApiV1* api = keraGetRendererApiV1();
    ASSERT_NE(api, nullptr);

    KeraRendererApiV1 truncated = *api;
    truncated.destroy = +[](KeraRenderer*) {};
    truncated.struct_size = KERA_RENDERER_API_V1_SIZE_THROUGH(destroy_ibl_environment);
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(static_cast<uintptr_t>(1u)), &truncated);
    const auto checked = renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .color_formats = {kera::ETextureFormat::RGBA8},
    });
    ASSERT_FALSE(checked);
    EXPECT_EQ(checked.error().code(), kera::ErrorCode::UNSUPPORTED);
    KeraAttachmentError error{};
    const KeraAttachmentTextureDesc texture_desc{
        .struct_size = sizeof(KeraAttachmentTextureDesc),
    };
    const KeraAttachmentRenderingDesc rendering_desc{
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
    };
    const KeraAttachmentGraphicsPipelineDesc pipeline_desc{
        .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
    };

    EXPECT_FALSE(renderer.supportsAttachmentRendering());
    EXPECT_FALSE(renderer.supportsAttachmentResolve());
    EXPECT_EQ(renderer.getAttachmentCapabilities().max_color_attachments, 0u);
    EXPECT_FALSE(renderer.validateAttachmentTextureDesc(texture_desc, &error));
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_UNSUPPORTED);
    EXPECT_FALSE(renderer.validateAttachmentRenderingDesc(rendering_desc, &error));
    EXPECT_FALSE(renderer.validateAttachmentGraphicsPipelineDesc(pipeline_desc, &error));
    EXPECT_FALSE(renderer.createAttachmentTexture(texture_desc, &error).isValid());
    EXPECT_FALSE(renderer.createAttachmentGraphicsPipeline(pipeline_desc, &error).isValid());
    EXPECT_FALSE(renderer.beginAttachmentRendering({}, rendering_desc, &error));
    EXPECT_FALSE(renderer.endAttachmentRendering({}, &error));
    EXPECT_FALSE(renderer.resolveAttachmentTexture({}, {}, {}, &error));
}

TEST(KeraRendererPublicApi, CheckedAttachmentPipelineForwardsOwnedFormatsAndState)
{
    using Format = kera::ETextureFormat;
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_attachment_graphics_pipeline =
        +[](KeraRenderer* renderer, const KeraAttachmentGraphicsPipelineDesc* desc, KeraAttachmentError*)
    {
        ++*reinterpret_cast<int*>(renderer);
        EXPECT_EQ(desc->struct_size, sizeof(*desc));
        EXPECT_EQ(desc->shader_program.index, 7);
        EXPECT_EQ(desc->color_format_count, 4u);
        if (desc->color_format_count == 4 && desc->color_formats)
        {
            EXPECT_EQ(desc->color_formats[0], KERA_TEXTURE_FORMAT_RGBA8_SRGB);
            EXPECT_EQ(desc->color_formats[1], KERA_TEXTURE_FORMAT_B10G11R11_UFLOAT);
            EXPECT_EQ(desc->color_formats[2], KERA_TEXTURE_FORMAT_RGBA8);
            EXPECT_EQ(desc->color_formats[3], KERA_TEXTURE_FORMAT_RGBA8_SRGB);
        }
        else
        {
            ADD_FAILURE() << "Missing color formats";
        }
        EXPECT_EQ(desc->has_depth_attachment, 0);
        EXPECT_EQ(desc->sample_count, KERA_ATTACHMENT_SAMPLE_COUNT_1);
        EXPECT_EQ(desc->topology, KERA_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        EXPECT_EQ(desc->cull_mode, KERA_CULL_MODE_BACK);
        EXPECT_EQ(desc->front_face, KERA_FRONT_FACE_CLOCKWISE);
        EXPECT_EQ(desc->blend_mode, KERA_BLEND_MODE_OPAQUE);
        EXPECT_EQ(desc->depth_test, 0);
        EXPECT_EQ(desc->depth_write, 0);
        return KeraGraphicsPipelineHandle{9, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    kera::AttachmentPipelineCreateDesc desc{
        .shader_program = {7, 1},
        .color_formats = {Format::RGB_A8_SRGB, Format::B10_G11_R11_UFLOAT, Format::RGBA8, Format::RGB_A8_SRGB},
    };
    const auto copy = desc;
    desc.color_formats = {Format::RGBA8};
    const auto pipeline = renderer.createAttachmentPipeline(copy);
    ASSERT_TRUE(pipeline);
    EXPECT_EQ(pipeline.value().index, 9);
    EXPECT_EQ(calls, 1);
}

TEST(KeraRendererPublicApi, CheckedAttachmentPipelinePreservesDepthOnlyVertexSubset)
{
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_attachment_graphics_pipeline =
        +[](KeraRenderer* renderer, const KeraAttachmentGraphicsPipelineDesc* desc, KeraAttachmentError*)
    {
        ++*reinterpret_cast<int*>(renderer);
        EXPECT_EQ(desc->color_format_count, 0u);
        EXPECT_EQ(desc->color_formats, nullptr);
        EXPECT_EQ(desc->has_depth_attachment, 1);
        EXPECT_EQ(desc->depth_format, KERA_TEXTURE_FORMAT_DEPTH32);
        EXPECT_EQ(desc->sample_count, KERA_ATTACHMENT_SAMPLE_COUNT_4);
        EXPECT_EQ(desc->cull_mode, KERA_CULL_MODE_NONE);
        EXPECT_EQ(desc->front_face, KERA_FRONT_FACE_COUNTER_CLOCKWISE);
        EXPECT_EQ(desc->depth_test, 1);
        EXPECT_EQ(desc->depth_write, 1);
        EXPECT_STREQ(desc->debug_name.data, "shadow");
        EXPECT_EQ(desc->vertex_input.field_count, 1u);
        EXPECT_EQ(desc->vertex_input.binding_count, 1u);
        if (desc->vertex_input.field_count && desc->vertex_input.binding_count)
        {
            EXPECT_STREQ(desc->vertex_input.fields[0].field_name.data, "position");
            EXPECT_EQ(desc->vertex_input.bindings[0].stride, sizeof(PublicVertex));
        }
        return KeraGraphicsPipelineHandle{1, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    EXPECT_TRUE(renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .vertex_input = kera::vertexLayout<PublicVertex>().only("position"),
        .depth_format = kera::ETextureFormat::DEPTH32,
        .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_4,
        .cull_mode = kera::ECullModeKind::NONE,
        .front_face = kera::EFrontFaceKind::COUNTER_CLOCKWISE,
        .depth_test = true,
        .depth_write = true,
        .debug_name = kera::stringView("shadow"),
    }));
    EXPECT_EQ(calls, 1);
}

TEST(KeraRendererPublicApi, CheckedAttachmentPipelineRejectsInvalidInputsBeforeDispatch)
{
    using Format = kera::ETextureFormat;
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_attachment_graphics_pipeline =
        +[](KeraRenderer* renderer, const KeraAttachmentGraphicsPipelineDesc*, KeraAttachmentError*)
    {
        ++*reinterpret_cast<int*>(renderer);
        return KeraGraphicsPipelineHandle{1, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    const auto invalid = renderer.createAttachmentPipeline({.color_formats = {Format::RGBA8}});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code(), kera::ErrorCode::INVALID_HANDLE);
    const auto mismatch = renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .vertex_input = kera::vertexLayout<PublicVertex>().only("missing"),
        .depth_format = Format::DEPTH32,
    });
    ASSERT_FALSE(mismatch);
    EXPECT_EQ(mismatch.error().code(), kera::ErrorCode::VERTEX_LAYOUT_MISMATCH);
    EXPECT_STREQ(mismatch.error().message(), "Unknown vertex field selection.");
    const auto overflow = renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .color_formats = {Format::RGBA8, Format::RGBA8, Format::RGBA8, Format::RGBA8, Format::RGBA8},
    });
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().code(), kera::ErrorCode::VALIDATION_FAILED);
    for (bool test : {false, true})
    {
        const auto missing_depth = renderer.createAttachmentPipeline({
            .shader_program = {1, 1},
            .color_formats = {Format::RGBA8},
            .depth_test = test,
            .depth_write = !test,
        });
        ASSERT_FALSE(missing_depth);
        EXPECT_EQ(missing_depth.error().code(), kera::ErrorCode::VALIDATION_FAILED);
    }
    EXPECT_EQ(calls, 0);
}

TEST(KeraRendererPublicApi, CheckedAttachmentPipelineMapsAndCopiesBorrowedErrors)
{
    char message[] = "busy!";
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_attachment_graphics_pipeline =
        +[](KeraRenderer* renderer, const KeraAttachmentGraphicsPipelineDesc*, KeraAttachmentError* error)
    {
        *error = {KERA_ATTACHMENT_ERROR_RESOURCE_IN_USE, {reinterpret_cast<char*>(renderer), 4}};
        return KeraGraphicsPipelineHandle{};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(message), &api);
    const auto result = renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .color_formats = {kera::ETextureFormat::RGBA8},
    });
    ASSERT_FALSE(result);
    message[0] = 'X';
    EXPECT_EQ(result.error().code(), kera::ErrorCode::RESOURCE_IN_USE);
    EXPECT_STREQ(result.error().message(), "busy");
}

TEST(KeraRendererPublicApi, CheckedAttachmentPipelineRejectsIncompatibleAbiBeforeDispatch)
{
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION + 1;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) { ADD_FAILURE(); };
    api.create_attachment_graphics_pipeline =
        +[](KeraRenderer* renderer, const KeraAttachmentGraphicsPipelineDesc*, KeraAttachmentError*)
    {
        ++*reinterpret_cast<int*>(renderer);
        return KeraGraphicsPipelineHandle{1, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    const auto result = renderer.createAttachmentPipeline({
        .shader_program = {1, 1},
        .color_formats = {kera::ETextureFormat::RGBA8},
    });
    ASSERT_FALSE(result);
    EXPECT_FALSE(renderer.isValid());
    EXPECT_EQ(renderer.native(), nullptr);
    EXPECT_EQ(calls, 0);
}

TEST(KeraRendererPublicApi, UnknownLayoutErrorProducesDiagnostic)
{
    kera::VertexInputLayout layout{};
    layout.error = static_cast<kera::VertexInputLayout::Error>(255);
    EXPECT_EQ(layout.validationReport().issue_count, 1u);
}

TEST(KeraRendererPublicApi, CoreAttachmentsValidatePublicDescriptors)
{
    const KeraRendererApiV1* api = keraGetRendererApiV1();
    ASSERT_NE(api, nullptr);

    KeraAttachmentError error{};
    KeraAttachmentTextureDesc texture_desc{
        .struct_size = sizeof(KeraAttachmentTextureDesc),
        .width = 64,
        .height = 64,
        .format = KERA_TEXTURE_FORMAT_RGBA8,
        .usage_flags = KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT | KERA_ATTACHMENT_TEXTURE_USAGE_TRANSFER_SRC,
        .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1,
    };
    EXPECT_EQ(api->validate_attachment_texture_desc(&texture_desc, &error), 1);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_NONE);

    texture_desc.width = 0;
    EXPECT_EQ(api->validate_attachment_texture_desc(&texture_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);
    EXPECT_EQ(std::string_view(error.message.data, error.message.size),
              "Attachment texture dimensions must be non-zero.");

    texture_desc.width = 64;
    texture_desc.usage_flags |= 1u << 31u;
    EXPECT_EQ(api->validate_attachment_texture_desc(&texture_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);

    texture_desc.usage_flags = KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT;
    texture_desc.sample_count = static_cast<KeraAttachmentSampleCount>(3);
    EXPECT_EQ(api->validate_attachment_texture_desc(&texture_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);

    texture_desc.sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_4;
    EXPECT_EQ(api->validate_attachment_texture_desc(&texture_desc, &error), 1);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_NONE);

    KeraColorAttachmentDesc color_attachment{};
    color_attachment.load_op = static_cast<KeraAttachmentLoadOp>(-1);
    KeraAttachmentRenderingDesc rendering_desc{
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
        .color_attachments = &color_attachment,
        .color_attachment_count = 1,
    };
    EXPECT_EQ(api->validate_attachment_rendering_desc(&rendering_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);

    KeraDepthAttachmentDesc depth_attachment{
        .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
        .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
        .clear_depth = 1.0f,
    };
    rendering_desc.color_attachments = nullptr;
    rendering_desc.color_attachment_count = 0;
    rendering_desc.depth_attachment = &depth_attachment;
    EXPECT_EQ(api->validate_attachment_rendering_desc(&rendering_desc, &error), 1);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_NONE);

    const KeraTextureFormat invalid_color_format = KERA_TEXTURE_FORMAT_DEPTH32;
    KeraAttachmentGraphicsPipelineDesc pipeline_desc{
        .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
        .color_formats = &invalid_color_format,
        .color_format_count = 1,
        .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1,
    };
    EXPECT_EQ(api->validate_attachment_graphics_pipeline_desc(&pipeline_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);

    const KeraAttachmentGraphicsPipelineDesc depth_only_pipeline_desc{
        .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
        .color_formats = nullptr,
        .color_format_count = 0,
        .depth_format = KERA_TEXTURE_FORMAT_DEPTH32,
        .has_depth_attachment = 1,
        .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1,
    };
    EXPECT_EQ(api->validate_attachment_graphics_pipeline_desc(&depth_only_pipeline_desc, &error), 1);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_NONE);

    const KeraTextureFormat valid_color_format = KERA_TEXTURE_FORMAT_RGBA8;
    pipeline_desc.color_formats = &valid_color_format;
    pipeline_desc.sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_4;
    EXPECT_EQ(api->validate_attachment_graphics_pipeline_desc(&pipeline_desc, &error), 1);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_NONE);

    pipeline_desc.cull_mode = static_cast<KeraCullModeKind>(-1);
    EXPECT_EQ(api->validate_attachment_graphics_pipeline_desc(&pipeline_desc, &error), 0);
    EXPECT_EQ(error.code, KERA_ATTACHMENT_ERROR_VALIDATION_FAILED);
}

TEST(KeraRendererPublicApi, FrameUniformUsesAlignedSlotAndCachesOnlyLayoutChecks)
{
    struct State
    {
        int checks = 0;
        int writes = 0;
        size_t offset = 0;
    } state;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.get_uniform_ring_buffer_info =
        +[](KeraRenderer*, KeraBufferHandle) { return KeraUniformRingBufferInfo{sizeof(float), 256, 3}; };
    api.get_uniform_ring_buffer_slot =
        +[](KeraRenderer*, KeraBufferHandle, KeraFrameHandle frame) { return static_cast<uint32_t>(frame.index); };
    api.get_uniform_ring_buffer_slot_offset =
        +[](KeraRenderer*, KeraBufferHandle, uint32_t slot) -> size_t { return slot * 256; };
    api.validate_descriptor_uniform_layout =
        +[](const KeraRenderer* renderer, KeraDescriptorSetHandle, KeraStringView, KeraUniformLayout)
    {
        ++const_cast<State*>(reinterpret_cast<const State*>(renderer))->checks;
        return KeraRendererValidationReport{};
    };
    api.update_descriptor_buffer = +[](KeraRenderer* renderer, KeraDescriptorSetHandle, KeraStringView,
                                       KeraBufferHandle, size_t offset, size_t range)
    {
        auto& data = *reinterpret_cast<State*>(renderer);
        ++data.writes;
        data.offset = offset;
        EXPECT_EQ(range, sizeof(float));
        return 1;
    };
    api.update_descriptor_texture =
        +[](KeraRenderer*, KeraDescriptorSetHandle, KeraStringView, KeraTextureHandle) { return 0; };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&state), &api);
    const kera::UniformBuffer<float> camera{{1, 1}, 3};
    const KeraDescriptorSetHandle set{3, 1};
    EXPECT_TRUE(renderer.updateDescriptors(set, {2, 1}).uniform("camera", camera));
    EXPECT_EQ(state.offset, 512u);
    EXPECT_TRUE(renderer.updateDescriptors(set, {1, 1}).uniform("camera", camera));
    EXPECT_EQ(state.offset, 256u);
    EXPECT_EQ(state.checks, 1);
    EXPECT_TRUE(renderer.updateDescriptors(set, {1, 1}).uniform("camera", camera, 0));
    EXPECT_EQ(state.offset, 0u);
    EXPECT_TRUE(renderer.updateDescriptors({3, 2}).uniform("camera", camera));
    EXPECT_TRUE(renderer.updateDescriptors({3, 2}).uniform("other", camera));
    EXPECT_EQ(state.checks, 3);
    auto invalid = renderer.updateDescriptors(set, {3, 1});
    invalid.uniform("camera", camera);
    ASSERT_EQ(invalid.validationReport().issue_count, 1u);
    EXPECT_STREQ(invalid.validationReport().issues[0].name.data, "camera");
    auto writer = renderer.updateDescriptors(set);
    writer.sampledImage("albedo", {}).uniform("camera", camera).sampler("filter", {});
    ASSERT_EQ(writer.validationReport().issue_count, 1u);
    EXPECT_STREQ(writer.validationReport().issues[0].name.data, "albedo");
    EXPECT_EQ(state.writes, 5);
    EXPECT_TRUE(renderer.updateDescriptors(set).uniformSlot("camera", camera, 2));
    EXPECT_EQ(state.offset, 512u);
    EXPECT_FALSE(renderer.updateDescriptors(set).uniformSlot<float>("camera", camera.handle, 3));
    EXPECT_EQ(state.writes, 6);
}

TEST(KeraRendererPublicApi, LoadsDefaultAndNamedShaderPasses)
{
    int calls = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_graphics_shader_program = +[](KeraRenderer* renderer, const KeraGraphicsShaderProgramDesc* desc)
    {
        const int pass = (*reinterpret_cast<int*>(renderer))++;
        EXPECT_EQ(desc->source, KERA_SHADER_SOURCE_SLANG_FILE);
        EXPECT_EQ(std::string(desc->path.data, desc->path.size), "triangle.slang");
        EXPECT_EQ(std::string(desc->vertex_entry_point.data, desc->vertex_entry_point.size),
                  pass == 1 ? "sceneVertex" : "vertexMain");
        EXPECT_EQ(std::string(desc->fragment_entry_point.data, desc->fragment_entry_point.size),
                  pass == 1 ? "sceneFragment" : "fragmentMain");
        if (pass == 1)
        {
            EXPECT_EQ(std::string(desc->debug_name.data, desc->debug_name.size), "Scene");
        }
        else
        {
            EXPECT_EQ(desc->debug_name.size, 0u);
        }
        return KeraShaderProgramHandle{1, 1};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&calls), &api);
    EXPECT_FALSE(renderer.addShaderSearchDirectory("shaders"));
    api.struct_size = sizeof(api);
    api.add_shader_search_directory = +[](KeraRenderer*, KeraStringView directory)
    {
        EXPECT_EQ(std::string(directory.data, directory.size), "shaders");
        return 1;
    };
    EXPECT_TRUE(renderer.addShaderSearchDirectory("shaders"));
    EXPECT_TRUE(renderer.loadShader("triangle.slang"));
    const auto source = renderer.shaderFile("triangle.slang");
    EXPECT_TRUE(source.graphics("sceneVertex", "sceneFragment", "Scene").isValid());
    EXPECT_TRUE(source.graphics().isValid());
    EXPECT_EQ(calls, 3);
}

TEST(KeraRendererPublicApi, ResultOperatorsAccessTheStoredValue)
{
    struct Payload
    {
        int count;
    };
    auto result = kera::Result<Payload>::success({1});
    ASSERT_TRUE(result);
    result->count = 2;
    EXPECT_EQ(&*result, &result.value());
    const auto& view = result;
    static_assert(std::is_same_v<decltype(*view), const Payload&>);
    static_assert(std::is_same_v<decltype(view.operator->()), const Payload*>);
    static_assert(std::is_same_v<decltype(*std::move(view)), const Payload&&>);
    EXPECT_EQ(view->count, 2);
}

TEST(KeraRendererPublicApi, ResultsSupportMoveOnlyOwnersAndVoid)
{
    auto result = kera::Result<kera::Renderer>::success(kera::Renderer{});
    ASSERT_TRUE(result);
    auto moved = std::move(result);
    auto renderer = *std::move(moved);
    auto shader = renderer.loadShader("missing.slang");
    ASSERT_FALSE(shader);
    EXPECT_EQ(shader.error().code(), kera::ErrorCode::INVALID_STATE);
    auto status = kera::Result<void>::failure(shader.error());
    EXPECT_FALSE(status);
    EXPECT_STREQ(status.error().message(), shader.error().message());
    EXPECT_TRUE(kera::Result<void>::success());
    EXPECT_TRUE(!status);
    EXPECT_TRUE(!shader);
}

TEST(KeraRendererPublicApi, LegacyCreationDoesNotGuessBackendFailureCauses)
{
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_graphics_shader_program =
        +[](KeraRenderer*, const KeraGraphicsShaderProgramDesc*) { return KeraShaderProgramHandle{}; };
    api.validate_vertex_input_layout = +[](const KeraRenderer*, KeraShaderProgramHandle, KeraVertexInputLayout)
    { return KeraRendererValidationReport{}; };
    api.create_graphics_pipeline =
        +[](KeraRenderer*, const KeraGraphicsPipelineCreateDesc*) { return KeraGraphicsPipelineHandle{}; };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&api), &api);
    EXPECT_EQ(renderer.loadShader(nullptr).error().code(), kera::ErrorCode::INVALID_ARGUMENT);
    auto shader = renderer.loadShader("bad.slang");
    ASSERT_FALSE(shader);
    EXPECT_EQ(shader.error().code(), kera::ErrorCode::BACKEND_FAILURE);
    EXPECT_NE(std::string(shader.error().message()).find("bad.slang"), std::string::npos);
    EXPECT_EQ(renderer.createPipeline({}).error().code(), kera::ErrorCode::INVALID_HANDLE);
    auto pipeline = renderer.createPipeline({.shader_program = {1, 1}});
    ASSERT_FALSE(pipeline);
    EXPECT_EQ(pipeline.error().code(), kera::ErrorCode::BACKEND_FAILURE);
}

TEST(KeraRendererPublicApi, CheckedCreationPreservesBackendErrorsWithoutPrevalidation)
{
    kera::Renderer empty;
    EXPECT_EQ(empty.validateVertexInputLayout({}, {}).issue_count, 1u);
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer*) {};
    api.create_graphics_shader_program_checked =
        +[](KeraRenderer*, const KeraGraphicsShaderProgramDesc*, KeraError* error)
    {
        *error = {KERA_ERROR_SHADER_COMPILATION_FAILED, "Missing entry point"};
        return KeraShaderProgramHandle{};
    };
    api.create_graphics_pipeline_checked = +[](KeraRenderer*, const KeraGraphicsPipelineCreateDesc*, KeraError* error)
    {
        *error = {KERA_ERROR_REFLECTION_MISSING, "Missing reflection"};
        return KeraGraphicsPipelineHandle{};
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&api), &api);
    const auto shader = renderer.loadShader("bad.slang");
    const auto pipeline = renderer.createPipeline({.shader_program = {1, 1}});
    ASSERT_FALSE(shader);
    ASSERT_FALSE(pipeline);
    EXPECT_EQ(shader.error().code(), kera::ErrorCode::SHADER_COMPILATION_FAILED);
    EXPECT_STREQ(shader.error().message(), "Missing entry point");
    EXPECT_EQ(pipeline.error().code(), kera::ErrorCode::REFLECTION_MISSING);
    EXPECT_STREQ(pipeline.error().message(), "Missing reflection");
}

TEST(KeraRendererPublicApi, CheckedAbiRejectsMissingInputs)
{
    const auto* api = keraGetRendererApiV1();
    ASSERT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, create_graphics_shader_program_checked));
    ASSERT_TRUE(KERA_RENDERER_API_HAS_MEMBER(api, create_graphics_pipeline_checked));
    KeraError error{};
    EXPECT_FALSE(api->create_graphics_shader_program_checked(nullptr, nullptr, &error).isValid());
    EXPECT_EQ(error.code, KERA_ERROR_INVALID_ARGUMENT);
    EXPECT_NE(error.message[0], '\0');
    EXPECT_FALSE(api->create_graphics_pipeline_checked(nullptr, nullptr, &error).isValid());
    EXPECT_EQ(error.code, KERA_ERROR_INVALID_ARGUMENT);
}

TEST(KeraRendererPublicApi, MovingSuccessfulResultDestroysOwnerExactlyOnce)
{
    int destroyed = 0;
    KeraRendererApiV1 api{};
    api.abi_version = KERA_RENDERER_ABI_VERSION;
    api.struct_size = sizeof(api);
    api.destroy = +[](KeraRenderer* renderer) { ++*reinterpret_cast<int*>(renderer); };
    {
        auto result =
            kera::Result<kera::Renderer>::success(kera::Renderer(reinterpret_cast<KeraRenderer*>(&destroyed), &api));
        auto moved = std::move(result);
        ASSERT_TRUE(moved);
        EXPECT_TRUE(moved->isValid());
        EXPECT_EQ(destroyed, 0);
    }
    EXPECT_EQ(destroyed, 1);
}

namespace
{
    struct RecordingTrace
    {
        std::string calls;
        KeraFrameHandle handle{7, 1};
        int submit_result = 1;

        static RecordingTrace& get(KeraRenderer* renderer)
        {
            return *reinterpret_cast<RecordingTrace*>(renderer);
        }

        static KeraRendererApiV1 makeApi()
        {
            KeraRendererApiV1 api{};
            api.abi_version = KERA_RENDERER_ABI_VERSION;
            api.struct_size = sizeof(api);
            api.destroy = [](KeraRenderer*) {};
            api.begin_frame = [](KeraRenderer* r)
            {
                get(r).calls += 'F';
                return get(r).handle;
            };
            api.begin_render_pass = [](KeraRenderer* r, KeraFrameHandle frame, const KeraRenderPassDesc* desc)
            {
                EXPECT_EQ(frame, get(r).handle);
                EXPECT_EQ(desc->clear_depth, 1.0f);
                get(r).calls += 'B';
            };
            api.begin_render_pass_target =
                [](KeraRenderer* r, KeraFrameHandle, KeraRenderTargetHandle target, const KeraRenderPassDesc* desc)
            {
                EXPECT_EQ(target.index, 8);
                EXPECT_EQ(desc->clear_depth, 0.5f);
                get(r).calls += 'T';
            };
            api.bind_pipeline = [](KeraRenderer* r, KeraFrameHandle, KeraGraphicsPipelineHandle)
            { get(r).calls += 'P'; };
            api.bind_vertex_buffer =
                [](KeraRenderer* r, KeraFrameHandle, uint32_t slot, KeraBufferHandle buffer, size_t offset)
            {
                EXPECT_EQ(slot, 0u);
                EXPECT_EQ(buffer.index, 2);
                EXPECT_EQ(offset, 0u);
                get(r).calls += 'V';
            };
            api.bind_index_buffer =
                [](KeraRenderer* r, KeraFrameHandle, KeraBufferHandle buffer, KeraIndexFormat format, size_t offset)
            {
                EXPECT_EQ(buffer.index, 3);
                EXPECT_EQ(format, KERA_INDEX_FORMAT_UINT16);
                EXPECT_EQ(offset, 0u);
                get(r).calls += 'I';
            };
            api.bind_descriptor_set = [](KeraRenderer* r, KeraFrameHandle, KeraGraphicsPipelineHandle pipeline,
                                         uint32_t slot, KeraDescriptorSetHandle set)
            {
                EXPECT_EQ(pipeline.index, 5);
                EXPECT_EQ(slot, 0u);
                EXPECT_EQ(set.index, 6);
                get(r).calls += 'S';
            };
            api.draw_indexed = [](KeraRenderer* r, KeraFrameHandle, uint32_t count, uint32_t instances)
            {
                EXPECT_EQ(count, 3u);
                EXPECT_EQ(instances, 1u);
                get(r).calls += 'D';
            };
            api.end_render_pass = [](KeraRenderer* r, KeraFrameHandle) { get(r).calls += 'E'; };
            api.end_frame = [](KeraRenderer* r, KeraFrameHandle frame)
            {
                EXPECT_EQ(frame, get(r).handle);
                get(r).calls += 'X';
                return get(r).submit_result;
            };
            return api;
        }
    };

    constexpr kera::VertexBuffer<PublicVertex> kVertices{{2, 1}, 3};
    constexpr kera::IndexBuffer<uint16_t> kIndices{{3, 1}, 3};
    static_assert(!std::is_copy_constructible_v<kera::RenderPassRecording>);
}

template <typename T>
concept HasExplicitPassBegin = requires(T& frame) { frame.beginRenderPass(); };

template <typename T>
concept HasExplicitPassEnd = requires(T& pass) { pass.end(); };

static_assert(!HasExplicitPassBegin<kera::Frame>);
static_assert(!HasExplicitPassEnd<kera::RenderPassRecording>);

TEST(KeraRendererPublicApi, RecordsTypedCommandsAndRejectsInvalidOrder)
{
    RecordingTrace trace;
    const auto api = RecordingTrace::makeApi();
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&trace), &api);
    auto frame = renderer.beginFrame();
    ASSERT_TRUE(frame);
    EXPECT_FALSE(renderer.beginFrame());
    const bool recorded = frame.renderPass(
        [&](auto& pass)
        {
            EXPECT_FALSE(frame.submit());
            EXPECT_FALSE(frame.renderPass([](auto&) { FAIL(); }));
            EXPECT_FALSE(pass.bindDescriptorSet({6, 1}));
            EXPECT_FALSE(pass.drawIndexed(3));
            EXPECT_TRUE(pass.bindPipeline({4, 1}));
            EXPECT_FALSE(pass.drawIndexed(3));
            EXPECT_TRUE(pass.bindVertexBuffer(kVertices));
            EXPECT_TRUE(pass.bindIndexBuffer(kIndices));
            renderer.bindPipeline(frame, {5, 1});
            EXPECT_TRUE(pass.bindDescriptorSet({6, 1}));
            EXPECT_TRUE(pass.drawIndexed(kIndices.count));
        });
    EXPECT_TRUE(recorded);
    EXPECT_TRUE(frame.submit());
    EXPECT_FALSE(frame.submit());
    EXPECT_EQ(trace.calls, "FBPVIPSDEX");
}

TEST(KeraRendererPublicApi, ScopesTargetAndBackbufferPassesAndRejectsStaleViews)
{
    RecordingTrace trace;
    const auto api = RecordingTrace::makeApi();
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&trace), &api);
    auto frame = renderer.beginFrame();
    auto copy = frame;
    EXPECT_FALSE(frame.renderPass(kera::RenderTargetHandle{}, [](auto&) { FAIL(); }));
    EXPECT_TRUE(frame.renderPass(kera::RenderTargetHandle{8, 1}, {.clear_depth = 0.5f},
                                 [](auto& pass)
                                 {
                                     EXPECT_TRUE(pass.bindPipeline({5, 1}));
                                     EXPECT_TRUE(pass.draw(kera::IndexedMesh{kVertices, kIndices}));
                                 }));
    EXPECT_TRUE(frame.renderPass([](auto& pass) { EXPECT_FALSE(pass.drawIndexed(3)); }));
    EXPECT_TRUE(frame.submit());
    auto next = renderer.beginFrame();
    EXPECT_FALSE(copy.renderPass([](auto&) { FAIL(); }));
    EXPECT_FALSE(copy.submit());
    kera::FrameHandle raw = next;
    renderer.beginRenderPass(raw, {.clear_depth = 1.0f});
    renderer.endRenderPass(raw);
    EXPECT_TRUE(renderer.endFrame(raw));
    EXPECT_FALSE(next);
    EXPECT_EQ(trace.calls, "FTPVIDEBEXFBEX");
}

TEST(KeraRendererPublicApi, FailedAcquisitionAndSubmissionAllowRetry)
{
    RecordingTrace trace;
    const auto api = RecordingTrace::makeApi();
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&trace), &api);
    trace.handle = {};
    auto failed = renderer.beginFrame();
    EXPECT_FALSE(failed);
    EXPECT_FALSE(failed.renderPass([](auto&) { FAIL(); }));
    EXPECT_FALSE(failed.submit());
    trace.handle = {7, 1};
    trace.submit_result = 0;
    auto frame = renderer.beginFrame();
    EXPECT_FALSE(frame.submit());
    EXPECT_FALSE(frame);
    trace.submit_result = 1;
    EXPECT_TRUE(renderer.beginFrame().submit());
    EXPECT_EQ(trace.calls, "FFXFX");
}

TEST(KeraRendererPublicApi, AttachmentAndScopedPassBoundariesAreExclusive)
{
    RecordingTrace trace;
    auto api = RecordingTrace::makeApi();
    api.struct_size = sizeof(api);
    api.begin_attachment_rendering =
        [](KeraRenderer* r, KeraFrameHandle, const KeraAttachmentRenderingDesc*, KeraAttachmentError*)
    {
        RecordingTrace::get(r).calls += 'A';
        return 1;
    };
    api.end_attachment_rendering = [](KeraRenderer* r, KeraFrameHandle, KeraAttachmentError*)
    {
        RecordingTrace::get(r).calls += 'Z';
        return 1;
    };
    kera::Renderer renderer(reinterpret_cast<KeraRenderer*>(&trace), &api);
    auto frame = renderer.beginFrame();
    ASSERT_TRUE(renderer.beginAttachmentRendering(frame, {}));
    EXPECT_FALSE(frame.renderPass([](auto&) { FAIL(); }));
    EXPECT_FALSE(frame.submit());
    ASSERT_TRUE(renderer.endAttachmentRendering(frame));
    const bool recorded = frame.renderPass(
        [&](auto& first)
        {
            EXPECT_FALSE(renderer.beginAttachmentRendering(frame, {}));
            renderer.endRenderPass(frame);
            renderer.beginRenderPass(frame, {.clear_depth = 1.0f});
            EXPECT_FALSE(first.bindPipeline({5, 1}));
        });
    EXPECT_TRUE(recorded);
    EXPECT_FALSE(frame.submit());
    renderer.endRenderPass(frame);
    EXPECT_TRUE(frame.submit());
    EXPECT_EQ(trace.calls, "FAZBEBEX");
}
