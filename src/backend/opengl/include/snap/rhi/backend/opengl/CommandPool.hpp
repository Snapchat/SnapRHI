#pragma once

#include "snap/rhi/backend/common/RecycledCommandPool.h"
#include "snap/rhi/backend/opengl/CommandBuffer.hpp"

namespace snap::rhi::backend::opengl {
/**
 * OpenGL command pool: recycles CommandBuffer objects whose CommandAllocator storage is reserved up front
 * (see CommandPoolCreateInfo::commandMemorySize), so recording within the reservation never reallocates.
 */
using CommandPool = snap::rhi::backend::common::RecycledCommandPool<snap::rhi::backend::opengl::CommandBuffer>;
} // namespace snap::rhi::backend::opengl
