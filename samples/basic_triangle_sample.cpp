// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "basic_triangle_sample.h"

#include "render_context.h"
#include "sample_utils.h"

#include <cstddef>
#include <vector>

namespace kera
{
    namespace
    {
        namespace basicTriangleShader
        {
            constexpr const char* kPath = "shaders/triangle.slang";
        }  // namespace basicTriangleShader
    }  // namespace

    BasicTriangleSample::BasicTriangleSample(Renderer& renderer)
        : Sample("Basic Triangle"), m_renderer(renderer), m_rotation_angle(0.0f)
    {
    }

    void BasicTriangleSample::initialize()
    {
        sampleLogInfo("Initializing " + std::string(getName()));

        if (!createShaderProgram())
        {
            sampleLogError("Failed to create Basic Triangle shader program");
            return;
        }

        if (!createGeometry())
        {
            sampleLogError("Failed to create Basic Triangle geometry");
            return;
        }

        if (!createPipeline())
        {
            sampleLogError("Failed to create Basic Triangle pipeline");
            return;
        }

        sampleLogInfo("Basic Triangle sample initialized successfully");
    }

    bool BasicTriangleSample::createShaderProgram()
    {
        const auto shader = m_renderer.loadShader(basicTriangleShader::kPath);

        if (!shader)
        {
            sampleLogError(shader.error().message());
            return false;
        }

        m_shader_program = *shader;

        return true;
    }

    bool BasicTriangleSample::createGeometry()
    {
        std::vector<TriangleVertex> vertices = {
            {{-0.5f, -0.5f, 0.0f}, {1.0f, 0.0f, 0.0f}},
            {{0.5f, -0.5f, 0.0f}, {0.0f, 1.0f, 0.0f}},
            {{0.0f, 0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        };

        std::vector<uint16_t> indices = {0, 1, 2};

        m_vertex_buffer = m_renderer.createVertexBuffer(vertices);

        if (!m_vertex_buffer.isValid())
        {
            return false;
        }

        m_index_buffer = m_renderer.createIndexBuffer(indices);

        return m_index_buffer.isValid();
    }

    bool BasicTriangleSample::createPipeline()
    {
        const auto pipeline = m_renderer.createPipeline({
            .shader_program = m_shader_program,
            .vertex_input = vertexLayout<TriangleVertex>(),
            .topology = EPrimitiveTopologyKind::TRIANGLE_LIST,
        });

        if (!pipeline)
        {
            sampleLogError(pipeline.error().message());
            return false;
        }

        m_pipeline = *pipeline;

        return true;
    }

    void BasicTriangleSample::update(float delta_time)
    {
        m_rotation_angle += delta_time * 45.0f;
        if (m_rotation_angle >= 360.0f)
        {
            m_rotation_angle -= 360.0f;
        }
    }

    void BasicTriangleSample::render(RenderContext& context)
    {
        if (!m_pipeline.isValid() || !m_vertex_buffer.isValid() || !m_index_buffer.isValid())
        {
            sampleLogWarning("Render called before Basic Triangle resources were initialized");
            return;
        }

        context.renderToBackbuffer(getClearColor(),
                                   [this](FrameHandle frame)
                                   {
                                       m_renderer.bindPipeline(frame, m_pipeline);
                                       m_renderer.bindVertexBuffer(frame, 0, m_vertex_buffer);
                                       m_renderer.bindIndexBuffer(frame, m_index_buffer);
                                       m_renderer.drawIndexed(frame, m_index_buffer.count);
                                   });
    }

    void BasicTriangleSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        if (m_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_pipeline);
            m_pipeline = {};
        }

        if (m_index_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_index_buffer);
            m_index_buffer = {};
        }

        if (m_vertex_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_vertex_buffer);
            m_vertex_buffer = {};
        }

        if (m_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_shader_program);
            m_shader_program = {};
        }
    }
}  // namespace kera
