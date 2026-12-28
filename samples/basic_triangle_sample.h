// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"
#include "samples.h"

namespace kera
{
    struct TriangleVertex
    {
        float position[3];
        float color[3];
    };

    class BasicTriangleSample : public Sample
    {
    public:
        explicit BasicTriangleSample(Renderer& renderer);

        void initialize() override;
        void update(float delta_time) override;
        void render(RenderContext& context) override;
        void cleanup() override;

    private:
        bool createShaderProgram();
        bool createGeometry();
        bool createPipeline();

        Renderer& m_renderer;
        ShaderProgramHandle m_shader_program;
        VertexBuffer<TriangleVertex> m_vertex_buffer;
        IndexBuffer<uint16_t> m_index_buffer;
        GraphicsPipelineHandle m_pipeline;
        float m_rotation_angle;
    };

}  // namespace kera

KERA_STRUCT(kera::TriangleVertex,
    KERA_VECTOR_MEMBER(position),
    KERA_VECTOR_MEMBER(color)
);
