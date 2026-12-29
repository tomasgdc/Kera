// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "damaged_helmet_sample.h"

#include "damaged_helmet_uniforms.h"
#include "render_context.h"
#include "sample_utils.h"

#include <string>

namespace kera
{
    namespace
    {

        namespace damagedHelmetShader
        {
            constexpr const char* kPath = "shaders/damaged_helmet.slang";
            constexpr const char* kMeshVertexEntryPoint = "helmetVertexMain";
            constexpr const char* kMeshFragmentEntryPoint = "helmetFragmentMain";
            constexpr const char* kFullscreenVertexEntryPoint = "fullscreenVertexMain";
            constexpr const char* kFullscreenFragmentEntryPoint = "fullscreenFragmentMain";
            constexpr const char* kHelmetParams = "helmetParams";
            constexpr const char* kSceneTexture = "sceneTexture";
        }  // namespace damagedHelmetShader

        constexpr uint32_t kUniformRingSlots = 3;
        constexpr uint32_t kMaxDamagedHelmetDebugView = 11;
    }  // namespace

    DamagedHelmetSample::DamagedHelmetSample(Renderer& renderer)
        : Sample("Damaged Helmet Texture Loading"), m_renderer(renderer)
    {
    }

    DamagedHelmetSample::DamagedHelmetSample(Renderer& renderer, uint32_t debug_view)
        : Sample("Damaged Helmet Texture Loading")
        , m_renderer(renderer)
        , m_debug_view(debug_view <= kMaxDamagedHelmetDebugView ? debug_view : 0)
    {
    }

    DamagedHelmetSample::DamagedHelmetSample(Renderer& renderer, uint32_t debug_view, bool fixed_yaw, float yaw_radians)
        : Sample("Damaged Helmet Texture Loading")
        , m_renderer(renderer)
        , m_initial_yaw_radians(fixed_yaw ? yaw_radians : 2.2f)
        , m_debug_view(debug_view <= kMaxDamagedHelmetDebugView ? debug_view : 0)
        , m_fixed_yaw(fixed_yaw)
    {
    }

    void DamagedHelmetSample::initialize()
    {
        sampleLogInfo("Initializing " + std::string(getName()));
        m_initialized = false;

        if (!createShaderPrograms())
        {
            sampleLogError("Failed to create DamagedHelmet shader programs.");
            cleanup();
            return;
        }

        if (!loadGltfModelResources())
        {
            sampleLogError("Failed to load DamagedHelmet glTF model resources.");
            cleanup();
            return;
        }

        if (!createFullscreenGeometry())
        {
            sampleLogError("Failed to create DamagedHelmet fullscreen geometry.");
            cleanup();
            return;
        }

        if (!recreateRenderResources(m_renderer.getDrawableExtent()))
        {
            sampleLogError("Failed to create DamagedHelmet render resources.");
            cleanup();
            return;
        }

        m_initialized = true;
        sampleLogInfo("DamagedHelmet sample initialized successfully.");
    }

    bool DamagedHelmetSample::createShaderPrograms()
    {
        const auto mesh_shader =
            m_renderer.loadShader(damagedHelmetShader::kPath, damagedHelmetShader::kMeshVertexEntryPoint,
                                  damagedHelmetShader::kMeshFragmentEntryPoint);

        if (!mesh_shader)
        {
            sampleLogError(mesh_shader.error().message());
            return false;
        }

        m_mesh_shader_program = *mesh_shader;

        if (!validateSampleUniform<HelmetUniforms>(m_renderer, m_mesh_shader_program,
                                                   damagedHelmetShader::kHelmetParams))
        {
            return false;
        }

        const auto display_shader =
            m_renderer.loadShader(damagedHelmetShader::kPath, damagedHelmetShader::kFullscreenVertexEntryPoint,
                                  damagedHelmetShader::kFullscreenFragmentEntryPoint);

        if (!display_shader)
        {
            sampleLogError(display_shader.error().message());
            return false;
        }

        m_display_shader_program = *display_shader;

        return true;
    }

    bool DamagedHelmetSample::loadGltfModelResources()
    {
        const std::string asset_path = resolveSampleAssetPath("assets/gltf/DamagedHelmet/DamagedHelmet.gltf");
        if (!m_renderer.loadGltfModel(
                {
                    .path = sampleStringView(asset_path),
                    .debug_name = stringView("DamagedHelmet"),
                    .require_material_textures = 1,
                },
                m_model))
        {
            sampleLogError("DamagedHelmet glTF load failed.");
            return false;
        }

        m_uniform_buffer = m_renderer.createUniformBuffer<HelmetUniforms>(kUniformRingSlots);
        return m_uniform_buffer.isValid();
    }

    bool DamagedHelmetSample::createFullscreenGeometry()
    {
        const auto& vertices = fullscreenTriangleVertices();
        const auto& indices = fullscreenTriangleIndices();
        m_fullscreen_vertex_buffer =
            m_renderer.createVertexBuffer(vertices, stringView("DamagedHelmet Fullscreen Vertex Buffer"));
        if (!m_fullscreen_vertex_buffer.isValid())
        {
            return false;
        }

        m_fullscreen_index_buffer =
            m_renderer.createIndexBuffer(indices, stringView("DamagedHelmet Fullscreen Index Buffer"));
        return m_fullscreen_index_buffer.isValid();
    }

    bool DamagedHelmetSample::recreateRenderResources(Extent2D extent)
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
            .debug_name = stringView("DamagedHelmet Scene Texture"),
        });

        m_scene_depth_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::DEPTH32,
            .render_target = true,
            .sampled = false,
            .depth_stencil = true,
            .debug_name = stringView("DamagedHelmet Depth Texture"),
        });

        if (!m_scene_texture.isValid() || !m_scene_depth_texture.isValid())
        {
            return false;
        }

        m_scene_render_target = m_renderer.createRenderTarget({
            .color_texture = m_scene_texture,
            .depth_texture = m_scene_depth_texture,
            .debug_name = stringView("DamagedHelmet Render Target"),
        });

        return m_scene_render_target.isValid() && createMeshPipeline() && createDisplayPipeline();
    }

    bool DamagedHelmetSample::createMeshPipeline()
    {
        const auto& material = m_model.material_factors;
        const bool transparent = material.alpha_mode == KERA_GLTF_ALPHA_BLEND;

        const auto mesh_pipeline = m_renderer.createPipeline({
            .shader_program = m_mesh_shader_program,
            .vertex_input = vertexLayout<GltfVertex>(),
            .render_target = m_scene_render_target,
            .cull_mode = material.double_sided ? ECullModeKind::NONE : ECullModeKind::BACK,
            .front_face = EFrontFaceKind::CLOCKWISE,
            .blend_mode = transparent ? EBlendModeKind::ALPHA : EBlendModeKind::OPAQUE,
            .depth_test = true,
            .depth_write = !transparent,
            .debug_name = stringView("DamagedHelmet Mesh Pipeline"),
        });

        if (!mesh_pipeline)
        {
            sampleLogError(mesh_pipeline.error().message());
            return false;
        }

        m_mesh_pipeline = *mesh_pipeline;

        // Each in-flight frame binds its own uniform slot, but shares the material textures.
        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_uniform_buffer.handle);

        m_mesh_descriptor_sets.clear();
        m_mesh_descriptor_sets.reserve(ring_info.slot_count);

        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            DescriptorSetHandle descriptor_set = m_renderer.createDescriptorSet(m_mesh_pipeline);
            if (!descriptor_set.isValid())
            {
                return false;
            }

            m_mesh_descriptor_sets.push_back(descriptor_set);

            auto writer = m_renderer.updateDescriptors(descriptor_set);
            writer.uniformSlot(damagedHelmetShader::kHelmetParams, m_uniform_buffer, slot);
            helmet::bindMaterialTextures(writer, m_model);

            if (!checkDescriptorUpdate(writer))
            {
                return false;
            }
        }

        return true;
    }

    bool DamagedHelmetSample::createDisplayPipeline()
    {
        const auto display_pipeline = m_renderer.createPipeline({
            .shader_program = m_display_shader_program,
            .vertex_input = vertexLayout<FullscreenTriangleVertex>(),
            .cull_mode = ECullModeKind::NONE,
            .debug_name = stringView("DamagedHelmet Display Pipeline"),
        });

        if (!display_pipeline)
        {
            sampleLogError(display_pipeline.error().message());
            return false;
        }

        m_display_pipeline = *display_pipeline;

        m_display_descriptor_set = m_renderer.createDescriptorSet(m_display_pipeline);
        if (!m_display_descriptor_set.isValid())
        {
            return false;
        }

        auto writer = m_renderer.updateDescriptors(m_display_descriptor_set);
        writer.sampledImage(damagedHelmetShader::kSceneTexture, m_scene_texture);
        writer.sampler(helmet::kMaterialSampler, m_model.material_sampler);

        return checkDescriptorUpdate(writer);
    }

    void DamagedHelmetSample::update(float delta_time)
    {
        if (m_initialized)
        {
            m_elapsed_time += delta_time;
        }
    }

    void DamagedHelmetSample::resize(Extent2D extent)
    {
        if (extent == m_render_extent || extent.width == 0 || extent.height == 0)
        {
            return;
        }

        if (!recreateRenderResources(extent))
        {
            sampleLogError("Failed to resize DamagedHelmet render resources.");
            m_initialized = false;
        }
    }

    DamagedHelmetSample::HelmetUniforms DamagedHelmetSample::frameUniforms() const
    {
        HelmetUniforms uniforms{};
        const float yaw = m_fixed_yaw ? m_initial_yaw_radians : m_initial_yaw_radians + m_elapsed_time * 0.25f;
        helmet::setTransforms(uniforms, m_model, m_render_extent, yaw);
        helmet::setMaterial(uniforms, m_model.material_factors);
        helmet::setLighting(uniforms, m_debug_view);
        return uniforms;
    }

    void DamagedHelmetSample::drawScene(RenderPassRecording& pass, FrameHandle frame)
    {
        if (!m_renderer.uploadUniformBuffer(m_uniform_buffer, frame, frameUniforms()))
        {
            sampleLogError("Failed to upload DamagedHelmet uniforms.");
            return;
        }

        const uint32_t slot = m_renderer.getUniformRingBufferSlot(m_uniform_buffer.handle, frame);
        if (slot >= m_mesh_descriptor_sets.size())
        {
            sampleLogError("Invalid helmet uniform ring slot.");
            return;
        }

        pass.bindPipeline(m_mesh_pipeline);
        pass.bindVertexBuffer(m_model.vertex_buffer);
        pass.bindIndexBuffer(m_model.index_buffer, static_cast<EIndexFormat>(m_model.index_format));
        pass.bindDescriptorSet(m_mesh_descriptor_sets[slot]);
        pass.drawIndexed(m_model.index_count);
    }

    void DamagedHelmetSample::render(RenderContext& context)
    {
        if (!m_initialized)
        {
            return;
        }

        if (!m_mesh_pipeline.isValid() || !m_display_pipeline.isValid() || !m_scene_render_target.isValid() ||
            m_mesh_descriptor_sets.empty() || !m_display_descriptor_set.isValid())
        {
            sampleLogWarning("Render called before DamagedHelmet resources were initialized.");
            return;
        }

        // Render into a sampleable color texture, then display it on the backbuffer.
        context.recordTexture(m_scene_render_target, getClearColor(),
                              [this, frame = context.frame()](RenderPassRecording& pass) { drawScene(pass, frame); });

        context.recordBackbuffer(getClearColor(),
                                 [this](RenderPassRecording& pass)
                                 {
                                     pass.bindPipeline(m_display_pipeline);
                                     pass.bindDescriptorSet(m_display_descriptor_set);
                                     pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer});
                                 });
    }

    ClearColorValue DamagedHelmetSample::getClearColor() const
    {
        return {0.9f, 0.9f, 0.88f, 1.0f};
    }

    void DamagedHelmetSample::destroyRenderResources()
    {
        if (m_display_descriptor_set.isValid())
        {
            m_renderer.destroyDescriptorSet(m_display_descriptor_set);
            m_display_descriptor_set = {};
        }
        for (DescriptorSetHandle descriptor_set : m_mesh_descriptor_sets)
        {
            if (descriptor_set.isValid())
            {
                m_renderer.destroyDescriptorSet(descriptor_set);
            }
        }

        m_mesh_descriptor_sets.clear();

        if (m_display_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_display_pipeline);
            m_display_pipeline = {};
        }

        if (m_mesh_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_mesh_pipeline);
            m_mesh_pipeline = {};
        }

        if (m_scene_render_target.isValid())
        {
            m_renderer.destroyRenderTarget(m_scene_render_target);
            m_scene_render_target = {};
        }

        if (m_scene_depth_texture.isValid())
        {
            m_renderer.destroyTexture(m_scene_depth_texture);
            m_scene_depth_texture = {};
        }

        if (m_scene_texture.isValid())
        {
            m_renderer.destroyTexture(m_scene_texture);
            m_scene_texture = {};
        }
    }

    void DamagedHelmetSample::destroyLoadedResources()
    {
        if (m_uniform_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_uniform_buffer);
            m_uniform_buffer = {};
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
        m_renderer.destroyGltfModel(m_model);
    }

    void DamagedHelmetSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        m_initialized = false;

        destroyRenderResources();
        destroyLoadedResources();

        if (m_display_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_display_shader_program);
            m_display_shader_program = {};
        }

        if (m_mesh_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_mesh_shader_program);
            m_mesh_shader_program = {};
        }
    }

}  // namespace kera
