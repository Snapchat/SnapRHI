#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/CommandPool.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/QueryPool.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"

namespace snap::rhi::backend::vulkan {

CommandBuffer::CommandBuffer(snap::rhi::backend::vulkan::Device* device,
                             const snap::rhi::CommandBufferCreateInfo& info,
                             NativeCommandPool& nativePool)
    : snap::rhi::backend::common::CommandBuffer(device, info),
      validationLayer(device->getValidationLayer()),
      vkDevice(device->getVkLogicalDevice()),
      nativePool(nativePool),
      commandBuffer(nativePool.allocateNativeCommandBuffer()),
      blitCommandEncoder(device, this),
      computeCommandEncoder(device, this),
      renderCommandEncoder(device, this) {}

void CommandBuffer::reset(const snap::rhi::CommandBufferCreateInfo& info) {
    snap::rhi::backend::common::CommandBuffer::onReset(info);
    if (commandBuffer == VK_NULL_HANDLE) {
        commandBuffer = nativePool.allocateNativeCommandBuffer();
    } else if (nativeBufferNeedsReset) {
        assert(nativePool.isCommandBufferResetEnabled());
        const VkResult result = vkResetCommandBuffer(commandBuffer, nativePool.getCommandBufferResetFlags());
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[CommandBuffer::reset] vkResetCommandBuffer failed (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }
    beginRecording();
    nativeBufferNeedsReset = true;
}

void CommandBuffer::release() noexcept {
    snap::rhi::backend::common::CommandBuffer::onReset({});
    if (nativePool.shouldFreeCommandBufferOnRelease() && commandBuffer != VK_NULL_HANDLE) {
        nativePool.freeNativeCommandBuffer(commandBuffer);
        commandBuffer = VK_NULL_HANDLE;
        nativeBufferNeedsReset = false;
    }
}

void CommandBuffer::beginRecording() {
    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .pNext = nullptr,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        .pInheritanceInfo = nullptr,
    };
    const VkResult result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[CommandBuffer::beginRecording] vkBeginCommandBuffer failed (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

void CommandBuffer::resetQueryPool(snap::rhi::QueryPool* queryPool, uint32_t firstQuery, uint32_t queryCount) {
    auto* vulkanQueryPool = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::QueryPool>(queryPool);
    if (!vulkanQueryPool) {
        return;
    }
    vkCmdResetQueryPool(commandBuffer, vulkanQueryPool->getVkQueryPool(), firstQuery, queryCount);
}

snap::rhi::RenderCommandEncoder* CommandBuffer::getRenderCommandEncoder() {
    return &renderCommandEncoder;
}

snap::rhi::BlitCommandEncoder* CommandBuffer::getBlitCommandEncoder() {
    return &blitCommandEncoder;
}

snap::rhi::ComputeCommandEncoder* CommandBuffer::getComputeCommandEncoder() {
    return &computeCommandEncoder;
}

void CommandBuffer::finishRecording() {
    const VkResult result = vkEndCommandBuffer(commandBuffer);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[CommandBuffer::finishRecording] vkEndCommandBuffer failed (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
    snap::rhi::backend::common::CommandBuffer::onSubmitted(validationLayer);
}

void CommandBuffer::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_COMMAND_BUFFER, reinterpret_cast<uint64_t>(commandBuffer), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
