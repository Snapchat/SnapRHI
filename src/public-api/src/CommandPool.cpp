#include "snap/rhi/CommandPool.hpp"

namespace snap::rhi {
CommandPool::CommandPool(Device* device, const CommandPoolCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::CommandPool), info(info) {}
} // namespace snap::rhi
