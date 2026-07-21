#include "snap/rhi/backend/vulkan/internal/Extensions.h"

#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/common/OS.h"

#include <algorithm>
#include <array>
#include <set>
#include <string_view>

namespace {
using namespace std::literals;

enum class Platform : uint8_t {
    None = 0,
    Windows = 1 << 0,
    Linux = 1 << 1,
    Android = 1 << 2,
    Apple = 1 << 3,

    Desktop = Windows | Linux | Apple,
    Mobile = Android | Apple,
    Posix = Linux | Android | Apple,
    All = Windows | Linux | Android | Apple,
};

constexpr Platform operator|(Platform a, Platform b) {
    return static_cast<Platform>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

constexpr bool hasFlag(Platform flags, Platform flag) {
    return (static_cast<uint8_t>(flags) & static_cast<uint8_t>(flag)) != 0;
}

constexpr Platform getCurrentPlatform() {
#if SNAP_RHI_OS_WINDOWS()
    return Platform::Windows;
#elif SNAP_RHI_OS_ANDROID()
    return Platform::Android;
#elif SNAP_RHI_OS_APPLE()
    return Platform::Apple;
#elif SNAP_RHI_OS_LINUX_BASED()
    return Platform::Linux;
#else
    return Platform::None;
#endif
}

struct ExtensionDescriptor {
    std::string_view name;
    uint32_t promotedToCore;
    bool isRequired;
    Platform platforms;
    std::array<std::string_view, 4> dependencies;
    size_t dependencyCount;
};

constexpr std::array<ExtensionDescriptor, 8> kInstanceExtensionRegistry = {{
    {
        .name = VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::None,
        .dependencies = {},
        .dependencyCount = 0,
    },

    {
        .name = VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Windows | Platform::Linux | Platform::Apple,
        .dependencies = {},
        .dependencyCount = 0,
    },

    {
        .name = VK_KHR_EXTERNAL_MEMORY_CAPABILITIES_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Windows | Platform::Linux,
        .dependencies = {VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    {
        .name = VK_KHR_EXTERNAL_SEMAPHORE_CAPABILITIES_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Android,
        .dependencies = {VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    {
        .name = VK_KHR_EXTERNAL_FENCE_CAPABILITIES_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Android,
        .dependencies = {VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    {
        .name = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = SNAP_RHI_VULKAN_DYNAMIC_LOADING(),
        .platforms = Platform::Apple,
        .dependencies = {},
        .dependencyCount = 0,
    },

    {
        .name = VK_KHR_SURFACE_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::None,
        .dependencies = {},
        .dependencyCount = 0,
    },

    {
        .name = VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::None,
        .dependencies = {},
        .dependencyCount = 0,
    },
}};

constexpr std::array kDeviceExtensionRegistry = {
    ExtensionDescriptor{
        .name = VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Apple,
        .dependencies = {},
        .dependencyCount = 0,
    },

#if defined(VK_USE_PLATFORM_METAL_EXT)
    ExtensionDescriptor{
        .name = VK_EXT_METAL_OBJECTS_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Apple,
        .dependencies = {},
        .dependencyCount = 0,
    },
#endif

    ExtensionDescriptor{
        .name = VK_KHR_MAINTENANCE1_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    // VK_EXT_index_type_uint8 - 8-bit index buffers. Optional.
    ExtensionDescriptor{
        .name = VK_EXT_INDEX_TYPE_UINT8_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    // VK_EXT_descriptor_indexing - bindless descriptor arrays (large arrays indexed in-shader). Optional;
    // promoted to core in Vulkan 1.2. Depends on VK_KHR_maintenance3 (resolved as a dependency on pre-1.2
    // devices; core on 1.1+). Only used when the device also reports the required sub-features (see Device.cpp).
    ExtensionDescriptor{
        .name = VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {VK_KHR_MAINTENANCE_3_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    // VK_KHR_draw_indirect_count - GPU-sourced draw count for multi-draw-indirect (vkCmdDraw[Indexed]IndirectCount).
    // Optional; promoted to core in Vulkan 1.2, where it is gated by VkPhysicalDeviceVulkan12Features::
    // drawIndirectCount (enabled in Device.cpp).
    ExtensionDescriptor{
        .name = VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_MAINTENANCE_2_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_MAINTENANCE_3_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::None,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = "VK_KHR_multiview"sv,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Windows | Platform::Linux,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = "VK_KHR_external_memory_win32"sv,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Windows,
        .dependencies = {VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Linux,
        .dependencies = {VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Android,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Linux | Platform::Android,
        .dependencies = {VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_FENCE_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_1,
        .isRequired = false,
        .platforms = Platform::Android,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_EXTERNAL_FENCE_FD_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::Android,
        .dependencies = {VK_KHR_EXTERNAL_FENCE_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {"VK_KHR_multiview"sv, VK_KHR_MAINTENANCE_2_EXTENSION_NAME},
        .dependencyCount = 2,
    },

    ExtensionDescriptor{
        .name = VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_3,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_IMAGELESS_FRAMEBUFFER_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME},
        .dependencyCount = 1,
    },

    ExtensionDescriptor{
        .name = VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_3,
        .isRequired = false,
        .platforms = Platform::None,
        .dependencies = {},
        .dependencyCount = 0,
    },

    ExtensionDescriptor{
        .name = VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME,
        .promotedToCore = VK_API_VERSION_1_2,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },

#ifdef VK_EXT_MEMORY_BUDGET_EXTENSION_NAME
    ExtensionDescriptor{
        .name = VK_EXT_MEMORY_BUDGET_EXTENSION_NAME,
        .promotedToCore = 0,
        .isRequired = false,
        .platforms = Platform::All,
        .dependencies = {},
        .dependencyCount = 0,
    },
#endif
};

[[nodiscard]] bool isRequiredForCurrentPlatform(const ExtensionDescriptor& ext) {
    return hasFlag(ext.platforms, getCurrentPlatform());
}

[[nodiscard]] bool isPromotedToCore(const ExtensionDescriptor& ext, uint32_t apiVersion) {
    return ext.promotedToCore != 0 && apiVersion >= ext.promotedToCore;
}

template<size_t N>
[[nodiscard]] const ExtensionDescriptor* findExtension(const std::array<ExtensionDescriptor, N>& registry,
                                                       std::string_view name) {
    for (const auto& ext : registry) {
        if (ext.name == name) {
            return &ext;
        }
    }
    return nullptr;
}

} // namespace

namespace snap::rhi::backend::vulkan::extensions {

bool isExtensionSupported(std::string_view extensionName,
                          const std::vector<VkExtensionProperties>& supportedExtensions) {
    return std::any_of(
        supportedExtensions.begin(), supportedExtensions.end(), [extensionName](const VkExtensionProperties& prop) {
            return extensionName == prop.extensionName;
        });
}

std::vector<const char*> buildInstanceExtensions(const std::vector<VkExtensionProperties>& supportedExtensions,
                                                 uint32_t apiVersion,
                                                 snap::rhi::backend::common::ValidationLayer& validationLayer) {
    std::vector<const char*> result;
    std::set<std::string_view> enabledSet;

    std::vector<const ExtensionDescriptor*> candidateExtensions;
    for (const auto& ext : kInstanceExtensionRegistry) {
        if (isRequiredForCurrentPlatform(ext)) {
            candidateExtensions.push_back(&ext);
        }
    }

    std::sort(candidateExtensions.begin(),
              candidateExtensions.end(),
              [](const ExtensionDescriptor* a, const ExtensionDescriptor* b) {
                  return a->dependencyCount < b->dependencyCount;
              });

    for (const ExtensionDescriptor* ext : candidateExtensions) {
        if (isPromotedToCore(*ext, apiVersion)) {
            SNAP_RHI_LOGI("[Vulkan][Extensions] Skipping %s - promoted to core in Vulkan %u.%u",
                          ext->name.data(),
                          VK_API_VERSION_MAJOR(ext->promotedToCore),
                          VK_API_VERSION_MINOR(ext->promotedToCore));
            enabledSet.insert(ext->name);
            continue;
        }

        if (!isExtensionSupported(ext->name, supportedExtensions)) {
            if (ext->isRequired) {
                SNAP_RHI_REPORT(validationLayer,
                                snap::rhi::ReportLevel::CriticalError,
                                snap::rhi::ValidationTag::CreateOp,
                                "[Vulkan::Device] Required instance extension %s is not supported",
                                ext->name.data());
            } else {
                SNAP_RHI_LOGW("[Vulkan][Extensions] Optional instance extension %s is not supported", ext->name.data());
            }
            continue;
        }

        bool dependenciesMet = true;
        for (size_t i = 0; i < ext->dependencyCount; ++i) {
            if (enabledSet.find(ext->dependencies[i]) == enabledSet.end()) {
                const ExtensionDescriptor* depExt = findExtension(kInstanceExtensionRegistry, ext->dependencies[i]);
                if (depExt && isExtensionSupported(depExt->name, supportedExtensions) &&
                    !isPromotedToCore(*depExt, apiVersion)) {
                    result.push_back(depExt->name.data());
                    enabledSet.insert(depExt->name);
                    SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling instance extension %s (dependency of %s)",
                                  depExt->name.data(),
                                  ext->name.data());
                } else if (depExt && isPromotedToCore(*depExt, apiVersion)) {
                    enabledSet.insert(depExt->name);
                } else {
                    dependenciesMet = false;
                    SNAP_RHI_LOGW("[Vulkan][Extensions] Cannot enable %s - dependency %s not available",
                                  ext->name.data(),
                                  ext->dependencies[i].data());
                    break;
                }
            }
        }

        if (dependenciesMet) {
            result.push_back(ext->name.data());
            enabledSet.insert(ext->name);
            SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling instance extension %s", ext->name.data());
        }
    }

    return result;
}

std::vector<const char*> buildDeviceExtensions(const std::vector<VkExtensionProperties>& supportedExtensions,
                                               uint32_t apiVersion,
                                               snap::rhi::backend::common::ValidationLayer& validationLayer) {
    std::vector<const char*> result;
    std::set<std::string_view> enabledSet;

    auto enableExtension = [&](const ExtensionDescriptor& ext, auto&& self) -> bool {
        if (enabledSet.count(ext.name))
            return true;

        if (isPromotedToCore(ext, apiVersion)) {
            enabledSet.insert(ext.name);
            return true;
        }

        if (!isExtensionSupported(ext.name, supportedExtensions)) {
            if (ext.isRequired) {
                SNAP_RHI_VALIDATE(validationLayer,
                                  false,
                                  snap::rhi::ReportLevel::CriticalError,
                                  snap::rhi::ValidationTag::CreateOp,
                                  "[Vulkan::Device] Required device extension %s is not supported",
                                  ext.name.data());
            } else {
                SNAP_RHI_LOGW("[Vulkan][Extensions] Optional device extension %s is not supported", ext.name.data());
            }
            return false;
        }

        for (size_t i = 0; i < ext.dependencyCount; ++i) {
            const ExtensionDescriptor* depExt = findExtension(kDeviceExtensionRegistry, ext.dependencies[i]);
            if (!depExt || !self(*depExt, self)) {
                SNAP_RHI_LOGW("[Vulkan][Extensions] Cannot enable %s - dependency %s failed",
                              ext.name.data(),
                              ext.dependencies[i].data());
                return false;
            }
        }

        result.push_back(ext.name.data());
        enabledSet.insert(ext.name);
        SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling device extension %s", ext.name.data());
        return true;
    };

    for (const auto& ext : kDeviceExtensionRegistry) {
        if (isRequiredForCurrentPlatform(ext)) {
            enableExtension(ext, enableExtension);
        }
    }

    return result;
}

bool isExtensionEnabled(std::string_view extensionName,
                        const std::vector<const char*>& enabledExtensions,
                        uint32_t apiVersion) {
    for (const auto& ext : kDeviceExtensionRegistry) {
        if (ext.name == extensionName && isPromotedToCore(ext, apiVersion)) {
            return true;
        }
    }
    for (const auto& ext : kInstanceExtensionRegistry) {
        if (ext.name == extensionName && isPromotedToCore(ext, apiVersion)) {
            return true;
        }
    }

    return std::any_of(enabledExtensions.begin(), enabledExtensions.end(), [extensionName](const char* enabled) {
        return extensionName == enabled;
    });
}
} // namespace snap::rhi::backend::vulkan::extensions
