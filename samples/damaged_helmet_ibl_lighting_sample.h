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
        using HelmetUniforms = DamagedHelmetIBLUniforms;

        bool createShaderPrograms();
        bool loadGltfModelResources();
        bool loadIblEnvironmentResources();
        bool createFullscreenGeometry();
        bool recreateRenderResources(Extent2D extent);
        bool createMeshPipeline();
        bool createDisplayPipeline();
        bool createSkyboxPipeline();
        HelmetUniforms frameUniforms() const;
        void setEnvironmentLighting(HelmetUniforms& uniforms) const;
        void drawScene(RenderPassRecording& pass, FrameHandle frame);
        void destroyRenderResources();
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
        TextureHandle m_scene_texture;
        TextureHandle m_scene_depth_texture;
        RenderTargetHandle m_scene_render_target;
        GraphicsPipelineHandle m_mesh_pipeline;
        GraphicsPipelineHandle m_display_pipeline;
        GraphicsPipelineHandle m_skybox_pipeline;
        std::vector<DescriptorSetHandle> m_mesh_descriptor_sets;
        std::vector<DescriptorSetHandle> m_skybox_descriptor_sets;
        DescriptorSetHandle m_display_descriptor_set;
        Extent2D m_render_extent;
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
