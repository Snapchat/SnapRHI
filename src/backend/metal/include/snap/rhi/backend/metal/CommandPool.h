#pragma once

#include "snap/rhi/backend/common/RecycledCommandPool.h"
#include "snap/rhi/backend/metal/CommandBuffer.h"

namespace snap::rhi::backend::metal {
/**
 * Metal command pool: recycles CommandBuffer objects (context, resource batcher, encoders); a fresh native command
 * buffer is bound on each acquire, since native command buffers are single-use.
 */
using CommandPool = snap::rhi::backend::common::RecycledCommandPool<snap::rhi::backend::metal::CommandBuffer>;
} // namespace snap::rhi::backend::metal
