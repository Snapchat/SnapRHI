#pragma once

#include "snap/rhi/backend/common/RecycledCommandPool.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;

/**
 * @brief Owns the pool-wide native @c VkCommandPool. Base-from-member idiom: logically a member of @ref CommandPool,
 * packaged as its first base because the RecycledCommandPool base already allocates from the native pool during
 * construction and destroys the wrapper objects during destruction — only a preceding base subobject is constructed
 * before and destroyed after it. Destroying the native pool last implicitly frees every command buffer.
 */
class NativeCommandPool {
public:
    /// Allocates one primary command buffer from the native pool.
    [[nodiscard]] VkCommandBuffer allocateNativeCommandBuffer();

    /// Returns the storage of @p commandBuffer to the native pool for future allocations.
    void freeNativeCommandBuffer(VkCommandBuffer commandBuffer) noexcept;

    /// Whether command buffers allocated from the native pool can be reset individually.
    [[nodiscard]] bool isCommandBufferResetEnabled() const noexcept {
        return commandBufferResetEnabled;
    }

    /// Whether releasing an RHI command buffer must return its native allocation immediately.
    [[nodiscard]] bool shouldFreeCommandBufferOnRelease() const noexcept {
        return freeCommandBufferOnRelease;
    }

    /// VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT for Transient pools, so re-arming does not retain storage.
    [[nodiscard]] VkCommandBufferResetFlags getCommandBufferResetFlags() const noexcept {
        return commandBufferResetFlags;
    }

protected:
    NativeCommandPool(snap::rhi::backend::vulkan::Device* device, const snap::rhi::CommandPoolCreateInfo& info);
    ~NativeCommandPool();

    const snap::rhi::backend::common::ValidationLayer& validationLayer;
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkCommandPool nativeCommandPool = VK_NULL_HANDLE;
    /// VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT for Transient pools, so pool reset does not retain storage.
    VkCommandPoolResetFlags nativeResetFlags = 0;

private:
    bool commandBufferResetEnabled = false;
    bool freeCommandBufferOnRelease = false;
    VkCommandBufferResetFlags commandBufferResetFlags = 0;
};

/**
 * Vulkan command pool: recycles CommandBuffer objects whose primary @c VkCommandBuffer s live in a single pool-wide
 * native @c VkCommandPool. @ref reset() maps to @c vkResetCommandPool. Retained pools use the native per-buffer-reset
 * capability internally so the submission tracker can defer recycling; an unretained pool without public individual
 * reset support instead returns each native allocation when its RHI command buffer is released.
 *
 * Allocation, re-arming, and pool reset access the shared native pool and require external synchronization. The
 * public snap::rhi::CommandPool contract applies the same synchronization domain to recording and release or
 * destruction of command buffers from this pool: use one pool per recording thread.
 */
class CommandPool final
    : public NativeCommandPool,
      public snap::rhi::backend::common::RecycledCommandPool<snap::rhi::backend::vulkan::CommandBuffer> {
public:
    CommandPool(snap::rhi::backend::vulkan::Device* device, const snap::rhi::CommandPoolCreateInfo& info);

    /// Resets the shared native pool once and re-arms every currently allocated command buffer.
    void reset() override;
};
} // namespace snap::rhi::backend::vulkan
