#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/backend/common/LiveResourceTracker.h"

#include <catch2/catch.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace {
class TrackerTestResource final : public snap::rhi::DeviceChild {
public:
    TrackerTestResource() : snap::rhi::DeviceChild(nullptr, snap::rhi::ResourceType::Buffer) {}

    uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    uint64_t getGPUMemoryUsage() const override {
        return 0;
    }
};
} // namespace

TEST_CASE("LiveResourceTracker snapshots permit reentrant removal", "[common][live-resource-tracker]") {
    snap::rhi::backend::common::LiveResourceTracker tracker;
    auto resource = std::make_shared<TrackerTestResource>();
    const auto slot = tracker.track(resource.get());

    const auto snapshot = tracker.snapshot();
    REQUIRE(snapshot.size() == 1);
    CHECK(snapshot.front().lock() == resource);

    tracker.untrack(slot, resource.get());

    CHECK(tracker.empty());
    CHECK(snapshot.front().lock() == resource);
    resource.reset();
    CHECK(snapshot.front().expired());
}

TEST_CASE("LiveResourceTracker recycles slots under churn", "[common][live-resource-tracker]") {
    constexpr size_t ResourceCount = 128;

    snap::rhi::backend::common::LiveResourceTracker tracker;
    std::vector<std::shared_ptr<TrackerTestResource>> resources;
    std::vector<snap::rhi::backend::common::LiveResourceTracker::Slot> slots;
    resources.reserve(ResourceCount);
    slots.reserve(ResourceCount);

    for (size_t i = 0; i < ResourceCount; ++i) {
        resources.push_back(std::make_shared<TrackerTestResource>());
        slots.push_back(tracker.track(resources.back().get()));
    }
    CHECK(tracker.size() == ResourceCount);

    for (size_t i = 0; i < ResourceCount; ++i) {
        tracker.untrack(slots[i], resources[i].get());
    }
    CHECK(tracker.empty());

    const auto recycledResource = std::make_shared<TrackerTestResource>();
    const auto recycledSlot = tracker.track(recycledResource.get());
    CHECK(recycledSlot == slots.back());
    tracker.untrack(recycledSlot, recycledResource.get());
}
