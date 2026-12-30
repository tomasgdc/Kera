// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/renderer/backend/vulkan/layout_utils.h"
#include "kera/renderer/backend/vulkan/vulkan_renderer.h"
#include "kera/renderer/command_buffer.h"
#include "kera/renderer/descriptor_contracts.h"
#include "kera/renderer/descriptors.h"
#include "kera/renderer/resource_registry.h"
#include "kera/renderer/validation.h"
#include "kera/utilities/logger.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>

namespace
{
    struct TestHandleTag
    {
    };

    using TestHandle = kera::Handle<TestHandleTag>;

    struct TestResource
    {
        int value = 0;
    };

}

TEST(KeraRendererLifecycle, RejectsUninitializedCommandBufferOperations)
{
    const kera::ELogLevel previous_log_level = kera::Logger::getInstance().getLogLevel();
    kera::Logger::getInstance().setLogLevel(kera::ELogLevel::FATAL);

    kera::CommandBuffer command_buffer;
    EXPECT_FALSE(command_buffer.begin());
    EXPECT_FALSE(command_buffer.end());
    EXPECT_FALSE(command_buffer.reset());
    EXPECT_FALSE(command_buffer.markSubmitted());
    command_buffer.markCompleted();
    EXPECT_FALSE(command_buffer.isRecording());
    EXPECT_FALSE(command_buffer.isPending());

    kera::Logger::getInstance().setLogLevel(previous_log_level);
}

TEST(KeraRendererLifecycle, ResourceRegistryRejectsStaleHandles)
{
    kera::ResourceRegistry<TestResource, TestHandle> registry;
    TestHandle handle = registry.emplace(TestResource{42});
    EXPECT_TRUE(handle.isValid());
    EXPECT_EQ(registry.activeCount(), 1u);
    EXPECT_NE(registry.get(handle), nullptr);
    EXPECT_TRUE(registry.remove(handle));
    EXPECT_EQ(registry.get(handle), nullptr);
    EXPECT_EQ(registry.activeCount(), 0u);
}

TEST(KeraRendererLifecycle, DescriptorLayoutsMatchByBindingNumber)
{
    const kera::DescriptorSetLayoutDesc descriptor_layout{
        .set = 0,
        .bindings =
            {
                {.binding = 0, .type = kera::EDescriptorType::UNIFORM_BUFFER, .stage = kera::EShaderStage::VERTEX},
                {.binding = 1, .type = kera::EDescriptorType::SAMPLED_IMAGE, .stage = kera::EShaderStage::FRAGMENT},
                {.binding = 2, .type = kera::EDescriptorType::SAMPLER, .stage = kera::EShaderStage::FRAGMENT},
            },
    };

    EXPECT_TRUE(kera::descriptorBindingAccepts(descriptor_layout, 0, kera::EDescriptorType::UNIFORM_BUFFER));
    EXPECT_FALSE(kera::descriptorBindingAccepts(descriptor_layout, 0, kera::EDescriptorType::SAMPLED_IMAGE));
    EXPECT_TRUE(kera::descriptorBindingAccepts(descriptor_layout, 1, kera::EDescriptorType::SAMPLED_IMAGE));
    EXPECT_TRUE(kera::descriptorBindingAccepts(descriptor_layout, 2, kera::EDescriptorType::SAMPLER));
    EXPECT_FALSE(kera::descriptorBindingAccepts(descriptor_layout, 3, kera::EDescriptorType::SAMPLER));

    kera::DescriptorSetLayoutDesc reordered_descriptor_layout{
        .set = 0,
        .bindings =
            {
                {.binding = 2, .type = kera::EDescriptorType::SAMPLER, .stage = kera::EShaderStage::FRAGMENT},
                {.binding = 1, .type = kera::EDescriptorType::SAMPLED_IMAGE, .stage = kera::EShaderStage::FRAGMENT},
                {.binding = 0, .type = kera::EDescriptorType::UNIFORM_BUFFER, .stage = kera::EShaderStage::VERTEX},
            },
    };
    EXPECT_TRUE(kera::descriptorSetLayoutsCompatible(descriptor_layout, reordered_descriptor_layout));

    reordered_descriptor_layout.bindings[0].type = kera::EDescriptorType::UNIFORM_BUFFER;
    EXPECT_FALSE(kera::descriptorSetLayoutsCompatible(descriptor_layout, reordered_descriptor_layout));
}

TEST(KeraRendererLifecycle, ResourceDescriptorsHaveStableDefaults)
{
    kera::GraphicsPipelineDesc default_pipeline_desc{};
    EXPECT_EQ(default_pipeline_desc.blend_mode, kera::EBlendModeKind::OPAQUE);

    kera::TextureDesc default_texture_desc{};
    EXPECT_EQ(default_texture_desc.mip_levels, 1u);
    EXPECT_FALSE(default_texture_desc.generate_mipmaps);
    EXPECT_EQ(kera::textureFullMipLevelCount(1, 1), 1u);
    EXPECT_EQ(kera::textureFullMipLevelCount(1024, 512), 11u);

    kera::SamplerDesc default_sampler_desc{};
    EXPECT_EQ(default_sampler_desc.mip_filter, kera::ESamplerMipFilter::LINEAR);
    EXPECT_EQ(default_sampler_desc.min_lod, 0.0f);
    EXPECT_EQ(default_sampler_desc.max_lod, 0.0f);
    EXPECT_EQ(default_sampler_desc.max_anisotropy, 1.0f);
    default_sampler_desc.address_mode_u = kera::ESamplerAddressMode::MIRRORED_REPEAT;
    EXPECT_EQ(default_sampler_desc.address_mode_u, kera::ESamplerAddressMode::MIRRORED_REPEAT);
}

TEST(KeraRendererLifecycle, RendererResultAndValidationReportPreserveErrors)
{
    const auto result = kera::rendererFailure<void>(kera::ErrorCode::INVALID_STATE, "renderer state rejected");
    EXPECT_FALSE(result);
    EXPECT_EQ(result.error().code(), kera::ErrorCode::INVALID_STATE);
    EXPECT_FALSE(std::string(result.error().message()).empty());

    kera::RendererValidationReport report;
    report.addIssue(kera::ErrorCode::INVALID_HANDLE, kera::ERendererValidationCategory::DESCRIPTOR, "invalid texture",
                    1, 2, "albedo");
    EXPECT_FALSE(report);
    ASSERT_FALSE(report.issues.empty());
    EXPECT_EQ(report.issues.front().code, kera::ErrorCode::INVALID_HANDLE);
    EXPECT_EQ(report.issues.front().category, kera::ERendererValidationCategory::DESCRIPTOR);
    EXPECT_EQ(kera::rendererValidationCategoryName(report.issues.front().category), std::string("Descriptor"));
    EXPECT_EQ(kera::textureFormatBytesPerPixel(kera::ETextureFormat::RGBA8), 4u);
    EXPECT_EQ(kera::textureFormatBytesPerPixel(kera::ETextureFormat::RGB_A8_SRGB), 4u);
    EXPECT_EQ(kera::textureFormatBytesPerPixel(kera::ETextureFormat::DEPTH32), 4u);
}

TEST(KeraRendererLifecycle, VulkanImageLayoutMasksUseSync2Stages)
{
    EXPECT_EQ(kera::vulkanStageMaskForImageLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL),
              VK_PIPELINE_STAGE_2_TRANSFER_BIT);
    EXPECT_EQ(kera::vulkanAccessMaskForImageLayout(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL),
              VK_ACCESS_2_TRANSFER_WRITE_BIT);
    EXPECT_EQ(kera::vulkanStageMaskForImageLayout(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
              VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT);
    EXPECT_EQ(kera::vulkanAccessMaskForImageLayout(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL),
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    EXPECT_EQ(kera::vulkanStageMaskForImageLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL),
              VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT);
    EXPECT_EQ(kera::vulkanAccessMaskForImageLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL),
              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

TEST(KeraRendererLifecycle, UniformDescriptorsPreservePhysicalOffsetsAndRejectOverflow)
{
    for (VkDeviceSize offset : {0u, 256u, 512u})
    {
        const auto info = kera::uniformDescriptorInfo(VK_NULL_HANDLE, 768, offset, 128);
        EXPECT_EQ(info.offset, offset);
        EXPECT_EQ(info.range, 128u);
    }
    EXPECT_EQ(kera::uniformDescriptorInfo(VK_NULL_HANDLE, 768, 512, 0).range, 256u);
    EXPECT_EQ(kera::uniformDescriptorInfo(VK_NULL_HANDLE, 768, 768, 0).range, 0u);
    EXPECT_EQ(kera::uniformDescriptorInfo(VK_NULL_HANDLE, 768, 256, UINT64_MAX).range, 0u);
}

TEST(KeraRendererLifecycle, RecordingProtectsBuffersAndFailedSubmissionBlocksAcquisition)
{
    const char* enabled = SDL_getenv("KERA_RUN_GPU_SMOKE");
    if (!enabled || std::string_view(enabled) != "1")
    {
        GTEST_SKIP() << "Requires Vulkan GPU smoke tests";
    }
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO));
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Kera lifecycle", 128, 128, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    ASSERT_NE(window, nullptr);
    kera::VulkanRenderer renderer;
    ASSERT_TRUE(renderer.initialize(window.get(), 128, 128));
    const auto program =
        renderer.createGraphicsShaderProgram({.path = KERA_SOURCE_DIR "/tests/recording_lifetime.slang"});
    ASSERT_TRUE(program.isValid());
    const auto pipeline = renderer.createGraphicsPipeline({}, program);
    ASSERT_TRUE(pipeline.isValid());
    const auto set = renderer.createDescriptorSet(pipeline);
    ASSERT_TRUE(set.isValid());
    const auto ring = renderer.createUniformRingBuffer(128, 3);
    ASSERT_TRUE(ring.isValid());
    const auto info = renderer.getUniformRingBufferInfo(ring);
    EXPECT_FALSE(renderer.updateDescriptorSet(set, 0u, ring, info.slot_stride * 3, 0));
    EXPECT_FALSE(renderer.updateDescriptorSet(set, 0u, ring, info.slot_stride, SIZE_MAX));
    ASSERT_TRUE(renderer.updateDescriptorSet(set, 0u, ring, info.slot_stride, 128));
    const auto indices = renderer.createBuffer(
        {.size = 12, .usage = kera::EBufferUsageKind::INDEX, .memory_access = kera::EMemoryAccess::CPU_WRITE});
    ASSERT_TRUE(indices.isValid());
    constexpr uint32_t kIndices[] = {0, 1, 2};
    ASSERT_TRUE(renderer.uploadBuffer(indices, kIndices, sizeof(kIndices)));
    const auto buffer = renderer.createBuffer({.size = 128, .usage = kera::EBufferUsageKind::VERTEX});
    ASSERT_TRUE(buffer.isValid());
    const auto frame = renderer.beginFrame();
    ASSERT_TRUE(frame.isValid());
    renderer.beginRenderPass(frame, {});
    renderer.bindPipeline(frame, pipeline);
    renderer.bindVertexBuffer(frame, 0, buffer);
    renderer.bindIndexBuffer(frame, indices, kera::EIndexFormat::U_INT32);
    renderer.bindDescriptorSet(frame, pipeline, set);
    renderer.drawIndexed(frame, 3);
    EXPECT_FALSE(renderer.destroyGraphicsPipeline(pipeline));
    EXPECT_FALSE(renderer.destroyDescriptorSet(set));
    EXPECT_FALSE(renderer.updateDescriptorSet(set, 0u, ring, 0, 128));
    EXPECT_FALSE(renderer.destroyBuffer(indices));
    EXPECT_FALSE(renderer.destroyBuffer(buffer));

    // An open pass forces rejection after acquisition but before queue submission.
    EXPECT_FALSE(renderer.endFrame(frame));
    EXPECT_FALSE(renderer.beginFrame().isValid());
    EXPECT_TRUE(renderer.destroyBuffer(buffer));
    EXPECT_TRUE(renderer.destroyBuffer(indices));
    EXPECT_TRUE(renderer.destroyDescriptorSet(set));
    EXPECT_TRUE(renderer.destroyGraphicsPipeline(pipeline));
    renderer.shutdown();
}
