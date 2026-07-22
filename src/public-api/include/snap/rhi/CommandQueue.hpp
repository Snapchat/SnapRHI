//
//  CommandQueue.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/Structs.h"
#include <span>

namespace snap::rhi {
class Device;
class CommandBuffer;
class Semaphore;
class Fence;

/**
 * @brief GPU command queue used to submit command buffers for execution.
 *
 * Command queues are created by the `snap::rhi::Device` and represent the execution context for recorded
 * command buffers. Ordering between submissions is expressed through the semaphores and fences passed to
 * `submitCommands()`.
 *
 * ## Thread-safety
 * Not thread-safe. Submissions from multiple threads must be externally synchronized.
 */
class CommandQueue : public snap::rhi::DeviceChild {
public:
    explicit CommandQueue(Device* device);
    ~CommandQueue() override = default;

    /**
     * @brief Submits one or more command buffers to the queue.
     *
     * @param waitSemaphores Semaphores to wait on before execution begins.
     * @param waitDstStageMask Pipeline stage masks associated with @p waitSemaphores.
     * @param buffers Command buffers to submit, in submission order.
     * @param signalSemaphores Semaphores to signal when the submission completes.
     * @param waitType Whether to block the CPU until the submission is scheduled/completed.
     * @param fence Optional fence that will be signaled when the submission completes.
     *
     * ## Lifetime and synchronization contract
     * - If @p fence is not `nullptr`, it must be in the unsignaled state prior to submission.
     * - The application must ensure that submitted command buffers (and any resources they reference, depending on
     *   the command buffer create flags) remain valid until GPU execution has completed.
     */
    virtual void submitCommands(std::span<snap::rhi::Semaphore* const> waitSemaphores,
                                std::span<const snap::rhi::PipelineStageBits> waitDstStageMask,
                                std::span<snap::rhi::CommandBuffer* const> buffers,
                                std::span<snap::rhi::Semaphore* const> signalSemaphores,
                                snap::rhi::CommandBufferWaitType waitType,
                                snap::rhi::Fence* fence) = 0;

    /**
     * @brief Convenience overload to submit a single command buffer.
     *
     * Equivalent to calling `submitCommands()` with:
     * - a single-element `buffers` span,
     * - empty wait/signal semaphore lists.
     *
     * @param commandBuffer Command buffer to submit.
     * @param waitType Whether to block the CPU until the submission is scheduled/completed.
     * @param fence Optional fence that will be signaled when the submission completes.
     */
    void submitCommandBuffer(CommandBuffer* commandBuffer,
                             CommandBufferWaitType waitType = CommandBufferWaitType::DoNotWait,
                             Fence* fence = nullptr);

    /**
     * @brief Blocks until previously submitted work is at least scheduled for execution.
     *
     * @note On devices where submission itself schedules the work, this returns immediately.
     */
    virtual void waitUntilScheduled() = 0;

    /**
     * @brief Blocks until all previously submitted work to this queue is completed.
     *
     * When this call returns, all GPU work submitted to this queue before the call has finished executing.
     */
    virtual void waitIdle() = 0;

    /**
     * @brief Returns estimated CPU memory usage attributed to this queue.
     */
    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns estimated GPU/driver memory usage attributed to this queue.
     */
    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

private:
};
} // namespace snap::rhi
