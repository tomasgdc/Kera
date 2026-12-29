// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "multi_pass_rendering_sample.h"

#include "kera/renderer/test_attachment_capture.h"
#include "render_context.h"
#include "sample_utils.h"

#ifdef KERA_HAS_IMGUI
#include <imgui.h>
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace
{
    struct SponzaSceneUniforms
    {
        glm::mat4 model;
        glm::mat4 normal_matrix;
        glm::mat4 view;
        glm::mat4 projection;
        glm::mat4 light_view;
        glm::mat4 light_projection;
        glm::vec4 camera_position;
        glm::vec4 light_direction_shadow_bias;
        glm::vec4 base_color_factor;
        glm::vec4 emissive_factor_normal_scale;
        glm::vec4 metallic_roughness_occlusion;
        glm::vec4 alpha_mode_cutoff_double_sided;
    };

    struct SponzaShadowUniforms
    {
        glm::mat4 model;
        glm::mat4 light_view;
        glm::mat4 light_projection;
        glm::vec4 alpha_mode_cutoff_base_alpha;
    };

    struct SceneVertex
    {
        glm::vec3 position;
        glm::vec3 color;
    };
}  // namespace

KERA_STRUCT(SponzaSceneUniforms,
    KERA_MEMBER(model),
    KERA_MEMBER_AS(normal_matrix, "normalMatrix"),
    KERA_MEMBER(view),
    KERA_MEMBER(projection),
    KERA_MEMBER_AS(light_view, "lightView"),
    KERA_MEMBER_AS(light_projection, "lightProjection"),
    KERA_MEMBER_AS(camera_position, "cameraPosition"),
    KERA_MEMBER_AS(light_direction_shadow_bias, "lightDirectionShadowBias"),
    KERA_MEMBER_AS(base_color_factor, "baseColorFactor"),
    KERA_MEMBER_AS(emissive_factor_normal_scale, "emissiveFactorNormalScale"),
    KERA_MEMBER_AS(metallic_roughness_occlusion, "metallicRoughnessOcclusion"),
    KERA_MEMBER_AS(alpha_mode_cutoff_double_sided, "alphaModeCutoffDoubleSided")
);
KERA_STRUCT(SponzaShadowUniforms,
    KERA_MEMBER(model),
    KERA_MEMBER_AS(light_view, "lightView"),
    KERA_MEMBER_AS(light_projection, "lightProjection"),
    KERA_MEMBER_AS(alpha_mode_cutoff_base_alpha, "alphaModeCutoffBaseAlpha")
);

KERA_STRUCT(SceneVertex,
    KERA_MEMBER(position),
    KERA_MEMBER(color)
);

namespace kera
{
    namespace
    {

        constexpr uint32_t kSampledColorUsage =
            KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT | KERA_ATTACHMENT_TEXTURE_USAGE_SAMPLED;
        constexpr uint32_t kSampledDepthUsage =
            KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT | KERA_ATTACHMENT_TEXTURE_USAGE_SAMPLED;

        constexpr const char* kShaderPath = "shaders/multi_pass.slang";
        constexpr const char* kCaptureName = "Multi-Pass Scene Colour";
        constexpr const char* kSponzaAssetPath = "assets/gltf/Sponza/glTF/Sponza.gltf";
        constexpr uint32_t kExpectedSponzaDrawCount = 103;
        constexpr uint32_t kSponzaUniformRingSlots = 3;
        constexpr uint32_t kShadowComparisonReferenceResolution = 1024;
        constexpr std::array<const char*, 11> kAttachmentPassTimingNames = {
            "",
            "Shadow map",
            "Shadow map reference",
            "Main scene",
            "Main scene resolve",
            "MSAA reference",
            "Shadow lens active",
            "Shadow lens active resolve",
            "Shadow lens reference",
            "Shadow lens reference resolve",
            "Backbuffer composite",
        };

        const char* attachmentPassTimingName(uint32_t scope_id)
        {
            return scope_id < kAttachmentPassTimingNames.size() ? kAttachmentPassTimingNames[scope_id] : "Unknown";
        }

        namespace multiPassSponzaShader
        {
            constexpr const char* kSceneVertexEntryPoint = "gltfSceneVertexMain";
            constexpr const char* kSceneFragmentEntryPoint = "gltfSceneFragmentMain";
            constexpr const char* kShadowVertexEntryPoint = "gltfShadowVertexMain";
            constexpr const char* kShadowFragmentEntryPoint = "gltfShadowFragmentMain";
            constexpr const char* kSceneParams = "sceneParams";
            constexpr const char* kShadowParams = "shadowParams";
            constexpr const char* kBaseColorTexture = "baseColorTexture";
            constexpr const char* kMetalRoughnessTexture = "metalRoughnessTexture";
            constexpr const char* kEmissiveTexture = "emissiveTexture";
            constexpr const char* kOcclusionTexture = "occlusionTexture";
            constexpr const char* kNormalTexture = "normalTexture";
            constexpr const char* kMaterialSampler = "materialSampler";
            constexpr const char* kShadowTexture = "shadowTexture";
            constexpr const char* kShadowSampler = "shadowSampler";
        }  // namespace multiPassSponzaShader

        float toShaderAlphaMode(KeraGltfAlphaMode alpha_mode)
        {
            return static_cast<float>(alpha_mode);
        }

        std::string attachmentErrorText(const KeraAttachmentError& error)
        {
            return error.message.data ? std::string(error.message.data, error.message.size)
                                      : "unknown attachment error";
        }

        void logAttachmentFailure(const std::string& operation, const KeraAttachmentError& error)
        {
            sampleLogError(operation + ": " + attachmentErrorText(error));
        }

        GraphicsPipelineHandle createScenePipeline(Renderer& renderer, KeraAttachmentSampleCount sample_count,
                                                   ShaderProgramHandle shader_program,
                                                   const VertexInputLayout& vertex_input, ECullModeKind cull_mode,
                                                   EFrontFaceKind front_face, const char* debug_name)
        {
            const auto pipeline = renderer.createAttachmentPipeline({
                .shader_program = shader_program,
                .vertex_input = vertex_input,
                .color_formats = {ETextureFormat::RGBA8},
                .depth_format = ETextureFormat::DEPTH32,
                .sample_count = sample_count,
                .cull_mode = cull_mode,
                .front_face = front_face,
                .depth_test = true,
                .depth_write = true,
                .debug_name = stringView(debug_name),
            });

            if (!pipeline)
            {
                sampleLogError(std::string(debug_name) + ": " + pipeline.error().message());
                return {};
            }
            return *pipeline;
        }

        uint32_t attachmentSampleCountValue(KeraAttachmentSampleCount sample_count)
        {
            switch (sample_count)
            {
                case KERA_ATTACHMENT_SAMPLE_COUNT_8:
                    return 8;
                case KERA_ATTACHMENT_SAMPLE_COUNT_4:
                    return 4;
                case KERA_ATTACHMENT_SAMPLE_COUNT_2:
                    return 2;
                default:
                    return 1;
            }
        }

        bool attachmentConfigsEqual(const AttachmentPlaygroundConfig& left, const AttachmentPlaygroundConfig& right)
        {
            return left.requested_msaa_samples == right.requested_msaa_samples &&
                   left.shadow_resolution == right.shadow_resolution && left.shadows_enabled == right.shadows_enabled &&
                   left.preview_shadow_map == right.preview_shadow_map &&
                   left.preview_shadow_inset == right.preview_shadow_inset &&
                   left.preview_msaa_comparison == right.preview_msaa_comparison &&
                   left.preview_shadow_comparison == right.preview_shadow_comparison;
        }

        bool attachmentResourcesDiffer(const AttachmentPlaygroundConfig& left, const AttachmentPlaygroundConfig& right)
        {
            return left.requested_msaa_samples != right.requested_msaa_samples ||
                   left.shadow_resolution != right.shadow_resolution || left.shadows_enabled != right.shadows_enabled ||
                   left.preview_msaa_comparison != right.preview_msaa_comparison ||
                   left.preview_shadow_comparison != right.preview_shadow_comparison;
        }

        void logAttachmentConfiguration(const AttachmentPlaygroundConfig& config, uint32_t active_sample_count,
                                        Extent2D extent)
        {
            sampleLogInfo("ATTACHMENT_PLAYGROUND_CONFIG requested_msaa=" +
                          (config.requested_msaa_samples == 0 ? std::string("auto")
                                                              : std::to_string(config.requested_msaa_samples)) +
                          " active_msaa=" + std::to_string(active_sample_count) +
                          " shadow_resolution=" + std::to_string(config.shadow_resolution) +
                          " shadows=" + std::string(config.shadows_enabled ? "on" : "off") +
                          " preview=" + std::string(config.preview_shadow_map ? "on" : "off") +
                          " inset=" + std::string(config.preview_shadow_inset ? "on" : "off") +
                          " msaa_compare=" + std::string(config.preview_msaa_comparison ? "on" : "off") +
                          " shadow_compare=" + std::string(config.preview_shadow_comparison ? "on" : "off") +
                          " extent=" + std::to_string(extent.width) + "x" + std::to_string(extent.height));
        }
    }  // namespace

    MultiPassRenderingSample::MultiPassRenderingSample(Renderer& renderer, bool capture_smoke,
                                                       bool capture_after_resize_smoke,
                                                       AttachmentPlaygroundConfig config, bool reconfigure_smoke,
                                                       bool performance_smoke, float sun_orbit_phase_radians,
                                                       bool sun_orbit_enabled)
        : Sample("Attachment Playground (Sponza)")
        , m_renderer(renderer)
        , m_capture_smoke(capture_smoke)
        , m_capture_after_resize_smoke(capture_after_resize_smoke)
        , m_active_config(config)
        , m_requested_config(config)
        , m_reconfigure_smoke(reconfigure_smoke)
        , m_performance_smoke(performance_smoke)
    {
        m_sun_orbit_phase_radians = sun_orbit_phase_radians;
        m_sun_orbit_enabled = sun_orbit_enabled;
    }

    void MultiPassRenderingSample::initialize()
    {
        sampleLogInfo("Initializing " + std::string(getName()));
        m_gpu_timing_supported = m_renderer.supportsGpuTiming();

        if (m_performance_smoke && !m_gpu_timing_supported)
        {
            sampleLogError("Attachment performance smoke requires Vulkan GPU timestamp support.");
            m_performance_smoke_failed = true;
        }

        if (!m_renderer.supportsAttachmentRendering())
        {
            sampleLogError("Attachment Playground requires core attachment-rendering support.");
            return;
        }

        const KeraAttachmentCapabilities capabilities = m_renderer.getAttachmentCapabilities();
        if (capabilities.max_color_attachments < 1 || !capabilities.supports_depth_only_rendering ||
            (capabilities.supported_sample_counts & KERA_ATTACHMENT_SAMPLE_COUNT_1) == 0)
        {
            sampleLogError("Attachment Playground requires single-sample colour and depth-only attachments.");
            return;
        }

        if (!initializeResources())
        {
            sampleLogError("Failed to initialize Attachment Playground resources.");
            cleanup();
            return;
        }

        m_initialized = true;
        sampleLogInfo("Attachment Playground initialized successfully with " +
                      std::to_string(attachmentSampleCountValue(m_scene_sample_count)) + "x MSAA and a " +
                      std::to_string(m_active_config.shadow_resolution) + "px shadow map.");

        if (m_active_config.preview_shadow_map)
        {
            sampleLogInfo("Multi-Pass shadow depth preview enabled.");
        }

        if (m_active_config.preview_shadow_inset)
        {
            sampleLogInfo("Multi-Pass shadow inset diagnostic enabled.");
        }

        if (m_active_config.preview_msaa_comparison)
        {
            sampleLogInfo(m_attachment_resources.msaa_reference_scene.isValid()
                              ? "Multi-Pass MSAA comparison diagnostic enabled."
                              : "Multi-Pass MSAA comparison requires an active sample count above 1x.");
        }

        if (m_active_config.preview_shadow_comparison)
        {
            sampleLogInfo(m_attachment_resources.shadow_comparison_reference.isValid()
                              ? "Multi-Pass shadow comparison diagnostic enabled."
                              : "Multi-Pass shadow comparison requires an active shadow map above 1024 px.");
        }

        if (m_scene_sample_count == KERA_ATTACHMENT_SAMPLE_COUNT_4)
        {
            sampleLogInfo("Multi-Pass 4x MSAA resolve enabled.");
        }
    }

    // Frame order: shadow depth -> scene colour -> optional comparison views -> backbuffer.
    void MultiPassRenderingSample::render(RenderContext& context)
    {
        if (!m_initialized)
        {
            return;
        }

        m_initialized = recordFrame(context);
    }

    bool MultiPassRenderingSample::recordFrame(RenderContext& context)
    {
        const FrameHandle frame = context.frame();
        if (!prepareFrame(frame)) return false;
        if (!renderShadowMaps(frame)) return false;
        if (!renderMainScene(frame)) return false;
        if (!renderComparisons(frame)) return false;
        if (!compositeToBackbuffer(context)) return false;
        return scheduleCapture(frame);
    }

    bool MultiPassRenderingSample::prepareFrame(FrameHandle frame)
    {
        if (m_capture_requested && !m_capture_verified)
        {
            m_capture_verified = verifyCapture();
            if (!m_capture_verified)
            {
                return false;
            }
        }

        if (!uploadSponzaUniforms(frame))
        {
            sampleLogError("Failed to upload Multi-Pass Sponza per-draw uniforms.");
            return false;
        }
        return true;
    }

    bool MultiPassRenderingSample::renderShadowMaps(FrameHandle frame)
    {
        const auto& targets = m_attachment_resources;
        // Always clear the main map: the scene samples it even when shadows are disabled.
        if (!renderPass(frame, SceneMode::SHADOW, AttachmentPassTimingScope::SHADOW_MAP, targets.shadow))
        {
            return false;
        }

        if (!m_active_config.shadows_enabled || !targets.shadow_comparison_reference.isValid())
        {
            return true;
        }
        return renderPass(frame, SceneMode::SHADOW, AttachmentPassTimingScope::SHADOW_REFERENCE,
                          targets.shadow_comparison_reference);
    }

    bool MultiPassRenderingSample::renderMainScene(FrameHandle frame)
    {
        const auto& targets = m_attachment_resources;
        const bool multisampled = m_scene_sample_count != KERA_ATTACHMENT_SAMPLE_COUNT_1;
        const auto color = multisampled ? targets.scene_msaa : targets.scene;

        if (!renderPass(frame, SceneMode::MAIN, AttachmentPassTimingScope::MAIN_SCENE, targets.scene_depth, color))
        {
            return false;
        }
        return !multisampled ||
               resolveScene(frame, AttachmentPassTimingScope::MAIN_SCENE_RESOLVE, color, targets.scene);
    }

    bool MultiPassRenderingSample::showShadowComparison() const
    {
        return m_active_config.shadows_enabled && m_active_config.preview_shadow_comparison &&
               m_attachment_resources.shadow_comparison_reference.isValid() &&
               m_attachment_resources.shadow_comparison_active_scene.isValid() &&
               m_attachment_resources.msaa_reference_scene.isValid();
    }

    bool MultiPassRenderingSample::renderComparisons(FrameHandle frame)
    {
        const auto& targets = m_attachment_resources;
        if (!targets.msaa_reference_scene.isValid())
        {
            return true;
        }

        if (!showShadowComparison())
        {
            return renderPass(frame, SceneMode::MSAA_REFERENCE, AttachmentPassTimingScope::MSAA_REFERENCE,
                              targets.msaa_reference_scene_depth, targets.msaa_reference_scene);
        }

        // Unlike the 1x MSAA reference above, both shadow views use the same sample count.
        // Only shadow resolution should change. The two lenses share the reference output.
        const bool multisampled = targets.shadow_comparison_active_scene_msaa.isValid();
        const auto active =
            multisampled ? targets.shadow_comparison_active_scene_msaa : targets.shadow_comparison_active_scene;
        if (!renderPass(frame, SceneMode::SHADOW_COMPARISON_ACTIVE, AttachmentPassTimingScope::SHADOW_LENS_ACTIVE,
                        targets.shadow_comparison_active_scene_depth, active))
        {
            return false;
        }

        if (multisampled && !resolveScene(frame, AttachmentPassTimingScope::SHADOW_LENS_ACTIVE_RESOLVE, active,
                                          targets.shadow_comparison_active_scene))
        {
            return false;
        }

        const auto reference = multisampled ? targets.shadow_comparison_scene_msaa : targets.msaa_reference_scene;
        const auto depth = multisampled ? targets.shadow_comparison_scene_depth : targets.msaa_reference_scene_depth;
        if (!renderPass(frame, SceneMode::SHADOW_COMPARISON_REFERENCE, AttachmentPassTimingScope::SHADOW_LENS_REFERENCE,
                        depth, reference))
        {
            return false;
        }
        return !multisampled || resolveScene(frame, AttachmentPassTimingScope::SHADOW_LENS_REFERENCE_RESOLVE, reference,
                                             targets.msaa_reference_scene);
    }

    bool MultiPassRenderingSample::renderPass(FrameHandle frame, SceneMode mode, AttachmentPassTimingScope scope,
                                              TextureHandle depth, TextureHandle color)
    {
        // Only the shadow depth is sampled later. Scene depth is scratch space for visibility tests.
        const bool shadow = mode == SceneMode::SHADOW;
        const KeraDepthAttachmentDesc depth_attachment{
            .texture = depth,
            .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
            .store_op = shadow ? KERA_ATTACHMENT_STORE_OP_STORE : KERA_ATTACHMENT_STORE_OP_DONT_CARE,
            .clear_depth = 1.0f,
        };

        const KeraColorAttachmentDesc color_attachment{
            .texture = color,
            .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
            .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
            .clear_color = {0.025f, 0.035f, 0.085f, 1.0f},
        };

        const KeraAttachmentRenderingDesc pass{
            .struct_size = sizeof(KeraAttachmentRenderingDesc),
            .color_attachments = shadow ? nullptr : &color_attachment,
            .color_attachment_count = shadow ? 0u : 1u,
            .depth_attachment = &depth_attachment,
        };

        if (!beginPerformanceTimingScope(frame, scope))
        {
            return false;
        }

        KeraAttachmentError error{};
        const char* name = attachmentPassTimingName(static_cast<uint32_t>(scope));
        if (!m_renderer.beginAttachmentRendering(frame, pass, &error))
        {
            logAttachmentFailure(std::string("Failed to begin ") + name, error);
            endPerformanceTimingScope(frame, scope);
            return false;
        }

        // Finish recording and timing the pass even if a draw fails.
        bool draw_ok = true;
        if (!shadow || m_active_config.shadows_enabled)
        {
            if (m_uses_sponza)
            {
                draw_ok = drawSponzaScene(frame, mode);
            }
            else
            {
                drawProceduralScene(frame, mode);
            }
        }

        if (!m_renderer.endAttachmentRendering(frame, &error))
        {
            logAttachmentFailure(std::string("Failed to end ") + name, error);
            endPerformanceTimingScope(frame, scope);
            return false;
        }
        return endPerformanceTimingScope(frame, scope) && draw_ok;
    }

    void MultiPassRenderingSample::drawProceduralScene(FrameHandle frame, SceneMode mode)
    {
        // The active shadow comparison uses the normal procedural scene bindings.
        auto pipeline = m_attachment_pipelines.scene;
        auto set = m_attachment_resources.scene_descriptor_set;
        if (mode == SceneMode::SHADOW)
        {
            pipeline = m_shadow_pipeline;
        }
        else if (mode == SceneMode::MSAA_REFERENCE)
        {
            pipeline = m_attachment_pipelines.msaa_reference_scene;
            set = m_attachment_resources.msaa_reference_scene_descriptor_set;
        }
        else if (mode == SceneMode::SHADOW_COMPARISON_REFERENCE)
        {
            set = m_attachment_resources.shadow_comparison_scene_descriptor_set;
        }

        m_renderer.bindPipeline(frame, pipeline);
        if (mode != SceneMode::SHADOW)
        {
            m_renderer.bindDescriptorSet(frame, pipeline, set);
        }

        m_renderer.bindVertexBuffer(frame, 0, m_scene_vertex_buffer);
        m_renderer.bindIndexBuffer(frame, m_scene_index_buffer);
        m_renderer.drawIndexed(frame, m_scene_index_buffer.count);
    }

    bool MultiPassRenderingSample::resolveScene(FrameHandle frame, AttachmentPassTimingScope scope,
                                                TextureHandle source, TextureHandle destination)
    {
        if (!beginPerformanceTimingScope(frame, scope))
        {
            return false;
        }

        KeraAttachmentError error{};
        if (!m_renderer.resolveAttachmentTexture(frame, source, destination, &error))
        {
            logAttachmentFailure(
                std::string("Failed to resolve ") + attachmentPassTimingName(static_cast<uint32_t>(scope)), error);
            endPerformanceTimingScope(frame, scope);
            return false;
        }
        return endPerformanceTimingScope(frame, scope);
    }

    bool MultiPassRenderingSample::compositeToBackbuffer(RenderContext& context)
    {
        constexpr auto scope = AttachmentPassTimingScope::BACKBUFFER_COMPOSITE;
        if (!beginPerformanceTimingScope(context.frame(), scope))
        {
            return false;
        }
        context.recordBackbuffer(getClearColor(), [this](RenderPassRecording& pass) { drawComposite(pass); });
        return endPerformanceTimingScope(context.frame(), scope);
    }

    void MultiPassRenderingSample::drawComposite(RenderPassRecording& pass)
    {
        const auto& config = m_active_config;
        const auto& sets = m_attachment_resources;
        const auto draw = [this, &pass](GraphicsPipelineHandle pipeline, DescriptorSetHandle set)
        {
            pass.bindPipeline(pipeline);
            pass.bindDescriptorSet(set);
            pass.draw(IndexedMesh{m_fullscreen_vertex_buffer, m_fullscreen_index_buffer});
        };

        if (config.shadows_enabled && config.preview_shadow_map)
        {
            draw(m_shadow_preview_pipeline, sets.shadow_preview_descriptor_set);
        }
        else if (config.shadows_enabled && config.preview_shadow_inset)
        {
            draw(m_shadow_inset_pipeline, sets.shadow_inset_descriptor_set);
        }
        else if (showShadowComparison())
        {
            draw(m_shadow_comparison_pipeline, sets.shadow_comparison_descriptor_set);
        }
        else if (config.preview_msaa_comparison && sets.msaa_reference_scene.isValid())
        {
            draw(m_msaa_comparison_pipeline, sets.msaa_comparison_descriptor_set);
        }
        else
        {
            draw(m_composite_pipeline, sets.composite_descriptor_set);
        }
    }

    bool MultiPassRenderingSample::scheduleCapture(FrameHandle frame)
    {
        if (m_capture_after_resize_frame_pending)
        {
            // Render one complete frame at the final extent before scheduling the readback.
            m_capture_after_resize_frame_pending = false;
        }
        else if (m_capture_smoke && !m_capture_requested &&
                 (!m_capture_after_resize_smoke || m_non_zero_resize_count >= 3) &&
                 (!m_reconfigure_smoke || m_reconfigure_smoke_stage >= 6))
        {
            if (!test::requestAttachmentCapture(m_renderer.native(), frame, m_attachment_resources.scene, kCaptureName))
            {
                sampleLogError("Failed to request the Multi-Pass offscreen capture.");
                return false;
            }
            m_capture_requested = true;
        }
        return true;
    }

    bool MultiPassRenderingSample::initializeResources()
    {
        if (!createShaderPrograms()) return false;
        if (!loadSponzaSceneIfAvailable()) return false;
        if (!createGeometry()) return false;
        if (!createPipelines()) return false;
        return applyAttachmentConfiguration(m_renderer.getDrawableExtent(), m_active_config, false);
    }

    bool MultiPassRenderingSample::loadProgram(ShaderProgramHandle& program, const char* vertex, const char* fragment,
                                               const char* name)
    {
        const auto shader = m_renderer.loadShader(kShaderPath, vertex, fragment, name);

        if (!shader)
        {
            sampleLogError(std::string(name) + ": " + shader.error().message());
            return false;
        }

        program = *shader;
        return true;
    }

    bool MultiPassRenderingSample::createShaderPrograms()
    {
        const auto load =
            [this](ShaderProgramHandle& program, const char* vertex, const char* fragment, const char* label)
        {
            const std::string name = std::string("Multi-Pass ") + label + " Shader";
            return loadProgram(program, vertex, fragment, name.c_str());
        };

        // Try every program so one run reports all shader errors.
        bool ok = true;
        ok &= load(m_scene_shader_program, "sceneVertexMain", "sceneFragmentMain", "Scene");
        ok &= load(m_shadow_shader_program, "shadowVertexMain", "shadowFragmentMain", "Shadow");

        constexpr auto screen = "compositeVertexMain";
        ok &= load(m_composite_shader_program, screen, "compositeFragmentMain", "Composite");
        ok &= load(m_shadow_preview_shader_program, screen, "shadowPreviewFragmentMain", "Shadow Preview");
        ok &= load(m_shadow_inset_shader_program, screen, "shadowInsetFragmentMain", "Shadow Inset");
        ok &= load(m_msaa_comparison_shader_program, screen, "msaaComparisonFragmentMain", "MSAA Comparison");
        ok &= load(m_shadow_comparison_shader_program, screen, "shadowComparisonFragmentMain", "Shadow Comparison");
        return ok;
    }

    bool MultiPassRenderingSample::loadSponzaSceneIfAvailable()
    {
        const char* override_path = std::getenv("KERA_SPONZA_ASSET_PATH");
        const std::string asset_path = override_path && override_path[0] != '\0'
                                           ? std::string(override_path)
                                           : resolveSampleAssetPath(kSponzaAssetPath);
        std::error_code file_error;
        if (!std::filesystem::is_regular_file(asset_path, file_error))
        {
            sampleLogInfo("Multi-Pass Sponza asset is not packaged; using the procedural attachment fallback.");
            return true;
        }

        if (!m_renderer.supportsGltfSceneLoading())
        {
            sampleLogError("Multi-Pass Sponza requires the V1 static glTF scene-loader capability.");
            return false;
        }

        if (!m_renderer.loadGltfScene(
                {
                    .path = sampleStringView(asset_path),
                    .debug_name = stringView("Sponza"),
                    .require_material_textures = 1,
                },
                m_sponza_scene))
        {
            sampleLogError("Multi-Pass failed to load the packaged Sponza glTF scene.");
            return false;
        }

        if (m_sponza_scene.draw_count != kExpectedSponzaDrawCount)
        {
            sampleLogError("Multi-Pass Sponza draw count did not match the approved asset manifest.");
            m_renderer.destroyGltfScene(m_sponza_scene);
            return false;
        }

        m_sponza_scene_uniform_buffers.reserve(m_sponza_scene.draw_count);
        m_sponza_shadow_diagnostic_uniform_buffers.reserve(m_sponza_scene.draw_count);
        m_sponza_shadow_uniform_buffers.reserve(m_sponza_scene.draw_count);
        for (uint32_t draw_index = 0; draw_index < m_sponza_scene.draw_count; ++draw_index)
        {
            m_sponza_scene_uniform_buffers.push_back(
                m_renderer.createUniformBuffer<SponzaSceneUniforms>(kSponzaUniformRingSlots).handle);

            m_sponza_shadow_diagnostic_uniform_buffers.push_back(
                m_renderer.createUniformBuffer<SponzaSceneUniforms>(kSponzaUniformRingSlots).handle);

            m_sponza_shadow_uniform_buffers.push_back(
                m_renderer.createUniformBuffer<SponzaShadowUniforms>(kSponzaUniformRingSlots).handle);

            if (!m_sponza_scene_uniform_buffers.back().isValid() ||
                !m_sponza_shadow_diagnostic_uniform_buffers.back().isValid() ||
                !m_sponza_shadow_uniform_buffers.back().isValid())
            {
                sampleLogError("Multi-Pass failed to allocate aligned Sponza per-draw uniform buffers.");
                destroySponzaResources();
                return false;
            }
        }

        m_uses_sponza = true;
        sampleLogInfo("Multi-Pass Sponza scene loaded: 103 draw items.");
        return true;
    }

    bool MultiPassRenderingSample::createGeometry()
    {
        const std::array<SceneVertex, 6> scene_vertices = {{
            {{-0.95f, -0.82f, 0.85f}, {0.22f, 0.34f, 0.88f}},
            {{0.95f, -0.82f, 0.85f}, {0.24f, 0.52f, 0.92f}},
            {{0.00f, 0.92f, 0.85f}, {0.44f, 0.30f, 0.76f}},
            {{-0.65f, -0.50f, 0.20f}, {0.98f, 0.18f, 0.12f}},
            {{0.05f, -0.42f, 0.20f}, {0.96f, 0.74f, 0.12f}},
            {{-0.28f, 0.28f, 0.20f}, {0.16f, 0.86f, 0.36f}},
        }};

        const std::array<uint16_t, 6> scene_indices = {0, 1, 2, 3, 4, 5};
        const auto& fullscreen_vertices = fullscreenTriangleVertices();
        const auto& fullscreen_indices = fullscreenTriangleIndices();

        m_scene_vertex_buffer =
            m_renderer.createVertexBuffer(scene_vertices, stringView("Multi-Pass Scene Vertex Buffer")).handle;
        if (!m_scene_vertex_buffer.isValid())
        {
            return false;
        }
        m_scene_index_buffer = m_renderer.createIndexBuffer(scene_indices, stringView("Multi-Pass Scene Index Buffer"));

        if (!m_scene_index_buffer.isValid())
        {
            return false;
        }
        m_fullscreen_vertex_buffer =
            m_renderer.createVertexBuffer(fullscreen_vertices, stringView("Multi-Pass Fullscreen Vertex Buffer"));

        if (!m_fullscreen_vertex_buffer.isValid())
        {
            return false;
        }

        m_fullscreen_index_buffer =
            m_renderer.createIndexBuffer(fullscreen_indices, stringView("Multi-Pass Fullscreen Index Buffer"));
        return m_fullscreen_index_buffer.isValid();
    }

    bool MultiPassRenderingSample::createFullscreenPipeline(GraphicsPipelineHandle& target, ShaderProgramHandle program,
                                                            const char* name)
    {
        const auto pipeline = m_renderer.createPipeline({
            .shader_program = program,
            .vertex_input = vertexLayout<FullscreenTriangleVertex>(),
            .cull_mode = ECullModeKind::NONE,
            .debug_name = stringView(name),
        });

        if (!pipeline)
        {
            sampleLogError(std::string(name) + ": " + pipeline.error().message());
            return false;
        }

        target = *pipeline;
        return true;
    }

    bool MultiPassRenderingSample::createPipelines()
    {
        const VertexInputLayout shadow_vertex_input = vertexLayout<SceneVertex>().only("position");

        const auto shadow = m_renderer.createAttachmentPipeline({
            .shader_program = m_shadow_shader_program,
            .vertex_input = shadow_vertex_input,
            .depth_format = ETextureFormat::DEPTH32,
            .cull_mode = ECullModeKind::NONE,
            .front_face = EFrontFaceKind::COUNTER_CLOCKWISE,
            .depth_test = true,
            .depth_write = true,
            .debug_name = stringView("Attachment Playground Shadow Depth Pipeline"),
        });

        if (!shadow)
        {
            sampleLogError(std::string("Failed to create Attachment Playground shadow pipeline: ") +
                           shadow.error().message());
            return false;
        }
        m_shadow_pipeline = *shadow;

        bool success = true;
        success &= createFullscreenPipeline(m_composite_pipeline, m_composite_shader_program,
                                            "Attachment Playground Composite Pipeline");
        success &= createFullscreenPipeline(m_shadow_preview_pipeline, m_shadow_preview_shader_program,
                                            "Attachment Playground Shadow Preview Pipeline");
        success &= createFullscreenPipeline(m_shadow_inset_pipeline, m_shadow_inset_shader_program,
                                            "Attachment Playground Shadow Inset Pipeline");
        success &= createFullscreenPipeline(m_msaa_comparison_pipeline, m_msaa_comparison_shader_program,
                                            "Attachment Playground MSAA Comparison Pipeline");
        success &= createFullscreenPipeline(m_shadow_comparison_pipeline, m_shadow_comparison_shader_program,
                                            "Attachment Playground Shadow Comparison Pipeline");
        if (!success)
        {
            return false;
        }

        m_scene_sampler = m_renderer.createSampler({});
        m_shadow_inset_sampler = m_renderer.createSampler({
            .min_filter = KERA_SAMPLER_FILTER_NEAREST,
            .mag_filter = KERA_SAMPLER_FILTER_NEAREST,
            .mip_filter = KERA_SAMPLER_MIP_FILTER_NEAREST,
            .debug_name = stringView("Attachment Playground Shadow Inset Sampler"),
        });

        if (!m_scene_sampler.isValid() || !m_shadow_inset_sampler.isValid())
        {
            return false;
        }

        return !m_uses_sponza || createSponzaPipelines();
    }

    bool MultiPassRenderingSample::createSponzaShadowPipeline(GraphicsPipelineHandle& target, const char* debug_name)
    {
        const auto pipeline = m_renderer.createAttachmentPipeline({
            .shader_program = m_sponza_shadow_shader_program,
            .vertex_input = vertexLayout<GltfVertex>().only("position", "uv"),
            .depth_format = ETextureFormat::DEPTH32,
            .cull_mode = ECullModeKind::NONE,
            .depth_test = true,
            .depth_write = true,
            .debug_name = stringView(debug_name),
        });

        if (!pipeline)
        {
            sampleLogError(std::string(debug_name) + ": " + pipeline.error().message());
            return false;
        }
        target = *pipeline;
        return true;
    }

    bool MultiPassRenderingSample::createSponzaPipelines()
    {
        bool success = true;
        success &=
            loadProgram(m_sponza_scene_shader_program, multiPassSponzaShader::kSceneVertexEntryPoint,
                        multiPassSponzaShader::kSceneFragmentEntryPoint, "Attachment Playground Sponza Scene Shader");
        success &=
            loadProgram(m_sponza_shadow_shader_program, multiPassSponzaShader::kShadowVertexEntryPoint,
                        multiPassSponzaShader::kShadowFragmentEntryPoint, "Attachment Playground Sponza Shadow Shader");
        if (!success)
        {
            return false;
        }

        if (!validateSampleUniform<SponzaSceneUniforms>(m_renderer, m_sponza_scene_shader_program,
                                                        multiPassSponzaShader::kSceneParams) ||
            !validateSampleUniform<SponzaShadowUniforms>(m_renderer, m_sponza_shadow_shader_program,
                                                         multiPassSponzaShader::kShadowParams))
        {
            return false;
        }

        success &= createSponzaShadowPipeline(m_sponza_shadow_pipeline, "Attachment Playground Sponza Shadow Pipeline");
        success &= createSponzaShadowPipeline(m_sponza_shadow_double_sided_pipeline,
                                              "Attachment Playground Sponza Shadow Double-Sided Pipeline");
        return success;
    }

    bool MultiPassRenderingSample::createAttachmentPipelines(KeraAttachmentSampleCount sample_count,
                                                             AttachmentPipelines& pipelines)
    {
        if (m_uses_sponza)
        {
            const VertexInputLayout vertex_input = vertexLayout<GltfVertex>();

            pipelines.sponza_scene = createScenePipeline(m_renderer, sample_count, m_sponza_scene_shader_program,
                                                         vertex_input, ECullModeKind::BACK, EFrontFaceKind::CLOCKWISE,
                                                         "Attachment Playground Sponza Scene Pipeline");

            pipelines.sponza_scene_double_sided = createScenePipeline(
                m_renderer, sample_count, m_sponza_scene_shader_program, vertex_input, ECullModeKind::NONE,
                EFrontFaceKind::CLOCKWISE, "Attachment Playground Sponza Scene Double-Sided Pipeline");

            if (!pipelines.sponza_scene.isValid() || !pipelines.sponza_scene_double_sided.isValid())
            {
                destroyAttachmentPipelines(pipelines);
                return false;
            }
            return true;
        }

        const VertexInputLayout vertex_input = vertexLayout<SceneVertex>();

        pipelines.scene =
            createScenePipeline(m_renderer, sample_count, m_scene_shader_program, vertex_input, ECullModeKind::NONE,
                                EFrontFaceKind::COUNTER_CLOCKWISE, "Attachment Playground Scene Pipeline");
        if (!pipelines.scene.isValid())
        {
            destroyAttachmentPipelines(pipelines);
            return false;
        }
        return true;
    }

    bool MultiPassRenderingSample::createMsaaReferenceAttachmentPipelines(AttachmentPipelines& pipelines)
    {
        if (m_uses_sponza)
        {
            const VertexInputLayout vertex_input = vertexLayout<GltfVertex>();

            pipelines.msaa_reference_sponza_scene =
                createScenePipeline(m_renderer, KERA_ATTACHMENT_SAMPLE_COUNT_1, m_sponza_scene_shader_program,
                                    vertex_input, ECullModeKind::BACK, EFrontFaceKind::CLOCKWISE,
                                    "Attachment Playground MSAA Reference Sponza Scene Pipeline");

            pipelines.msaa_reference_sponza_scene_double_sided =
                createScenePipeline(m_renderer, KERA_ATTACHMENT_SAMPLE_COUNT_1, m_sponza_scene_shader_program,
                                    vertex_input, ECullModeKind::NONE, EFrontFaceKind::CLOCKWISE,
                                    "Attachment Playground MSAA Reference Sponza Double-Sided Pipeline");

            if (pipelines.msaa_reference_sponza_scene.isValid() &&
                pipelines.msaa_reference_sponza_scene_double_sided.isValid())
            {
                return true;
            }
        }
        else
        {
            const VertexInputLayout vertex_input = vertexLayout<SceneVertex>();

            pipelines.msaa_reference_scene = createScenePipeline(
                m_renderer, KERA_ATTACHMENT_SAMPLE_COUNT_1, m_scene_shader_program, vertex_input, ECullModeKind::NONE,
                EFrontFaceKind::COUNTER_CLOCKWISE, "Attachment Playground MSAA Reference Scene Pipeline");

            if (pipelines.msaa_reference_scene.isValid())
            {
                return true;
            }
        }

        return false;
    }

    bool MultiPassRenderingSample::recreateAttachmentResources(Extent2D extent)
    {
        return applyAttachmentConfiguration(extent, m_active_config, false);
    }

    bool MultiPassRenderingSample::createSceneDescriptor(const AttachmentPipelines& pipelines,
                                                         AttachmentResources& resources)
    {
        resources.scene_descriptor_set = m_renderer.createDescriptorSet(pipelines.scene);
        return resources.scene_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.scene_descriptor_set)
                                         .sampledImage("shadowTexture", resources.shadow)
                                         .sampler("shadowSampler", m_scene_sampler));
    }

    bool MultiPassRenderingSample::createMsaaReferenceSceneDescriptor(const AttachmentPipelines& pipelines,
                                                                      AttachmentResources& resources)
    {
        resources.msaa_reference_scene_descriptor_set = m_renderer.createDescriptorSet(pipelines.msaa_reference_scene);
        return resources.msaa_reference_scene_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.msaa_reference_scene_descriptor_set)
                                         .sampledImage("shadowTexture", resources.shadow)
                                         .sampler("shadowSampler", m_scene_sampler));
    }

    bool MultiPassRenderingSample::createShadowComparisonSceneDescriptor(const AttachmentPipelines& pipelines,
                                                                         AttachmentResources& resources)
    {
        resources.shadow_comparison_scene_descriptor_set = m_renderer.createDescriptorSet(pipelines.scene);
        return resources.shadow_comparison_scene_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.shadow_comparison_scene_descriptor_set)
                                         .sampledImage("shadowTexture", resources.shadow_comparison_reference)
                                         .sampler("shadowSampler", m_scene_sampler));
    }

    namespace
    {
        void bindSurfaceTextures(DescriptorSetWriter& writer, const KeraGltfLoadedModel& draw)
        {
            const auto& textures = draw.material_textures;
            writer.sampledImage(multiPassSponzaShader::kBaseColorTexture, textures.base_color);
            writer.sampledImage(multiPassSponzaShader::kMetalRoughnessTexture, textures.metal_roughness);
            writer.sampledImage(multiPassSponzaShader::kEmissiveTexture, textures.emissive);
            writer.sampledImage(multiPassSponzaShader::kOcclusionTexture, textures.occlusion);
            writer.sampledImage(multiPassSponzaShader::kNormalTexture, textures.normal);
            writer.sampler(multiPassSponzaShader::kMaterialSampler, draw.material_sampler);
        }

        void bindShadowMask(DescriptorSetWriter& writer, const KeraGltfLoadedModel& draw)
        {
            // The shadow shader reads opacity from the base colour texture, not the lighting maps.
            writer.sampledImage(multiPassSponzaShader::kBaseColorTexture, draw.material_textures.base_color);
            writer.sampler(multiPassSponzaShader::kMaterialSampler, draw.material_sampler);
        }
    }  // namespace

    bool MultiPassRenderingSample::createSponzaSceneSets(uint32_t slot_count, GraphicsPipelineHandle pipeline,
                                                         std::vector<DescriptorSetHandle>& sets,
                                                         const std::vector<BufferHandle>& uniform_buffers,
                                                         TextureHandle shadow_texture)
    {
        sets.reserve(m_sponza_scene.draw_count * slot_count);
        for (size_t draw_index = 0; draw_index < m_sponza_scene.draw_count; ++draw_index)
        {
            const KeraGltfLoadedModel& draw = m_sponza_scene.draw_items[draw_index];
            for (uint32_t slot = 0; slot < slot_count; ++slot)
            {
                const auto set = m_renderer.createDescriptorSet(pipeline);
                if (!set.isValid()) return false;
                sets.push_back(set);

                auto writer = m_renderer.updateDescriptors(set);
                writer.uniformSlot<SponzaSceneUniforms>(multiPassSponzaShader::kSceneParams,
                                                        uniform_buffers[draw_index], slot);
                bindSurfaceTextures(writer, draw);
                writer.sampledImage(multiPassSponzaShader::kShadowTexture, shadow_texture);
                writer.sampler(multiPassSponzaShader::kShadowSampler, m_shadow_inset_sampler);
                if (!checkDescriptorUpdate(writer)) return false;
            }
        }
        return true;
    }

    bool MultiPassRenderingSample::createSponzaShadowSets(uint32_t slot_count, GraphicsPipelineHandle pipeline,
                                                          std::vector<DescriptorSetHandle>& sets)
    {
        sets.reserve(m_sponza_scene.draw_count * slot_count);
        for (size_t draw_index = 0; draw_index < m_sponza_scene.draw_count; ++draw_index)
        {
            const KeraGltfLoadedModel& draw = m_sponza_scene.draw_items[draw_index];
            for (uint32_t slot = 0; slot < slot_count; ++slot)
            {
                const auto set = m_renderer.createDescriptorSet(pipeline);
                if (!set.isValid()) return false;
                sets.push_back(set);

                auto writer = m_renderer.updateDescriptors(set);
                writer.uniformSlot<SponzaShadowUniforms>(multiPassSponzaShader::kShadowParams,
                                                         m_sponza_shadow_uniform_buffers[draw_index], slot);
                bindShadowMask(writer, draw);
                if (!checkDescriptorUpdate(writer)) return false;
            }
        }
        return true;
    }

    bool MultiPassRenderingSample::createSponzaDescriptors(const AttachmentPipelines& pipelines,
                                                           AttachmentResources& resources)
    {
        if (m_sponza_scene_uniform_buffers.size() != m_sponza_scene.draw_count ||
            m_sponza_shadow_diagnostic_uniform_buffers.size() != m_sponza_scene.draw_count ||
            m_sponza_shadow_uniform_buffers.size() != m_sponza_scene.draw_count)
        {
            sampleLogError("Attachment Playground Sponza per-draw uniform-buffer allocation is incomplete.");
            return false;
        }

        const KeraUniformRingBufferInfo scene_ring_info =
            m_renderer.getUniformRingBufferInfo(m_sponza_scene_uniform_buffers.front());

        const KeraUniformRingBufferInfo diagnostic_ring_info =
            m_renderer.getUniformRingBufferInfo(m_sponza_shadow_diagnostic_uniform_buffers.front());

        const KeraUniformRingBufferInfo shadow_ring_info =
            m_renderer.getUniformRingBufferInfo(m_sponza_shadow_uniform_buffers.front());

        if (scene_ring_info.slot_count == 0 || scene_ring_info.slot_count != diagnostic_ring_info.slot_count ||
            scene_ring_info.slot_count != shadow_ring_info.slot_count)
        {
            sampleLogError("Attachment Playground Sponza uniform-ring configuration is invalid.");
            return false;
        }

        const uint32_t slot_count = scene_ring_info.slot_count;

        bool success = true;
        success &= createSponzaSceneSets(slot_count, pipelines.sponza_scene, resources.sponza_scene_descriptor_sets,
                                         m_sponza_scene_uniform_buffers, resources.shadow);
        success &= createSponzaSceneSets(slot_count, pipelines.sponza_scene_double_sided,
                                         resources.sponza_scene_double_sided_descriptor_sets,
                                         m_sponza_scene_uniform_buffers, resources.shadow);

        if (pipelines.msaa_reference_sponza_scene.isValid())
        {
            success &= createSponzaSceneSets(slot_count, pipelines.msaa_reference_sponza_scene,
                                             resources.msaa_reference_sponza_scene_descriptor_sets,
                                             m_sponza_scene_uniform_buffers, resources.shadow);
            success &= createSponzaSceneSets(slot_count, pipelines.msaa_reference_sponza_scene_double_sided,
                                             resources.msaa_reference_sponza_scene_double_sided_descriptor_sets,
                                             m_sponza_scene_uniform_buffers, resources.shadow);
        }

        if (resources.shadow_comparison_reference.isValid())
        {
            success &= createSponzaSceneSets(slot_count, pipelines.sponza_scene,
                                             resources.shadow_comparison_active_sponza_scene_descriptor_sets,
                                             m_sponza_shadow_diagnostic_uniform_buffers, resources.shadow);
            success &=
                createSponzaSceneSets(slot_count, pipelines.sponza_scene_double_sided,
                                      resources.shadow_comparison_active_sponza_scene_double_sided_descriptor_sets,
                                      m_sponza_shadow_diagnostic_uniform_buffers, resources.shadow);
            success &= createSponzaSceneSets(
                slot_count, pipelines.sponza_scene, resources.shadow_comparison_sponza_scene_descriptor_sets,
                m_sponza_shadow_diagnostic_uniform_buffers, resources.shadow_comparison_reference);
            success &= createSponzaSceneSets(slot_count, pipelines.sponza_scene_double_sided,
                                             resources.shadow_comparison_sponza_scene_double_sided_descriptor_sets,
                                             m_sponza_shadow_diagnostic_uniform_buffers,
                                             resources.shadow_comparison_reference);
        }

        success &=
            createSponzaShadowSets(slot_count, m_sponza_shadow_pipeline, resources.sponza_shadow_descriptor_sets);
        success &= createSponzaShadowSets(slot_count, m_sponza_shadow_double_sided_pipeline,
                                          resources.sponza_shadow_double_sided_descriptor_sets);
        return success;
    }

    bool MultiPassRenderingSample::createCompositeDescriptor(AttachmentResources& resources)
    {
        resources.composite_descriptor_set = m_renderer.createDescriptorSet(m_composite_pipeline);
        return resources.composite_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.composite_descriptor_set)
                                         .sampledImage("sceneTexture", resources.scene)
                                         .sampler("sceneSampler", m_scene_sampler));
    }

    bool MultiPassRenderingSample::createShadowPreviewDescriptor(AttachmentResources& resources)
    {
        resources.shadow_preview_descriptor_set = m_renderer.createDescriptorSet(m_shadow_preview_pipeline);
        return resources.shadow_preview_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.shadow_preview_descriptor_set)
                                         .sampledImage("shadowPreviewTexture", resources.shadow)
                                         .sampler("shadowPreviewSampler", m_shadow_inset_sampler));
    }

    bool MultiPassRenderingSample::createShadowInsetDescriptor(AttachmentResources& resources)
    {
        resources.shadow_inset_descriptor_set = m_renderer.createDescriptorSet(m_shadow_inset_pipeline);
        return resources.shadow_inset_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.shadow_inset_descriptor_set)
                                         .sampledImage("sceneTexture", resources.scene)
                                         .sampler("sceneSampler", m_scene_sampler)
                                         .sampledImage("shadowPreviewTexture", resources.shadow)
                                         .sampler("shadowPreviewSampler", m_shadow_inset_sampler));
    }

    bool MultiPassRenderingSample::createMsaaComparisonDescriptor(AttachmentResources& resources)
    {
        resources.msaa_comparison_descriptor_set = m_renderer.createDescriptorSet(m_msaa_comparison_pipeline);
        return resources.msaa_comparison_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.msaa_comparison_descriptor_set)
                                         .sampledImage("sceneTexture", resources.scene)
                                         .sampler("sceneSampler", m_shadow_inset_sampler)
                                         .sampledImage("msaaReferenceTexture", resources.msaa_reference_scene)
                                         .sampler("msaaReferenceSampler", m_shadow_inset_sampler));
    }

    bool MultiPassRenderingSample::createShadowComparisonDescriptor(AttachmentResources& resources)
    {
        resources.shadow_comparison_descriptor_set = m_renderer.createDescriptorSet(m_shadow_comparison_pipeline);
        return resources.shadow_comparison_descriptor_set.isValid() &&
               checkDescriptorUpdate(m_renderer.updateDescriptors(resources.shadow_comparison_descriptor_set)
                                         .sampledImage("sceneTexture", resources.scene)
                                         .sampler("sceneSampler", m_scene_sampler)
                                         .sampledImage("shadowActiveTexture", resources.shadow_comparison_active_scene)
                                         .sampler("shadowActiveSampler", m_shadow_inset_sampler)
                                         .sampledImage("shadowReferenceTexture", resources.msaa_reference_scene)
                                         .sampler("shadowReferenceSampler", m_shadow_inset_sampler));
    }

    bool MultiPassRenderingSample::createPassTexture(TextureHandle& target, Extent2D extent, KeraTextureFormat format,
                                                     uint32_t usage, KeraAttachmentSampleCount samples,
                                                     const char* name)
    {
        KeraAttachmentError error{};
        target = m_renderer.createAttachmentTexture(
            {
                .struct_size = sizeof(KeraAttachmentTextureDesc),
                .width = extent.width,
                .height = extent.height,
                .format = format,
                .usage_flags = usage,
                .sample_count = samples,
                .debug_name = stringView(name),
            },
            &error);
        if (!target.isValid())
        {
            logAttachmentFailure(std::string("Failed to create ") + name, error);
            return false;
        }
        return true;
    }

    bool MultiPassRenderingSample::createComparisonTextures(Extent2D extent, KeraAttachmentSampleCount sample_count,
                                                            bool shadow_comparison, AttachmentResources& resources)
    {
        // Both comparison modes need a single-sample reference image.
        if (!createPassTexture(resources.msaa_reference_scene, extent, KERA_TEXTURE_FORMAT_RGBA8, kSampledColorUsage,
                               KERA_ATTACHMENT_SAMPLE_COUNT_1, "Attachment Playground Diagnostic Reference Colour"))
        {
            return false;
        }
        if (!createPassTexture(resources.msaa_reference_scene_depth, extent, KERA_TEXTURE_FORMAT_DEPTH32,
                               KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, KERA_ATTACHMENT_SAMPLE_COUNT_1,
                               "Attachment Playground Diagnostic Reference Depth"))
        {
            return false;
        }

        if (!shadow_comparison)
        {
            return true;
        }

        if (!createPassTexture(resources.shadow_comparison_reference,
                               {kShadowComparisonReferenceResolution, kShadowComparisonReferenceResolution},
                               KERA_TEXTURE_FORMAT_DEPTH32, kSampledDepthUsage, KERA_ATTACHMENT_SAMPLE_COUNT_1,
                               "Attachment Playground Shadow Comparison Reference"))
        {
            return false;
        }
        if (!createPassTexture(resources.shadow_comparison_active_scene, extent, KERA_TEXTURE_FORMAT_RGBA8,
                               kSampledColorUsage, KERA_ATTACHMENT_SAMPLE_COUNT_1,
                               "Attachment Playground Shadow Comparison Active Colour"))
        {
            return false;
        }
        if (!createPassTexture(resources.shadow_comparison_active_scene_depth, extent, KERA_TEXTURE_FORMAT_DEPTH32,
                               KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, sample_count,
                               "Attachment Playground Shadow Comparison Active Depth"))
        {
            return false;
        }

        if (sample_count == KERA_ATTACHMENT_SAMPLE_COUNT_1)
        {
            return true;
        }

        if (!createPassTexture(resources.shadow_comparison_active_scene_msaa, extent, KERA_TEXTURE_FORMAT_RGBA8,
                               KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT, sample_count,
                               "Attachment Playground Shadow Comparison Active MSAA Colour"))
        {
            return false;
        }
        if (!createPassTexture(resources.shadow_comparison_scene_msaa, extent, KERA_TEXTURE_FORMAT_RGBA8,
                               KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT, sample_count,
                               "Attachment Playground Shadow Comparison Reference MSAA Colour"))
        {
            return false;
        }
        return createPassTexture(resources.shadow_comparison_scene_depth, extent, KERA_TEXTURE_FORMAT_DEPTH32,
                                 KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, sample_count,
                                 "Attachment Playground Shadow Comparison Reference MSAA Depth");
    }

    bool MultiPassRenderingSample::buildAttachmentResources(Extent2D extent, KeraAttachmentSampleCount sample_count,
                                                            const AttachmentPlaygroundConfig& config,
                                                            AttachmentPipelines& pipelines,
                                                            AttachmentResources& resources)
    {
        if (extent.width == 0 || extent.height == 0 || config.shadow_resolution == 0)
        {
            return false;
        }

        const bool needs_msaa_reference =
            config.preview_msaa_comparison && sample_count != KERA_ATTACHMENT_SAMPLE_COUNT_1;
        const bool needs_shadow_comparison = config.preview_shadow_comparison && config.shadows_enabled &&
                                             config.shadow_resolution > kShadowComparisonReferenceResolution;

        const bool needs_reference_scene = needs_msaa_reference || needs_shadow_comparison;

        bool textures_ready = createSceneTextures(extent, sample_count, config.shadow_resolution, resources);
        if (textures_ready && needs_reference_scene)
        {
            textures_ready = createComparisonTextures(extent, sample_count, needs_shadow_comparison, resources);
        }
        if (textures_ready && needs_msaa_reference)
        {
            textures_ready = createMsaaReferenceAttachmentPipelines(pipelines);
        }
        if (!textures_ready)
        {
            destroyAttachmentResources(resources);
            return false;
        }

        bool success;
        if (m_uses_sponza)
        {
            success = createSponzaDescriptors(pipelines, resources);
        }
        else
        {
            success = createSceneDescriptor(pipelines, resources);
            if (needs_msaa_reference)
            {
                success &= createMsaaReferenceSceneDescriptor(pipelines, resources);
            }
            if (needs_shadow_comparison)
            {
                success &= createShadowComparisonSceneDescriptor(pipelines, resources);
            }
        }

        success &= createCompositeDescriptor(resources);
        success &= createShadowPreviewDescriptor(resources);
        success &= createShadowInsetDescriptor(resources);
        if (needs_msaa_reference)
        {
            success &= createMsaaComparisonDescriptor(resources);
        }
        if (needs_shadow_comparison)
        {
            success &= createShadowComparisonDescriptor(resources);
        }

        if (!success)
        {
            sampleLogError("Failed to create Attachment Playground descriptor sets.");
            destroyAttachmentResources(resources);
        }
        return success;
    }

    bool MultiPassRenderingSample::createSceneTextures(Extent2D extent, KeraAttachmentSampleCount sample_count,
                                                       uint32_t shadow_resolution, AttachmentResources& resources)
    {
        if (!createPassTexture(resources.scene, extent, KERA_TEXTURE_FORMAT_RGBA8,
                               kSampledColorUsage | KERA_ATTACHMENT_TEXTURE_USAGE_TRANSFER_SRC,
                               KERA_ATTACHMENT_SAMPLE_COUNT_1, "Attachment Playground Resolved Colour"))
        {
            return false;
        }
        if (sample_count != KERA_ATTACHMENT_SAMPLE_COUNT_1)
        {
            if (!createPassTexture(resources.scene_msaa, extent, KERA_TEXTURE_FORMAT_RGBA8,
                                   KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT, sample_count,
                                   "Attachment Playground MSAA Colour"))
            {
                return false;
            }
        }
        if (!createPassTexture(resources.scene_depth, extent, KERA_TEXTURE_FORMAT_DEPTH32,
                               KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, sample_count,
                               "Attachment Playground Scene Depth"))
        {
            return false;
        }
        return createPassTexture(resources.shadow, {shadow_resolution, shadow_resolution}, KERA_TEXTURE_FORMAT_DEPTH32,
                                 kSampledDepthUsage, KERA_ATTACHMENT_SAMPLE_COUNT_1,
                                 "Attachment Playground Shadow Map");
    }

    KeraAttachmentSampleCount MultiPassRenderingSample::selectAttachmentSampleCount(
        Extent2D extent, const AttachmentPlaygroundConfig& config, AttachmentPipelines& pipelines,
        AttachmentResources& resources)
    {
        constexpr std::array<KeraAttachmentSampleCount, 4> kCandidates = {
            KERA_ATTACHMENT_SAMPLE_COUNT_8,
            KERA_ATTACHMENT_SAMPLE_COUNT_4,
            KERA_ATTACHMENT_SAMPLE_COUNT_2,
            KERA_ATTACHMENT_SAMPLE_COUNT_1,
        };

        const KeraAttachmentCapabilities capabilities = m_renderer.getAttachmentCapabilities();
        for (const KeraAttachmentSampleCount candidate : kCandidates)
        {
            const uint32_t candidate_value = attachmentSampleCountValue(candidate);
            if (config.requested_msaa_samples != 0 && candidate_value > config.requested_msaa_samples)
            {
                continue;
            }

            if ((capabilities.supported_sample_counts & candidate) == 0 ||
                (candidate != KERA_ATTACHMENT_SAMPLE_COUNT_1 && !m_renderer.supportsAttachmentResolve()))
            {
                continue;
            }

            AttachmentPipelines candidate_pipelines{};
            AttachmentResources candidate_resources{};
            if (!createAttachmentPipelines(candidate, candidate_pipelines))
            {
                continue;
            }

            if (!buildAttachmentResources(extent, candidate, config, candidate_pipelines, candidate_resources))
            {
                destroyAttachmentPipelines(candidate_pipelines);
                continue;
            }

            pipelines = std::move(candidate_pipelines);
            resources = std::move(candidate_resources);
            return candidate;
        }
        return static_cast<KeraAttachmentSampleCount>(0);
    }

    bool MultiPassRenderingSample::applyAttachmentConfiguration(Extent2D extent,
                                                                const AttachmentPlaygroundConfig& config,
                                                                bool wait_for_idle)
    {
        if (extent.width == 0 || extent.height == 0)
        {
            return false;
        }
        if (wait_for_idle && !m_renderer.resize(extent))
        {
            sampleLogError("Failed to reach a frame-safe boundary for Attachment Playground reconfiguration.");
            return false;
        }

        AttachmentPipelines candidate_pipelines{};
        AttachmentResources candidate_resources{};
        // Build a complete replacement before retiring the working configuration.
        const KeraAttachmentSampleCount selected_sample_count =
            selectAttachmentSampleCount(extent, config, candidate_pipelines, candidate_resources);
        if (selected_sample_count == static_cast<KeraAttachmentSampleCount>(0))
        {
            sampleLogError("Attachment Playground could not build a complete requested MSAA/shadow configuration.");
            return false;
        }

        if (!destroyAttachmentResources(m_attachment_resources) || !destroyAttachmentPipelines(m_attachment_pipelines))
        {
            sampleLogError("Attachment Playground could not retire the prior configuration safely.");
            destroyAttachmentResources(candidate_resources);
            destroyAttachmentPipelines(candidate_pipelines);
            m_initialized = false;
            return false;
        }

        m_attachment_pipelines = std::move(candidate_pipelines);
        m_attachment_resources = std::move(candidate_resources);
        m_render_extent = extent;
        m_scene_sample_count = selected_sample_count;
        m_active_config = config;

        const uint32_t actual_samples = attachmentSampleCountValue(m_scene_sample_count);
        if (config.requested_msaa_samples != 0 && actual_samples != config.requested_msaa_samples)
        {
            sampleLogWarning("Attachment Playground requested " + std::to_string(config.requested_msaa_samples) +
                             "x MSAA and selected " + std::to_string(actual_samples) + "x.");
        }
        else
        {
            sampleLogInfo("Attachment Playground selected " + std::to_string(actual_samples) + "x MSAA.");
        }
        logAttachmentConfiguration(config, actual_samples, extent);
        return true;
    }

    bool MultiPassRenderingSample::applyPendingConfiguration()
    {
        if (!m_config_dirty || attachmentConfigsEqual(m_active_config, m_requested_config))
        {
            m_config_dirty = false;
            return true;
        }

        if (!attachmentResourcesDiffer(m_active_config, m_requested_config))
        {
            m_active_config = m_requested_config;
            m_config_dirty = false;
            m_configuration_error.clear();
            sampleLogInfo("Attachment Playground updated shadows and diagnostic view without recreating attachments.");
            logAttachmentConfiguration(m_active_config, attachmentSampleCountValue(m_scene_sample_count),
                                       m_render_extent);
            return true;
        }

        if (!applyAttachmentConfiguration(m_render_extent, m_requested_config, true))
        {
            if (m_initialized)
            {
                m_configuration_error = "Requested configuration was rejected; active settings were retained.";
                m_requested_config = m_active_config;
                m_config_dirty = false;
                sampleLogError(
                    "Attachment Playground configuration change was rejected; active settings were retained.");
            }
            return false;
        }
        m_config_dirty = false;
        m_configuration_error.clear();
        return true;
    }

    bool MultiPassRenderingSample::destroyDescriptorSets(std::vector<DescriptorSetHandle>& sets)
    {
        bool success = true;
        for (auto& set : sets)
        {
            if (set.isValid() && !m_renderer.destroyDescriptorSet(set))
            {
                success = false;
            }
            else
            {
                set = {};
            }
        }
        if (success)
        {
            sets.clear();
        }
        return success;
    }

    bool MultiPassRenderingSample::destroyAttachmentResources(AttachmentResources& resources)
    {
        bool success = true;
        // Visit every group even if an earlier release failed.
        for (auto* group :
             {&resources.shadow_comparison_active_sponza_scene_descriptor_sets,
              &resources.shadow_comparison_active_sponza_scene_double_sided_descriptor_sets,
              &resources.shadow_comparison_sponza_scene_descriptor_sets,
              &resources.shadow_comparison_sponza_scene_double_sided_descriptor_sets,
              &resources.msaa_reference_sponza_scene_descriptor_sets,
              &resources.msaa_reference_sponza_scene_double_sided_descriptor_sets,
              &resources.sponza_scene_descriptor_sets, &resources.sponza_scene_double_sided_descriptor_sets,
              &resources.sponza_shadow_descriptor_sets, &resources.sponza_shadow_double_sided_descriptor_sets})
        {
            if (!destroyDescriptorSets(*group))
            {
                success = false;
            }
        }

        for (auto* handle :
             {&resources.shadow_comparison_scene_descriptor_set, &resources.msaa_reference_scene_descriptor_set,
              &resources.shadow_comparison_descriptor_set, &resources.msaa_comparison_descriptor_set,
              &resources.scene_descriptor_set, &resources.shadow_inset_descriptor_set,
              &resources.shadow_preview_descriptor_set, &resources.composite_descriptor_set})
        {
            if (handle->isValid() && !m_renderer.destroyDescriptorSet(*handle))
            {
                success = false;
                continue;
            }
            *handle = {};
        }

        for (auto* handle :
             {&resources.shadow_comparison_scene_depth, &resources.shadow_comparison_scene_msaa,
              &resources.shadow_comparison_active_scene_depth, &resources.shadow_comparison_active_scene_msaa,
              &resources.shadow_comparison_active_scene, &resources.msaa_reference_scene_depth,
              &resources.msaa_reference_scene, &resources.shadow_comparison_reference, &resources.shadow,
              &resources.scene_depth, &resources.scene_msaa, &resources.scene})
        {
            if (handle->isValid() && !m_renderer.destroyTexture(*handle))
            {
                success = false;
                continue;
            }
            *handle = {};
        }
        return success;
    }

    bool MultiPassRenderingSample::destroyAttachmentPipelines(AttachmentPipelines& pipelines)
    {
        bool success = true;
        for (auto* handle : {&pipelines.msaa_reference_sponza_scene_double_sided,
                             &pipelines.msaa_reference_sponza_scene, &pipelines.msaa_reference_scene,
                             &pipelines.sponza_scene_double_sided, &pipelines.sponza_scene, &pipelines.scene})
        {
            if (handle->isValid() && !m_renderer.destroyGraphicsPipeline(*handle))
            {
                success = false;
                continue;
            }
            *handle = {};
        }
        return success;
    }

    void MultiPassRenderingSample::update(float delta_time)
    {
        pollPerformanceTiming();
        m_elapsed_seconds += delta_time;
        if (m_uses_sponza && m_sun_orbit_enabled)
        {
            constexpr float kFullTurnRadians = 6.28318530718f;
            const float elapsed_seconds = std::clamp(delta_time, 0.0f, 0.25f);
            const float period_seconds = std::max(m_sun_orbit_period_seconds, 1.0f);
            m_sun_orbit_phase_radians = std::fmod(
                m_sun_orbit_phase_radians + elapsed_seconds * kFullTurnRadians / period_seconds, kFullTurnRadians);
        }
        ++m_update_count;

        if (m_reconfigure_smoke && !m_config_dirty)
        {
            if (m_reconfigure_smoke_stage == 0 && m_update_count >= 2)
            {
                m_requested_config.requested_msaa_samples = 1;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
            else if (m_reconfigure_smoke_stage == 1 && m_update_count >= 3)
            {
                m_requested_config.requested_msaa_samples = 4;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
            else if (m_reconfigure_smoke_stage == 2 && m_update_count >= 4)
            {
                m_requested_config.shadow_resolution = 1024;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
            else if (m_reconfigure_smoke_stage == 3 && m_update_count >= 5)
            {
                m_requested_config.shadows_enabled = false;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
            else if (m_reconfigure_smoke_stage == 4 && m_update_count >= 6)
            {
                m_requested_config.shadows_enabled = true;
                m_requested_config.preview_shadow_map = true;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
            else if (m_reconfigure_smoke_stage == 5 && m_update_count >= 7)
            {
                m_requested_config.preview_shadow_map = false;
                m_config_dirty = true;
                ++m_reconfigure_smoke_stage;
            }
        }

        const bool configuration_applied = applyPendingConfiguration();
        if (m_reconfigure_smoke && m_reconfigure_smoke_stage == 6 && configuration_applied)
        {
            sampleLogInfo("ATTACHMENT_PLAYGROUND_RECONFIGURE_SMOKE complete active_msaa=" +
                          std::to_string(attachmentSampleCountValue(m_scene_sample_count)) +
                          " shadow_resolution=" + std::to_string(m_active_config.shadow_resolution) +
                          " shadows=" + std::string(m_active_config.shadows_enabled ? "on" : "off") +
                          " preview=" + std::string(m_active_config.preview_shadow_map ? "on" : "off"));
            ++m_reconfigure_smoke_stage;
        }
    }

    bool MultiPassRenderingSample::beginPerformanceTimingScope(FrameHandle frame, AttachmentPassTimingScope scope)
    {
        if (!m_gpu_timing_supported)
        {
            return true;
        }

        if (m_renderer.beginGpuTimingScope(frame, static_cast<uint32_t>(scope)))
        {
            return true;
        }

        if (m_performance_smoke)
        {
            sampleLogError(std::string("Failed to begin GPU timing scope: ") +
                           attachmentPassTimingName(static_cast<uint32_t>(scope)));
            m_performance_smoke_failed = true;
            return false;
        }
        return true;
    }

    bool MultiPassRenderingSample::endPerformanceTimingScope(FrameHandle frame, AttachmentPassTimingScope scope)
    {
        if (!m_gpu_timing_supported)
        {
            return true;
        }

        if (m_renderer.endGpuTimingScope(frame, static_cast<uint32_t>(scope)))
        {
            return true;
        }

        if (m_performance_smoke)
        {
            sampleLogError(std::string("Failed to end GPU timing scope: ") +
                           attachmentPassTimingName(static_cast<uint32_t>(scope)));
            m_performance_smoke_failed = true;
            return false;
        }
        return true;
    }

    void MultiPassRenderingSample::pollPerformanceTiming()
    {
        if (!m_gpu_timing_supported || m_performance_smoke_failed)
        {
            return;
        }

        KeraGpuTimingFrameList timing_frames{};
        if (!m_renderer.takeCompletedGpuTimings(timing_frames))
        {
            if (m_performance_smoke && !m_performance_smoke_reported)
            {
                sampleLogError("Failed to collect completed attachment GPU timings.");
                m_performance_smoke_failed = true;
            }
            return;
        }

        if (timing_frames.frame_count > 0)
        {
            const KeraGpuTimingFrame& latest_frame = timing_frames.frames[timing_frames.frame_count - 1];
            m_last_gpu_timing_frame = latest_frame.frame_index;
            m_last_gpu_timing_total_ms = 0.0;
            m_last_gpu_timing_samples.clear();
            m_last_gpu_timing_samples.reserve(latest_frame.sample_count);
            for (size_t sample_idx = 0; sample_idx < latest_frame.sample_count; ++sample_idx)
            {
                const KeraGpuTimingSample& sample = latest_frame.samples[sample_idx];
                m_last_gpu_timing_samples.push_back({sample.scope_id, sample.milliseconds});
                m_last_gpu_timing_total_ms += sample.milliseconds;
            }
        }

        if (!m_performance_smoke || m_performance_smoke_reported)
        {
            m_renderer.destroyGpuTimings(timing_frames);
            return;
        }

        for (size_t frame_idx = 0; frame_idx < timing_frames.frame_count; ++frame_idx)
        {
            const KeraGpuTimingFrame& timing_frame = timing_frames.frames[frame_idx];
            size_t expected_count = 3;
            if (m_active_config.shadows_enabled && m_attachment_resources.shadow_comparison_reference.isValid())
            {
                ++expected_count;
            }

            if (m_scene_sample_count != KERA_ATTACHMENT_SAMPLE_COUNT_1)
            {
                ++expected_count;
            }
            const bool render_shadow_comparison = m_active_config.shadows_enabled &&
                                                  m_active_config.preview_shadow_comparison &&
                                                  m_attachment_resources.shadow_comparison_reference.isValid() &&
                                                  m_attachment_resources.shadow_comparison_active_scene.isValid();
            if (render_shadow_comparison)
            {
                expected_count += 2;
                if (m_attachment_resources.shadow_comparison_active_scene_msaa.isValid())
                {
                    expected_count += 2;
                }
            }
            else if (m_attachment_resources.msaa_reference_scene.isValid())
            {
                ++expected_count;
            }

            if (timing_frame.sample_count != expected_count)
            {
                sampleLogError("Attachment GPU timing scope count mismatch: expected " +
                               std::to_string(expected_count) + ", observed " +
                               std::to_string(timing_frame.sample_count) + ".");
                m_performance_smoke_failed = true;
                m_renderer.destroyGpuTimings(timing_frames);
                return;
            }

            for (size_t sample_idx = 0; sample_idx < timing_frame.sample_count; ++sample_idx)
            {
                const KeraGpuTimingSample& timing = timing_frame.samples[sample_idx];
                if (!std::isfinite(timing.milliseconds) || timing.milliseconds < 0.0)
                {
                    sampleLogError("Attachment GPU timing result is not a finite duration.");
                    m_performance_smoke_failed = true;
                    m_renderer.destroyGpuTimings(timing_frames);
                    return;
                }
                sampleLogInfo("ATTACHMENT_GPU_TIMING frame=" + std::to_string(timing_frame.frame_index) +
                              " scope=" + attachmentPassTimingName(timing.scope_id) +
                              " milliseconds=" + std::to_string(timing.milliseconds));
            }

            if (!m_active_config.shadows_enabled)
            {
                sampleLogInfo("ATTACHMENT_PERFORMANCE_SMOKE expected_count=3 observed_count=3");
            }
            else
            {
                sampleLogInfo("ATTACHMENT_PERFORMANCE_SMOKE verified expected_count=" + std::to_string(expected_count) +
                              " observed_count=" + std::to_string(timing_frame.sample_count));
            }
            m_performance_smoke_reported = true;
            m_renderer.destroyGpuTimings(timing_frames);
            return;
        }
        m_renderer.destroyGpuTimings(timing_frames);
    }

    void MultiPassRenderingSample::resize(Extent2D extent)
    {
        if (extent.width == 0 || extent.height == 0 || !m_initialized)
        {
            return;
        }

        if (!recreateAttachmentResources(extent))
        {
            sampleLogError(
                "Attachment Playground retained its prior configuration after resize reconfiguration failed.");
            return;
        }
        ++m_non_zero_resize_count;
        m_capture_after_resize_frame_pending = m_capture_after_resize_smoke && m_non_zero_resize_count >= 3;
    }

#ifdef KERA_HAS_IMGUI
    void MultiPassRenderingSample::drawConfigurationControls()
    {
        constexpr const char* kMsaaOptions[] = {"Auto", "1x", "2x", "4x", "8x"};

        constexpr uint32_t kMsaaValues[] = {0, 1, 2, 4, 8};
        int msaa_index = 3;
        for (int i = 0; i < IM_ARRAYSIZE(kMsaaValues); ++i)
        {
            if (kMsaaValues[i] == m_requested_config.requested_msaa_samples)
            {
                msaa_index = i;
            }
        }
        if (ImGui::Combo("Requested MSAA", &msaa_index, kMsaaOptions, IM_ARRAYSIZE(kMsaaOptions)))
        {
            m_requested_config.requested_msaa_samples = kMsaaValues[msaa_index];
        }

        ImGui::Checkbox("Shadows", &m_requested_config.shadows_enabled);

        auto& config = m_requested_config;
        const auto preview = [&config](const char* label, bool& selected)
        {
            if (ImGui::Checkbox(label, &selected) && selected)
            {
                config.preview_shadow_map = config.preview_shadow_inset = false;
                config.preview_msaa_comparison = config.preview_shadow_comparison = false;
                selected = true;
            }
        };
        preview("Preview Shadow Map Full Screen", config.preview_shadow_map);
        preview("Preview Shadow Map", config.preview_shadow_inset);
        preview("Preview MSAA Comparison", config.preview_msaa_comparison);
        preview("Preview Shadow Comparison", config.preview_shadow_comparison);
        constexpr const char* kShadowOptions[] = {"1024 px", "2048 px", "4096 px"};
        int shadow_index =
            m_requested_config.shadow_resolution == 1024 ? 0 : (m_requested_config.shadow_resolution == 4096 ? 2 : 1);
        if (ImGui::Combo("Shadow Map Resolution", &shadow_index, kShadowOptions, IM_ARRAYSIZE(kShadowOptions)))
        {
            constexpr uint32_t kShadowResolutions[] = {1024, 2048, 4096};
            m_requested_config.shadow_resolution = kShadowResolutions[shadow_index];
        }

        if (m_uses_sponza)
        {
            ImGui::Checkbox("Animate sun", &m_sun_orbit_enabled);
            ImGui::SliderFloat("Sun orbit period", &m_sun_orbit_period_seconds, 30.0f, 300.0f, "%.0f s",
                               ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            if (ImGui::Button("Reset sun"))
            {
                m_sun_orbit_phase_radians = 0.0f;
            }
            ImGui::Text("Sun orbit: %s (%.0f s)", m_sun_orbit_enabled ? "running" : "paused",
                        m_sun_orbit_period_seconds);
        }

        if (ImGui::Button("Reset"))
        {
            m_requested_config = {};
        }
    }

    void MultiPassRenderingSample::drawConfigurationStatus()
    {
        ImGui::Separator();
        ImGui::Text("Active MSAA: %ux", attachmentSampleCountValue(m_scene_sample_count));
        ImGui::Text("Active Shadow Map: %u px", m_active_config.shadow_resolution);
        if (m_active_config.preview_msaa_comparison)
        {
            if (m_attachment_resources.msaa_reference_scene.isValid())
            {
                ImGui::Text("MSAA lens: 1x reference / %ux resolved", attachmentSampleCountValue(m_scene_sample_count));
            }
            else
            {
                ImGui::TextDisabled("MSAA lens needs active MSAA above 1x");
            }
        }

        if (m_active_config.preview_shadow_comparison)
        {
            if (m_attachment_resources.shadow_comparison_reference.isValid())
            {
                ImGui::Text("Shadow lens: 1024 px reference / %u px active", m_active_config.shadow_resolution);
                ImGui::TextUnformatted("Target: Sponza brick wall shadow transition");
            }
            else
            {
                ImGui::TextDisabled("Shadow lens needs Shadows on and a map above 1024 px");
            }
        }

        ImGui::TextUnformatted(m_uses_sponza ? "Scene: Sponza" : "Scene: procedural fallback");
        if (m_config_dirty)
        {
            ImGui::TextDisabled("Applying requested configuration...");
        }
        else if (!m_configuration_error.empty())
        {
            ImGui::TextDisabled("%s", m_configuration_error.c_str());
        }
    }

    void MultiPassRenderingSample::drawGpuTimings()
    {
        ImGui::Separator();
        if (!m_gpu_timing_supported)
        {
            ImGui::TextDisabled("GPU Pass Timings: unavailable");
        }
        else if (m_last_gpu_timing_samples.empty())
        {
            ImGui::TextDisabled("GPU Pass Timings: collecting...");
        }
        else if (ImGui::CollapsingHeader("GPU Pass Timings", ImGuiTreeNodeFlags_DefaultOpen))
        {
            const uint32_t active_msaa = attachmentSampleCountValue(m_scene_sample_count);
            ImGui::Text("Total: %.3f ms (frame %llu, %ux MSAA)", m_last_gpu_timing_total_ms,
                        static_cast<unsigned long long>(m_last_gpu_timing_frame), active_msaa);
            for (const GpuTimingDisplayEntry& entry : m_last_gpu_timing_samples)
            {
                if (entry.scope_id == static_cast<uint32_t>(AttachmentPassTimingScope::MAIN_SCENE))
                {
                    ImGui::Text("  Main scene (%ux%s): %.3f ms", active_msaa, active_msaa > 1 ? " MSAA" : "",
                                entry.milliseconds);
                }
                else
                {
                    ImGui::Text("  %s: %.3f ms", attachmentPassTimingName(entry.scope_id), entry.milliseconds);
                }
            }
            if (active_msaa == 1)
            {
                ImGui::TextDisabled("  Main scene resolve: skipped (1x MSAA)");
            }
        }
    }

#endif

    void MultiPassRenderingSample::drawUi()
    {
#ifdef KERA_HAS_IMGUI
        const ImVec2 display_size = ImGui::GetIO().DisplaySize;
        const ImVec2 default_position(12.0f, 180.0f);
        const ImVec2 maximum_size(std::max(320.0f, display_size.x - 24.0f),
                                  std::max(300.0f, display_size.y - default_position.y - 12.0f));
        const ImVec2 default_size(std::min(620.0f, maximum_size.x), std::min(520.0f, maximum_size.y));
        const ImVec2 minimum_size(std::min(520.0f, maximum_size.x), std::min(320.0f, maximum_size.y));
        ImGui::SetNextWindowPos(default_position, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(default_size, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(minimum_size, maximum_size);
        ImGui::Begin("Attachment Playground");

        const ImVec2 panel_position = ImGui::GetWindowPos();
        const ImVec2 panel_size = ImGui::GetWindowSize();
        const bool panel_is_offscreen =
            panel_position.x + panel_size.x < 32.0f || panel_position.y + panel_size.y < 32.0f ||
            panel_position.x > display_size.x - 32.0f || panel_position.y > display_size.y - 32.0f;
        if (panel_is_offscreen)
        {
            ImGui::SetWindowPos(default_position, ImGuiCond_Always);
            ImGui::SetWindowSize(default_size, ImGuiCond_Always);
        }

        drawConfigurationControls();
        drawConfigurationStatus();
        drawGpuTimings();

        ImGui::End();

        if (m_performance_smoke && m_performance_smoke_reported)
        {
            const ImVec2 marker_min(display_size.x * 0.02f, display_size.y * 0.02f);
            const ImVec2 marker_max(marker_min.x + 20.0f, marker_min.y + 20.0f);
            ImGui::GetForegroundDrawList()->AddRectFilled(marker_min, marker_max, IM_COL32(0, 255, 0, 255));
        }

        const bool configuration_changed = !attachmentConfigsEqual(m_active_config, m_requested_config);
        if (configuration_changed)
        {
            m_configuration_error.clear();
        }
        m_config_dirty = configuration_changed;
#endif
    }

    namespace
    {
        struct SponzaFrame
        {
            glm::vec3 camera_position;
            glm::mat4 view;
            glm::mat4 comparison_view;
            glm::mat4 projection;
            glm::vec3 light_direction;
            glm::mat4 light_view;
            glm::mat4 light_projection;
        };

        glm::vec3 sunDirection(float phase)
        {
            const auto initial = glm::normalize(glm::vec3(-0.45f, 0.78f, -0.43f));
            const float sine = std::sin(phase);
            const float cosine = std::cos(phase);
            return {initial.x * cosine - initial.z * sine, initial.y, initial.x * sine + initial.z * cosine};
        }

        SponzaFrame makeSponzaFrame(Extent2D extent, float sun_phase)
        {
            const float aspect =
                extent.height ? static_cast<float>(extent.width) / static_cast<float>(extent.height) : 16.0f / 9.0f;
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            const glm::vec3 eye(-9.50f, 1.80f, -0.31f);
            const glm::vec3 target(8.50f, 4.25f, -0.31f);
            // Aim farther down the hall to show the shadow edge on the brick wall.
            const glm::vec3 comparison_target(10.50f, 4.25f, -0.31f);

            const glm::vec3 center(-0.48f, 4.50f, -0.31f);
            const auto direction = sunDirection(sun_phase);
            const auto light_position = center + direction * 32.0f;
            return {
                .camera_position = eye,
                .view = glm::lookAt(eye, target, up),
                .comparison_view = glm::lookAt(eye, comparison_target, up),
                .projection = glm::perspectiveRH_ZO(glm::radians(52.0f), aspect, 0.1f, 100.0f),
                .light_direction = direction,
                .light_view = glm::lookAt(light_position, center, up),
                .light_projection = glm::orthoRH_ZO(-20.0f, 20.0f, -20.0f, 20.0f, 0.1f, 100.0f),
            };
        }

        void setCameraAndLighting(const SponzaFrame& frame, SponzaSceneUniforms& scene, SponzaShadowUniforms& shadow)
        {
            scene.view = frame.view;
            scene.projection = frame.projection;
            scene.camera_position = glm::vec4(frame.camera_position, 1.0f);
            scene.light_direction_shadow_bias = glm::vec4(frame.light_direction, 0.0015f);

            // Both passes must project geometry into the same shadow map coordinates.
            scene.light_view = frame.light_view;
            scene.light_projection = frame.light_projection;
            shadow.light_view = frame.light_view;
            shadow.light_projection = frame.light_projection;
        }

        void setModelTransform(const glm::mat4& model, SponzaSceneUniforms& scene, SponzaShadowUniforms& shadow)
        {
            scene.model = model;
            scene.normal_matrix = glm::transpose(glm::inverse(model));
            shadow.model = model;
        }

        void setSurfaceMaterial(const KeraGltfMaterialFactors& material, SponzaSceneUniforms& scene)
        {
            // Pack glTF material factors in the order expected by the scene shader.
            scene.base_color_factor = glm::make_vec4(material.base_color);
            scene.emissive_factor_normal_scale = glm::vec4(glm::make_vec3(material.emissive), material.normal_scale);
            scene.metallic_roughness_occlusion =
                glm::vec4(material.metallic, material.roughness, material.occlusion_strength, 0.0f);
            scene.alpha_mode_cutoff_double_sided =
                glm::vec4(toShaderAlphaMode(material.alpha_mode), material.alpha_cutoff,
                          material.double_sided != 0 ? 1.0f : 0.0f, 0.0f);
        }

        void setShadowMaterial(const KeraGltfMaterialFactors& material, SponzaShadowUniforms& shadow)
        {
            // The depth pass only needs alpha to cut out the same holes as the visible surface.
            shadow.alpha_mode_cutoff_base_alpha =
                glm::vec4(toShaderAlphaMode(material.alpha_mode), material.alpha_cutoff, material.base_color[3], 0.0f);
        }
    }  // namespace

    bool MultiPassRenderingSample::uploadSponzaUniforms(FrameHandle frame)
    {
        if (!m_uses_sponza) return true;

        const auto upload = [this, frame](BufferHandle buffer, const auto& uniforms)
        { return m_renderer.uploadUniformRingBuffer(buffer, frame, &uniforms, sizeof(uniforms)); };

        const auto camera_and_light = makeSponzaFrame(m_render_extent, m_sun_orbit_phase_radians);
        SponzaSceneUniforms scene{};
        SponzaShadowUniforms shadow{};
        setCameraAndLighting(camera_and_light, scene, shadow);

        for (uint32_t i = 0; i < m_sponza_scene.draw_count; ++i)
        {
            const auto& draw = m_sponza_scene.draw_items[i];
            setModelTransform(glm::make_mat4(draw.transform), scene, shadow);
            setSurfaceMaterial(draw.material_factors, scene);
            setShadowMaterial(draw.material_factors, shadow);

            // The comparison camera changes direction, not position or field of view.
            auto comparison = scene;
            comparison.view = camera_and_light.comparison_view;

            if (!upload(m_sponza_scene_uniform_buffers[i], scene)) return false;
            if (!upload(m_sponza_shadow_diagnostic_uniform_buffers[i], comparison)) return false;
            if (!upload(m_sponza_shadow_uniform_buffers[i], shadow)) return false;
        }
        return true;
    }

    MultiPassRenderingSample::SponzaBindings MultiPassRenderingSample::sponzaBindings(SceneMode mode,
                                                                                      bool double_sided) const
    {
        const auto& sets = m_attachment_resources;
        const auto& pipelines = m_attachment_pipelines;
        const auto scene = double_sided ? pipelines.sponza_scene_double_sided : pipelines.sponza_scene;
        switch (mode)
        {
            case SceneMode::SHADOW:
                return {double_sided ? m_sponza_shadow_double_sided_pipeline : m_sponza_shadow_pipeline,
                        double_sided ? sets.sponza_shadow_double_sided_descriptor_sets
                                     : sets.sponza_shadow_descriptor_sets};
            case SceneMode::MSAA_REFERENCE:
                return {double_sided ? pipelines.msaa_reference_sponza_scene_double_sided
                                     : pipelines.msaa_reference_sponza_scene,
                        double_sided ? sets.msaa_reference_sponza_scene_double_sided_descriptor_sets
                                     : sets.msaa_reference_sponza_scene_descriptor_sets};
            case SceneMode::SHADOW_COMPARISON_ACTIVE:
                return {scene, double_sided ? sets.shadow_comparison_active_sponza_scene_double_sided_descriptor_sets
                                            : sets.shadow_comparison_active_sponza_scene_descriptor_sets};
            case SceneMode::SHADOW_COMPARISON_REFERENCE:
                return {scene, double_sided ? sets.shadow_comparison_sponza_scene_double_sided_descriptor_sets
                                            : sets.shadow_comparison_sponza_scene_descriptor_sets};
            case SceneMode::MAIN:
            default:
                return {scene, double_sided ? sets.sponza_scene_double_sided_descriptor_sets
                                            : sets.sponza_scene_descriptor_sets};
        }
    }

    bool MultiPassRenderingSample::drawSponzaScene(FrameHandle frame, SceneMode mode)
    {
        const bool shadow_pass = mode == SceneMode::SHADOW;
        const bool shadow_diagnostic =
            mode == SceneMode::SHADOW_COMPARISON_ACTIVE || mode == SceneMode::SHADOW_COMPARISON_REFERENCE;
        const std::vector<BufferHandle>& uniform_buffers =
            shadow_pass
                ? m_sponza_shadow_uniform_buffers
                : (shadow_diagnostic ? m_sponza_shadow_diagnostic_uniform_buffers : m_sponza_scene_uniform_buffers);
        if (uniform_buffers.empty())
        {
            sampleLogError("Attachment Playground Sponza has no per-draw uniform buffers.");
            return false;
        }

        const uint32_t slot = m_renderer.getUniformRingBufferSlot(uniform_buffers.front(), frame);
        const uint32_t slot_count = m_renderer.getUniformRingBufferInfo(uniform_buffers.front()).slot_count;
        if (slot >= slot_count)
        {
            sampleLogError("Attachment Playground Sponza selected an invalid uniform-ring slot.");
            return false;
        }

        const auto single_sided = sponzaBindings(mode, false);
        const auto two_sided = sponzaBindings(mode, true);
        for (uint32_t draw_index = 0; draw_index < m_sponza_scene.draw_count; ++draw_index)
        {
            const KeraGltfLoadedModel& draw = m_sponza_scene.draw_items[draw_index];
            const bool double_sided = draw.material_factors.double_sided != 0;
            const auto& [pipeline, descriptor_sets] = double_sided ? two_sided : single_sided;

            // Sets are allocated draw by draw, with one entry per in-flight uniform slot.
            const size_t descriptor_index = static_cast<size_t>(draw_index) * slot_count + slot;
            if (descriptor_index >= descriptor_sets.size())
            {
                sampleLogError("Attachment Playground Sponza descriptor-set layout is incomplete.");
                return false;
            }

            m_renderer.bindPipeline(frame, pipeline);
            m_renderer.bindVertexBuffer(frame, 0, draw.vertex_buffer);
            m_renderer.bindIndexBuffer(frame, draw.index_buffer, static_cast<EIndexFormat>(draw.index_format));
            m_renderer.bindDescriptorSet(frame, pipeline, descriptor_sets[descriptor_index]);
            m_renderer.drawIndexed(frame, draw.index_count);
        }
        return true;
    }

    bool MultiPassRenderingSample::verifyCapture()
    {
        test::AttachmentCapture capture{};
        if (!test::takeAttachmentCapture(m_renderer.native(), kCaptureName, capture))
        {
            sampleLogError("Failed to retire the Multi-Pass offscreen capture.");
            return false;
        }

        const size_t expected_size = static_cast<size_t>(capture.width) * static_cast<size_t>(capture.height) * 4u;
        if (capture.width != m_render_extent.width || capture.height != m_render_extent.height ||
            capture.format != KERA_TEXTURE_FORMAT_RGBA8 || capture.bytes.size() != expected_size ||
            capture.bytes.empty())
        {
            sampleLogError("Multi-Pass offscreen capture returned unexpected dimensions, format, or byte count.");
            return false;
        }

        const size_t row_stride = static_cast<size_t>(capture.width) * 4u;
        const std::array<size_t, 4> corner_offsets = {
            0u,
            (static_cast<size_t>(capture.width) - 1u) * 4u,
            (static_cast<size_t>(capture.height) - 1u) * row_stride,
            (static_cast<size_t>(capture.height) - 1u) * row_stride + (static_cast<size_t>(capture.width) - 1u) * 4u,
        };

        std::array<uint32_t, 3> background_sum = {};
        for (const size_t corner_offset : corner_offsets)
        {
            for (size_t channel = 0; channel < background_sum.size(); ++channel)
            {
                background_sum[channel] += capture.bytes[corner_offset + channel];
            }
        }

        std::array<uint8_t, 3> background_rgb = {};
        for (size_t channel = 0; channel < background_rgb.size(); ++channel)
        {
            background_rgb[channel] = static_cast<uint8_t>(background_sum[channel] / corner_offsets.size());
        }

        size_t scene_pixel_count = 0;
        size_t shadowed_scene_pixel_count = 0;
        for (size_t offset = 0; offset < capture.bytes.size(); offset += 4u)
        {
            const uint32_t colour_distance =
                static_cast<uint32_t>(
                    std::abs(static_cast<int>(capture.bytes[offset + 0u]) - static_cast<int>(background_rgb[0]))) +
                static_cast<uint32_t>(
                    std::abs(static_cast<int>(capture.bytes[offset + 1u]) - static_cast<int>(background_rgb[1]))) +
                static_cast<uint32_t>(
                    std::abs(static_cast<int>(capture.bytes[offset + 2u]) - static_cast<int>(background_rgb[2])));
            if (colour_distance <= 18u)
            {
                continue;
            }
            ++scene_pixel_count;
            const uint32_t luma =
                54u * capture.bytes[offset + 0u] + 182u * capture.bytes[offset + 1u] + 18u * capture.bytes[offset + 2u];
            // Exclude partially covered edge pixels blended with the dark clear colour.
            shadowed_scene_pixel_count += colour_distance > 96u && luma < 51u * 255u ? 1u : 0u;
        }

        const size_t pixel_count = capture.bytes.size() / 4u;
        sampleLogInfo("Multi-Pass capture metrics: scene_pixels=" + std::to_string(scene_pixel_count) +
                      " shadowed_scene_pixels=" + std::to_string(shadowed_scene_pixel_count) +
                      " total_pixels=" + std::to_string(pixel_count));
        const size_t min_scene_coverage_denominator = m_uses_sponza ? 7u : 5u;
        if (scene_pixel_count * min_scene_coverage_denominator < pixel_count)
        {
            sampleLogError("Multi-Pass offscreen capture did not contain sufficient scene coverage.");
            return false;
        }

        if (!m_uses_sponza && m_active_config.shadows_enabled && shadowed_scene_pixel_count * 200u < pixel_count)
        {
            sampleLogError("Multi-Pass offscreen capture did not contain sufficient shadow coverage.");
            return false;
        }

        // The procedural fallback has no intentionally dark albedo, while Sponza does.
        // Allow a small antialiasing fringe without accepting visible fallback shadow coverage.
        if (!m_uses_sponza && !m_active_config.shadows_enabled && shadowed_scene_pixel_count * 1000u > pixel_count)
        {
            sampleLogError("Multi-Pass shadows-disabled capture contained excessive shadowed scene pixels.");
            return false;
        }

        const std::string capture_suffix = m_capture_after_resize_smoke ? " after final resize" : "";
        sampleLogInfo("Multi-Pass offscreen capture verified" + capture_suffix + ": " + std::to_string(capture.width) +
                      "x" + std::to_string(capture.height) + " RGBA8 " + std::to_string(capture.bytes.size()) +
                      " bytes.");
        if (!m_active_config.shadows_enabled)
        {
            sampleLogInfo(m_uses_sponza ? "Multi-Pass Sponza shadows-disabled scene capture verified."
                                        : "Multi-Pass shadows-disabled capture verified.");
        }
        else if (m_uses_sponza)
        {
            sampleLogInfo("Multi-Pass Sponza scene capture verified.");
        }
        else
        {
            sampleLogInfo("Multi-Pass shadow coverage verified.");
        }
        return true;
    }

    void MultiPassRenderingSample::destroySponzaResources()
    {
        for (BufferHandle uniform_buffer : m_sponza_shadow_uniform_buffers)
        {
            if (uniform_buffer.isValid())
            {
                m_renderer.destroyBuffer(uniform_buffer);
            }
        }

        m_sponza_shadow_uniform_buffers.clear();
        for (BufferHandle uniform_buffer : m_sponza_shadow_diagnostic_uniform_buffers)
        {
            if (uniform_buffer.isValid())
            {
                m_renderer.destroyBuffer(uniform_buffer);
            }
        }

        m_sponza_shadow_diagnostic_uniform_buffers.clear();
        for (BufferHandle uniform_buffer : m_sponza_scene_uniform_buffers)
        {
            if (uniform_buffer.isValid())
            {
                m_renderer.destroyBuffer(uniform_buffer);
            }
        }

        m_sponza_scene_uniform_buffers.clear();
        if (m_sponza_scene.draw_items)
        {
            m_renderer.destroyGltfScene(m_sponza_scene);
        }
        m_sponza_scene = {};
        m_uses_sponza = false;
    }

    void MultiPassRenderingSample::cleanup()
    {
        m_initialized = false;
        destroyAttachmentResources(m_attachment_resources);
        destroyAttachmentPipelines(m_attachment_pipelines);
        destroySponzaResources();
        if (m_shadow_inset_sampler.isValid())
        {
            m_renderer.destroySampler(m_shadow_inset_sampler);
            m_shadow_inset_sampler = {};
        }

        if (m_scene_sampler.isValid())
        {
            m_renderer.destroySampler(m_scene_sampler);
            m_scene_sampler = {};
        }

        if (m_sponza_shadow_double_sided_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_sponza_shadow_double_sided_pipeline);
            m_sponza_shadow_double_sided_pipeline = {};
        }

        if (m_sponza_shadow_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_sponza_shadow_pipeline);
            m_sponza_shadow_pipeline = {};
        }

        if (m_shadow_comparison_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_shadow_comparison_pipeline);
            m_shadow_comparison_pipeline = {};
        }

        if (m_msaa_comparison_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_msaa_comparison_pipeline);
            m_msaa_comparison_pipeline = {};
        }

        if (m_shadow_inset_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_shadow_inset_pipeline);
            m_shadow_inset_pipeline = {};
        }

        if (m_shadow_preview_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_shadow_preview_pipeline);
            m_shadow_preview_pipeline = {};
        }

        if (m_composite_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_composite_pipeline);
            m_composite_pipeline = {};
        }

        if (m_shadow_pipeline.isValid())
        {
            m_renderer.destroyGraphicsPipeline(m_shadow_pipeline);
            m_shadow_pipeline = {};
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

        if (m_scene_index_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_scene_index_buffer);
            m_scene_index_buffer = {};
        }

        if (m_scene_vertex_buffer.isValid())
        {
            m_renderer.destroyBuffer(m_scene_vertex_buffer);
            m_scene_vertex_buffer = {};
        }

        if (m_sponza_shadow_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_sponza_shadow_shader_program);
            m_sponza_shadow_shader_program = {};
        }

        if (m_sponza_scene_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_sponza_scene_shader_program);
            m_sponza_scene_shader_program = {};
        }

        if (m_shadow_comparison_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_shadow_comparison_shader_program);
            m_shadow_comparison_shader_program = {};
        }

        if (m_msaa_comparison_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_msaa_comparison_shader_program);
            m_msaa_comparison_shader_program = {};
        }

        if (m_shadow_inset_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_shadow_inset_shader_program);
            m_shadow_inset_shader_program = {};
        }

        if (m_shadow_preview_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_shadow_preview_shader_program);
            m_shadow_preview_shader_program = {};
        }

        if (m_composite_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_composite_shader_program);
            m_composite_shader_program = {};
        }

        if (m_shadow_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_shadow_shader_program);
            m_shadow_shader_program = {};
        }

        if (m_scene_shader_program.isValid())
        {
            m_renderer.destroyShaderProgram(m_scene_shader_program);
            m_scene_shader_program = {};
        }
    }
}  // namespace kera
