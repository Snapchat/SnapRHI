#pragma once

#include <cassert>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "snap/rhi/common/OS.h"

#include "snap/rhi/CommandPool.hpp"
#include "snap/rhi/CommandQueue.hpp"
#include "snap/rhi/Device.hpp"

#include "snap/rhi/DeviceContext.hpp"
#include "snap/rhi/backend/common/FencePool.h"
#include "snap/rhi/backend/common/LiveResourceTracker.h"
#include "snap/rhi/backend/common/ProfilingScope.hpp"
#include "snap/rhi/backend/common/SubmissionTracker.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"

#include <snap/rhi/common/Concat.h>

#if SNAP_RHI_ENABLE_CUSTOM_PROFILING_LABELS
#define SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, labelName)                                                     \
    [[maybe_unused]] snap::rhi::backend::common::ProfilingScope SNAP_RHI_CONCAT(rhiInternalPerfEvent,                  \
                                                                                __LINE__)(device, labelName)
#else
#define SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, labelName)
#endif

namespace snap::rhi::backend::common {
class Device : public snap::rhi::Device {
private:
    using ResourceTrackerSlot = LiveResourceTracker::Slot;

    template<typename PublicType>
    struct RetainingResourceDeleter final {
        std::shared_ptr<snap::rhi::Device> deviceBase;
        ResourceTrackerSlot trackerSlot = LiveResourceTracker::InvalidSlot;

        void operator()(PublicType* ptr) const {
            auto* device = snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::Device>(deviceBase.get());
            device->unregisterResource(trackerSlot, ptr);
            SNAP_RHI_VALIDATE_RESOURCE_LIFETIMES(device);
            delete ptr;
        }
    };

    template<typename PublicType>
    struct NonRetainingResourceDeleter final {
        Device* device = nullptr;
        ResourceTrackerSlot trackerSlot = LiveResourceTracker::InvalidSlot;

        void operator()(PublicType* ptr) const {
            device->unregisterResource(trackerSlot, ptr);
            SNAP_RHI_VALIDATE_RESOURCE_LIFETIMES(device);
            delete ptr;
        }
    };

    template<typename PoolType>
    struct RecycledCommandBufferDeleter final {
        std::shared_ptr<snap::rhi::DeviceChild> poolRef;
        uint32_t poolSlot = 0;
        ResourceTrackerSlot trackerSlot = LiveResourceTracker::InvalidSlot;

        void operator()(snap::rhi::CommandBuffer* ptr) const {
            auto* pool = snap::rhi::backend::common::smart_cast<PoolType>(poolRef.get());
            auto* device =
                snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::Device>(pool->getDevice());
            device->unregisterResource(trackerSlot, ptr);
            SNAP_RHI_VALIDATE_RESOURCE_LIFETIMES(device);
            pool->release(typename PoolType::Allocation{
                snap::rhi::backend::common::smart_cast<typename PoolType::CommandBufferType>(ptr), poolSlot});
        }
    };

public:
    explicit Device(const snap::rhi::DeviceCreateInfo& info);
    ~Device() noexcept override;

    const ValidationLayer& getValidationLayer() const {
        return validationLayer;
    }

    template<typename PublicType, typename ImplType, typename... Args>
    std::shared_ptr<PublicType> createResource(Args&&... args) {
        using Deleter = RetainingResourceDeleter<PublicType>;
        auto resource = std::shared_ptr<PublicType>(new ImplType(std::forward<Args>(args)...),
                                                    Deleter{.deviceBase = shared_from_this()});
        registerResource<Deleter>(resource);
        return resource;
    }

    template<typename PublicType, typename ImplType, typename... Args>
    std::shared_ptr<PublicType> createResourceNoDeviceRetain(Args&&... args) {
        using Deleter = NonRetainingResourceDeleter<PublicType>;
        auto resource = std::shared_ptr<PublicType>(new ImplType(std::forward<Args>(args)...), Deleter{.device = this});
        registerResource<Deleter>(resource);
        return resource;
    }

    /**
     * @brief Implements `createCommandBuffer()`: allocates from `info.commandPool` and wraps it for automatic
     * release.
     *
     * `PoolType` is the backend pool implementation; it must expose `CommandBufferType`,
     * `Allocation`, `acquire(const CommandBufferCreateInfo&)` and `release(Allocation)`. The returned shared_ptr
     * retains the pool, which also keeps the device alive, so its deleter can recycle the buffer safely. Callers must
     * still satisfy the public pool lifetime contract.
     */
    template<typename PoolType>
    std::shared_ptr<snap::rhi::CommandBuffer> createCommandBufferImpl(const snap::rhi::CommandBufferCreateInfo& info) {
        if (!validateCommandBufferCreation(info)) {
            return nullptr;
        }

        auto poolRef = resolveResource(info.commandPool);
        if (!poolRef) {
            return nullptr;
        }
        auto* pool = snap::rhi::backend::common::smart_cast<PoolType>(info.commandPool);
        const auto allocation = pool->acquire(info);
        if (!allocation) {
            return nullptr;
        }
        auto* buffer = allocation.buffer;

        using Deleter = RecycledCommandBufferDeleter<PoolType>;
        auto resource = std::shared_ptr<snap::rhi::CommandBuffer>(
            buffer, Deleter{.poolRef = std::move(poolRef), .poolSlot = allocation.slot});
        registerResource<Deleter>(resource);
#if SNAP_RHI_ENABLE_DEBUG_LABELS
        // A recycled wrapper represents a new logical command buffer and must not inherit the previous one's label.
        if (!resource->getDebugLabel().empty()) {
            resource->setDebugLabel({});
        }
#endif
        return resource;
    }

    std::shared_ptr<snap::rhi::DeviceChild> resolveResource(snap::rhi::DeviceChild* resource) const {
        if (resource == nullptr || resource->getDevice() != this) {
            assert(false);
            return nullptr;
        }

        auto resolved = resource->weak_from_this().lock();
        if (resolved) {
            return resolved;
        }

        assert(false);
        return nullptr;
    }

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    std::weak_ptr<snap::rhi::DeviceChild> observeResource(snap::rhi::DeviceChild* resource) const {
        if (resource == nullptr || resource->getDevice() != this) {
            assert(false);
            return {};
        }
        return resource->weak_from_this();
    }
#endif

    uint64_t getCPUMemoryUsage() const override {
        uint64_t totalSize = 0;
        for (const auto& resource : getLiveResourceSnapshot()) {
            if (const auto ptr = resource.lock(); ptr) {
                totalSize += ptr->getCPUMemoryUsage();
            }
        }

        return totalSize;
    }

    uint64_t getGPUMemoryUsage() const override {
        uint64_t totalSize = 0;
        for (const auto& resource : getLiveResourceSnapshot()) {
            if (const auto ptr = resource.lock(); ptr) {
                totalSize += ptr->getGPUMemoryUsage();
            }
        }

        return totalSize;
    }

    const std::unique_ptr<snap::rhi::backend::common::SubmissionTracker>& getSubmissionTrackerPtr() const {
        return submissionTracker;
    }

    snap::rhi::backend::common::SubmissionTracker& getSubmissionTracker() const {
        assert(submissionTracker);
        return *submissionTracker;
    }

    FencePool& getFencePool() const {
        assert(fencePool);
        return *fencePool;
    }

    snap::rhi::CommandQueue* getCommandQueue(const uint32_t queueFamilyIndex, const uint32_t queueIndex) override;

    DeviceMemorySnapshot captureMemorySnapshot() const final;

    void waitForTrackedSubmissions() final;

protected:
    template<typename Deleter, typename PublicType>
    void registerResource(const std::shared_ptr<PublicType>& resource) {
        auto* deleter = std::get_deleter<Deleter>(resource);
        assert(deleter != nullptr);
        deleter->trackerSlot = liveResourceTracker.track(resource.get());
    }

    void unregisterResource(ResourceTrackerSlot slot, snap::rhi::DeviceChild* resource) noexcept {
        liveResourceTracker.untrack(slot, resource);
    }

    [[nodiscard]] std::vector<std::weak_ptr<snap::rhi::DeviceChild>> getLiveResourceSnapshot() const {
        return liveResourceTracker.snapshot();
    }

    void validateTextureCreation(const snap::rhi::TextureCreateInfo& info);

    /// Reports validation errors for invalid @ref snap::rhi::CommandBufferCreateInfo.
    bool validateCommandBufferCreation(const snap::rhi::CommandBufferCreateInfo& info);

    /// Reports validation errors for invalid @ref snap::rhi::CommandPoolCreateInfo. Returns whether @p info is valid.
    bool validateCommandPoolCreation(const snap::rhi::CommandPoolCreateInfo& info);

    ValidationLayer validationLayer;
    LiveResourceTracker liveResourceTracker;

    /**
     * std::unique_ptr is used to destroy and init it in derived class
     * So all resources and DeviceContext can be initialized/released properly
     */
    std::unique_ptr<snap::rhi::backend::common::SubmissionTracker> submissionTracker = nullptr;
    std::unique_ptr<snap::rhi::backend::common::FencePool> fencePool = nullptr;
    std::vector<std::vector<std::unique_ptr<snap::rhi::CommandQueue>>> commandQueues;
};
} // namespace snap::rhi::backend::common
