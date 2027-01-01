// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "samples.h"

#include "basic_triangle_sample.h"
#include "damaged_helmet_ibl_lighting_sample.h"
#include "damaged_helmet_sample.h"
#include "instanced_triangle_many_lights_sample.h"
#include "instanced_triangle_sample.h"
#include "multi_pass_rendering_sample.h"
#include "render_context.h"
#include "sample_utils.h"
#include "stats_overlay.h"

#include <SDL3/SDL.h>

#ifdef KERA_HAS_RENDERDOC_API
#define NOMINMAX
#include <renderdoc_app.h>
#include <windows.h>
#endif

#include <chrono>

namespace kera
{

    namespace
    {
        constexpr int kInitialWindowWidth = 1280;
        constexpr int kInitialWindowHeight = 720;
        constexpr Extent2D kResizeSmokeExtent{800, 600};
        constexpr Extent2D kZeroResizeSmokeExtent{0, 0};
        constexpr Extent2D kMultiPassRestoreSmokeExtent{960, 540};
        constexpr Extent2D kMultiPassSecondResizeSmokeExtent{1024, 640};

        bool triggerCapture([[maybe_unused]] const char* path)
        {
#ifdef KERA_HAS_RENDERDOC_API
            const auto module = GetModuleHandleW(L"renderdoc.dll");
            if (!module)
            {
                return false;
            }

            const auto get_api = reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module, "RENDERDOC_GetAPI"));
            if (!get_api)
            {
                return false;
            }

            void* api{};
            if (get_api(eRENDERDOC_API_Version_1_0_0, &api) != 1)
            {
                return false;
            }
            const auto renderdoc = static_cast<RENDERDOC_API_1_0_0*>(api);
            renderdoc->SetCaptureFilePathTemplate(path);
            renderdoc->TriggerCapture();
            return true;
#else
            return false;
#endif
        }

        bool isPreviousSampleKey(const SDL_Event& event)
        {
            return event.key.key == SDLK_A;
        }

        bool isNextSampleKey(const SDL_Event& event)
        {
            return event.key.key == SDLK_D;
        }

        bool isToggleStatsKey(const SDL_Event& event)
        {
            return event.key.key == SDLK_F1;
        }

        void cleanupActiveSample(std::vector<std::unique_ptr<Sample>>& samples, int& active_sample_index)
        {
            if (active_sample_index < 0 || active_sample_index >= static_cast<int>(samples.size()))
            {
                return;
            }

            samples[active_sample_index]->cleanup();
            active_sample_index = -1;
        }

    }  // namespace

    struct SampleApplication::SampleWindow
    {
        SDL_Window* window = nullptr;
        int width = 0;
        int height = 0;
        bool should_close = false;
        bool was_resized = false;

        bool initialize(const char* title, int initial_width, int initial_height)
        {
            if (!SDL_Init(SDL_INIT_VIDEO))
            {
                sampleLogError("Failed to initialize SDL: " + std::string(SDL_GetError()));
                return false;
            }

            window = SDL_CreateWindow(title, initial_width, initial_height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
            if (!window)
            {
                sampleLogError("Failed to create SDL window: " + std::string(SDL_GetError()));
                return false;
            }

            width = initial_width;
            height = initial_height;
            should_close = false;
            was_resized = false;
            return true;
        }

        void shutdown()
        {
            if (window)
            {
                SDL_DestroyWindow(window);
                window = nullptr;
            }
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }

        void processEvents(Renderer* renderer, StatsOverlay* stats_overlay, SampleApplication& app)
        {
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                if (renderer)
                {
                    renderer->handleUiEvent(&event);
                }

                switch (event.type)
                {
                    case SDL_EVENT_QUIT:
                        should_close = true;
                        break;
                    case SDL_EVENT_WINDOW_RESIZED:
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                        width = event.window.data1;
                        height = event.window.data2;
                        was_resized = true;
                        break;
                    case SDL_EVENT_KEY_DOWN:
                        if (!event.key.repeat)
                        {
                            if (isPreviousSampleKey(event))
                            {
                                app.switchActiveSample(-1);
                            }
                            else if (isNextSampleKey(event))
                            {
                                app.switchActiveSample(1);
                            }
                            else if (isToggleStatsKey(event) && stats_overlay)
                            {
                                stats_overlay->toggleVisible();
                            }
                        }
                        break;
                    default:
                        break;
                }
            }
        }
    };

    SampleApplication::SampleApplication() : m_active_sample_index(-1) {}

    SampleApplication::~SampleApplication()
    {
        cleanupActiveSample(m_samples, m_active_sample_index);
        cleanupRenderer();
    }

    void SampleApplication::addSample(std::unique_ptr<Sample> sample)
    {
        m_samples.push_back(std::move(sample));
    }

    void SampleApplication::setActiveSample(int index)
    {
        if (index < 0 || index >= static_cast<int>(m_samples.size()))
        {
            sampleLogError("Invalid sample index: " + std::to_string(index));
            return;
        }

        cleanupActiveSample(m_samples, m_active_sample_index);

        m_active_sample_index = index;
        m_samples[m_active_sample_index]->initialize();
        sampleLogInfo("Switched to sample: " + m_samples[m_active_sample_index]->getName());
    }

    void SampleApplication::switchActiveSample(int offset)
    {
        if (m_samples.empty())
        {
            return;
        }

        const int sample_count = static_cast<int>(m_samples.size());
        const int current_index = m_active_sample_index < 0 ? 0 : m_active_sample_index;
        const int next_index = (current_index + offset + sample_count) % sample_count;
        if (next_index == m_active_sample_index)
        {
            return;
        }

        setActiveSample(next_index);
    }

    bool SampleApplication::initializeRenderer()
    {
        sampleLogInfo("Initializing renderer");

        m_window = std::make_unique<SampleWindow>();
        if (!m_window->initialize("Kera Samples", kInitialWindowWidth, kInitialWindowHeight))
        {
            sampleLogError("Failed to create window");
            return false;
        }
        sampleLogInfo("Window created successfully (" + std::to_string(kInitialWindowWidth) + "x" +
                      std::to_string(kInitialWindowHeight) + ")");

        auto renderer = Renderer::create({
            .backend = static_cast<KeraGraphicsBackend>(EGraphicsBackend::VULKAN),
            .sdl_window = m_window->window,
            .width = static_cast<uint32_t>(m_window->width),
            .height = static_cast<uint32_t>(m_window->height),
        });
        if (!renderer.isValid())
        {
            sampleLogError("Failed to create renderer");
            return false;
        }
        renderer.addShaderSearchDirectory("..");
        renderer.addShaderSearchDirectory("samples");
        m_renderer = std::make_unique<Renderer>(std::move(renderer));

        m_renderer->initializeUi();
        m_stats_overlay = std::make_unique<StatsOverlay>();

        sampleLogInfo("Renderer initialized successfully");
        return true;
    }

    bool SampleApplication::recreateSwapchainResources()
    {
        if (!m_window || !m_renderer)
        {
            return false;
        }

        const int width = m_window->width;
        const int height = m_window->height;
        if (width <= 0 || height <= 0)
        {
            return false;
        }

        sampleLogInfo("Recreating swapchain resources for window size " + std::to_string(width) + "x" +
                      std::to_string(height));

        if (!m_renderer->resize({
                static_cast<uint32_t>(width),
                static_cast<uint32_t>(height),
            }))
        {
            sampleLogError("Failed to resize renderer");
            return false;
        }

        if (m_active_sample_index >= 0 && m_active_sample_index < static_cast<int>(m_samples.size()))
        {
            m_samples[m_active_sample_index]->resize({
                static_cast<uint32_t>(width),
                static_cast<uint32_t>(height),
            });
        }

        m_window->was_resized = false;
        sampleLogInfo("Swapchain resources recreated successfully");
        return true;
    }

    void SampleApplication::cleanupRenderer()
    {
        cleanupActiveSample(m_samples, m_active_sample_index);

        if (m_stats_overlay)
        {
            m_stats_overlay.reset();
        }

        if (m_renderer)
        {
            m_renderer->shutdownUi();
        }

        if (m_renderer)
        {
            m_renderer->shutdown();
            m_renderer.reset();
        }
        if (m_window)
        {
            m_window->shutdown();
            m_window.reset();
        }
    }

    bool SampleApplication::run(const SampleRunOptions& options)
    {
        sampleLogInfo("Starting Kera Sample Application");

        if (!initializeRenderer())
        {
            sampleLogError("Failed to initialize renderer");
            return false;
        }
        if (m_stats_overlay)
        {
            m_stats_overlay->setVisible(options.show_stats_overlay);
        }

        addSample(std::make_unique<BasicTriangleSample>(*m_renderer));
        addSample(std::make_unique<InstancedTriangleSample>(*m_renderer));
        addSample(std::make_unique<InstancedTriangleManyLightsSample>(*m_renderer));
        addSample(std::make_unique<DamagedHelmetSample>(*m_renderer, options.damaged_helmet_debug_view,
                                                        options.damaged_helmet_fixed_yaw,
                                                        options.damaged_helmet_yaw_radians));
        addSample(std::make_unique<DamagedHelmetIBLLightingSample>(*m_renderer, options.damaged_helmet_debug_view,
                                                                   options.damaged_helmet_fixed_yaw,
                                                                   options.damaged_helmet_yaw_radians));
        AttachmentPlaygroundConfig attachment_config{
            .requested_msaa_samples = options.multi_pass_requested_msaa_samples,
            .shadow_resolution = options.multi_pass_shadow_resolution,
            .shadows_enabled = options.multi_pass_shadows_enabled,
            .preview_shadow_map = options.multi_pass_preview_shadow_map,
            .preview_shadow_inset = options.multi_pass_preview_shadow_inset,
            .preview_msaa_comparison = options.multi_pass_preview_msaa_comparison,
            .preview_shadow_comparison = options.multi_pass_preview_shadow_comparison,
        };
        addSample(std::make_unique<MultiPassRenderingSample>(
            *m_renderer, options.multi_pass_capture_smoke,
            options.multi_pass_capture_smoke && options.multi_pass_resize_smoke, attachment_config,
            options.multi_pass_reconfigure_smoke, options.multi_pass_performance_smoke,
            options.multi_pass_sun_orbit_phase_radians, options.multi_pass_sun_orbit_enabled));

        sampleLogInfo("Available samples:");
        for (size_t i = 0; i < m_samples.size(); ++i)
        {
            sampleLogInfo("  " + std::to_string(i) + ": " + m_samples[i]->getName());
        }

        if (m_samples.empty())
        {
            sampleLogWarning("No samples registered");
            return false;
        }

        uint32_t initial_sample_index = options.initial_sample_index;
        if (!options.initial_sample_id.empty())
        {
            if (options.initial_sample_id == "attachment-playground")
            {
                initial_sample_index = static_cast<uint32_t>(m_samples.size() - 1);
            }
            else
            {
                sampleLogError("Unknown sample id: " + options.initial_sample_id);
                return false;
            }
        }

        if (initial_sample_index >= m_samples.size())
        {
            sampleLogError("Requested sample index is out of range: " + std::to_string(initial_sample_index));
            return false;
        }

        setActiveSample(static_cast<int>(initial_sample_index));
        sampleLogInfo("Running windowed render loop");

        auto previous_frame_time = std::chrono::steady_clock::now();
        uint32_t rendered_frames = 0;
        const auto* capture_path = SDL_getenv("KERA_CAPTURE_FRAME");
        const bool capture_all = capture_path != nullptr && SDL_getenv("KERA_CAPTURE_ALL") != nullptr;
        bool resize_smoke_triggered = false;
        bool zero_resize_smoke_triggered = false;
        uint32_t multi_pass_resize_smoke_stage = 0;
        bool success = true;
        unsigned acquisition_failures = 0;
        while (!m_window->should_close)
        {
            const auto current_frame_time = std::chrono::steady_clock::now();
            const std::chrono::duration<float> frame_delta = current_frame_time - previous_frame_time;
            previous_frame_time = current_frame_time;

            const float delta_time = frame_delta.count();
            const float frame_time_ms = delta_time * 1000.0f;

            m_window->processEvents(m_renderer.get(), m_stats_overlay.get(), *this);
            if (m_active_sample_index < 0 || m_active_sample_index >= static_cast<int>(m_samples.size()))
            {
                success = false;
                break;
            }
            if (m_window->width <= 0 || m_window->height <= 0)
            {
                continue;
            }

            if (options.resize_smoke && !resize_smoke_triggered && rendered_frames > 0)
            {
                sampleLogInfo("Running resize smoke step at 800x600.");
                if (!m_renderer->resize(kResizeSmokeExtent))
                {
                    sampleLogError("Resize smoke step failed.");
                    success = false;
                    break;
                }
                m_samples[m_active_sample_index]->resize(kResizeSmokeExtent);
                resize_smoke_triggered = true;
            }
            if (options.zero_resize_smoke && !zero_resize_smoke_triggered && rendered_frames > 0)
            {
                sampleLogInfo("Running zero-size resize smoke step.");
                if (!m_renderer->resize(kZeroResizeSmokeExtent))
                {
                    sampleLogError("Zero-size resize smoke step failed.");
                    success = false;
                    break;
                }
                m_samples[m_active_sample_index]->resize(kZeroResizeSmokeExtent);
                zero_resize_smoke_triggered = true;
                sampleLogInfo("Sample zero-size resize completed.");
                break;
            }
            if (options.multi_pass_resize_smoke && rendered_frames > 0 && multi_pass_resize_smoke_stage < 4)
            {
                Extent2D extent{};
                const char* step_name = "";
                switch (multi_pass_resize_smoke_stage)
                {
                    case 0:
                        extent = kResizeSmokeExtent;
                        step_name = "first non-zero resize";
                        break;
                    case 1:
                        extent = kZeroResizeSmokeExtent;
                        step_name = "zero-size minimize";
                        break;
                    case 2:
                        extent = kMultiPassRestoreSmokeExtent;
                        step_name = "restore resize";
                        break;
                    default:
                        extent = kMultiPassSecondResizeSmokeExtent;
                        step_name = "second non-zero resize";
                        break;
                }
                sampleLogInfo(std::string("Running Multi-Pass resize smoke step: ") + step_name + ".");
                if (!m_renderer->resize(extent))
                {
                    sampleLogError("Multi-Pass resize smoke step failed.");
                    success = false;
                    break;
                }
                m_samples[m_active_sample_index]->resize(extent);
                ++multi_pass_resize_smoke_stage;
                if (extent.width == 0 || extent.height == 0)
                {
                    continue;
                }
            }

            if (m_window->was_resized)
            {
                if (m_window->width == 0 || m_window->height == 0)
                {
                    continue;
                }

                if (!recreateSwapchainResources())
                {
                    sampleLogError("Failed to handle window resize");
                    success = false;
                    break;
                }
            }

            Sample& active_sample = *m_samples[m_active_sample_index];
            // Keep smoke images independent of shader compilation and GPU speed.
            constexpr float kSmokeDeltaSeconds = 1.0f / 60.0f;
            active_sample.update(options.max_frames > 0 ? kSmokeDeltaSeconds : delta_time);

            if (rendered_frames == 1 && capture_path != nullptr)
            {
                std::string prefix{capture_path};
                if (capture_all)
                {
                    prefix += "/sample-" + std::to_string(m_active_sample_index) + "/capture";
                }
                if (!triggerCapture(prefix.c_str()))
                {
                    sampleLogError("RenderDoc capture requires the app header at build time and its Vulkan layer");
                    success = false;
                    break;
                }
            }

            if (m_renderer->isUiAvailable())
            {
                m_renderer->beginUi();
                if (options.show_sample_ui)
                {
                    active_sample.drawUi();
                }
                if (m_stats_overlay)
                {
                    m_stats_overlay->draw(*m_renderer, m_active_sample_index, active_sample.getName(), frame_time_ms);
                }
                m_renderer->endUi();
            }

            auto frame = m_renderer->beginFrame();
            if (!frame.isValid())
            {
                // Allow a transient out-of-date swapchain to be recreated.
                if (++acquisition_failures >= 3)
                {
                    sampleLogError("Repeated frame acquisition failure.");
                    success = false;
                    break;
                }
                continue;
            }

            acquisition_failures = 0;
            RenderContext context(*m_renderer, frame);
            active_sample.render(context);
            if (!context.hasRenderedBackbuffer())
            {
                sampleLogError("Sample failed to record the backbuffer.");
                success = false;
                break;
            }

            if (!frame.submit())
            {
                sampleLogError("Failed to end frame");
                success = false;
                break;
            }

            ++rendered_frames;
            if (options.max_frames > 0 && rendered_frames >= options.max_frames)
            {
                const int next_index = m_active_sample_index + 1;
                if (capture_all && next_index < static_cast<int>(m_samples.size()))
                {
                    setActiveSample(next_index);
                    rendered_frames = 0;
                    continue;
                }
                sampleLogInfo("Sample smoke frame limit reached.");
                break;
            }
        }

        cleanupRenderer();
        return success;
    }

}  // namespace kera
