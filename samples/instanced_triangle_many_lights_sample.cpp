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

        m_instance_buffer = m_renderer.createBuffer({
            .size = m_instance_count * sizeof(TriangleInstance),
            .usage = EBufferUsageKind::VERTEX,
            .memory_access = EMemoryAccess::CPU_WRITE,
        });

        if (!m_instance_buffer.isValid())
        {
            return false;
        }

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

        m_geometry_uniform_buffer = m_renderer.createBuffer({
            .size = sizeof(GeometryUniforms),
            .usage = EBufferUsageKind::UNIFORM,
            .memory_access = EMemoryAccess::CPU_WRITE,
        });

        m_lighting_uniform_buffer = m_renderer.createBuffer({
            .size = sizeof(LightingUniforms),
            .usage = EBufferUsageKind::UNIFORM,
            .memory_access = EMemoryAccess::CPU_WRITE,
        });

        return m_geometry_uniform_buffer.isValid() && m_lighting_uniform_buffer.isValid();
    }

    bool InstancedTriangleManyLightsSample::recreateRenderResources(Extent2D extent)
    {
        if (extent.width == 0 || extent.height == 0)
        {
            return false;
        }

        destroyRenderResources();
        m_render_extent = extent;

        m_scene_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::RGBA8,
            .render_target = true,
            .sampled = true,
        });

        if (!m_scene_texture.isValid())
        {
            return false;
        }

        m_scene_depth_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::DEPTH32,
            .render_target = true,
            .sampled = false,
            .depth_stencil = true,
        });

        if (!m_scene_depth_texture.isValid())
        {
            return false;
        }

        m_scene_render_target = m_renderer.createRenderTarget({
            .color_texture = m_scene_texture,
            .depth_texture = m_scene_depth_texture,
        });

        if (!m_scene_render_target.isValid())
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

        return createGeometryPipeline() && createLightingPipeline();
    }

    bool InstancedTriangleManyLightsSample::createGeometryPipeline()
    {
        const VertexInputLayout geometry_vertex_input = VertexInputLayoutBuilder{}
                                                            .vertex<InstancedVertex>("vertex")
                                                            .instance<TriangleInstance>("instance")
                                                            .layout();

        const auto geometry_pipeline = m_renderer.createPipeline({
            .shader_program = m_geometry_shader_program,
            .vertex_input = geometry_vertex_input,
            .render_target = m_scene_render_target,
            .cull_mode = ECullModeKind::NONE,
            .depth_test = true,
            .depth_write = true,
        });

        if (!geometry_pipeline)
        {
            sampleLogError(geometry_pipeline.error().message());
            return false;
        }

        m_geometry_pipeline = *geometry_pipeline;

        m_geometry_descriptor_set = m_renderer.createDescriptorSet(m_geometry_pipeline);

        if (!m_geometry_descriptor_set.isValid())
        {
            return false;
        }

        auto writer = m_renderer.updateDescriptors(m_geometry_descriptor_set);
        writer.uniform<GeometryUniforms>(manyLightsShader::kGeometryParams, m_geometry_uniform_buffer);

        return checkDescriptorUpdate(writer);
    }

    bool InstancedTriangleManyLightsSample::createLightingPipeline()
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

        m_lighting_pipeline = *lighting_pipeline;

        m_lighting_descriptor_set = m_renderer.createDescriptorSet(m_lighting_pipeline);

        if (!m_lighting_descriptor_set.isValid())
        {
            return false;
        }

        auto writer = m_renderer.updateDescriptors(m_lighting_descriptor_set);
        writer.uniform<LightingUniforms>(manyLightsShader::kLightingParams, m_lighting_uniform_buffer);
        writer.sampledImage(manyLightsShader::kSceneTexture, m_scene_texture);
        writer.sampler(manyLightsShader::kSceneSampler, m_scene_sampler);

        return checkDescriptorUpdate(writer);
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
            m_initialized = false;
        }
    }

    void InstancedTriangleManyLightsSample::update(float delta_time)
    {
        if (!m_initialized)
        {
            return;
        }

        m_elapsed_time += delta_time;
        updateInstances(m_elapsed_time);
        updateGeometryUniforms();
        updateLightingUniforms();
    }

    void InstancedTriangleManyLightsSample::updateInstances(float angle_radians)
    {
        void* mapped_data = nullptr;
        if (!m_renderer.mapBuffer(m_instance_buffer, &mapped_data))
        {
            sampleLogError("Failed to map many-lights instance buffer.");
            return;
        }

        TriangleInstance* data = static_cast<TriangleInstance*>(mapped_data);
        for (uint32_t i = 0; i < m_instance_count; ++i)
        {
            data[i].model_matrix = animatedTransform(i, angle_radians);
        }

        m_renderer.unmapBuffer(m_instance_buffer);
    }

    void InstancedTriangleManyLightsSample::updateGeometryUniforms()
    {
        void* mapped_data = nullptr;
        if (!m_renderer.mapBuffer(m_geometry_uniform_buffer, &mapped_data))
        {
            sampleLogError("Failed to map many-lights geometry uniforms.");
            return;
        }

        GeometryUniforms* uniforms = static_cast<GeometryUniforms*>(mapped_data);
        const float aspect = m_render_extent.height == 0 ? 16.0f / 9.0f
                                                         : static_cast<float>(m_render_extent.width) /
                                                               static_cast<float>(m_render_extent.height);
        uniforms->view =
            glm::lookAt(glm::vec3(0.0f, 0.0f, -8.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        uniforms->projection = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 100.0f);

        m_renderer.unmapBuffer(m_geometry_uniform_buffer);
    }

    void InstancedTriangleManyLightsSample::updateLightingUniforms()
    {
        void* mapped_data = nullptr;
        if (!m_renderer.mapBuffer(m_lighting_uniform_buffer, &mapped_data))
        {
            sampleLogError("Failed to map many-lights lighting uniforms.");
            return;
        }

        LightingUniforms* uniforms = static_cast<LightingUniforms*>(mapped_data);
        uniforms->ambient_time_light_count = glm::vec4(0.08f, m_elapsed_time, static_cast<float>(kLightCount), 0.0f);

        for (uint32_t i = 0; i < kLightCount; ++i)
        {
            const auto light = animatedLight(i, m_elapsed_time);
            uniforms->lights[i] = packLight(light);
        }

        m_renderer.unmapBuffer(m_lighting_uniform_buffer);
    }

    void InstancedTriangleManyLightsSample::render(RenderContext& context)
    {
        if (!m_initialized)
        {
            return;
        }

        if (!m_geometry_pipeline.isValid() || !m_lighting_pipeline.isValid() || !m_scene_render_target.isValid() ||
            !m_geometry_descriptor_set.isValid() || !m_lighting_descriptor_set.isValid())
        {
            sampleLogWarning("Render called before many-lights resources were initialized");
            return;
        }

        // Render the grid once, then apply all lights to the resulting image.
        context.recordTexture(m_scene_render_target, {0.0f, 0.0f, 0.0f, 1.0f},
                              [this](RenderPassRecording& pass)
                              {
                                  pass.bindPipeline(m_geometry_pipeline);
                                  pass.bindVertexBuffer(m_vertex_buffer);
                                  pass.bindVertexBuffer(m_instance_buffer, 1);
                                  pass.bindIndexBuffer(m_index_buffer);
                                  pass.bindDescriptorSet(m_geometry_descriptor_set);
                                  pass.drawIndexed(m_index_buffer.count, m_instance_count);
                              });

        context.recordBackbuffer(getClearColor(),
                                 [this](RenderPassRecording& pass)
                                 {
                                     pass.bindPipeline(m_lighting_pipeline);
                                     pass.bindDescriptorSet(m_lighting_descriptor_set);
                                     pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer});
                                 });
    }

    void InstancedTriangleManyLightsSample::destroyRenderResources()
    {
        if (m_lighting_descriptor_set.isValid())
        {
            m_renderer.destroyDescriptorSet(m_lighting_descriptor_set);
            m_lighting_descriptor_set = {};
        }

        if (m_geometry_descriptor_set.isValid())
        {
            m_renderer.destroyDescriptorSet(m_geometry_descriptor_set);
            m_geometry_descriptor_set = {};
        }

        if (m_lighting_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_lighting_pipeline);
            m_lighting_pipeline = {};
        }

        if (m_geometry_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_geometry_pipeline);
            m_geometry_pipeline = {};
        }

        if (m_scene_render_target.isValid())
        {
            m_renderer.destroyRenderTarget(m_scene_render_target);
            m_scene_render_target = {};
        }

        if (m_scene_texture.isValid())
        {
            m_renderer.destroyTexture(m_scene_texture);
            m_scene_texture = {};
        }

        if (m_scene_depth_texture.isValid())
        {
            m_renderer.destroyTexture(m_scene_depth_texture);
            m_scene_depth_texture = {};
        }
    }

    void InstancedTriangleManyLightsSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        m_initialized = false;

        destroyRenderResources();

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
