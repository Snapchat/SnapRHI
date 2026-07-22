#include <cassert>
#include <mutex>
#include <snap/rhi/backend/common/CommandBuffer.h>
#include <snap/rhi/backend/common/Device.hpp>
#include <snap/rhi/backend/common/SubmissionTracker.h>
#include <snap/rhi/backend/common/Utils.hpp>

namespace {
constexpr snap::rhi::DeviceContextCreateInfo DCCreateInfo{};
} // unnamed namespace

namespace snap::rhi::backend::common {
SubmissionTracker::SubmissionTracker(Device* device, const DeviceContextCreateFunc& deviceContextCreateFunc)
    : device(device) {
    if (const bool enableBackgroundThread = static_cast<bool>(device->getDeviceCreateInfo().deviceCreateFlags &
                                                              snap::rhi::DeviceCreateFlags::ReclaimAsync);
        enableBackgroundThread && !workerThread.joinable()) {
        workerThread = std::thread([this, threadDeviceContext = deviceContextCreateFunc(DCCreateInfo)]() {
            auto deviceContextGuard = this->device->setCurrent(threadDeviceContext.get());
            while (isRunning) {
                processSubmissions();
            }
        });
    }
}

SubmissionTracker::~SubmissionTracker() {
    isRunning.store(false);
    conditionVariable.notify_one();
    if (workerThread.joinable()) {
        workerThread.join();
    }

    std::vector<TrackedSubmission> submissionsToDestroy;
    {
        std::lock_guard lock(accessMutex);
        assert(inFlightSubmissions.size() == freeSlots.size());
        submissionsToDestroy = std::move(inFlightSubmissions);
    }
    // Shared-pointer deleters may re-enter the tracker, so submissions are destroyed after releasing its mutex.
}

void SubmissionTracker::track(snap::rhi::CommandBuffer* commandBufferPublic, snap::rhi::Fence* fence) {
    assert(fence != nullptr);
    if (!fence) {
        return;
    }

    auto* commandBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::CommandBuffer>(commandBufferPublic);
    std::shared_ptr<snap::rhi::CommandBuffer> commandBufferSharedRef;
    if (!commandBuffer->usesUnretainedResources()) {
        commandBufferSharedRef = smart_cast<snap::rhi::CommandBuffer>(device->resolveResource(commandBufferPublic));
    }
    auto fenceSharedRef = smart_cast<snap::rhi::Fence>(device->resolveResource(fence));

    TrackedSubmission trackedSubmission{};
    trackedSubmission.retainedCommandBuffer = std::move(commandBufferSharedRef);
    trackedSubmission.fence = std::move(fenceSharedRef);
    trackedSubmission.generationID = fence->getGenerationID();
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    trackedSubmission.resourceLifetimeSnapshot = commandBuffer->captureResourceLifetimeSnapshot();
    trackedSubmission.resourceLifetimeSnapshot.push_back(ResourceLifetimeDebugInfo{
        .resource = commandBufferPublic,
        .resourceType = snap::rhi::ResourceType::CommandBuffer,
        .weakRef = device->observeResource(commandBufferPublic),
    });
#endif

    {
        std::lock_guard lock(accessMutex);
        if (!freeSlots.empty()) {
            const uint32_t slotIdx = freeSlots.top();
            freeSlots.pop();
            inFlightSubmissions[slotIdx] = std::move(trackedSubmission);
        } else {
            inFlightSubmissions.push_back(std::move(trackedSubmission));
        }
    }
    conditionVariable.notify_one();
}

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
void SubmissionTracker::validateResourceLifetimes() const {
    std::lock_guard lock(accessMutex);
    for (const auto& submission : inFlightSubmissions) {
        if (submission.fence) {
            validateResourceLifetimeSnapshot(submission.resourceLifetimeSnapshot,
                                             *submission.fence,
                                             submission.generationID,
                                             device->getValidationLayer());
        }
    }
}
#endif

void SubmissionTracker::tryReclaim() {
    std::unique_lock lock(accessMutex);
    for (size_t i = 0; i < inFlightSubmissions.size(); ++i) {
        if (inFlightSubmissions[i].fence && !inFlightSubmissions[i].beingProcessed &&
            inFlightSubmissions[i].fence->getStatus(inFlightSubmissions[i].generationID) ==
                snap::rhi::FenceStatus::Completed) {
            reclaimSubmissionUnsafe(i, lock);
        }
    }
}

void SubmissionTracker::reclaim() {
    {
        std::unique_lock lock(accessMutex);
        if (device->isNativeContextAttached()) {
            reclaimUnsafe(lock);
        } else {
            /**
             * Clear all in-flight submissions without waiting, as we cannot
             * make any GPU progress without a valid context.
             */
            for (size_t i = 0; i < inFlightSubmissions.size(); ++i) {
                if (inFlightSubmissions[i].fence) {
                    reclaimSubmissionUnsafe(i, lock);
                }
            }
        }
    }

    /**
     * Wait until any background processing is completed
     */
    isProcessingSubmissions.wait(true, std::memory_order_relaxed);
}

void SubmissionTracker::reclaimUnsafe(std::unique_lock<SubmissionTracker::MutexType>& lock) {
    for (size_t i = 0; i < inFlightSubmissions.size(); ++i) {
        if (!inFlightSubmissions[i].fence || inFlightSubmissions[i].beingProcessed) {
            continue;
        }

        inFlightSubmissions[i].beingProcessed = true;
        auto fence = inFlightSubmissions[i].fence;
        const uint64_t generationID = inFlightSubmissions[i].generationID;
        lock.unlock();
        if (fence->getStatus(generationID) != snap::rhi::FenceStatus::Completed) {
            fence->waitForComplete();
        }
        lock.lock();

        const bool submissionIsCurrent = inFlightSubmissions[i].fence == fence &&
                                         inFlightSubmissions[i].generationID == generationID &&
                                         inFlightSubmissions[i].beingProcessed;
        if (!submissionIsCurrent) {
            // A concurrent reclaimer may have removed the slot, leaving the waiter as the fence's last owner.
            lock.unlock();
            fence.reset();
            lock.lock();
            continue;
        }

        // The tracked submission keeps the fence alive until it is destroyed outside the lock.
        fence.reset();
        reclaimSubmissionUnsafe(i, lock);
    }
}

void SubmissionTracker::reclaimSubmissionUnsafe(size_t index, std::unique_lock<MutexType>& lock) {
    assert(lock.owns_lock());
    TrackedSubmission reclaimedSubmission = std::move(inFlightSubmissions[index]);
    inFlightSubmissions[index] = {};
    freeSlots.push(static_cast<uint32_t>(index));

    // Command-buffer and fence deleters can re-enter the tracker and the owning command pool.
    lock.unlock();
    reclaimedSubmission = {};
    lock.lock();
}

void SubmissionTracker::processSubmissions() {
    std::unique_lock lock(accessMutex);
    conditionVariable.wait(lock,
                           [this] { return inFlightSubmissions.size() != freeSlots.size() || !isRunning.load(); });
    isProcessingSubmissions.test_and_set();
    reclaimUnsafe(lock);
    isProcessingSubmissions.clear(std::memory_order_release);
    isProcessingSubmissions.notify_one();
}
} // namespace snap::rhi::backend::common
