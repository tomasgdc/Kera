// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "damaged_helmet_ibl_lighting_sample.h"

#include "damaged_helmet_uniforms.h"
#include "render_context.h"
#include "sample_utils.h"

#include <iterator>
#include <string>
#include <utility>

namespace kera
{
    namespace
    {

        namespace damagedHelmetIblShader
        {
            constexpr const char* kPath = "shaders/damaged_helmet_ibl.slang";
            constexpr const char* kMeshVertexEntryPoint = "helmetVertexMain";
            constexpr const char* kMeshFragmentEntryPoint = "helmetFragmentMain";
            constexpr const char* kFullscreenVertexEntryPoint = "fullscreenVertexMain";
            constexpr const char* kFullscreenFragmentEntryPoint = "fullscreenFragmentMain";
            constexpr const char* kSkyboxVertexEntryPoint = "skyboxVertexMain";
            constexpr const char* kSkyboxFragmentEntryPoint = "skyboxFragmentMain";
            constexpr const char* kHelmetParams = "helmetParams";
            constexpr const char* kSceneTexture = "sceneTexture";
            constexpr const char* kSkyboxTexture = "skyboxTexture";
            constexpr const char* kSkyboxSampler = "skyboxSampler";
            constexpr const char* kEnvironmentTexture = "environmentTexture";
            constexpr const char* kEnvironmentSampler = "environmentSampler";
        }  // namespace damagedHelmetIblShader

        constexpr uint32_t kUniformRingSlots = 3;
        constexpr uint32_t kMaxDamagedHelmetDebugView = 11;
    }  // namespace

    DamagedHelmetIBLLightingSample::DamagedHelmetIBLLightingSample(Renderer& renderer)
        : Sample("Damaged Helmet IBL Lighting"), m_renderer(renderer)
    {
    }

    DamagedHelmetIBLLightingSample::DamagedHelmetIBLLightingSample(Renderer& renderer, uint32_t debug_view)
        : Sample("Damaged Helmet IBL Lighting")
        , m_renderer(renderer)
        , m_debug_view(debug_view <= kMaxDamagedHelmetDebugView ? debug_view : 0)
    {
    }

    DamagedHelmetIBLLightingSample::DamagedHelmetIBLLightingSample(Renderer& renderer, uint32_t debug_view,
                                                                   bool fixed_yaw, float yaw_radians)
        : Sample("Damaged Helmet IBL Lighting")
        , m_renderer(renderer)
        , m_initial_yaw_radians(fixed_yaw ? yaw_radians : 2.2f)
        , m_debug_view(debug_view <= kMaxDamagedHelmetDebugView ? debug_view : 0)
        , m_fixed_yaw(fixed_yaw)
    {
    }

    void DamagedHelmetIBLLightingSample::initialize()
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

        if (!loadIblEnvironmentResources())
        {
            sampleLogError("Failed to load DamagedHelmet IBL environment resources.");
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

    bool DamagedHelmetIBLLightingSample::createShaderPrograms()
    {
        const auto mesh_shader =
            m_renderer.loadShader(damagedHelmetIblShader::kPath, damagedHelmetIblShader::kMeshVertexEntryPoint,
                                  damagedHelmetIblShader::kMeshFragmentEntryPoint);

        if (!mesh_shader)
        {
            sampleLogError(mesh_shader.error().message());
            return false;
        }

        m_mesh_shader_program = *mesh_shader;

        if (!validateSampleUniform<HelmetUniforms>(m_renderer, m_mesh_shader_program,
                                                   damagedHelmetIblShader::kHelmetParams))
        {
            return false;
        }

        const auto display_shader =
            m_renderer.loadShader(damagedHelmetIblShader::kPath, damagedHelmetIblShader::kFullscreenVertexEntryPoint,
                                  damagedHelmetIblShader::kFullscreenFragmentEntryPoint);

        if (!display_shader)
        {
            sampleLogError(display_shader.error().message());
            return false;
        }

        m_display_shader_program = *display_shader;

        const auto skybox_shader =
            m_renderer.loadShader(damagedHelmetIblShader::kPath, damagedHelmetIblShader::kSkyboxVertexEntryPoint,
                                  damagedHelmetIblShader::kSkyboxFragmentEntryPoint);

        if (!skybox_shader)
        {
            sampleLogError(skybox_shader.error().message());
            return false;
        }

        m_skybox_shader_program = *skybox_shader;

        return validateSampleUniform<HelmetUniforms>(m_renderer, m_skybox_shader_program,
                                                     damagedHelmetIblShader::kHelmetParams);
    }

    bool DamagedHelmetIBLLightingSample::loadGltfModelResources()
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

    bool DamagedHelmetIBLLightingSample::loadIblEnvironmentResources()
    {
        const std::string ibl_base_path =
            resolveSampleAssetPath("assets/ibl/autum_field_puresky/generated/generated_ibl.ktx");

        const std::string skybox_path =
            resolveSampleAssetPath("assets/ibl/autum_field_puresky/generated/generated_skybox.ktx");

        const std::string spherical_harmonics_path =
            resolveSampleAssetPath("assets/ibl/autum_field_puresky/generated/sh.txt");

        if (!m_renderer.loadIblEnvironment(
                {
                    .ibl_ktx_path = sampleStringView(ibl_base_path),
                    .skybox_ktx_path = sampleStringView(skybox_path),
                    .spherical_harmonics_path = sampleStringView(spherical_harmonics_path),
                    .debug_name = stringView("DamagedHelmet IBL Environment"),
                },
                m_ibl_environment))
        {
            sampleLogError("DamagedHelmet IBL environment load failed.");
            return false;
        }

        return true;
    }

    bool DamagedHelmetIBLLightingSample::createFullscreenGeometry()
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

    bool DamagedHelmetIBLLightingSample::recreateRenderResources(Extent2D extent)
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

    bool DamagedHelmetIBLLightingSample::createRenderResources(Extent2D extent, RenderResources& resources)
    {
        resources.scene_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::RGBA8,
            .render_target = true,
            .sampled = true,
            .debug_name = stringView("DamagedHelmet Scene Texture"),
        });

        resources.scene_depth_texture = m_renderer.createTexture({
            .width = extent.width,
            .height = extent.height,
            .format = ETextureFormat::DEPTH32,
            .render_target = true,
            .sampled = false,
            .depth_stencil = true,
            .debug_name = stringView("DamagedHelmet Depth Texture"),
        });

        if (!resources.scene_texture.isValid() || !resources.scene_depth_texture.isValid())
        {
            return false;
        }

        resources.scene_render_target = m_renderer.createRenderTarget({
            .color_texture = resources.scene_texture,
            .depth_texture = resources.scene_depth_texture,
            .debug_name = stringView("DamagedHelmet Render Target"),
        });

        if (!resources.scene_render_target.isValid())
        {
            return false;
        }

        if (!createMeshPipeline(resources))
        {
            return false;
        }

        if (!createDisplayPipeline(resources))
        {
            return false;
        }

        return createSkyboxPipeline(resources);
    }

    bool DamagedHelmetIBLLightingSample::createMeshPipeline(RenderResources& resources)
    {
        const auto& material = m_model.material_factors;
        const bool transparent = material.alpha_mode == KERA_GLTF_ALPHA_BLEND;

        const auto mesh_pipeline = m_renderer.createPipeline({
            .shader_program = m_mesh_shader_program,
            .vertex_input = vertexLayout<GltfVertex>(),
            .render_target = resources.scene_render_target,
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

        resources.mesh_pipeline = *mesh_pipeline;

        // Each in-flight frame binds its own uniform slot, but shares the material textures.
        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_uniform_buffer.handle);

        resources.mesh_descriptor_sets.clear();
        resources.mesh_descriptor_sets.reserve(ring_info.slot_count);

        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            DescriptorSetHandle descriptor_set = m_renderer.createDescriptorSet(resources.mesh_pipeline);
            if (!descriptor_set.isValid())
            {
                return false;
            }

            resources.mesh_descriptor_sets.push_back(descriptor_set);

            auto writer = m_renderer.updateDescriptors(descriptor_set);
            writer.uniformSlot(damagedHelmetIblShader::kHelmetParams, m_uniform_buffer, slot);
            helmet::bindMaterialTextures(writer, m_model);

            writer.sampledImage(damagedHelmetIblShader::kEnvironmentTexture, m_ibl_environment.ibl_texture);
            writer.sampler(damagedHelmetIblShader::kEnvironmentSampler, m_ibl_environment.sampler);

            if (!checkDescriptorUpdate(writer))
            {
                return false;
            }
        }

        return true;
    }

    bool DamagedHelmetIBLLightingSample::createDisplayPipeline(RenderResources& resources)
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

        resources.display_pipeline = *display_pipeline;

        resources.display_descriptor_set = m_renderer.createDescriptorSet(resources.display_pipeline);

        if (!resources.display_descriptor_set.isValid())
        {
            return false;
        }

        auto writer = m_renderer.updateDescriptors(resources.display_descriptor_set);
        writer.sampledImage(damagedHelmetIblShader::kSceneTexture, resources.scene_texture);
        writer.sampler(helmet::kMaterialSampler, m_model.material_sampler);

        return checkDescriptorUpdate(writer);
    }

    bool DamagedHelmetIBLLightingSample::createSkyboxPipeline(RenderResources& resources)
    {
        const auto skybox_pipeline = m_renderer.createPipeline({
            .shader_program = m_skybox_shader_program,
            .vertex_input = vertexLayout<FullscreenTriangleVertex>(),
            .render_target = resources.scene_render_target,
            .cull_mode = ECullModeKind::NONE,
            .depth_test = false,
            .depth_write = false,
            .debug_name = stringView("DamagedHelmet Skybox Pipeline"),
        });

        if (!skybox_pipeline)
        {
            sampleLogError(skybox_pipeline.error().message());
            return false;
        }

        resources.skybox_pipeline = *skybox_pipeline;

        const auto ring_info = m_renderer.getUniformRingBufferInfo(m_uniform_buffer.handle);
        resources.skybox_descriptor_sets.clear();
        resources.skybox_descriptor_sets.reserve(ring_info.slot_count);

        for (uint32_t slot = 0; slot < ring_info.slot_count; ++slot)
        {
            DescriptorSetHandle descriptor_set = m_renderer.createDescriptorSet(resources.skybox_pipeline);
            if (!descriptor_set.isValid())
            {
                return false;
            }

            resources.skybox_descriptor_sets.push_back(descriptor_set);

            auto writer = m_renderer.updateDescriptors(descriptor_set);
            writer.uniformSlot(damagedHelmetIblShader::kHelmetParams, m_uniform_buffer, slot);
            writer.sampledImage(damagedHelmetIblShader::kSkyboxTexture, m_ibl_environment.skybox_texture);
            writer.sampler(damagedHelmetIblShader::kSkyboxSampler, m_ibl_environment.sampler);

            if (!checkDescriptorUpdate(writer))
            {
                return false;
            }
        }

        return true;
    }

    void DamagedHelmetIBLLightingSample::update(float delta_time)
    {
        if (m_initialized)
        {
            m_elapsed_time += delta_time;
        }
    }

    void DamagedHelmetIBLLightingSample::resize(Extent2D extent)
    {
        if (extent == m_render_extent || extent.width == 0 || extent.height == 0)
        {
            return;
        }

        if (!recreateRenderResources(extent))
        {
            sampleLogError("Failed to resize DamagedHelmet render resources.");
        }
    }

    DamagedHelmetIBLLightingSample::HelmetUniforms DamagedHelmetIBLLightingSample::frameUniforms() const
    {
        HelmetUniforms uniforms{};
        const float yaw = m_fixed_yaw ? m_initial_yaw_radians : m_initial_yaw_radians + m_elapsed_time * 0.25f;
        helmet::setTransforms(uniforms, m_model, m_render_extent, yaw);
        helmet::setMaterial(uniforms, m_model.material_factors);
        helmet::setLighting(uniforms, m_debug_view);

        setEnvironmentLighting(uniforms);
        return uniforms;
    }

    void DamagedHelmetIBLLightingSample::setEnvironmentLighting(HelmetUniforms& uniforms) const
    {
        // Reconstruct a world-space ray from each fullscreen skybox pixel.
        uniforms.inverse_view = glm::inverse(uniforms.view);
        uniforms.inverse_projection = glm::inverse(uniforms.projection);

        // Specular reflections use prefiltered mip levels; diffuse light uses nine spherical harmonics.
        uniforms.padding2.y = static_cast<float>(m_ibl_environment.ibl_mip_levels);
        uniforms.padding2.z = static_cast<float>(m_ibl_environment.skybox_mip_levels);
        const auto& coefficients = m_ibl_environment.spherical_harmonics.coefficients;
        for (size_t i = 0; i < std::size(uniforms.sh_coefficient); ++i)
        {
            uniforms.sh_coefficient[i] = glm::vec4(glm::make_vec3(coefficients[i]), 0.0f);
        }
    }

    bool DamagedHelmetIBLLightingSample::drawScene(RenderPassRecording& pass, uint32_t slot)
    {
        // Draw the background without writing depth, then let the mesh cover it.
        if (!pass.bindPipeline(m_resources.skybox_pipeline))
        {
            return false;
        }

        if (!pass.bindDescriptorSet(m_resources.skybox_descriptor_sets[slot]))
        {
            return false;
        }

        if (!pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer}))
        {
            return false;
        }

        if (!pass.bindPipeline(m_resources.mesh_pipeline))
        {
            return false;
        }

        if (!pass.bindVertexBuffer(m_model.vertex_buffer))
        {
            return false;
        }

        if (!pass.bindIndexBuffer(m_model.index_buffer, static_cast<EIndexFormat>(m_model.index_format)))
        {
            return false;
        }

        if (!pass.bindDescriptorSet(m_resources.mesh_descriptor_sets[slot]))
        {
            return false;
        }

        const bool drawn = pass.drawIndexed(m_model.index_count);
        return drawn;
    }

    void DamagedHelmetIBLLightingSample::render(RenderContext& context)
    {
        if (!m_initialized)
        {
            return;
        }

        if (!m_resources.mesh_pipeline.isValid() || !m_resources.display_pipeline.isValid() ||
            !m_resources.scene_render_target.isValid() || m_resources.mesh_descriptor_sets.empty() ||
            !m_resources.display_descriptor_set.isValid())
        {
            sampleLogWarning("Render called before DamagedHelmet resources were initialized.");
            return;
        }

        if (!m_renderer.uploadUniformBuffer(m_uniform_buffer, context.frame(), frameUniforms()))
        {
            sampleLogError("Failed to upload DamagedHelmet uniforms.");
            return;
        }

        const uint32_t slot = m_renderer.getUniformRingBufferSlot(m_uniform_buffer.handle, context.frame());
        if (slot >= m_resources.mesh_descriptor_sets.size() || slot >= m_resources.skybox_descriptor_sets.size())
        {
            sampleLogError("Invalid helmet uniform ring slot.");
            return;
        }

        // The display pass samples the color written by the scene pass.
        if (!context.recordTexture(m_resources.scene_render_target, getClearColor(),
                                   [this, slot](RenderPassRecording& pass) { return drawScene(pass, slot); }))
        {
            return;
        }

        context.recordBackbuffer(getClearColor(),
                                 [this](RenderPassRecording& pass)
                                 {
                                     pass.bindPipeline(m_resources.display_pipeline);
                                     pass.bindDescriptorSet(m_resources.display_descriptor_set);
                                     pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer});
                                 });
    }

    ClearColorValue DamagedHelmetIBLLightingSample::getClearColor() const
    {
        return {0.9f, 0.9f, 0.88f, 1.0f};
    }

    void DamagedHelmetIBLLightingSample::destroyRenderResources(RenderResources& resources)
    {
        if (resources.display_descriptor_set.isValid())
        {
            m_renderer.destroyDescriptorSet(resources.display_descriptor_set);
            resources.display_descriptor_set = {};
        }

        for (DescriptorSetHandle descriptor_set : resources.mesh_descriptor_sets)
        {
            if (descriptor_set.isValid())
            {
                m_renderer.destroyDescriptorSet(descriptor_set);
            }
        }

        for (DescriptorSetHandle descriptor_set : resources.skybox_descriptor_sets)
        {
            if (descriptor_set.isValid())
            {
                m_renderer.destroyDescriptorSet(descriptor_set);
            }
        }

        resources.mesh_descriptor_sets.clear();
        resources.skybox_descriptor_sets.clear();

        if (resources.display_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(resources.display_pipeline);
            resources.display_pipeline = {};
        }

        if (resources.mesh_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(resources.mesh_pipeline);
            resources.mesh_pipeline = {};
        }

        if (resources.skybox_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(resources.skybox_pipeline);
            resources.skybox_pipeline = {};
        }

        if (resources.scene_render_target.isValid())
        {
            m_renderer.destroyRenderTarget(resources.scene_render_target);
            resources.scene_render_target = {};
        }

        if (resources.scene_depth_texture.isValid())
        {
            m_renderer.destroyTexture(resources.scene_depth_texture);
            resources.scene_depth_texture = {};
        }

        if (resources.scene_texture.isValid())
        {
            m_renderer.destroyTexture(resources.scene_texture);
            resources.scene_texture = {};
        }
    }

    void DamagedHelmetIBLLightingSample::destroyLoadedResources()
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
        m_renderer.destroyIblEnvironment(m_ibl_environment);
    }

    void DamagedHelmetIBLLightingSample::cleanup()
    {
        sampleLogInfo("Cleaning up " + std::string(getName()));
        m_initialized = false;

        destroyRenderResources(m_resources);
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
