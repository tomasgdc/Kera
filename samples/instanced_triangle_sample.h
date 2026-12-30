// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"
#include "sample_utils.h"
#include "samples.h"

#include <glm/mat4x4.hpp>

#include <cstdint>
#include <vector>

namespace kera
{

    struct InstancedTriangleUniforms
    {
        glm::mat4 projection;
        glm::mat4 view;
    };

    class InstancedTriangleSample : public Sample
    {
    public:
        explicit InstancedTriangleSample(Renderer& renderer);

        void initialize() override;
        void update(float delta_time) override;
        void render(RenderContext& context) override;
        void cleanup() override;

    private:
        using Uniforms = InstancedTriangleUniforms;

        bool createShaderProgram();
        bool createGeometry();
        bool createPipeline();
        bool createUniformSets();
        bool uploadInstances(BufferHandle instance_buffer);

        Renderer& m_renderer;
        ShaderProgramHandle m_shader_program;
        BufferHandle m_vertex_buffer;
        IndexBuffer<uint16_t> m_index_buffer;
        std::vector<BufferHandle> m_instance_buffers;
        UniformBuffer<Uniforms> m_uniform_buffer;
        std::vector<DescriptorSetHandle> m_uniform_descriptor_sets;
        uint32_t m_instance_count;
        GraphicsPipelineHandle m_pipeline;
        float m_rotation_angle;
    };

}  // namespace kera

KERA_STRUCT(kera::InstancedTriangleUniforms,
    KERA_MEMBER(projection),
    KERA_MEMBER(view)
);
