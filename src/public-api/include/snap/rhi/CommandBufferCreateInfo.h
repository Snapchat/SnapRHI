//
//  CommandBufferCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <compare>

namespace snap::rhi {
class CommandPool;

/**
 * @brief Describes how to create a `snap::rhi::CommandBuffer`.
 *
 * This struct is passed to `snap::rhi::Device::createCommandBuffer()`.
 *
 * ## Pool allocation
 * Command buffers are always allocated from a `snap::rhi::CommandPool`: `commandPool` provides the recording
 * resources, which return to the pool after the command buffer's final reference is released. In retained mode, an
 * in-flight submission may hold that reference until GPU completion. The pool also determines the queue the command
 * buffer must be submitted on (`CommandPoolCreateInfo::commandQueue`).
 *
 * ## Resource retention model
 * The owning pool's `CommandPoolCreateFlags::UnretainedResources` setting determines whether SnapRHI retains the
 * command buffer and resources referenced during encoding. All command buffers from one pool use the same policy. In
 * unretained mode, the application must keep the command buffer and every referenced resource alive until all GPU work
 * submitted with that command buffer has completed.
 *
 * @warning Misuse can result in use-after-free on the GPU.
 */
struct CommandBufferCreateInfo {
    /**
     * @brief Pool the command buffer's recording resources are allocated from.
     *
     * Allocation may fail — `Device::createCommandBuffer()` returns `nullptr` — if the pool has no available command
     * buffer (see `CommandPoolCreateInfo::maxCommandBuffers`).
     *
     * @warning Must not be `nullptr`.
     *
     * @warning Lifetime
     * The application must keep the pool alive until every command buffer allocated from it has been released and its
     * GPU work has completed.
     */
    CommandPool* commandPool = nullptr;

    constexpr friend auto operator<=>(const CommandBufferCreateInfo&,
                                      const CommandBufferCreateInfo&) noexcept = default;
};
} // namespace snap::rhi
