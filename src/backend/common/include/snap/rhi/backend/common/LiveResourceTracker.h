#pragma once

#include "snap/rhi/DeviceChild.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

namespace snap::rhi::backend::common {
class LiveResourceTracker final {
public:
    using Slot = uint32_t;
    static constexpr Slot InvalidSlot = std::numeric_limits<Slot>::max();

    LiveResourceTracker() = default;
    ~LiveResourceTracker() = default;

    [[nodiscard]] Slot track(snap::rhi::DeviceChild* resource);
    void untrack(Slot slot, snap::rhi::DeviceChild* resource) noexcept;

    [[nodiscard]] std::vector<std::weak_ptr<snap::rhi::DeviceChild>> snapshot() const;
    [[nodiscard]] size_t size() const;
    [[nodiscard]] bool empty() const;

private:
    struct Entry final {
        snap::rhi::DeviceChild* resource = nullptr;
        Slot nextFree = InvalidSlot;
    };

    mutable std::mutex accessMutex;
    std::vector<Entry> entries;
    Slot firstFreeSlot = InvalidSlot;
    size_t liveResourceCount = 0;
};
} // namespace snap::rhi::backend::common
