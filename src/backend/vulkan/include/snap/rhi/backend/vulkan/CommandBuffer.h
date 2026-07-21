#pragma once

#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/BlitCommandEncoder.h"
#include "snap/rhi/backend/vulkan/ComputeCommandEncoder.h"
#include "snap/rhi/backend/vulkan/RenderCommandEncoder.h"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;
class NativeCommandPool;
class Texture;

/**
 * @brief Vulkan backend command buffer.
 *
 * Wraps one primary @c VkCommandBuffer allocated from the owning pool's shared native @c VkCommandPool (see
 * vulkan::CommandPool). Objects are constructed parked and armed via @ref reset(). Retained pools and pools that
 * permit public individual resets re-arm the same native buffer; an unretained pool without individual reset support
 * frees the native allocation on release and allocates a new one when the wrapper is acquired again.
 * @c finishRecording() seals recording with @c vkEndCommandBuffer.
 *
 * Allocation, recording, reset, and release or destruction must follow the owning snap::rhi::CommandPool threading
 * contract.
 */
class CommandBuffer final : public snap::rhi::backend::common::CommandBuffer {
public:
    /**
     * Creates a parked command buffer with a primary @c VkCommandBuffer allocated from @p nativePool. Recording
     * starts after @ref reset().
     */
    CommandBuffer(snap::rhi::backend::vulkan::Device* vkDevice,
                  const snap::rhi::CommandBufferCreateInfo& info,
                  NativeCommandPool& nativePool);

    ~CommandBuffer() override = default;

    /**
     * Arms the CommandBuffer for reuse: resets the states, resets the native command buffer and begins recording.
     * The previous recording must have completed on the GPU (or never been submitted).
     */
    void reset(const snap::rhi::CommandBufferCreateInfo& info);

    void reset() override {
        if (!validateIndividualReset()) {
            return;
        }
        reset(getCreateInfo());
    }

    /// Releases the CommandBuffer back to its pool and returns native storage when required by the pool policy.
    void release() noexcept;

    void markNativePoolReset() noexcept {
        nativeBufferNeedsReset = false;
    }

    void setDebugLabel(std::string_view label) override;

    void resetQueryPool(snap::rhi::QueryPool* queryPool, uint32_t firstQuery, uint32_t queryCount) override;

    snap::rhi::RenderCommandEncoder* getRenderCommandEncoder() override;
    snap::rhi::BlitCommandEncoder* getBlitCommandEncoder() override;
    snap::rhi::ComputeCommandEncoder* getComputeCommandEncoder() override;

    void finishRecording();

    /// The single underlying VkCommandBuffer this object wraps. All encoders record into it directly.
    [[nodiscard]] VkCommandBuffer getCommandBuffer() const {
        return commandBuffer;
    }

private:
    void beginRecording();

    const snap::rhi::backend::common::ValidationLayer& validationLayer;
    VkDevice vkDevice = VK_NULL_HANDLE;

    NativeCommandPool& nativePool;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    bool nativeBufferNeedsReset = false;

    snap::rhi::backend::vulkan::BlitCommandEncoder blitCommandEncoder;
    snap::rhi::backend::vulkan::ComputeCommandEncoder computeCommandEncoder;
    snap::rhi::backend::vulkan::RenderCommandEncoder renderCommandEncoder;
};
} // namespace snap::rhi::backend::vulkan
