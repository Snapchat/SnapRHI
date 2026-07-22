#include "TestHarness/DeviceTestFixture.h"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PipelineLayout.hpp"

#include <catch2/catch.hpp>

#include <vector>

TEST_CASE("PipelineLayout owns its set-layout pointer array", "[api][pipeline-layout]") {
    for (const auto api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto first = ctx->device->createDescriptorSetLayout({});
            auto second = ctx->device->createDescriptorSetLayout({});
            std::vector<snap::rhi::DescriptorSetLayout*> pointers{first.get(), second.get()};
            const auto* sourceData = pointers.data();

            auto pipelineLayout = ctx->device->createPipelineLayout({.setLayouts = pointers});

            REQUIRE(pipelineLayout != nullptr);
            REQUIRE(pipelineLayout->getCreateInfo().setLayouts.size() == 2);
            CHECK(pipelineLayout->getCreateInfo().setLayouts.data() != sourceData);
            CHECK(pipelineLayout->getCreateInfo().setLayouts[0] == first.get());
            CHECK(pipelineLayout->getCreateInfo().setLayouts[1] == second.get());
        }
    }
}

TEST_CASE("PipelineLayout rejects invalid set-layout arrays", "[api][pipeline-layout]") {
    for (const auto api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto layout = ctx->device->createDescriptorSetLayout({});

            SECTION("Null entry") {
                snap::rhi::DescriptorSetLayout* pointers[] = {layout.get(), nullptr};
                CHECK_THROWS(ctx->device->createPipelineLayout({.setLayouts = pointers}));
            }

            SECTION("Too many set slots") {
                std::vector<snap::rhi::DescriptorSetLayout*> pointers(
                    snap::rhi::SupportedLimit::MaxBoundDescriptorSets + 1u, layout.get());
                CHECK_THROWS(ctx->device->createPipelineLayout({.setLayouts = pointers}));
            }
        }
    }
}
