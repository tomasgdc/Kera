// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "instanced_triangle_sample.h"

#include "render_context.h"
#include "sample_utils.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstddef>
#include <vector>

namespace kera
{
    namespace
    {
        namespace instancedTriangleShader
        {
            constexpr const char* kPath = "shaders/instanced_triangle.slang";
            constexpr const char* kGlobalParams = "globalParams";
        }  // namespace instancedTriangleShader

        glm::vec3 gridPosition(uint32_t index)
        {
            const float x = (static_cast<float>(index % 10) - 4.5f) * 0.9f;
            const float y = (static_cast<float>(index / 10) - 2.0f) * 0.8f;
            return {x, y, 0.0f};
        }

        InstancedTriangleUniforms cameraUniforms(float rotation_angle)
        {
            const float angle_radians = glm::radians(rotation_angle);
            const float time_factor = std::sin(angle_radians * 0.5f) * 0.05f;
            InstancedTriangleUniforms uniforms{};
            uniforms.view =
                glm::lookAt(glm::vec3(0.0f, 0.0f, -7.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            uniforms.projection = glm::perspective(glm::radians(45.0f), 16.0f / 9.0f, 0.1f, 100.0f) *
                                  glm::scale(glm::mat4(1.0f), glm::vec3(1.0f + time_factor, 1.0f, 1.0f));
            return uniforms;
        }
        glm::mat4 animatedTransform(uint32_t i, float angle_radians)
        {
            const float phase = static_cast<float>(i) * 0.31f;
            const float bob = std::sin(angle_radians * 2.0f + phase) * 0.16f;
            const float drift = std::cos(angle_radians * 1.3f + phase) * 0.08f;
            const float spin = angle_radians + phase;
            const float scale = 0.78f + 0.08f * std::sin(angle_radians * 1.7f + phase);

            glm::mat4 model = glm::translate(glm::mat4(1.0f), gridPosition(i) + glm::vec3(drift, bob, 0.0f));
            model = glm::rotate(model, spin, glm::vec3(0.0f, 0.0f, 1.0f));
            model = glm::scale(model, glm::vec3(scale, scale, 1.0f));
            return model;
        }
    }  // namespace

    InstancedTriangleSample::InstancedTriangleSample(Renderer& renderer)
        : Sample("Instanced Triangle"), m_renderer(renderer), m_instance_count(0), m_rotation_angle(0.0f)
    {
    }

    void InstancedTriangleSample::initialize()
    {
        sampleLogInfo("Initializing " + std::string(getName()));

        if (!createShaderProgram())
        {
            sampleLogError("Failed to create Instanced Triangle shader program");
            cleanup();
            return;
        }

        if (!createGeometry())
        {
            sampleLogError("Failed to create Instanced Triangle geometry");
            cleanup();
            return;
        }

        if (!createPipeline())
        {
            sampleLogError("Failed to create Instanced Triangle pipeline");
            cleanup();
            return;
        }

        sampleLogInfo("Instanced Triangle sample initialized successfully");
    }

    bool InstancedTriangleSample::createShaderProgram()
    {
        const auto shader = m_renderer.loadShader(instancedTriangleShader::kPath);

        if (!shader)
        {
            sampleLogError(shader.error().message());
            return false;
        }

        m_shader_program = *shader;

        return validateSampleUniform<Uniforms>(m_renderer, m_shader_program, instancedTriangleShader::kGlobalParams);
    }

    bool InstancedTriangleSample::createGeometry()
    {
        std::vector<InstancedVertex> vertices = {
            {{-0.35f, -0.35f, 0.0f}, {1.0f, 0.0f, 0.0f}},
            {{0.35f, -0.35f, 0.0f}, {0.0f, 1.0f, 0.0f}},
            {{0.0f, 0.35f, 0.0f}, {0.0f, 0.0f, 1.0f}},
        };

        std::vector<uint16_t> indices = {0, 1, 2};

        m_vertex_buffer = m_renderer.createVertexBuffer(vertices).handle;
        if (!m_vertex_buffer.isValid())
        {
            return false;
        }

        m_index_buffer = m_renderer.createIndexBuffer(indices);
        if (!m_index_buffer.isValid())
        {
            return false;
        }

        m_instance_count = 50;
        std::vector<TriangleInstance> instance_data(m_instance_count);
        for (uint32_t i = 0; i < m_instance_count; ++i)
        {
            instance_data[i].model_matrix = glm::translate(glm::mat4(1.0f), gridPosition(i));
        }

        m_instance_buffer = m_renderer.createVertexBuffer(instance_data).handle;
        if (!m_instance_buffer.isValid())
        {
            return false;
        }
        m_uniform_buffer = m_renderer.createUniformBuffer<Uniforms>();

        return m_uniform_buffer.isValid();
    }

    bool InstancedTriangleSample::createPipeline()
    {
        const VertexInputLayout vertex_input = VertexInputLayoutBuilder{}
                                                   .vertex<InstancedVertex>("vertex")
                                                   .instance<TriangleInstance>("instance")
                                                   .layout();

        const auto pipeline = m_renderer.createPipeline({
            .shader_program = m_shader_program,
            .vertex_input = vertex_input,
            .topology = EPrimitiveTopologyKind::TRIANGLE_LIST,
            .cull_mode = ECullModeKind::NONE,
        });

        if (!pipeline)
        {
            sampleLogError(pipeline.error().message());
            return false;
        }

        m_pipeline = *pipeline;

        return createUniformSets();
    }

    bool InstancedTriangleSample::createUniformSets()
    {
        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_uniform_buffer.handle);
        if (ring_info.slot_count == 0)
        {
            sampleLogError("Instanced Triangle uniform buffer has no slots.");
            return false;
        }

        m_uniform_descriptor_sets.clear();
        m_uniform_descriptor_sets.reserve(ring_info.slot_count);

        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            DescriptorSetHandle descriptor_set = m_renderer.createDescriptorSet(m_pipeline);
            if (!descriptor_set.isValid())
            {
                return false;
            }

            auto writer = m_renderer.updateDescriptors(descriptor_set);
            writer.uniformSlot(instancedTriangleShader::kGlobalParams, m_uniform_buffer, slot);

            if (!checkDescriptorUpdate(writer))
            {
                m_renderer.destroyDescriptorSet(descriptor_set);
                return false;
            }
            m_uniform_descriptor_sets.push_back(descriptor_set);
        }

        return true;
    }

    void InstancedTriangleSample::update(float delta_time)
    {
        if (!m_instance_buffer.isValid())
        {
            return;
        }

        m_rotation_angle += delta_time * 45.0f;
        if (m_rotation_angle >= 360.0f)
        {
            m_rotation_angle -= 360.0f;
        }

        const float angle_radians = glm::radians(m_rotation_angle);
        void* mapped_data = nullptr;
        if (!m_renderer.mapBuffer(m_instance_buffer, &mapped_data))
        {
            sampleLogError("Failed to map instance buffer for update.");
            return;
        }

        TriangleInstance* data = static_cast<TriangleInstance*>(mapped_data);

        for (uint32_t i = 0; i < m_instance_count; ++i)
        {
            data[i].model_matrix = animatedTransform(i, angle_radians);
        }

        m_renderer.unmapBuffer(m_instance_buffer);
    }

    DescriptorSetHandle InstancedTriangleSample::prepareUniforms(FrameHandle frame)
    {
        const auto uniforms = cameraUniforms(m_rotation_angle);
        if (!m_renderer.uploadUniformBuffer(m_uniform_buffer, frame, uniforms))
        {
            sampleLogError("Failed to upload instanced triangle uniforms.");
            return {};
        }

        const auto uniform_buffer_slot = m_renderer.getUniformRingBufferSlot(m_uniform_buffer.handle, frame);
        if (uniform_buffer_slot >= m_uniform_descriptor_sets.size())
        {
            return {};
        }

        const auto uniform_descriptor_set = m_uniform_descriptor_sets[uniform_buffer_slot];
        auto writer = m_renderer.updateDescriptors(uniform_descriptor_set, frame);
        writer.uniform(instancedTriangleShader::kGlobalParams, m_uniform_buffer);

        if (!checkDescriptorUpdate(writer))
        {
            sampleLogError("Failed to update instanced triangle uniform descriptor.");
            return {};
        }

        return uniform_descriptor_set;
    }

    void InstancedTriangleSample::render(RenderContext& context)
    {
        if (!m_pipeline.isValid() || !m_vertex_buffer.isValid() || !m_index_buffer.isValid() ||
            !m_instance_buffer.isValid() || !m_uniform_buffer.isValid() || m_uniform_descriptor_sets.empty())
        {
            sampleLogWarning("Render called before Instanced Triangle resources were initialized");
            return;
        }

        const auto uniform_descriptor_set = prepareUniforms(context.frame());
        if (!uniform_descriptor_set.isValid())
        {
            return;
        }

        context.recordBackbuffer(getClearColor(),
                                 [this, uniform_descriptor_set](RenderPassRecording& pass)
                                 {
                                     pass.bindPipeline(m_pipeline);
                                     pass.bindVertexBuffer(m_vertex_buffer);
                                     pass.bindVertexBuffer(m_instance_buffer, 1);
                                     pass.bindIndexBuffer(m_index_buffer);
                                     pass.bindDescriptorSet(uniform_descriptor_set);
                                     pass.drawIndexed(m_index_buffer.count, m_instance_count);
                                 });
    }

    void InstancedTriangleSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        for (DescriptorSetHandle descriptor_set : m_uniform_descriptor_sets)
        {
            if (descriptor_set.isValid())
            {
                m_renderer.destroyDescriptorSet(descriptor_set);
            }
        }
        m_uniform_descriptor_sets.clear();

        if (m_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_pipeline);
            m_pipeline = {};
        }

        if (m_uniform_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_uniform_buffer);
            m_uniform_buffer = {};
        }

        if (m_instance_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_instance_buffer);
            m_instance_buffer = {};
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
