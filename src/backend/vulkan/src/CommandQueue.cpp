#include "snap/rhi/backend/vulkan/CommandQueue.h"
#include "snap/rhi/TextureInterop.h"
#include "snap/rhi/backend/common/TextureInterop.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Fence.h"
#include "snap/rhi/backend/vulkan/ImageWithMemory.h"
#include "snap/rhi/backend/vulkan/Semaphore.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/common/small_vector.h"
#include <algorithm>
#include <ranges>
#include <snap/rhi/common/Scope.h>

namespace {
constexpr size_t kSubmitItemsInlineCap = 8;

template<class T>
using SubmitScratch = snap::rhi::common::small_vector<T, kSubmitItemsInlineCap>;
} // namespace

namespace {
[[maybe_unused]] void recordCrossSubmitQueueMemoryBarrier(VkCommandBuffer commandBuffer) {
    VkMemoryBarrier memoryBarrier{};
    memoryBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    memoryBarrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    memoryBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(commandBuffer,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0,
                         1,
                         &memoryBarrier,
                         0,
                         nullptr,
                         0,
                         nullptr);
}

template<class Result>
void insertSemaphores(const auto& container, Result& result) {
    for (const auto& semaphorePtr : container) {
        snap::rhi::backend::vulkan::Semaphore* semaphore = nullptr;
        if constexpr (std::is_pointer_v<std::decay_t<decltype(semaphorePtr)>>) {
            semaphore = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Semaphore>(semaphorePtr);
        } else {
            semaphore =
                snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Semaphore>(semaphorePtr.get());
        }
        result.push_back(semaphore ? semaphore->getSemaphore() : VK_NULL_HANDLE);
    }
}

void preserveSemaphoreRefs(const auto& container, snap::rhi::CommandBuffer* commandBuffer) {
    auto* implCommandBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::CommandBuffer>(commandBuffer);
    auto& resourceResidencySet = implCommandBuffer->getResourceResidencySet();

    for (const auto& resource : container) {
        if constexpr (std::is_pointer_v<std::decay_t<decltype(resource)>>) {
            resourceResidencySet.track(resource);
        } else {
            resourceResidencySet.track(resource.get());
        }
    }
}

std::shared_ptr<snap::rhi::Fence> buildFence(snap::rhi::Fence*& fence,
                                             snap::rhi::backend::vulkan::Device* vkDevice,
                                             bool trackSubmissions) {
    if (fence || !trackSubmissions) {
        return nullptr;
    }

    auto syncFenceRef = vkDevice->getFencePool().acquireFence();
    fence = syncFenceRef.get();
    return syncFenceRef;
}

void processCommandBuffers(std::span<snap::rhi::CommandBuffer* const> buffers,
                           SubmitScratch<VkCommandBuffer>& commandBuffers) {
    for (size_t i = 0; i < buffers.size(); ++i) {
        auto* commandBuffer =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(buffers[i]);
        commandBuffers.push_back(commandBuffer->getCommandBuffer());
        commandBuffer->finishRecording();
    }
}

void processWaitSemaphores(std::span<snap::rhi::Semaphore* const> waitSemaphores,
                           std::span<std::shared_ptr<snap::rhi::Semaphore>> interopWaitSemaphores,
                           std::span<snap::rhi::CommandBuffer* const> buffers,
                           SubmitScratch<VkSemaphore>& waitSemaphoresNative) {
    snap::rhi::CommandBuffer* waitSemaphoresCommandBuffer = buffers[0];

    insertSemaphores(waitSemaphores, waitSemaphoresNative);
    preserveSemaphoreRefs(waitSemaphores, waitSemaphoresCommandBuffer);

    insertSemaphores(interopWaitSemaphores, waitSemaphoresNative);
    preserveSemaphoreRefs(interopWaitSemaphores, waitSemaphoresCommandBuffer);
}

void processSignalSemaphores(std::span<snap::rhi::Semaphore* const> signalSemaphores,
                             std::span<snap::rhi::CommandBuffer* const> buffers,
                             SubmitScratch<VkSemaphore>& signalSemaphoresNative) {
    snap::rhi::CommandBuffer* signalSemaphoresCommandBuffer = buffers.back();

    insertSemaphores(signalSemaphores, signalSemaphoresNative);
    preserveSemaphoreRefs(signalSemaphores, signalSemaphoresCommandBuffer);
}

void processDstStageMasks(std::span<const snap::rhi::PipelineStageBits> waitDstStageMask,
                          std::span<std::shared_ptr<snap::rhi::Semaphore>> interopWaitSemaphores,
                          SubmitScratch<VkPipelineStageFlags>& result) {
    for (const auto stage : waitDstStageMask) {
        result.push_back(snap::rhi::backend::vulkan::toVkPipelineStageFlags(stage));
    }
    for (size_t i = 0; i < interopWaitSemaphores.size(); ++i) {
        result.push_back(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
    }
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
CommandQueue::CommandQueue(snap::rhi::backend::vulkan::Device* vkDevice,
                           const uint32_t queueFamilyIndex,
                           const uint32_t queueIndex)
    : snap::rhi::CommandQueue(vkDevice), queueFamilyIndex(queueFamilyIndex) {
    vkGetDeviceQueue(vkDevice->getVkLogicalDevice(), queueFamilyIndex, queueIndex, &queue);
    assert(queue);
}

CommandQueue::~CommandQueue() {
    waitIdle();
}

void CommandQueue::submitCommands(std::span<snap::rhi::Semaphore* const> waitSemaphores,
                                  std::span<const snap::rhi::PipelineStageBits> waitDstStageMask,
                                  std::span<snap::rhi::CommandBuffer* const> buffers,
                                  std::span<snap::rhi::Semaphore* const> signalSemaphores,
                                  snap::rhi::CommandBufferWaitType waitType,
                                  snap::rhi::Fence* fence) {
    auto* vkDevice = snap::rhi::backend::common::smart_cast<Device>(device);
    const auto& validationLayer = vkDevice->getValidationLayer();
    auto& submissionTracker = vkDevice->getSubmissionTracker();

    const bool trackSubmissions = snap::rhi::backend::common::requiresSubmissionTracking(buffers);
    if (trackSubmissions) {
        submissionTracker.tryReclaim();
    }

    if (!buffers.empty()) {
        auto [interopSignalFence, interopWaitSemaphores] = common::processTextureInterop(buffers, fence);
        auto syncFenceRef = buildFence(fence, vkDevice, trackSubmissions);
        SubmitScratch<VkCommandBuffer> commandBuffers;
        SubmitScratch<VkSemaphore> waitSemaphoresNative;
        SubmitScratch<VkSemaphore> signalSemaphoresNative;
        SubmitScratch<VkPipelineStageFlags> waitDstStageMaskNative;
        processCommandBuffers(buffers, commandBuffers);
        processWaitSemaphores(waitSemaphores, interopWaitSemaphores, buffers, waitSemaphoresNative);
        processSignalSemaphores(signalSemaphores, buffers, signalSemaphoresNative);
        processDstStageMasks(waitDstStageMask, interopWaitSemaphores, waitDstStageMaskNative);

        SNAP_RHI_ON_SCOPE_EXIT {
            if (trackSubmissions) {
                for (auto* cmdBuffer : buffers) {
                    auto* commandBuffer =
                        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(cmdBuffer);
                    if (SNAP_RHI_ENABLE_SLOW_VALIDATIONS() || !commandBuffer->usesUnretainedResources()) {
                        submissionTracker.track(commandBuffer, fence);
                    }
                }
            }
        };

        const VkSubmitInfo submitInfo{
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .pNext = nullptr,
            .waitSemaphoreCount = static_cast<uint32_t>(waitSemaphoresNative.size()),
            .pWaitSemaphores = waitSemaphoresNative.empty() ? nullptr : waitSemaphoresNative.data(),
            .pWaitDstStageMask = waitDstStageMaskNative.empty() ? nullptr : waitDstStageMaskNative.data(),
            .commandBufferCount = static_cast<uint32_t>(commandBuffers.size()),
            .pCommandBuffers = commandBuffers.empty() ? nullptr : commandBuffers.data(),
            .signalSemaphoreCount = static_cast<uint32_t>(signalSemaphoresNative.size()),
            .pSignalSemaphores = signalSemaphoresNative.empty() ? nullptr : signalSemaphoresNative.data(),
        };

        auto syncFence = fence ? snap::rhi::backend::common::smart_cast<Fence>(fence)->getFence() : VK_NULL_HANDLE;
        const VkResult result = vkQueueSubmit(queue, 1, &submitInfo, syncFence);
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CommandQueueOp,
                          "[Vulkan::CommandQueue] Cannot submit command buffer to queue (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }

    if (waitType == snap::rhi::CommandBufferWaitType::WaitUntilCompleted) {
        waitIdle();
    }
}

void CommandQueue::waitUntilScheduled() {
    // Vulkan schedules the execution of a command buffer when call vkQueueSubmit
}

void CommandQueue::waitIdle() {
    vkQueueWaitIdle(queue);

    auto* vkDevice = snap::rhi::backend::common::smart_cast<Device>(device);
    auto& submissionTracker = vkDevice->getSubmissionTracker();
    submissionTracker.tryReclaim();
}
} // namespace snap::rhi::backend::vulkan
