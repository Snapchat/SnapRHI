#pragma once

#include "snap/rhi/CommandPool.hpp"
#include "snap/rhi/backend/common/CommandBufferRecycler.h"
#include "snap/rhi/backend/common/Device.hpp"

namespace snap::rhi::backend::common {

/**
 * @brief Generic `snap::rhi::CommandPool` implementation backed by a @ref CommandBufferRecycler.
 *
 * Preallocates `CommandPoolCreateInfo::maxCommandBuffers` backend command buffer objects and all recycler bookkeeping.
 * Parameterized by the backend command buffer type and a construction factory; backends with pool-wide native state
 * derive from it (see vulkan::CommandPool).
 */
template<typename CommandBufferT>
class RecycledCommandPool : public snap::rhi::CommandPool {
public:
    using CommandBufferType = CommandBufferT;
    using Allocation = typename CommandBufferRecycler<CommandBufferT>::Allocation;

    RecycledCommandPool(snap::rhi::backend::common::Device* device,
                        const snap::rhi::CommandPoolCreateInfo& info,
                        typename CommandBufferRecycler<CommandBufferT>::Factory factory)
        : snap::rhi::CommandPool(device, info),
          commonDevice(device),
          recycler(device->getValidationLayer(), std::move(factory), info.maxCommandBuffers) {}

    /**
     * @brief Acquire a command buffer reset for @p cbInfo.
     *
     * If the pool is exhausted, completed submissions are reclaimed once and the acquisition is retried. Returns
     * an empty allocation if the pool is still saturated.
     */
    [[nodiscard]] Allocation acquire(const snap::rhi::CommandBufferCreateInfo& cbInfo) {
        auto allocation = recycler.acquire(cbInfo);
        if (!allocation) {
            // Reclaim outside the recycler lock: completed submissions destroy their CommandBuffer objects, whose
            // deleters call back into release().
            commonDevice->getSubmissionTracker().tryReclaim();
            allocation = recycler.acquire(cbInfo);
            if (!allocation) {
                SNAP_RHI_REPORT(commonDevice->getValidationLayer(),
                                snap::rhi::ReportLevel::Warning,
                                snap::rhi::ValidationTag::CommandBufferOp,
                                "[CommandPool] more than %u simultaneously allocated command buffers requested",
                                info.maxCommandBuffers);
            }
        }
        return allocation;
    }

    void release(Allocation allocation) {
        recycler.release(allocation);
    }

    void reset() override {
        if constexpr (ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                            snap::rhi::ValidationTag::CommandBufferOp)) {
            if (!validatePoolReset()) {
                return;
            }
        }
        resetAllocatedCommandBuffers();
    }

    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        uint64_t totalSize = 0;
        recycler.forEach([&totalSize](const CommandBufferT& buffer) { totalSize += buffer.getPooledCPUMemoryUsage(); });
        return totalSize;
    }

protected:
    [[nodiscard]] bool validatePoolReset() {
        bool valid = true;
        recycler.forEachAllocated(
            [&valid](CommandBufferT& buffer) { valid = buffer.validateResetForReuse() && valid; });
        return valid;
    }

    void resetAllocatedCommandBuffers() {
        // Pool-wide reset is not subject to CommandPoolCreateFlags::AllowCommandBufferReset.
        recycler.forEachAllocated([](CommandBufferT& buffer) { buffer.reset(buffer.getCreateInfo()); });
    }

    snap::rhi::backend::common::Device* const commonDevice;
    CommandBufferRecycler<CommandBufferT> recycler;
};
} // namespace snap::rhi::backend::common
