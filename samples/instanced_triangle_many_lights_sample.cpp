// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "instanced_triangle_many_lights_sample.h"

#include "render_context.h"
#include "sample_utils.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace
{
    struct GeometryUniforms
    {
        glm::mat4 projection;
        glm::mat4 view;
    };

    struct LightData
    {
        glm::vec4 position_radius;
        glm::vec4 color_intensity;
    };

    constexpr uint32_t kLightCount = 64;

    struct LightingUniforms
    {
        glm::vec4 ambient_time_light_count;
        std::array<LightData, kLightCount> lights;
    };

    struct ScreenLight
    {
        glm::vec2 position;
        float radius;
        glm::vec3 color;
        float intensity;
    };

    ScreenLight animatedLight(uint32_t i, float time)
    {
        const float column = static_cast<float>(i % 8);
        const float row = static_cast<float>(i / 8);
        const float phase = static_cast<float>(i) * 0.41f;
        const float radius = 0.13f + 0.035f * std::sin(time + phase);
        const float center_x = 0.12f + column * 0.11f;
        const float center_y = 0.15f + row * 0.10f;
        const float x = center_x + 0.055f * std::cos(time * 0.9f + phase);
        const float y = center_y + 0.045f * std::sin(time * 1.2f + phase);

        const glm::vec3 color(0.55f + 0.45f * std::sin(phase), 0.55f + 0.45f * std::sin(phase + 2.1f),
                              0.55f + 0.45f * std::sin(phase + 4.2f));
        const float intensity = 0.75f + 0.2f * std::sin(time + phase);
        return {{x, y}, radius, color, intensity};
    }

    LightData packLight(const ScreenLight& light)
    {
        return {
            .position_radius = glm::vec4(light.position, light.radius, 0.0f),
            .color_intensity = glm::vec4(light.color, light.intensity),
        };
    }
}

KERA_STRUCT(GeometryUniforms,
    KERA_MEMBER(projection),
    KERA_MEMBER(view)
);

KERA_STRUCT(LightData,
    KERA_MEMBER_AS(position_radius, "positionRadius"),
    KERA_MEMBER_AS(color_intensity, "colorIntensity")
);

KERA_STRUCT(LightingUniforms,
    KERA_MEMBER_AS(ambient_time_light_count, "ambientTimeLightCount"),
    KERA_MEMBER(lights)
);

namespace kera
{

    namespace
    {

        namespace manyLightsShader
        {
            constexpr const char* kPath = "shaders/instanced_triangle_many_lights.slang";
            constexpr const char* kGeometryVertexEntryPoint = "geometryVertexMain";
            constexpr const char* kGeometryFragmentEntryPoint = "geometryFragmentMain";
            constexpr const char* kFullscreenVertexEntryPoint = "fullscreenVertexMain";
            constexpr const char* kLightingFragmentEntryPoint = "lightingFragmentMain";

            constexpr const char* kGeometryParams = "geometryParams";
            constexpr const char* kLightingParams = "lightingParams";
            constexpr const char* kSceneTexture = "sceneTexture";
            constexpr const char* kSceneSampler = "sceneSampler";
        }  // namespace manyLightsShader

        glm::mat4 animatedTransform(uint32_t i, float angle_radians)
        {
            const float x = (static_cast<float>(i % 15) - 7.0f) * 0.62f;
            const float y = (static_cast<float>(i / 15) - 3.5f) * 0.62f;
            const float phase = static_cast<float>(i) * 0.37f;
            const float bob = std::sin(angle_radians * 1.8f + phase) * 0.08f;
            const float drift = std::cos(angle_radians * 1.1f + phase) * 0.05f;
            const float spin = angle_radians * (0.55f + 0.02f * static_cast<float>(i % 7)) + phase;
            const float scale = 0.58f + 0.08f * std::sin(angle_radians + phase);

            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x + drift, y + bob, 0.0f));
            model = glm::rotate(model, spin, glm::vec3(0.0f, 0.0f, 1.0f));
            model = glm::scale(model, glm::vec3(scale, scale, 1.0f));
            return model;
        }
    }  // namespace

    InstancedTriangleManyLightsSample::InstancedTriangleManyLightsSample(Renderer& renderer)
        : Sample("Instanced Triangle Many Lights"), m_renderer(renderer)
    {
    }

    void InstancedTriangleManyLightsSample::initialize()
    {
        sampleLogInfo("Initializing " + std::string(getName()));
        m_initialized = false;

        if (!createShaderPrograms())
        {
            sampleLogError("Failed to create many-lights shader programs");
            cleanup();
            return;
        }

        if (!createGeometry())
        {
            sampleLogError("Failed to create many-lights geometry");
            cleanup();
            return;
        }

        if (!recreateRenderResources(m_renderer.getDrawableExtent()))
        {
            sampleLogError("Failed to create many-lights render resources");
            cleanup();
            return;
        }

        m_initialized = true;
        sampleLogInfo("Many-lights sample initialized successfully");
    }

    bool InstancedTriangleManyLightsSample::createShaderPrograms()
    {
        const auto geometry_shader =
            m_renderer.loadShader(manyLightsShader::kPath, manyLightsShader::kGeometryVertexEntryPoint,
                                  manyLightsShader::kGeometryFragmentEntryPoint);

        if (!geometry_shader)
        {
            sampleLogError(geometry_shader.error().message());
            return false;
        }

        m_geometry_shader_program = *geometry_shader;

        if (!validateSampleUniform<GeometryUniforms>(m_renderer, m_geometry_shader_program,
                                                     manyLightsShader::kGeometryParams))
        {
            return false;
        }

        const auto lighting_shader =
            m_renderer.loadShader(manyLightsShader::kPath, manyLightsShader::kFullscreenVertexEntryPoint,
                                  manyLightsShader::kLightingFragmentEntryPoint);

        if (!lighting_shader)
        {
            sampleLogError(lighting_shader.error().message());
            return false;
        }

        m_lighting_shader_program = *lighting_shader;

        return validateSampleUniform<LightingUniforms>(m_renderer, m_lighting_shader_program,
                                                       manyLightsShader::kLightingParams);
    }

    bool InstancedTriangleManyLightsSample::createGeometry()
    {
        const std::vector<InstancedVertex> vertices = {
            {{-0.32f, -0.32f, 0.0f}, {1.0f, 0.1f, 0.0f}},
            {{0.32f, -0.32f, 0.0f}, {0.0f, 1.0f, 0.35f}},
            {{0.0f, 0.32f, 0.0f}, {0.15f, 0.3f, 1.0f}},
        };
        const std::vector<uint16_t> indices = {0, 1, 2};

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

        m_instance_count = 120;

        const auto& fullscreen_vertices = fullscreenTriangleVertices();
        const auto& fullscreen_indices = fullscreenTriangleIndices();
        m_fullscreen_vertex_buffer = m_renderer.createVertexBuffer(fullscreen_vertices);

        if (!m_fullscreen_vertex_buffer.isValid())
        {
            return false;
        }
        m_fullscreen_index_buffer = m_renderer.createIndexBuffer(fullscreen_indices);

        if (!m_fullscreen_index_buffer.isValid())
        {
            return false;
        }

        m_geometry_uniform_buffer = m_renderer.createUniformBuffer<GeometryUniforms>().handle;
        if (!m_geometry_uniform_buffer.isValid())
        {
            return false;
        }
        m_lighting_uniform_buffer = m_renderer.createUniformBuffer<LightingUniforms>().handle;
        if (!m_lighting_uniform_buffer.isValid())
        {
            return false;
        }

        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_geometry_uniform_buffer);
        m_instance_buffers.resize(ring_info.slot_count);
        for (auto& buffer : m_instance_buffers)
        {
            buffer = m_renderer.createBuffer({
                .size = m_instance_count * sizeof(TriangleInstance),
                .usage = EBufferUsageKind::VERTEX,
                .memory_access = EMemoryAccess::CPU_WRITE,
            });
            if (!buffer.isValid())
            {
                return false;
            }
        }
        return !m_instance_buffers.empty();
    }

    bool InstancedTriangleManyLightsSample::recreateRenderResources(Extent2D extent)
    {
        if (extent.width == 0 || extent.height == 0)
        {
            return false;
        }

        RenderResources candidate;
        if (!createRenderResources(extent, candidate))
        {
            destroyRenderResources(candidate);
            return false;
        }

        destroyRenderResources(m_resources);
        m_resources = std::move(candidate);
        m_render_extent = extent;
        return true;
    }

    bool InstancedTriangleManyLightsSample::createRenderResources(Extent2D extent, RenderResources& resources)
    {
        resources.scene_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::RGBA8,
            .render_target = true,
            .sampled = true,
        });

        if (!resources.scene_texture.isValid())
        {
            return false;
        }

        resources.scene_depth_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::DEPTH32,
            .render_target = true,
            .sampled = false,
            .depth_stencil = true,
        });

        if (!resources.scene_depth_texture.isValid())
        {
            return false;
        }

        resources.scene_render_target = m_renderer.createRenderTarget({
            .color_texture = resources.scene_texture,
            .depth_texture = resources.scene_depth_texture,
        });

        if (!resources.scene_render_target.isValid())
        {
            return false;
        }

        if (!m_scene_sampler.isValid())
        {
            m_scene_sampler = m_renderer.createSampler({});
            if (!m_scene_sampler.isValid())
            {
                return false;
            }
        }

        if (!createGeometryPipeline(resources))
        {
            return false;
        }

        return createLightingPipeline(resources);
    }

    bool InstancedTriangleManyLightsSample::createGeometryPipeline(RenderResources& resources)
    {
        const VertexInputLayout geometry_vertex_input = VertexInputLayoutBuilder{}
                                                            .vertex<InstancedVertex>("vertex")
                                                            .instance<TriangleInstance>("instance")
                                                            .layout();

        const auto geometry_pipeline = m_renderer.createPipeline({
            .shader_program = m_geometry_shader_program,
            .vertex_input = geometry_vertex_input,
            .render_target = resources.scene_render_target,
            .cull_mode = ECullModeKind::NONE,
            .depth_test = true,
            .depth_write = true,
        });

        if (!geometry_pipeline)
        {
            sampleLogError(geometry_pipeline.error().message());
            return false;
        }

        resources.geometry_pipeline = *geometry_pipeline;

        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_geometry_uniform_buffer);
        auto& sets = resources.geometry_descriptor_sets;
        sets.reserve(ring_info.slot_count);
        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            const auto set = m_renderer.createDescriptorSet(resources.geometry_pipeline);
            if (!set.isValid())
            {
                return false;
            }

            sets.push_back(set);
            auto writer = m_renderer.updateDescriptors(set);
            writer.uniformSlot<GeometryUniforms>(manyLightsShader::kGeometryParams, m_geometry_uniform_buffer, slot);
            if (!checkDescriptorUpdate(writer))
            {
                return false;
            }
        }
        return !sets.empty();
    }

    bool InstancedTriangleManyLightsSample::createLightingPipeline(RenderResources& resources)
    {
        const auto lighting_pipeline = m_renderer.createPipeline({
            .shader_program = m_lighting_shader_program,
            .vertex_input = vertexLayout<FullscreenTriangleVertex>(),
            .cull_mode = ECullModeKind::NONE,
        });

        if (!lighting_pipeline)
        {
            sampleLogError(lighting_pipeline.error().message());
            return false;
        }

        resources.lighting_pipeline = *lighting_pipeline;

        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_lighting_uniform_buffer);
        auto& sets = resources.lighting_descriptor_sets;
        sets.reserve(ring_info.slot_count);
        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            const auto set = m_renderer.createDescriptorSet(resources.lighting_pipeline);
            if (!set.isValid())
            {
                return false;
            }

            sets.push_back(set);
            auto writer = m_renderer.updateDescriptors(set);
            writer.uniformSlot<LightingUniforms>(manyLightsShader::kLightingParams, m_lighting_uniform_buffer, slot);
            writer.sampledImage(manyLightsShader::kSceneTexture, resources.scene_texture);
            writer.sampler(manyLightsShader::kSceneSampler, m_scene_sampler);
            if (!checkDescriptorUpdate(writer))
            {
                return false;
            }
        }
        return !sets.empty();
    }

    void InstancedTriangleManyLightsSample::resize(Extent2D extent)
    {
        if (extent == m_render_extent || extent.width == 0 || extent.height == 0)
        {
            return;
        }

        if (!recreateRenderResources(extent))
        {
            sampleLogError("Failed to resize many-lights render resources.");
        }
    }

    void InstancedTriangleManyLightsSample::update(float delta_time)
    {
        if (!m_initialized)
        {
            return;
        }

        m_elapsed_time += delta_time;
    }

    bool InstancedTriangleManyLightsSample::uploadInstances(BufferHandle instance_buffer)
    {
        void* mapped_data = nullptr;
        if (!m_renderer.mapBuffer(instance_buffer, &mapped_data))
        {
            sampleLogError("Failed to map many-lights instance buffer.");
            return false;
        }

        TriangleInstance* data = static_cast<TriangleInstance*>(mapped_data);
        for (uint32_t i = 0; i < m_instance_count; ++i)
        {
            data[i].model_matrix = animatedTransform(i, m_elapsed_time);
        }

        m_renderer.unmapBuffer(instance_buffer);
        return true;
    }

    bool InstancedTriangleManyLightsSample::uploadGeometryUniforms(FrameHandle frame)
    {
        GeometryUniforms uniforms{};
        const float aspect = m_render_extent.height == 0 ? 16.0f / 9.0f
                                                         : static_cast<float>(m_render_extent.width) /
                                                               static_cast<float>(m_render_extent.height);
        uniforms.view =
            glm::lookAt(glm::vec3(0.0f, 0.0f, -8.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        uniforms.projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        return m_renderer.uploadUniformBuffer(UniformBuffer<GeometryUniforms>{m_geometry_uniform_buffer}, frame,
                                              uniforms);
    }

    bool InstancedTriangleManyLightsSample::uploadLightingUniforms(FrameHandle frame)
    {
        LightingUniforms uniforms{};
        uniforms.ambient_time_light_count = glm::vec4(0.08f, m_elapsed_time, static_cast<float>(kLightCount), 0.0f);

        for (uint32_t i = 0; i < kLightCount; ++i)
        {
            const auto light = animatedLight(i, m_elapsed_time);
            uniforms.lights[i] = packLight(light);
        }

        return m_renderer.uploadUniformBuffer(UniformBuffer<LightingUniforms>{m_lighting_uniform_buffer}, frame,
                                              uniforms);
    }

    void InstancedTriangleManyLightsSample::render(RenderContext& context)
    {
        if (!m_initialized)
        {
            return;
        }

        const auto frame = context.frame();
        const auto geometry_slot = m_renderer.getUniformRingBufferSlot(m_geometry_uniform_buffer, frame);
        const auto lighting_slot = m_renderer.getUniformRingBufferSlot(m_lighting_uniform_buffer, frame);
        if (geometry_slot >= m_instance_buffers.size() ||
            geometry_slot >= m_resources.geometry_descriptor_sets.size() ||
            lighting_slot >= m_resources.lighting_descriptor_sets.size())
        {
            sampleLogError("Invalid many-lights frame slots.");
            return;
        }

        // Each frame writes its own instance buffer and uniform slots.
        const auto instance_buffer = m_instance_buffers[geometry_slot];
        if (!uploadInstances(instance_buffer))
        {
            return;
        }
        if (!uploadGeometryUniforms(frame))
        {
            sampleLogError("Failed to upload many-lights geometry uniforms.");
            return;
        }
        if (!uploadLightingUniforms(frame))
        {
            sampleLogError("Failed to upload many-lights lighting uniforms.");
            return;
        }

        // Render the grid once, then apply all lights to the resulting image.
        if (!context.recordTexture(m_resources.scene_render_target, {0.0f, 0.0f, 0.0f, 1.0f},
                                   [this, instance_buffer, geometry_slot](RenderPassRecording& pass)
                                   { return drawGeometry(pass, instance_buffer, geometry_slot); }))
        {
            return;
        }

        context.recordBackbuffer(getClearColor(),
                                 [this, lighting_slot](RenderPassRecording& pass)
                                 {
                                     pass.bindPipeline(m_resources.lighting_pipeline);
                                     pass.bindDescriptorSet(m_resources.lighting_descriptor_sets[lighting_slot]);
                                     pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer});
                                 });
    }

    bool InstancedTriangleManyLightsSample::drawGeometry(RenderPassRecording& pass, BufferHandle instance_buffer,
                                                         uint32_t slot)
    {
        if (!pass.bindPipeline(m_resources.geometry_pipeline))
        {
            return false;
        }

        if (!pass.bindVertexBuffer(m_vertex_buffer))
        {
            return false;
        }

        if (!pass.bindVertexBuffer(instance_buffer, 1))
        {
            return false;
        }

        if (!pass.bindIndexBuffer(m_index_buffer))
        {
            return false;
        }

        if (!pass.bindDescriptorSet(m_resources.geometry_descriptor_sets[slot]))
        {
            return false;
        }

        const bool drawn = pass.drawIndexed(m_index_buffer.count, m_instance_count);
        return drawn;
    }

    void InstancedTriangleManyLightsSample::destroyRenderResources(RenderResources& resources)
    {
        for (auto set : resources.lighting_descriptor_sets)
        {
            m_renderer.destroyDescriptorSet(set);
        }
        resources.lighting_descriptor_sets.clear();

        for (auto set : resources.geometry_descriptor_sets)
        {
            m_renderer.destroyDescriptorSet(set);
        }
        resources.geometry_descriptor_sets.clear();

        if (resources.lighting_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(resources.lighting_pipeline);
            resources.lighting_pipeline = {};
        }

        if (resources.geometry_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(resources.geometry_pipeline);
            resources.geometry_pipeline = {};
        }

        if (resources.scene_render_target.isValid())
        {
            m_renderer.destroyRenderTarget(resources.scene_render_target);
            resources.scene_render_target = {};
        }

        if (resources.scene_texture.isValid())
        {
            m_renderer.destroyTexture(resources.scene_texture);
            resources.scene_texture = {};
        }

        if (resources.scene_depth_texture.isValid())
        {
            m_renderer.destroyTexture(resources.scene_depth_texture);
            resources.scene_depth_texture = {};
        }
    }

    void InstancedTriangleManyLightsSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        m_initialized = false;

        destroyRenderResources(m_resources);

        if (m_scene_sampler.isValid())
        {
            m_renderer.destroySampler(m_scene_sampler);
            m_scene_sampler = {};
        }

        if (m_lighting_uniform_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_lighting_uniform_buffer);
            m_lighting_uniform_buffer = {};
        }

        if (m_geometry_uniform_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_geometry_uniform_buffer);
            m_geometry_uniform_buffer = {};
        }

        if (m_fullscreen_index_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_fullscreen_index_buffer);
            m_fullscreen_index_buffer = {};
        }

        if (m_fullscreen_vertex_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_fullscreen_vertex_buffer);
            m_fullscreen_vertex_buffer = {};
        }

        for (auto buffer : m_instance_buffers)
        {
            if (buffer.isValid())
            {
                m_renderer.destroyBuffer(buffer);
            }
        }
        m_instance_buffers.clear();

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

        if (m_lighting_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_lighting_shader_program);
            m_lighting_shader_program = {};
        }

        if (m_geometry_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_geometry_shader_program);
            m_geometry_shader_program = {};
        }
    }

}  // namespace kera
