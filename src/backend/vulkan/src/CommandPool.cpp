#include "snap/rhi/backend/vulkan/CommandPool.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/CommandQueue.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"

namespace snap::rhi::backend::vulkan {

NativeCommandPool::NativeCommandPool(snap::rhi::backend::vulkan::Device* device,
                                     const snap::rhi::CommandPoolCreateInfo& info)
    : validationLayer(device->getValidationLayer()),
      vkDevice(device->getVkLogicalDevice()),
      nativeResetFlags(toVkCommandPoolResetFlags(info.commandPoolCreateFlags)),
      commandBufferResetEnabled(shouldEnableNativeCommandBufferReset(info.commandPoolCreateFlags)),
      freeCommandBufferOnRelease(shouldFreeNativeCommandBufferOnRelease(info.commandPoolCreateFlags)),
      commandBufferResetFlags(toVkCommandBufferResetFlags(info.commandPoolCreateFlags)) {
    const VkCommandPoolCreateInfo poolInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .pNext = nullptr,
        .flags = toVkCommandPoolCreateFlags(info.commandPoolCreateFlags),
        .queueFamilyIndex =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandQueue>(info.commandQueue)
                ->getQueueFamilyIndex(),
    };
    const VkResult result = vkCreateCommandPool(vkDevice, &poolInfo, nullptr, &nativeCommandPool);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[CommandPool] vkCreateCommandPool failed (VkResult=%d, %s)",
                      static_cast<int32_t>(result),
                      vkResultToString(result));
}

NativeCommandPool::~NativeCommandPool() {
    vkDestroyCommandPool(vkDevice, nativeCommandPool, nullptr);
}

VkCommandBuffer NativeCommandPool::allocateNativeCommandBuffer() {
    const VkCommandBufferAllocateInfo allocInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .pNext = nullptr,
        .commandPool = nativeCommandPool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer nativeCommandBuffer = VK_NULL_HANDLE;
    const VkResult result = vkAllocateCommandBuffers(vkDevice, &allocInfo, &nativeCommandBuffer);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS && nativeCommandBuffer != VK_NULL_HANDLE,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[CommandPool] vkAllocateCommandBuffers failed or returned a null command buffer "
                      "(VkResult=%d, %s)",
                      static_cast<int32_t>(result),
                      vkResultToString(result));
    return nativeCommandBuffer;
}

void NativeCommandPool::freeNativeCommandBuffer(VkCommandBuffer commandBuffer) noexcept {
    vkFreeCommandBuffers(vkDevice, nativeCommandPool, 1, &commandBuffer);
}

CommandPool::CommandPool(snap::rhi::backend::vulkan::Device* device, const snap::rhi::CommandPoolCreateInfo& info)
    : NativeCommandPool(device, info),
      snap::rhi::backend::common::RecycledCommandPool<snap::rhi::backend::vulkan::CommandBuffer>(
          device, info, [this, device] {
              return std::make_unique<snap::rhi::backend::vulkan::CommandBuffer>(
                  device, snap::rhi::CommandBufferCreateInfo{}, static_cast<NativeCommandPool&>(*this));
          }) {}

void CommandPool::reset() {
    if constexpr (snap::rhi::backend::common::ValidationLayer::isValidationCompiled(
                      snap::rhi::ReportLevel::Error, snap::rhi::ValidationTag::CommandBufferOp)) {
        if (!validatePoolReset()) {
            return;
        }
    }
    const VkResult result = vkResetCommandPool(vkDevice, nativeCommandPool, nativeResetFlags);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[CommandPool::reset] vkResetCommandPool failed (VkResult=%d, %s)",
                      static_cast<int32_t>(result),
                      vkResultToString(result));
    recycler.forEach([](snap::rhi::backend::vulkan::CommandBuffer& buffer) { buffer.markNativePoolReset(); });
    resetAllocatedCommandBuffers();
}
} // namespace snap::rhi::backend::vulkan
