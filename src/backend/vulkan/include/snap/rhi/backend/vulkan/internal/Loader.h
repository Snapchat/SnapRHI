#pragma once

#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan::loader {

void ensureVulkanManifests();

void logIcdManifestDiagnostics();

} // namespace snap::rhi::backend::vulkan::loader
