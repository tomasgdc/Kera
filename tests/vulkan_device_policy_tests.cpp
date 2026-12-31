// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "../src/renderer/vulkan_device_policy.h"

#include <gtest/gtest.h>

namespace kera::vulkanPolicy
{
    TEST(VulkanDevicePolicy, AcceptsNewerVersionsWithoutRaisingBaseline)
    {
        EXPECT_FALSE(supportsVersion(VK_API_VERSION_1_0));
        EXPECT_FALSE(supportsVersion(VK_API_VERSION_1_2));
        EXPECT_TRUE(supportsVersion(VK_API_VERSION_1_3));
        EXPECT_TRUE(supportsVersion(VK_MAKE_API_VERSION(0, 1, 4, 0)));
        EXPECT_FALSE(supportsVersion(VK_MAKE_API_VERSION(1, 1, 3, 0)));
    }

    TEST(VulkanDevicePolicy, RequiresOnlyUsedFeatures)
    {
        FeatureChain chain{};
        EXPECT_STREQ(chain.missingRequirement(), "synchronization2");
        chain.synchronization.synchronization2 = VK_TRUE;
        EXPECT_STREQ(chain.missingRequirement(), "dynamicRendering");
        chain.rendering.dynamicRendering = VK_TRUE;
        EXPECT_STREQ(chain.missingRequirement(), "timelineSemaphore");
        chain.timeline.timelineSemaphore = VK_TRUE;
        EXPECT_EQ(chain.missingRequirement(), nullptr);
    }

    TEST(VulkanDevicePolicy, EnablesOnlyRequestedFeatures)
    {
        VkPhysicalDeviceFeatures supported{};
        supported.geometryShader = VK_TRUE;
        FeatureChain enabled{};
        enabled.enableRequiredFeatures(supported);
        EXPECT_EQ(enabled.missingRequirement(), nullptr);
        EXPECT_FALSE(enabled.features.features.geometryShader);
        EXPECT_FALSE(enabled.features.features.samplerAnisotropy);
        supported.samplerAnisotropy = VK_TRUE;
        enabled.enableRequiredFeatures(supported);
        EXPECT_TRUE(enabled.features.features.samplerAnisotropy);
    }

    TEST(VulkanDevicePolicy, PrefersDiscreteThenIntegratedOverSoftware)
    {
        EXPECT_GT(preference(VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU), preference(VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU));
        EXPECT_GT(preference(VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU), preference(VK_PHYSICAL_DEVICE_TYPE_CPU));
    }
}
