#include "snap/rhi/backend/common/ResourceResidencySet.h"

#include <catch2/catch.hpp>

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
#include "snap/rhi/Fence.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"

#include <memory>

namespace {
class TestResource final : public snap::rhi::DeviceChild {
public:
    TestResource() : snap::rhi::DeviceChild(nullptr, snap::rhi::ResourceType::Buffer) {}

    uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    uint64_t getGPUMemoryUsage() const override {
        return 0;
    }
};

class TestFence final : public snap::rhi::Fence {
public:
    TestFence(snap::rhi::FenceStatus status, std::shared_ptr<TestResource>* resourceToRelease = nullptr)
        : snap::rhi::Fence(nullptr, {}), status(status), resourceToRelease(resourceToRelease) {}

    snap::rhi::FenceStatus getStatus(uint64_t) override {
        ++pollCount;
        if (resourceToRelease) {
            resourceToRelease->reset();
        }
        return status;
    }

    void waitForScheduled() override {}
    void waitForComplete() override {}

    std::unique_ptr<snap::rhi::PlatformSyncHandle> exportPlatformSyncHandle() override {
        return nullptr;
    }

    uint32_t pollCount = 0;

private:
    snap::rhi::FenceStatus status;
    std::shared_ptr<TestResource>* resourceToRelease = nullptr;
};
} // namespace

TEST_CASE("Resource lifetime validation observes expiration before polling the fence", "[common][resource-lifetime]") {
    const snap::rhi::backend::common::ValidationLayer validationLayer{
        snap::rhi::ValidationTag::CommandBufferOp,
        snap::rhi::ReportLevel::All,
    };

    SECTION("A live resource does not trigger an earlier fence poll") {
        auto resource = std::make_shared<TestResource>();
        const snap::rhi::backend::common::ResourceLifetimeSnapshot snapshot{{
            .resource = resource.get(),
            .resourceType = resource->getResourceType(),
            .weakRef = resource,
        }};
        TestFence fence(snap::rhi::FenceStatus::NotReady, &resource);

        CHECK_NOTHROW(
            snap::rhi::backend::common::validateResourceLifetimeSnapshot(snapshot, fence, 0, validationLayer));
        CHECK(fence.pollCount == 0);
        CHECK(resource != nullptr);
    }

    SECTION("A completed fence suppresses an expired observation") {
        auto resource = std::make_shared<TestResource>();
        const snap::rhi::backend::common::ResourceLifetimeSnapshot snapshot{{
            .resource = resource.get(),
            .resourceType = resource->getResourceType(),
            .weakRef = resource,
        }};
        resource.reset();
        TestFence fence(snap::rhi::FenceStatus::Completed);

        CHECK_NOTHROW(
            snap::rhi::backend::common::validateResourceLifetimeSnapshot(snapshot, fence, 0, validationLayer));
        CHECK(fence.pollCount == 1);
    }
}
#endif
