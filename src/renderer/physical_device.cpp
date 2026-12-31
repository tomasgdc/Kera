// Copyright 2026 Tomas Mikalauskas
// SPDX-License-Identifier: Apache-2.0

#include "kera/renderer/physical_device.h"

#include "kera/utilities/logger.h"
#include "vulkan_device_policy.h"

#include <vulkan/vulkan.h>

#include <set>
#include <string>
#include <utility>

namespace kera
{

    namespace
    {

        bool checkDeviceExtensionSupport(VkPhysicalDevice device)
        {
            uint32_t extension_count;
            if (vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, nullptr) != VK_SUCCESS)
            {
                Logger::getInstance().error("vkEnumerateDeviceExtensionProperties failed.");
                return false;
            }

            std::vector<VkExtensionProperties> available_extensions(extension_count);
            if (vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, available_extensions.data()) !=
                VK_SUCCESS)
            {
                Logger::getInstance().error("vkEnumerateDeviceExtensionProperties failed.");
                return false;
            }

            std::set<std::string> required_extensions(vulkanPolicy::kExtensions.begin(),
                                                      vulkanPolicy::kExtensions.end());

            for (const auto& extension : available_extensions)
            {
                required_extensions.erase(extension.extensionName);
            }

            return required_extensions.empty();
        }

        QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface)
        {
            QueueFamilyIndices indices;

            uint32_t queue_family_count = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &queue_family_count, nullptr);

            std::vector<VkQueueFamilyProperties> queue_families(queue_family_count);
            vkGetPhysicalDeviceQueueFamilyProperties(device, &queue_family_count, queue_families.data());

            int i = 0;
            for (const auto& queue_family : queue_families)
            {
                if (queue_family.queueFlags & VK_QUEUE_GRAPHICS_BIT)
                {
                    indices.graphics_family = i;
                }

                VkBool32 present_support = false;
                if (vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present_support) != VK_SUCCESS)
                {
                    Logger::getInstance().error("vkGetPhysicalDeviceSurfaceSupportKHR failed.");
                    return {};
                }

                if (present_support)
                {
                    indices.present_family = i;
                }

                if (indices.isComplete())
                {
                    break;
                }

                i++;
            }

            return indices;
        }

        SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface)
        {
            SwapChainSupportDetails details{};

            if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities) != VK_SUCCESS)
            {
                Logger::getInstance().error("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed.");
                return {};
            }

            uint32_t format_count;
            if (vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &format_count, nullptr) != VK_SUCCESS)
            {
                Logger::getInstance().error("vkGetPhysicalDeviceSurfaceFormatsKHR failed.");
                return {};
            }

            if (format_count != 0)
            {
                details.formats.resize(format_count);
                if (vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &format_count, details.formats.data()) !=
                    VK_SUCCESS)
                {
                    Logger::getInstance().error("vkGetPhysicalDeviceSurfaceFormatsKHR failed.");
                    return {};
                }
            }

            uint32_t present_mode_count;
            if (vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &present_mode_count, nullptr) != VK_SUCCESS)
            {
                Logger::getInstance().error("vkGetPhysicalDeviceSurfacePresentModesKHR failed.");
                return {};
            }

            if (present_mode_count != 0)
            {
                details.present_modes.resize(present_mode_count);
                if (vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &present_mode_count,
                                                              details.present_modes.data()) != VK_SUCCESS)
                {
                    Logger::getInstance().error("vkGetPhysicalDeviceSurfacePresentModesKHR failed.");
                    return {};
                }
            }

            return details;
        }

    }  // anonymous namespace

    PhysicalDevice::PhysicalDevice() : m_physical_device(VK_NULL_HANDLE) {}

    bool PhysicalDevice::initialize(VkInstance instance, VkSurfaceKHR surface)
    {
        shutdown();
        pickPhysicalDevice(instance, surface);
        return m_physical_device != VK_NULL_HANDLE;
    }

    void PhysicalDevice::shutdown()
    {
        m_physical_device = VK_NULL_HANDLE;
    }

    void PhysicalDevice::pickPhysicalDevice(VkInstance instance, VkSurfaceKHR surface)
    {
        uint32_t device_count = 0;
        if (vkEnumeratePhysicalDevices(instance, &device_count, nullptr) != VK_SUCCESS)
        {
            Logger::getInstance().error("vkEnumeratePhysicalDevices failed.");
            return;
        }

        if (device_count == 0)
        {
            Logger::getInstance().error("Failed to find GPUs with Vulkan support");
            return;
        }

        std::vector<VkPhysicalDevice> devices(device_count);
        if (vkEnumeratePhysicalDevices(instance, &device_count, devices.data()) != VK_SUCCESS)
        {
            Logger::getInstance().error("vkEnumeratePhysicalDevices failed.");
            return;
        }

        devices.resize(device_count);
        int best_preference = -1;
        for (const auto device : devices)
        {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(device, &properties);
            const std::string prefix = std::string("Skipping ") + properties.deviceName + ": ";
            if (!vulkanPolicy::supportsVersion(properties.apiVersion))
            {
                Logger::getInstance().info(prefix + "requires Vulkan 1.3, found " +
                                           vulkanPolicy::versionString(properties.apiVersion));
                continue;
            }

            vulkanPolicy::FeatureChain supported{};
            vkGetPhysicalDeviceFeatures2(device, &supported.features);
            if (const auto* missing = supported.missingRequirement())
            {
                Logger::getInstance().info(prefix + "missing " + missing);
                continue;
            }

            if (!checkDeviceExtensionSupport(device))
            {
                Logger::getInstance().info(prefix + "VK_KHR_swapchain unavailable");
                continue;
            }

            const auto queues = findQueueFamilies(device, surface);
            if (!queues.isComplete())
            {
                Logger::getInstance().info(prefix + "missing graphics or presentation queue");
                continue;
            }
            
            auto swapchain = querySwapChainSupport(device, surface);
            if (swapchain.formats.empty() || swapchain.present_modes.empty())
            {
                Logger::getInstance().info(prefix + "no usable surface formats or present modes");
                continue;
            }

            const int preference = vulkanPolicy::preference(properties.deviceType);
            if (preference > best_preference)
            {
                best_preference = preference;
                m_physical_device = device;
                m_properties = properties;
                m_features = supported.features.features;
                m_queue_families = queues;
                m_swap_chain_support = std::move(swapchain);
            }
        }

        if (m_physical_device == VK_NULL_HANDLE)
        {
            Logger::getInstance().error("Failed to find a suitable GPU");
        }
        else
        {
            Logger::getInstance().info("Selected physical device: " + getDeviceName());
        }
    }

    bool PhysicalDevice::checkDeviceExtensionSupport(VkPhysicalDevice device) const
    {
        return ::kera::checkDeviceExtensionSupport(device);
    }

    QueueFamilyIndices PhysicalDevice::findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface) const
    {
        return ::kera::findQueueFamilies(device, surface);
    }

    SwapChainSupportDetails PhysicalDevice::querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface) const
    {
        return ::kera::querySwapChainSupport(device, surface);
    }

    bool PhysicalDevice::isSuitable() const
    {
        return m_physical_device != VK_NULL_HANDLE && m_queue_families.isComplete();
    }

    std::string PhysicalDevice::getDeviceName() const
    {
        if (m_physical_device)
        {
            return m_properties.deviceName;
        }
        return "No device selected";
    }

    bool PhysicalDevice::refreshSwapchainSupport(VkSurfaceKHR surface)
    {
        if (m_physical_device == VK_NULL_HANDLE || surface == VK_NULL_HANDLE)
        {
            return false;
        }

        m_swap_chain_support = querySwapChainSupport(m_physical_device, surface);
        return !m_swap_chain_support.formats.empty() && !m_swap_chain_support.present_modes.empty();
    }

}  // namespace kera
