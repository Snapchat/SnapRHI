#include "snap/rhi/backend/common/CommandBufferRecycler.h"

#include <catch2/catch.hpp>

#include <memory>
#include <stdexcept>

namespace {
class FailingOnceCommandBuffer {
public:
    void reset(const snap::rhi::CommandBufferCreateInfo&) {
        if (isArmed) {
            throw std::logic_error("reset called without release");
        }
        isArmed = true;
        if (failNextReset) {
            failNextReset = false;
            throw std::runtime_error("reset failed");
        }
    }

    void release() noexcept {
        isArmed = false;
    }

    [[nodiscard]] bool armed() const noexcept {
        return isArmed;
    }

private:
    bool failNextReset = true;
    bool isArmed = false;
};
} // namespace

TEST_CASE("CommandBufferRecycler - Failed arming preserves capacity", "[common][command-pool]") {
    const snap::rhi::backend::common::ValidationLayer validationLayer{
        snap::rhi::ValidationTag::None,
        snap::rhi::ReportLevel::All,
    };
    snap::rhi::backend::common::CommandBufferRecycler<FailingOnceCommandBuffer> recycler(
        validationLayer, [] { return std::make_unique<FailingOnceCommandBuffer>(); }, 1);

    CHECK_THROWS_AS(recycler.acquire({}), std::runtime_error);

    const auto allocation = recycler.acquire({});
    REQUIRE(allocation);
    CHECK(allocation.buffer->armed());
    recycler.release(allocation);
}
