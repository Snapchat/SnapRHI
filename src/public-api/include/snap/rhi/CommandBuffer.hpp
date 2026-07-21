//
//  CommandBuffer.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include "snap/rhi/CommandBufferCreateInfo.h"
#include "snap/rhi/DeviceChild.hpp"

namespace snap::rhi {
class Device;
class CommandQueue;
class Framebuffer;
class BlitCommandEncoder;
class RenderCommandEncoder;
class ComputeCommandEncoder;
class QueryPool;

/**
 * @brief GPU command buffer used to record and later submit command encoders.
 *
 * A command buffer provides access to encoder objects (`RenderCommandEncoder`, `BlitCommandEncoder`,
 * `ComputeCommandEncoder`) that record commands into the buffer. Command buffers are created via
 * `snap::rhi::Device::createCommandBuffer()`.
 *
 * ## Thread-safety
 * The command buffer follows its owning pool's external-synchronization contract. Allocation, recording and
 * submission, reset, and release of the final `std::shared_ptr` reference must be synchronized with all operations on
 * that pool and its other command buffers.
 *
 * ## Encoder lifetime
 * The encoder pointers returned by `get*CommandEncoder()` are owned by the command buffer and remain valid for the
 * lifetime of the command buffer.
 *
 * @note The exact submission/recording lifecycle is implementation-defined and is managed by the queue and encoder
 * implementations. Use `getStatus()` for a coarse state.
 */
class CommandBuffer : public snap::rhi::DeviceChild {
public:
    CommandBuffer(Device* device, const CommandBufferCreateInfo& info);

    /**
     * @warning The application must ensure the command buffer is no longer in-flight and its owning pool remains
     * alive when it is destroyed. Destruction must follow the owning pool's thread-safety contract.
     */
    ~CommandBuffer() override = default;

    /**
     * @brief Discards all recorded commands and returns the command buffer to its initial, recording-ready state.
     *
     * After reset, the command buffer is logically equivalent to a fresh allocation from the same pool; references to
     * resources retained by the discarded recording are released.
     *
     * @warning All encoders must be ended before resetting, and the previous submission (if any) must have completed
     * on the GPU.
     *
     * @warning The owning pool must have been created with
     * `CommandPoolCreateFlags::AllowCommandBufferReset`.
     *
     * @thread_safety Must follow the owning pool's thread-safety contract (see `snap::rhi::CommandPool`).
     */
    virtual void reset() = 0;

    /**
     * @brief Resets a range of queries in a query pool.
     *
     * Every query **must** be reset before it can be used for the first time or
     * reused after a previous submission. The reset takes effect once this command
     * buffer is submitted to a queue and the GPU has executed the command.
     *
     * Calling @ref QueryPool::getResults on queries that have never been reset
     * is undefined behavior and may trigger validation errors or crashes.
     *
     * @param queryPool Pool containing the queries to reset.
     * @param firstQuery Index of the first query to reset.
     * @param queryCount Number of queries to reset.
     */
    virtual void resetQueryPool(snap::rhi::QueryPool* queryPool, uint32_t firstQuery, uint32_t queryCount) = 0;

    /**
     * @brief Returns the render command encoder associated with this command buffer.
     *
     * @note The returned pointer remains valid until the command buffer is destroyed.
     */
    virtual RenderCommandEncoder* getRenderCommandEncoder() = 0;

    /**
     * @brief Returns the blit (transfer) command encoder associated with this command buffer.
     *
     * @note The returned pointer remains valid until the command buffer is destroyed.
     */
    virtual BlitCommandEncoder* getBlitCommandEncoder() = 0;

    /**
     * @brief Returns the compute command encoder associated with this command buffer.
     *
     * @note The returned pointer remains valid until the command buffer is destroyed.
     */
    virtual ComputeCommandEncoder* getComputeCommandEncoder() = 0;

    /**
     * @brief Returns the command queue this command buffer is associated with — the queue of the pool it was
     * allocated from.
     */
    CommandQueue* getCommandQueue();

    /**
     * @brief Returns the current status of this command buffer.
     *
     * @note Status transitions are implementation-defined but generally follow:
     * `Initial -> Recording -> Submitted`.
     */
    [[nodiscard]] virtual CommandBufferStatus getStatus() const = 0;

    /**
     * @brief Returns estimated CPU memory usage attributed to this command buffer.
     *
     * @note Recording storage owned by a `snap::rhi::CommandPool` is reported by the pool rather than by each live
     * command buffer, so device-level aggregation counts that storage once.
     */
    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns estimated GPU/driver memory usage attributed to this command buffer.
     *
     * @note The base `snap::rhi::CommandBuffer` implementation returns 0. Implementations may include transient GPU
     * allocations attributable to a command buffer (for example, indirect buffers).
     */
    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns the immutable creation info used to create this command buffer.
     */
    [[nodiscard]] const CommandBufferCreateInfo& getCreateInfo() const {
        return info;
    }

protected:
    CommandBufferCreateInfo info{};
};
} // namespace snap::rhi
