#include "snap/rhi/backend/common/LiveResourceTracker.h"

#include "snap/rhi/common/Throw.h"

#include <cassert>
#include <mutex>

namespace snap::rhi::backend::common {
LiveResourceTracker::Slot LiveResourceTracker::track(snap::rhi::DeviceChild* resource) {
    assert(resource != nullptr);
    assert(!resource->weak_from_this().expired());

    std::lock_guard lock(accessMutex);
    Slot slot = InvalidSlot;
    if (firstFreeSlot != InvalidSlot) {
        slot = firstFreeSlot;
        Entry& entry = entries[slot];
        firstFreeSlot = entry.nextFree;
        assert(entry.resource == nullptr);
        entry = Entry{.resource = resource};
    } else {
        if (entries.size() >= InvalidSlot) {
            snap::rhi::common::throwException("[SnapRHI] Live resource tracker capacity exhausted");
        }
        slot = static_cast<Slot>(entries.size());
        entries.push_back(Entry{.resource = resource});
    }
    ++liveResourceCount;
    return slot;
}

void LiveResourceTracker::untrack(const Slot slot, snap::rhi::DeviceChild* resource) noexcept {
    if (slot == InvalidSlot) {
        return;
    }

    std::lock_guard lock(accessMutex);
    if (slot >= entries.size() || entries[slot].resource != resource) {
        assert(false);
        return;
    }

    Entry& entry = entries[slot];
    entry.resource = nullptr;
    entry.nextFree = firstFreeSlot;
    firstFreeSlot = slot;
    assert(liveResourceCount != 0);
    --liveResourceCount;
}

std::vector<std::weak_ptr<snap::rhi::DeviceChild>> LiveResourceTracker::snapshot() const {
    std::vector<std::weak_ptr<snap::rhi::DeviceChild>> result;
    std::lock_guard lock(accessMutex);
    result.reserve(liveResourceCount);
    for (const Entry& entry : entries) {
        if (entry.resource != nullptr) {
            result.push_back(entry.resource->weak_from_this());
        }
    }
    return result;
}

size_t LiveResourceTracker::size() const {
    std::lock_guard lock(accessMutex);
    return liveResourceCount;
}

bool LiveResourceTracker::empty() const {
    return size() == 0;
}
} // namespace snap::rhi::backend::common
