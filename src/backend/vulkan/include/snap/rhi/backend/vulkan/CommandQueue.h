#pragma once

#include "snap/rhi/CommandQueue.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;

/**
 * CommandQueue - thread unsafe object, should be sync manually
 * */
class CommandQueue final : public snap::rhi::CommandQueue {
public:
    CommandQueue(snap::rhi::backend::vulkan::Device* vkDevice,
                 const uint32_t queueFamilyIndex,
                 const uint32_t queueIndex);
    ~CommandQueue() override;

    void submitCommands(std::span<snap::rhi::Semaphore* const> waitSemaphores,
                        std::span<const snap::rhi::PipelineStageBits> waitDstStageMask,
                        std::span<snap::rhi::CommandBuffer* const> buffers,
                        std::span<snap::rhi::Semaphore* const> signalSemaphores,
                        snap::rhi::CommandBufferWaitType waitType,
                        snap::rhi::Fence* fence) override;
    void waitUntilScheduled() override;
    void waitIdle() override;

    VkQueue getQueue() const {
        return queue;
    }

    [[nodiscard]] uint32_t getQueueFamilyIndex() const {
        return queueFamilyIndex;
    }

private:
    VkQueue queue = VK_NULL_HANDLE;
    const uint32_t queueFamilyIndex;
};
} // namespace snap::rhi::backend::vulkan
