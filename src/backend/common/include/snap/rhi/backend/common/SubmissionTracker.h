#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <span>
#include <stack>
#include <thread>
#include <vector>

#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/DeviceContext.hpp"
#include "snap/rhi/DeviceContextCreateInfo.h"
#include "snap/rhi/Fence.hpp"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/Utils.hpp"

namespace snap::rhi::backend::common {
class Device;

/**
 * @brief Manages the lifetime of command buffers and tracks their completion via fences.
 *
 * Retained command buffers are kept alive until their submission fence signals. With slow validation enabled,
 * unretained submissions instead store weak lifetime observations so validation detects premature destruction without
 * changing application-visible ownership.
 */
class SubmissionTracker final {
public:
    using DeviceContextCreateFunc =
        std::function<std::shared_ptr<snap::rhi::DeviceContext>(const snap::rhi::DeviceContextCreateInfo&)>;

public:
    explicit SubmissionTracker(Device* device, const DeviceContextCreateFunc& deviceContextCreateFunc);

    /// Joins the reclaimer thread. The device must be idle before destruction.
    ~SubmissionTracker();

    /**
     * @brief Tracks a submitted command buffer until its fence signals.
     *
     * Retained command buffers receive a strong reference. Unretained command buffers are observed without extending
     * their lifetime when slow validation is enabled. Tracking ends after the fence signals.
     *
     * @warning Must be called only after the command buffer has been submitted.
     */
    void track(snap::rhi::CommandBuffer* commandBuffer, snap::rhi::Fence* fence);

    /// Releases completed tracked submissions without waiting.
    void tryReclaim();
    void reclaim();

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    /// Reports expired weak observations belonging to incomplete submissions.
    void validateResourceLifetimes() const;
#endif

private:
    using MutexType = std::mutex;

    void processSubmissions();
    void reclaimUnsafe(std::unique_lock<MutexType>& lock);
    void reclaimSubmissionUnsafe(size_t index, std::unique_lock<MutexType>& lock);

    struct TrackedSubmission {
        std::shared_ptr<snap::rhi::CommandBuffer> retainedCommandBuffer = nullptr;
        std::shared_ptr<snap::rhi::Fence> fence = nullptr;
        uint64_t generationID = 0;
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
        ResourceLifetimeSnapshot resourceLifetimeSnapshot;
#endif
        bool beingProcessed = false;
    };

    Device* device = nullptr;

    mutable MutexType accessMutex;
    std::condition_variable conditionVariable;
    std::vector<TrackedSubmission> inFlightSubmissions;
    std::atomic_flag isProcessingSubmissions;
    std::stack<uint32_t> freeSlots;

    std::atomic_bool isRunning{true};
    std::thread workerThread;
};
} // namespace snap::rhi::backend::common
