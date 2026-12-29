// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "kera/renderer/api.h"
#include "sample_utils.h"
#include "samples.h"

#include <array>
#include <string>
#include <vector>

namespace kera
{
    class MultiPassRenderingSample final : public Sample
    {
    public:
        MultiPassRenderingSample(Renderer& renderer, bool capture_smoke, bool capture_after_resize_smoke,
                                 AttachmentPlaygroundConfig config, bool reconfigure_smoke, bool performance_smoke,
                                 float sun_orbit_phase_radians = 0.0f, bool sun_orbit_enabled = true);

        void initialize() override;
        void update(float delta_time) override;
        void resize(Extent2D extent) override;
        void render(RenderContext& context) override;
        void drawUi() override;
        void cleanup() override;

    private:
        enum class SceneMode
        {
            SHADOW,
            MAIN,
            MSAA_REFERENCE,
            SHADOW_COMPARISON_ACTIVE,
            SHADOW_COMPARISON_REFERENCE,
        };

        enum class AttachmentPassTimingScope : uint32_t
        {
            SHADOW_MAP = 1,
            SHADOW_REFERENCE = 2,
            MAIN_SCENE = 3,
            MAIN_SCENE_RESOLVE = 4,
            MSAA_REFERENCE = 5,
            SHADOW_LENS_ACTIVE = 6,
            SHADOW_LENS_ACTIVE_RESOLVE = 7,
            SHADOW_LENS_REFERENCE = 8,
            SHADOW_LENS_REFERENCE_RESOLVE = 9,
            BACKBUFFER_COMPOSITE = 10,
            COUNT = 11,
        };

        struct AttachmentPipelines
        {
            GraphicsPipelineHandle scene;
            GraphicsPipelineHandle sponza_scene;
            GraphicsPipelineHandle sponza_scene_double_sided;
            GraphicsPipelineHandle msaa_reference_scene;
            GraphicsPipelineHandle msaa_reference_sponza_scene;
            GraphicsPipelineHandle msaa_reference_sponza_scene_double_sided;
        };

        struct AttachmentResources
        {
            TextureHandle scene;
            TextureHandle scene_msaa;
            TextureHandle scene_depth;
            TextureHandle shadow;
            TextureHandle shadow_comparison_reference;
            TextureHandle shadow_comparison_active_scene;
            TextureHandle shadow_comparison_active_scene_msaa;
            TextureHandle shadow_comparison_active_scene_depth;
            TextureHandle shadow_comparison_scene_msaa;
            TextureHandle shadow_comparison_scene_depth;
            TextureHandle msaa_reference_scene;
            TextureHandle msaa_reference_scene_depth;
            DescriptorSetHandle scene_descriptor_set;
            DescriptorSetHandle composite_descriptor_set;
            DescriptorSetHandle shadow_preview_descriptor_set;
            DescriptorSetHandle shadow_inset_descriptor_set;
            DescriptorSetHandle msaa_reference_scene_descriptor_set;
            DescriptorSetHandle shadow_comparison_scene_descriptor_set;
            DescriptorSetHandle msaa_comparison_descriptor_set;
            DescriptorSetHandle shadow_comparison_descriptor_set;
            std::vector<DescriptorSetHandle> sponza_scene_descriptor_sets;
            std::vector<DescriptorSetHandle> sponza_scene_double_sided_descriptor_sets;
            std::vector<DescriptorSetHandle> msaa_reference_sponza_scene_descriptor_sets;
            std::vector<DescriptorSetHandle> msaa_reference_sponza_scene_double_sided_descriptor_sets;
            std::vector<DescriptorSetHandle> shadow_comparison_active_sponza_scene_descriptor_sets;
            std::vector<DescriptorSetHandle> shadow_comparison_active_sponza_scene_double_sided_descriptor_sets;
            std::vector<DescriptorSetHandle> shadow_comparison_sponza_scene_descriptor_sets;
            std::vector<DescriptorSetHandle> shadow_comparison_sponza_scene_double_sided_descriptor_sets;
            std::vector<DescriptorSetHandle> sponza_shadow_descriptor_sets;
            std::vector<DescriptorSetHandle> sponza_shadow_double_sided_descriptor_sets;
        };

        // Frame execution, in recording order.
        bool recordFrame(RenderContext& context);
        bool prepareFrame(FrameHandle frame);
        bool renderShadowMaps(FrameHandle frame);
        bool renderMainScene(FrameHandle frame);
        bool renderComparisons(FrameHandle frame);
        bool compositeToBackbuffer(RenderContext& context);
        bool scheduleCapture(FrameHandle frame);

        // Pass recording and per-draw bindings.
        bool renderPass(FrameHandle frame, SceneMode mode, AttachmentPassTimingScope scope, TextureHandle depth,
                        TextureHandle color = {});
        bool resolveScene(FrameHandle frame, AttachmentPassTimingScope scope, TextureHandle source,
                          TextureHandle destination);
        bool showShadowComparison() const;
        void drawComposite(RenderPassRecording& pass);
        bool uploadSponzaUniforms(FrameHandle frame);

        struct SponzaBindings
        {
            GraphicsPipelineHandle pipeline;
            const std::vector<DescriptorSetHandle>& sets;
        };
        SponzaBindings sponzaBindings(SceneMode mode, bool double_sided) const;
        bool drawSponzaScene(FrameHandle frame, SceneMode mode);
        void drawProceduralScene(FrameHandle frame, SceneMode mode);

        // Pipeline, attachment and descriptor lifetime.
        bool loadProgram(ShaderProgramHandle& program, const char* vertex, const char* fragment, const char* name);
        bool initializeResources();
        bool createShaderPrograms();
        bool loadSponzaSceneIfAvailable();
        bool createGeometry();
        bool createFullscreenPipeline(GraphicsPipelineHandle& target, ShaderProgramHandle program, const char* name);
        bool createPipelines();
        bool createSponzaShadowPipeline(GraphicsPipelineHandle& target, const char* debug_name);
        bool createSponzaPipelines();
        bool createAttachmentPipelines(KeraAttachmentSampleCount sample_count, AttachmentPipelines& pipelines);
        bool createMsaaReferenceAttachmentPipelines(AttachmentPipelines& pipelines);
        bool recreateAttachmentResources(Extent2D extent);
        bool createPassTexture(TextureHandle& target, Extent2D extent, KeraTextureFormat format, uint32_t usage,
                               KeraAttachmentSampleCount samples, const char* name);
        bool createComparisonTextures(Extent2D extent, KeraAttachmentSampleCount sample_count, bool shadow_comparison,
                                      AttachmentResources& resources);
        bool createSceneTextures(Extent2D extent, KeraAttachmentSampleCount sample_count, uint32_t shadow_resolution,
                                 AttachmentResources& resources);
        bool buildAttachmentResources(Extent2D extent, KeraAttachmentSampleCount sample_count,
                                      const AttachmentPlaygroundConfig& config, AttachmentPipelines& pipelines,
                                      AttachmentResources& resources);
        bool createSceneDescriptor(const AttachmentPipelines& pipelines, AttachmentResources& resources);
        bool createMsaaReferenceSceneDescriptor(const AttachmentPipelines& pipelines, AttachmentResources& resources);
        bool createShadowComparisonSceneDescriptor(const AttachmentPipelines& pipelines,
                                                   AttachmentResources& resources);
        bool createSponzaSceneSets(uint32_t slot_count, GraphicsPipelineHandle pipeline,
                                   std::vector<DescriptorSetHandle>& sets,
                                   const std::vector<BufferHandle>& uniform_buffers, TextureHandle shadow_texture);
        bool createSponzaShadowSets(uint32_t slot_count, GraphicsPipelineHandle pipeline,
                                    std::vector<DescriptorSetHandle>& sets);
        bool createSponzaDescriptors(const AttachmentPipelines& pipelines, AttachmentResources& resources);
        bool createCompositeDescriptor(AttachmentResources& resources);
        bool createShadowPreviewDescriptor(AttachmentResources& resources);
        bool createShadowInsetDescriptor(AttachmentResources& resources);
        bool createMsaaComparisonDescriptor(AttachmentResources& resources);
        bool createShadowComparisonDescriptor(AttachmentResources& resources);
        bool applyPendingConfiguration();
        bool applyAttachmentConfiguration(Extent2D extent, const AttachmentPlaygroundConfig& config,
                                          bool wait_for_idle);
        KeraAttachmentSampleCount selectAttachmentSampleCount(Extent2D extent, const AttachmentPlaygroundConfig& config,
                                                              AttachmentPipelines& pipelines,
                                                              AttachmentResources& resources);
        bool destroyDescriptorSets(std::vector<DescriptorSetHandle>& sets);
        bool destroyAttachmentResources(AttachmentResources& resources);
        bool destroyAttachmentPipelines(AttachmentPipelines& pipelines);
        void destroySponzaResources();

        // Playground controls, timing and capture checks.
        void drawConfigurationControls();
        void drawConfigurationStatus();
        void drawGpuTimings();
        bool beginPerformanceTimingScope(FrameHandle frame, AttachmentPassTimingScope scope);
        bool endPerformanceTimingScope(FrameHandle frame, AttachmentPassTimingScope scope);
        void pollPerformanceTiming();
        bool verifyCapture();

        Renderer& m_renderer;
        ShaderProgramHandle m_scene_shader_program;
        ShaderProgramHandle m_shadow_shader_program;
        ShaderProgramHandle m_composite_shader_program;
        ShaderProgramHandle m_shadow_preview_shader_program;
        ShaderProgramHandle m_shadow_inset_shader_program;
        ShaderProgramHandle m_msaa_comparison_shader_program;
        ShaderProgramHandle m_shadow_comparison_shader_program;
        ShaderProgramHandle m_sponza_scene_shader_program;
        ShaderProgramHandle m_sponza_shadow_shader_program;
        BufferHandle m_scene_vertex_buffer;
        IndexBuffer<uint16_t> m_scene_index_buffer;
        VertexBuffer<FullscreenTriangleVertex> m_fullscreen_vertex_buffer;
        IndexBuffer<uint16_t> m_fullscreen_index_buffer;
        GltfLoadedScene m_sponza_scene{};
        std::vector<BufferHandle> m_sponza_scene_uniform_buffers;
        std::vector<BufferHandle> m_sponza_shadow_diagnostic_uniform_buffers;
        std::vector<BufferHandle> m_sponza_shadow_uniform_buffers;
        SamplerHandle m_scene_sampler;
        SamplerHandle m_shadow_inset_sampler;
        GraphicsPipelineHandle m_shadow_pipeline;
        GraphicsPipelineHandle m_composite_pipeline;
        GraphicsPipelineHandle m_shadow_preview_pipeline;
        GraphicsPipelineHandle m_shadow_inset_pipeline;
        GraphicsPipelineHandle m_msaa_comparison_pipeline;
        GraphicsPipelineHandle m_shadow_comparison_pipeline;
        GraphicsPipelineHandle m_sponza_shadow_pipeline;
        GraphicsPipelineHandle m_sponza_shadow_double_sided_pipeline;
        AttachmentPipelines m_attachment_pipelines;
        AttachmentResources m_attachment_resources;
        Extent2D m_render_extent{};
        uint32_t m_non_zero_resize_count = 0;
        float m_elapsed_seconds = 0.0f;
        float m_sun_orbit_phase_radians = 0.0f;
        float m_sun_orbit_period_seconds = 90.0f;
        bool m_sun_orbit_enabled = true;
        bool m_capture_smoke = false;
        bool m_capture_after_resize_smoke = false;
        bool m_capture_after_resize_frame_pending = false;
        AttachmentPlaygroundConfig m_active_config;
        AttachmentPlaygroundConfig m_requested_config;
        bool m_reconfigure_smoke = false;
        bool m_performance_smoke = false;
        bool m_performance_smoke_failed = false;
        bool m_performance_smoke_reported = false;
        bool m_gpu_timing_supported = false;
        struct GpuTimingDisplayEntry
        {
            uint32_t scope_id = 0;
            double milliseconds = 0.0;
        };
        uint64_t m_last_gpu_timing_frame = 0;
        double m_last_gpu_timing_total_ms = 0.0;
        std::vector<GpuTimingDisplayEntry> m_last_gpu_timing_samples;
        uint32_t m_update_count = 0;
        uint32_t m_reconfigure_smoke_stage = 0;
        bool m_config_dirty = false;
        std::string m_configuration_error;
        bool m_uses_sponza = false;
        KeraAttachmentSampleCount m_scene_sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1;
        bool m_capture_requested = false;
        bool m_capture_verified = false;
        bool m_initialized = false;
    };
}  // namespace kera
