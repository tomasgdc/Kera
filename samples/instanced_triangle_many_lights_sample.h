// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"
#include "sample_utils.h"
#include "samples.h"

#include <cstdint>
#include <vector>

namespace kera
{

    class InstancedTriangleManyLightsSample : public Sample
    {
    public:
        explicit InstancedTriangleManyLightsSample(Renderer& renderer);

        void initialize() override;
        void update(float delta_time) override;
        void resize(Extent2D extent) override;
        void render(RenderContext& context) override;
        void cleanup() override;

    private:
        struct RenderResources
        {
            TextureHandle scene_texture{};
            TextureHandle scene_depth_texture{};
            RenderTargetHandle scene_render_target{};
            GraphicsPipelineHandle geometry_pipeline{};
            GraphicsPipelineHandle lighting_pipeline{};
            std::vector<DescriptorSetHandle> geometry_descriptor_sets;
            std::vector<DescriptorSetHandle> lighting_descriptor_sets;
        };

        bool createShaderPrograms();
        bool createGeometry();
        bool recreateRenderResources(Extent2D extent);
        bool createRenderResources(Extent2D extent, RenderResources& resources);
        bool createGeometryPipeline(RenderResources& resources);
        bool createLightingPipeline(RenderResources& resources);
        void destroyRenderResources(RenderResources& resources);
        bool drawGeometry(RenderPassRecording& pass, BufferHandle instance_buffer, uint32_t slot);
        bool uploadInstances(BufferHandle instance_buffer);
        bool uploadGeometryUniforms(FrameHandle frame);
        bool uploadLightingUniforms(FrameHandle frame);

        Renderer& m_renderer;
        ShaderProgramHandle m_geometry_shader_program;
        ShaderProgramHandle m_lighting_shader_program;
        BufferHandle m_vertex_buffer;
        IndexBuffer<uint16_t> m_index_buffer;
        std::vector<BufferHandle> m_instance_buffers;
        VertexBuffer<FullscreenTriangleVertex> m_fullscreen_vertex_buffer;
        IndexBuffer<uint16_t> m_fullscreen_index_buffer;
        BufferHandle m_geometry_uniform_buffer;
        BufferHandle m_lighting_uniform_buffer;
        SamplerHandle m_scene_sampler;
        RenderResources m_resources;
        Extent2D m_render_extent{};
        uint32_t m_instance_count = 0;
        float m_elapsed_time = 0.0f;
        bool m_initialized = false;
    };

}  // namespace kera
