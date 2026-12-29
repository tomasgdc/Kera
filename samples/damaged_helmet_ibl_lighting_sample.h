// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"
#include "sample_utils.h"
#include "samples.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace kera
{

    struct DamagedHelmetIBLUniforms
    {
        glm::mat4 model;
        glm::mat4 view;
        glm::mat4 projection;
        glm::mat4 inverse_view;
        glm::mat4 inverse_projection;
        glm::vec4 camera_position;
        glm::vec4 light_direction_ambient;
        glm::vec4 base_color_factor;
        glm::vec4 emissive_factor_normal_scale;
        glm::vec4 metallic_roughness_occlusion;
        glm::vec4 alpha_mode_cutoff_reflection_exposure;
        glm::vec4 debug_view_gamma;
        glm::vec4 padding2;
        glm::vec4 sh_coefficient[9];
    };

    class DamagedHelmetIBLLightingSample : public Sample
    {
    public:
        explicit DamagedHelmetIBLLightingSample(Renderer& renderer);
        DamagedHelmetIBLLightingSample(Renderer& renderer, uint32_t debug_view);
        DamagedHelmetIBLLightingSample(Renderer& renderer, uint32_t debug_view, bool fixed_yaw, float yaw_radians);

        void initialize() override;
        void update(float delta_time) override;
        void resize(Extent2D extent) override;
        void render(RenderContext& context) override;
        void cleanup() override;
        ClearColorValue getClearColor() const override;

    private:
        struct RenderResources
        {
            TextureHandle scene_texture{};
            TextureHandle scene_depth_texture{};
            RenderTargetHandle scene_render_target{};
            GraphicsPipelineHandle mesh_pipeline{};
            GraphicsPipelineHandle display_pipeline{};
            GraphicsPipelineHandle skybox_pipeline{};
            std::vector<DescriptorSetHandle> mesh_descriptor_sets{};
            std::vector<DescriptorSetHandle> skybox_descriptor_sets{};
            DescriptorSetHandle display_descriptor_set{};
        };

        using HelmetUniforms = DamagedHelmetIBLUniforms;

        bool createShaderPrograms();
        bool loadGltfModelResources();
        bool loadIblEnvironmentResources();
        bool createFullscreenGeometry();
        bool recreateRenderResources(Extent2D extent);
        bool createRenderResources(Extent2D extent, RenderResources& resources);
        bool createMeshPipeline(RenderResources& resources);
        bool createDisplayPipeline(RenderResources& resources);
        bool createSkyboxPipeline(RenderResources& resources);
        HelmetUniforms frameUniforms() const;
        void setEnvironmentLighting(HelmetUniforms& uniforms) const;
        bool drawScene(RenderPassRecording& pass, uint32_t slot);
        void destroyRenderResources(RenderResources& resources);
        void destroyLoadedResources();

        Renderer& m_renderer;
        ShaderProgramHandle m_mesh_shader_program;
        ShaderProgramHandle m_display_shader_program;
        ShaderProgramHandle m_skybox_shader_program;
        GltfLoadedModel m_model;
        IblEnvironment m_ibl_environment;
        VertexBuffer<FullscreenTriangleVertex> m_fullscreen_vertex_buffer;
        IndexBuffer<uint16_t> m_fullscreen_index_buffer;
        UniformBuffer<HelmetUniforms> m_uniform_buffer;
        RenderResources m_resources;
        Extent2D m_render_extent{};
        float m_elapsed_time = 0.0f;
        float m_initial_yaw_radians = 2.2f;
        uint32_t m_debug_view = 0;
        bool m_fixed_yaw = false;
        bool m_initialized = false;
    };

}  // namespace kera

KERA_STRUCT(kera::DamagedHelmetIBLUniforms,
    KERA_MEMBER(model),
    KERA_MEMBER(view),
    KERA_MEMBER(projection),
    KERA_MEMBER_AS(inverse_view, "inverseView"),
    KERA_MEMBER_AS(inverse_projection, "inverseProjection"),
    KERA_MEMBER_AS(camera_position, "cameraPosition"),
    KERA_MEMBER_AS(light_direction_ambient, "lightDirectionAmbient"),
    KERA_MEMBER_AS(base_color_factor, "baseColorFactor"),
    KERA_MEMBER_AS(emissive_factor_normal_scale, "emissiveFactorNormalScale"),
    KERA_MEMBER_AS(metallic_roughness_occlusion, "metallicRoughnessOcclusion"),
    KERA_MEMBER_AS(alpha_mode_cutoff_reflection_exposure, "alphaModeCutoffReflectionExposure"),
    KERA_MEMBER_AS(debug_view_gamma, "debugViewGamma"),
    KERA_MEMBER(padding2),
    KERA_MEMBER_AS(sh_coefficient, "shCoefficients")
);
