#pragma once

#include "snap/rhi/Enums.h"
#include "snap/rhi/common/OS.h"
#include <cstdint>
#include <snap/rhi/common/Platform.h>
#include <string_view>

#if SNAP_RHI_OS_WINDOWS()
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif
#endif

#if SNAP_RHI_OS_APPLE()
#ifndef VK_USE_PLATFORM_METAL_EXT
#define VK_USE_PLATFORM_METAL_EXT 1
#endif
#endif

#if SNAP_RHI_VULKAN_STATIC_LINK
// Static linking mode: MoltenVK is linked directly into the binary.
// Use the standard Vulkan headers — function calls resolve at link time
// without GLAD's dlsym-based runtime loader.
#include <vulkan/vulkan.h>
#define SNAP_RHI_VULKAN_DYNAMIC_LOADING() (0)
#else
#include <GLAD/vulkan.h>
#define SNAP_RHI_VULKAN_DYNAMIC_LOADING() (1)
#endif

namespace snap::rhi::backend::vulkan {
enum class APIVersion : snap::rhi::APIVersionType {
    None = APIVersionNone,

    Vulkan_1_0 = 10,
    Vulkan_1_1,
    Vulkan_1_2,
    Vulkan_1_3,
    Vulkan_1_4,

    Latest = APIVersionLatest
};
} // namespace snap::rhi::backend::vulkan
