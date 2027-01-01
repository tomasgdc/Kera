// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/renderer/device.h"

#include "kera/renderer/physical_device.h"
#include "kera/utilities/logger.h"
#include "vulkan_device_policy.h"

#include <vulkan/vulkan.h>

#include <set>

namespace kera
{

    Device::Device()
        : m_physical_device(VK_NULL_HANDLE)
        , m_device(VK_NULL_HANDLE)
        , m_graphics_queue(VK_NULL_HANDLE)
        , m_present_queue(VK_NULL_HANDLE)
        , m_command_pool(VK_NULL_HANDLE)
        , m_graphics_queue_family_index(0)
    {
    }

    Device::~Device()
    {
        shutdown();
    }

    Device::Device(Device&& other) noexcept
        : m_physical_device(other.m_physical_device)
        , m_device(other.m_device)
        , m_graphics_queue(other.m_graphics_queue)
        , m_present_queue(other.m_present_queue)
        , m_command_pool(other.m_command_pool)
        , m_graphics_queue_family_index(other.m_graphics_queue_family_index)
    {
        other.m_physical_device = VK_NULL_HANDLE;
        other.m_device = VK_NULL_HANDLE;
        other.m_graphics_queue = VK_NULL_HANDLE;
        other.m_present_queue = VK_NULL_HANDLE;
        other.m_command_pool = VK_NULL_HANDLE;
        other.m_graphics_queue_family_index = 0;
    }

    Device& Device::operator=(Device&& other) noexcept
    {
        if (this != &other)
        {
            shutdown();
            m_physical_device = other.m_physical_device;
            m_device = other.m_device;
            m_graphics_queue = other.m_graphics_queue;
            m_present_queue = other.m_present_queue;
            m_command_pool = other.m_command_pool;
            m_graphics_queue_family_index = other.m_graphics_queue_family_index;

            other.m_physical_device = VK_NULL_HANDLE;
            other.m_device = VK_NULL_HANDLE;
            other.m_graphics_queue = VK_NULL_HANDLE;
            other.m_present_queue = VK_NULL_HANDLE;
            other.m_command_pool = VK_NULL_HANDLE;
            other.m_graphics_queue_family_index = 0;
        }
        return *this;
    }

    bool Device::initialize(const PhysicalDevice& physical_device)
    {
        if (m_device)
        {
            shutdown();
        }

        if (!physical_device.isSuitable())
        {
            Logger::getInstance().error("No compatible Vulkan device selected.");
            return false;
        }

        const auto vk_physical_device = physical_device.getVulkanPhysicalDevice();
        const auto& queue_families = physical_device.getQueueFamilyIndices();
        std::vector<VkDeviceQueueCreateInfo> queue_create_infos;
        std::set<uint32_t> unique_queue_families = {static_cast<uint32_t>(queue_families.graphics_family),
                                                    static_cast<uint32_t>(queue_families.present_family)};

        float queue_priority = 1.0f;
        for (uint32_t queue_family : unique_queue_families)
        {
            VkDeviceQueueCreateInfo queue_create_info{};
            queue_create_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queue_create_info.queueFamilyIndex = queue_family;
            queue_create_info.queueCount = 1;
            queue_create_info.pQueuePriorities = &queue_priority;
            queue_create_infos.push_back(queue_create_info);
        }

        vulkanPolicy::FeatureChain enabled_feature_policy{};
        enabled_feature_policy.enableRequiredFeatures(physical_device.getFeatures());

        VkDeviceCreateInfo create_info{};
        create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        create_info.pNext = &enabled_feature_policy.features;
        create_info.queueCreateInfoCount = static_cast<uint32_t>(queue_create_infos.size());
        create_info.pQueueCreateInfos = queue_create_infos.data();
        create_info.pEnabledFeatures = nullptr;
        create_info.enabledExtensionCount = static_cast<uint32_t>(vulkanPolicy::kExtensions.size());
        create_info.ppEnabledExtensionNames = vulkanPolicy::kExtensions.data();

        VkResult result = vkCreateDevice(vk_physical_device, &create_info, nullptr, &m_device);
        if (result != VK_SUCCESS)
        {
            Logger::getInstance().error("Failed to create logical device: " + std::to_string(result));
            return false;
        }

        m_physical_device = vk_physical_device;
        m_graphics_queue_family_index = static_cast<uint32_t>(queue_families.graphics_family);
        vkGetDeviceQueue(m_device, static_cast<uint32_t>(queue_families.graphics_family), 0, &m_graphics_queue);
        vkGetDeviceQueue(m_device, static_cast<uint32_t>(queue_families.present_family), 0, &m_present_queue);

        // Create command pool
        if (!createCommandPool())
        {
            Logger::getInstance().error("Failed to create command pool");
            shutdown();
            return false;
        }

        Logger::getInstance().debug("Logical device created successfully");
        return true;
    }

    void Device::shutdown()
    {
        destroyCommandPool();

        if (m_device)
        {
            vkDestroyDevice(m_device, nullptr);
            m_physical_device = VK_NULL_HANDLE;
            m_device = VK_NULL_HANDLE;
            m_graphics_queue = VK_NULL_HANDLE;
            m_present_queue = VK_NULL_HANDLE;
            m_graphics_queue_family_index = 0;
            Logger::getInstance().debug("Logical device destroyed");
        }
    }

    bool Device::createCommandPool()
    {
        if (!m_device)
        {
            return false;
        }

        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = m_graphics_queue_family_index;

        VkResult result = vkCreateCommandPool(m_device, &pool_info, nullptr, &m_command_pool);
        if (result != VK_SUCCESS)
        {
            Logger::getInstance().error("Failed to create command pool: " + std::to_string(result));
            return false;
        }

        return true;
    }

    void Device::destroyCommandPool()
    {
        if (m_command_pool && m_device)
        {
            vkDestroyCommandPool(m_device, m_command_pool, nullptr);
            m_command_pool = VK_NULL_HANDLE;
        }
    }

}  // namespace kera
