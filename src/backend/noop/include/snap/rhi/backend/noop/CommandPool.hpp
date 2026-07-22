#pragma once

#include "snap/rhi/backend/common/RecycledCommandPool.h"
#include "snap/rhi/backend/noop/CommandBuffer.hpp"

namespace snap::rhi::backend::noop {
using CommandPool = snap::rhi::backend::common::RecycledCommandPool<snap::rhi::backend::noop::CommandBuffer>;
} // namespace snap::rhi::backend::noop
