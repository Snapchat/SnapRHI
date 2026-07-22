#pragma once

#include "snap/rhi/DeviceCreateInfo.h"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
struct DeviceCreateInfo : public snap::rhi::DeviceCreateInfo {
    snap::rhi::backend::vulkan::APIVersion apiVersion = snap::rhi::backend::vulkan::APIVersion::Vulkan_1_0;

    std::span<const char* const> enabledInstanceExtensions;
    std::span<const char* const> enabledDeviceExtensions;

    /// Request Khronos Vulkan Validation Layers (VK_LAYER_KHRONOS_validation)
    /// and the VK_EXT_debug_utils messenger at instance creation.
    /// Only effective when the backend is built with validation layer support
    /// (SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS=1); otherwise silently ignored.
    /// Defaults to the compile-time setting so existing behaviour is preserved.
    bool enableValidationLayers = SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS;
};
} // namespace snap::rhi::backend::vulkan
