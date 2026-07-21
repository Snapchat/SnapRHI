#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/CommandPool.hpp"

namespace snap::rhi {
CommandBuffer::CommandBuffer(Device* device, const CommandBufferCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::CommandBuffer), info(info) {}

CommandQueue* CommandBuffer::getCommandQueue() {
    return info.commandPool->getCreateInfo().commandQueue;
}
} // namespace snap::rhi
