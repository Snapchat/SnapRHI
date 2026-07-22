#pragma once

#include "snap/rhi/CommandPoolCreateInfo.h"
#include "snap/rhi/DeviceChild.hpp"

namespace snap::rhi {
class Device;

/**
 * @brief Command pool object.
 *
 * A `CommandPool` owns and recycles the recording state for a bounded set of command buffers.
 * `CommandPoolCreateInfo::commandMemorySize` controls the per-buffer CPU storage reservation when applicable.
 *
 * Instances are created via `Device::createCommandPool()`. Command buffers are allocated from a pool by setting
 * `CommandBufferCreateInfo::commandPool` and calling `Device::createCommandBuffer()`. A command buffer's recording
 * resources return to the pool after its final reference is released; in retained mode, an in-flight submission may
 * hold that final reference until GPU completion.
 *
 * @note Allocation from a pool can fail — `Device::createCommandBuffer()` returns `nullptr` when every command buffer
 * backed by the pool is still live.
 *
 * The pool's `CommandPoolCreateFlags::UnretainedResources` setting applies to every command buffer allocated from
 * it. In unretained mode, the application owns command-buffer and recorded-resource lifetimes through GPU completion.
 *
 * ## Thread-safety
 * A pool and every command buffer allocated from it form one external-synchronization domain. Command-buffer
 * allocation, recording and submission, reset, release of the final `std::shared_ptr` reference, and pool destruction
 * must be externally synchronized with each other. Operations using different pools may run concurrently, subject to
 * the contracts of other shared objects. Use one pool per recording thread.
 *
 * ## Lifetime
 * The application must keep the pool alive until every command buffer allocated from it has been released and its GPU
 * work has completed. Internal retention by an implementation does not relax this API requirement.
 */
class CommandPool : public snap::rhi::DeviceChild {
public:
    CommandPool(Device* device, const CommandPoolCreateInfo& info);
    ~CommandPool() override = default;

    /**
     * @brief Resets every command buffer currently allocated from this pool, as if by `CommandBuffer::reset()`.
     *
     * Command buffers already released back to the pool remain available and are armed when next allocated.
     *
     * @warning No command buffer of this pool may have an open encoder or be executing on the GPU.
     *
     * @thread_safety Must be externally synchronized against allocation, recording, submission, reset, final-reference
     * release, and destruction involving this pool and every command buffer created from it.
     */
    virtual void reset() = 0;

    /**
     * @brief Returns the immutable creation info used to create this pool.
     */
    [[nodiscard]] const CommandPoolCreateInfo& getCreateInfo() const {
        return info;
    }

    /**
     * @brief Returns CPU memory usage attributed to this pool.
     *
     * @note Includes reserved command storage of pooled command buffers when commands are recorded into CPU memory.
     */
    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns GPU memory usage attributed to this pool.
     */
    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    CommandPoolCreateInfo info{};
};
} // namespace snap::rhi
