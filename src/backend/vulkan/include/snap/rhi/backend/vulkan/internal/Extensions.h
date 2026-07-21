#pragma once

#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

#include <string_view>
#include <vector>

namespace snap::rhi::backend::vulkan::extensions {

[[nodiscard]] bool isExtensionSupported(std::string_view extensionName,
                                        const std::vector<VkExtensionProperties>& supportedExtensions);

[[nodiscard]] std::vector<const char*> buildInstanceExtensions(
    const std::vector<VkExtensionProperties>& supportedExtensions,
    uint32_t apiVersion,
    snap::rhi::backend::common::ValidationLayer& validationLayer);

[[nodiscard]] std::vector<const char*> buildDeviceExtensions(
    const std::vector<VkExtensionProperties>& supportedExtensions,
    uint32_t apiVersion,
    snap::rhi::backend::common::ValidationLayer& validationLayer);

[[nodiscard]] bool isExtensionEnabled(std::string_view extensionName,
                                      const std::vector<const char*>& enabledExtensions,
                                      uint32_t apiVersion);

} // namespace snap::rhi::backend::vulkan::extensions
