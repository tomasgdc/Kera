// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <string>

namespace kera::vulkanPolicy
{
    inline constexpr auto kApiVersion = VK_API_VERSION_1_3;
    inline constexpr std::array<const char*, 1> kExtensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    inline bool supportsVersion(uint32_t version)
    {
        return VK_API_VERSION_VARIANT(version) == 0 && version >= kApiVersion;
    }

    inline std::string versionString(uint32_t version)
    {
        return std::to_string(VK_API_VERSION_MAJOR(version)) + "." + std::to_string(VK_API_VERSION_MINOR(version)) +
               "." + std::to_string(VK_API_VERSION_PATCH(version));
    }

    // The chain points into itself. Query support and request features on separate instances.
    struct FeatureChain
    {
        VkPhysicalDeviceFeatures2 features{};
        VkPhysicalDeviceSynchronization2Features synchronization{};
        VkPhysicalDeviceDynamicRenderingFeatures rendering{};
        VkPhysicalDeviceTimelineSemaphoreFeatures timeline{};

        FeatureChain()
        {
            features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            features.pNext = &synchronization;
            synchronization.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES;
            synchronization.pNext = &rendering;
            rendering.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
            rendering.pNext = &timeline;
            timeline.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
        }

        FeatureChain(const FeatureChain&) = delete;

        FeatureChain& operator=(const FeatureChain&) = delete;

        const char* missingRequirement() const
        {
            if (!synchronization.synchronization2)
            {
                return "synchronization2";
            }
            if (!rendering.dynamicRendering)
            {
                return "dynamicRendering";
            }
            if (!timeline.timelineSemaphore)
            {
                return "timelineSemaphore";
            }
            return nullptr;
        }

        void enableRequiredFeatures(const VkPhysicalDeviceFeatures& supported)
        {
            synchronization.synchronization2 = VK_TRUE;
            rendering.dynamicRendering = VK_TRUE;
            timeline.timelineSemaphore = VK_TRUE;
            features.features.samplerAnisotropy = supported.samplerAnisotropy;
        }
    };

    inline int preference(VkPhysicalDeviceType type)
    {
        switch (type)
        {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                return 3;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                return 2;
            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                return 0;
            default:
                return 1;
        }
    }
}
