#pragma once

#include "snap/rhi/CommandBufferCreateInfo.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/common/NonCopyable.h"

#include <cassert>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace snap::rhi::backend::common {

/**
 * @brief Fixed-capacity recycler of backend command buffer objects.
 *
 * Owns the wrapper objects (command buffer plus its inline encoders and recording storage) and hands them out as raw
 * pointers without allocating recycler bookkeeping on acquire. `CommandBufferT` must provide
 * `reset(const snap::rhi::CommandBufferCreateInfo&)`, which arms the object for a new recording (the create info is
 * already validated — `commandPool` is never null), and `release() noexcept`, which drops all references to external
 * objects before the object returns to the free list.
 *
 * All @p capacity objects are constructed eagerly by the factory, which is not retained afterwards; @ref acquire()
 * returns an empty allocation once every object is checked out.
 */
template<typename CommandBufferT>
class CommandBufferRecycler final : public snap::rhi::common::NonCopyable {
    static constexpr uint32_t InvalidSlot = std::numeric_limits<uint32_t>::max();
    static constexpr size_t NotAllocated = std::numeric_limits<size_t>::max();

    struct Slot {
        std::unique_ptr<CommandBufferT> buffer;
        size_t allocatedPosition = NotAllocated;
    };

public:
    using Factory = std::function<std::unique_ptr<CommandBufferT>()>;

    struct Allocation {
        CommandBufferT* buffer = nullptr;
        uint32_t slot = InvalidSlot;

        [[nodiscard]] explicit operator bool() const noexcept {
            return buffer != nullptr;
        }
    };

    static_assert(noexcept(std::declval<CommandBufferT&>().release()),
                  "CommandBufferRecycler release hooks must be noexcept");

    CommandBufferRecycler(const ValidationLayer& validationLayer, const Factory& factory, uint32_t capacity)
        : validationLayer(validationLayer) {
        slots.reserve(capacity);
        freeSlots.reserve(capacity);
        allocatedSlots.reserve(capacity);
        for (uint32_t slot = 0; slot < capacity; ++slot) {
            slots.push_back(Slot{factory()});
            assert(slots.back().buffer);
            freeSlots.push_back(slot);
        }
    }

    ~CommandBufferRecycler() {
        if constexpr (ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                            snap::rhi::ValidationTag::DestroyOp)) {
            std::lock_guard lock(mutex);
            SNAP_RHI_VALIDATE(validationLayer,
                              allocatedSlots.empty(),
                              snap::rhi::ReportLevel::Error,
                              snap::rhi::ValidationTag::DestroyOp,
                              "[CommandBufferRecycler] %zu command buffers still allocated at destruction",
                              allocatedSlots.size());
        }
    }

    /// Acquires a command buffer reset for @p info, or an empty allocation if the recycler is exhausted.
    [[nodiscard]] Allocation acquire(const snap::rhi::CommandBufferCreateInfo& info) {
        Allocation allocation;
        {
            std::lock_guard lock(mutex);
            if (freeSlots.empty()) {
                return {};
            }
            const uint32_t slot = freeSlots.back();
            freeSlots.pop_back();
            slots[slot].allocatedPosition = allocatedSlots.size();
            allocatedSlots.push_back(slot);
            allocation = Allocation{slots[slot].buffer.get(), slot};
        }
        // Arming stays outside the bookkeeping lock and runs under the public pool synchronization contract.
        try {
            allocation.buffer->reset(info);
        } catch (...) {
            release(allocation);
            throw;
        }
        return allocation;
    }

    void release(Allocation allocation) {
        {
            std::lock_guard lock(mutex);
            if constexpr (ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                                snap::rhi::ValidationTag::CommandBufferOp)) {
                const bool wasAllocated = isAllocated(allocation);
                SNAP_RHI_VALIDATE(validationLayer,
                                  wasAllocated,
                                  snap::rhi::ReportLevel::Error,
                                  snap::rhi::ValidationTag::CommandBufferOp,
                                  "[CommandBufferRecycler::release] attempt to release an unknown command buffer");
                if (!wasAllocated) {
                    return;
                }
            }
            removeAllocatedSlot(allocation.slot);
        }

        allocation.buffer->release();

        std::lock_guard lock(mutex);
        freeSlots.push_back(allocation.slot);
    }

    /// Visits every free or checked-out command buffer, excluding a buffer while its release hook runs.
    template<typename Fn>
    void forEach(Fn&& fn) const {
        std::lock_guard lock(mutex);
        for (const uint32_t slot : freeSlots) {
            fn(*slots[slot].buffer);
        }
        for (const uint32_t slot : allocatedSlots) {
            fn(*slots[slot].buffer);
        }
    }

    /// Visits every checked-out command buffer. Intended for pool-wide reset.
    template<typename Fn>
    void forEachAllocated(Fn&& fn) {
        std::lock_guard lock(mutex);
        for (const uint32_t slot : allocatedSlots) {
            fn(*slots[slot].buffer);
        }
    }

private:
    [[nodiscard]] bool isAllocated(Allocation allocation) const noexcept {
        if (!allocation.buffer || allocation.slot >= slots.size() ||
            slots[allocation.slot].buffer.get() != allocation.buffer) {
            return false;
        }
        const size_t position = slots[allocation.slot].allocatedPosition;
        return position != NotAllocated && position < allocatedSlots.size() &&
               allocatedSlots[position] == allocation.slot;
    }

    void removeAllocatedSlot(uint32_t slot) noexcept {
        const size_t position = slots[slot].allocatedPosition;
        assert(position < allocatedSlots.size() && allocatedSlots[position] == slot);
        const uint32_t movedSlot = allocatedSlots.back();
        allocatedSlots[position] = movedSlot;
        allocatedSlots.pop_back();
        slots[slot].allocatedPosition = NotAllocated;
        if (movedSlot != slot) {
            slots[movedSlot].allocatedPosition = position;
        }
    }

    const ValidationLayer& validationLayer;
    mutable std::mutex mutex;

    std::vector<Slot> slots;
    std::vector<uint32_t> freeSlots;
    std::vector<uint32_t> allocatedSlots;
};
} // namespace snap::rhi::backend::common
