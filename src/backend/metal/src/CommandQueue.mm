#include "snap/rhi/backend/metal/CommandQueue.h"
#include "snap/rhi/backend/common/TextureInterop.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/metal/CommandBuffer.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/Fence.h"
#include "snap/rhi/backend/metal/Semaphore.h"
#include "snap/rhi/common/Throw.h"
#include <future>

namespace {
std::shared_ptr<snap::rhi::Fence> buildFence(snap::rhi::Fence*& fence,
                                             snap::rhi::backend::metal::Device* device,
                                             bool trackSubmissions) {
    if (fence || !trackSubmissions) {
        return nullptr;
    }

    auto syncFenceRef = device->getFencePool().acquireFence();
    fence = syncFenceRef.get();
    return syncFenceRef;
}

void waitCommandBuffer(const id<MTLCommandBuffer>& commandBuffer, const snap::rhi::CommandBufferWaitType waitType) {
    switch (waitType) {
        case snap::rhi::CommandBufferWaitType::DoNotWait: {
            return;
        }

        case snap::rhi::CommandBufferWaitType::WaitUntilCompleted: {
            if (commandBuffer != nil && commandBuffer.status < MTLCommandBufferStatusCompleted) {
                [commandBuffer waitUntilCompleted];
            }
        } break;

        case snap::rhi::CommandBufferWaitType::WaitUntilScheduled: {
            if (commandBuffer != nil && commandBuffer.status < MTLCommandBufferStatusScheduled) {
                [commandBuffer waitUntilScheduled];
            }
        } break;

        default:
            snap::rhi::common::throwException("[CommandQueue::waitCommandBuffer] invalid waitType");
    }
}
} // unnamed namespace

namespace snap::rhi::backend::metal {
CommandQueue::CommandQueue(Device* mtlDevice, const id<MTLCommandQueue>& commandQueue)
    : snap::rhi::CommandQueue(mtlDevice), commandQueue(commandQueue) {}

CommandQueue::~CommandQueue() {
    waitIdle();
}

void CommandQueue::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    commandQueue.label = [NSString stringWithUTF8String:std::string(label).c_str()];
#endif
}

void CommandQueue::waitQueue(std::span<snap::rhi::Semaphore* const> semaphores) {
    if (!semaphores.empty()) {
        id<MTLCommandBuffer> nativeCommandBuffer = [commandQueue commandBuffer];
        for (size_t i = 0; i < semaphores.size(); ++i) {
            Semaphore* semaphore = snap::rhi::backend::common::smart_cast<Semaphore>(semaphores[i]);
            semaphore->wait(nativeCommandBuffer);
        }

        [nativeCommandBuffer commit];
    }
}

void CommandQueue::signalQueue(std::span<snap::rhi::Semaphore* const> semaphores, CommandBuffer* commandBuffer) {
    const auto& nativeCommandBuffer = commandBuffer->getContext().getCommandBuffer();
    for (size_t i = 0; i < semaphores.size(); ++i) {
        Semaphore* semaphore = snap::rhi::backend::common::smart_cast<Semaphore>(semaphores[i]);
        semaphore->signal(nativeCommandBuffer);
    }
}

void CommandQueue::submitCommands(std::span<snap::rhi::Semaphore* const> waitSemaphores,
                                  std::span<const snap::rhi::PipelineStageBits> waitDstStageMask,
                                  std::span<snap::rhi::CommandBuffer* const> buffers,
                                  std::span<snap::rhi::Semaphore* const> signalSemaphores,
                                  snap::rhi::CommandBufferWaitType waitType,
                                  snap::rhi::Fence* fence) {
    assert(buffers.size());

    auto* mtlDevice = snap::rhi::backend::common::smart_cast<Device>(device);

    auto& submissionTracker = mtlDevice->getSubmissionTracker();
    const bool trackSubmissions = snap::rhi::backend::common::requiresSubmissionTracking(buffers);
    if (trackSubmissions) {
        submissionTracker.tryReclaim();
    }

    /**
     * For Metal, SnapRHI might ignore waitSemaphores.
     * Only fence will be used to track the last submitted command buffer.
     */
    [[maybe_unused]] auto textureInteropsSyncInfo = common::processTextureInterop(buffers, fence);
    auto syncFenceRef = buildFence(fence, mtlDevice, trackSubmissions);

    waitQueue(waitSemaphores);

    auto* commandBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::CommandBuffer>(buffers.back());
    const id<MTLCommandBuffer>& lastCmdBuffer = commandBuffer->getContext().getCommandBuffer();

    // Signal semaphores must be encoded on the last command buffer BEFORE it is committed,
    // because Metal does not allow encoding on a committed command buffer.
    signalQueue(signalSemaphores, commandBuffer);

    for (auto* buffer : buffers) {
        auto* commandBuffer = snap::rhi::backend::common::smart_cast<CommandBuffer>(buffer);
        const auto& mtlCommandBuffer = commandBuffer->getContext().getCommandBuffer();

        [mtlCommandBuffer commit];
        commandBuffer->onSubmitted();
    }

    lastSubmitCommandBuffer = lastCmdBuffer;

    if (fence) {
        auto* mtlFence = snap::rhi::backend::common::smart_cast<Fence>(fence);
        mtlFence->setWaitCommandBuffer(lastCmdBuffer);
    }

    if (trackSubmissions) {
        for (auto* buffer : buffers) {
            auto* mtlCommandBuffer =
                snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::CommandBuffer>(buffer);
            if (SNAP_RHI_ENABLE_SLOW_VALIDATIONS() || !mtlCommandBuffer->usesUnretainedResources()) {
                submissionTracker.track(buffer, fence);
            }
        }
    }

    waitCommandBuffer(lastCmdBuffer, waitType);
}

void CommandQueue::wait(const snap::rhi::CommandBufferWaitType waitType) {
    if (waitType == snap::rhi::CommandBufferWaitType::DoNotWait) {
        return;
    }

    waitCommandBuffer(lastSubmitCommandBuffer, waitType);
}

void CommandQueue::waitUntilScheduled() {
    wait(snap::rhi::CommandBufferWaitType::WaitUntilScheduled);
}

void CommandQueue::waitIdle() {
    wait(snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

    auto* mtlDevice = snap::rhi::backend::common::smart_cast<Device>(device);
    auto& submissionTracker = mtlDevice->getSubmissionTracker();
    submissionTracker.tryReclaim();
}

const id<MTLCommandQueue>& CommandQueue::getMtlCommandQueue() const {
    return commandQueue;
}
} // namespace snap::rhi::backend::metal
