// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdint>
#include <vector>
#include <QDebug>
#include <QLibrary>
#include "vulkan_devices.h"

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

static QStringList FindVulkanDevices() {
    // The launcher has to start without Vulkan too, so it isn't linked to it.
#ifdef _WIN32
    QLibrary library{"vulkan-1"};
#else
    QLibrary library{"vulkan", 1};
#endif
    const auto get_proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        library.load() ? library.resolve("vkGetInstanceProcAddr") : nullptr);
    if (get_proc == nullptr) {
        qWarning() << "Failed to load Vulkan:" << library.errorString();
        return {};
    }
    const auto create_instance =
        reinterpret_cast<PFN_vkCreateInstance>(get_proc(nullptr, "vkCreateInstance"));
    if (create_instance == nullptr) {
        return {};
    }

    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "shadLauncher5";
    app_info.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo instance_info{};
    instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_info.pApplicationInfo = &app_info;
#ifdef __APPLE__
    // MoltenVK is listed only when it's asked for.
    const char* extension = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    instance_info.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    instance_info.enabledExtensionCount = 1;
    instance_info.ppEnabledExtensionNames = &extension;
#endif
    VkInstance instance{};
    if (const VkResult result = create_instance(&instance_info, nullptr, &instance);
        result != VK_SUCCESS) {
        qWarning() << "Failed to create a Vulkan instance:" << result;
        return {};
    }

    const auto enumerate_devices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        get_proc(instance, "vkEnumeratePhysicalDevices"));
    const auto get_properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        get_proc(instance, "vkGetPhysicalDeviceProperties"));
    const auto destroy_instance =
        reinterpret_cast<PFN_vkDestroyInstance>(get_proc(instance, "vkDestroyInstance"));

    QStringList names;
    std::uint32_t count = 0;
    enumerate_devices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    enumerate_devices(instance, &count, devices.data());
    devices.resize(count);
    for (const VkPhysicalDevice device : devices) {
        VkPhysicalDeviceProperties properties{};
        get_properties(device, &properties);
        names.append(QString::fromUtf8(properties.deviceName));
    }
    destroy_instance(instance, nullptr);
    return names;
}

const QStringList& GetVulkanDevices() {
    static const QStringList devices = FindVulkanDevices();
    return devices;
}
