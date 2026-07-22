#pragma once

#include "snap/rhi/Enums.h"
#include <compare>
#include <cstdint>

namespace snap::rhi {
class CommandQueue;

/**
 * @brief Configuration for creating a @ref snap::rhi::CommandPool.
 *
 * A command pool bounds and recycles the recording state for up to @ref maxCommandBuffers simultaneously allocated
 * command buffers. @ref commandMemorySize optionally reserves per-buffer CPU command storage.
 */
struct CommandPoolCreateInfo {
    /**
     * @brief Queue the pool's command buffers are submitted on.
     *
     * Command buffers allocated from this pool must only be submitted on this queue.
     *
     * @warning Must not be `nullptr`.
     *
     * @warning The queue must have been created by the device receiving this create request.
     */
    CommandQueue* commandQueue = nullptr;

    /**
     * @brief Maximum number of live command buffers backed by the pool.
     *
     * When the pool is exhausted, `Device::createCommandBuffer()` returns `nullptr` until a command buffer returns to
     * the pool. In retained mode, a submitted command buffer can remain live after the application releases its
     * reference and return only after its GPU work completes.
     *
     * @warning Must be greater than zero.
     */
    uint32_t maxCommandBuffers = 0;

    /**
     * @brief CPU command storage reserved per command buffer, in bytes.
     *
     * Implementations that record commands into CPU memory preallocate at least this much storage for each command
     * buffer in the pool; recording that stays within the reservation performs no memory allocation. Implementations
     * whose command storage is managed externally already satisfy the reservation without additional CPU storage.
     *
     * A value of `0` selects an implementation-defined reservation.
     */
    uint32_t commandMemorySize = 0;

    /**
     * @brief Pool creation flags controlling reset, resource retention, and recording-lifetime behavior.
     *
     * @see snap::rhi::CommandPoolCreateFlags
     */
    snap::rhi::CommandPoolCreateFlags commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::None;

    constexpr friend auto operator<=>(const CommandPoolCreateInfo&, const CommandPoolCreateInfo&) noexcept = default;
};
} // namespace snap::rhi
