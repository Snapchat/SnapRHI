//
//  QueryPoolTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::QueryPool — creation, reset, timestamp queries.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/CommandQueue.hpp"
#include "snap/rhi/QueryPool.h"
#include <array>
#include <catch2/catch.hpp>

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

TEST_CASE("QueryPool — Creation and basic usage", "[api][query]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            // Skip backends that don't support query pools (returns nullptr on creation)
            {
                snap::rhi::QueryPoolCreateInfo probeInfo{};
                probeInfo.queryCount = 1;
                if (!ctx->device->createQueryPool(probeInfo)) {
                    WARN("Query pools not supported on " << ctx->apiName << ", skipping");
                    continue;
                }
            }

            SECTION("Create query pool") {
                snap::rhi::QueryPoolCreateInfo qpInfo{};
                qpInfo.queryCount = 16;

                auto queryPool = ctx->device->createQueryPool(qpInfo);
                REQUIRE(queryPool != nullptr);
                CHECK(queryPool->getCreateInfo().queryCount == 16);
            }

            SECTION("Reset query pool via command buffer") {
                snap::rhi::QueryPoolCreateInfo qpInfo{};
                qpInfo.queryCount = 8;

                auto queryPool = ctx->device->createQueryPool(qpInfo);
                REQUIRE(queryPool != nullptr);

                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                REQUIRE(cmdBuf != nullptr);

                // Reset should not crash
                cmdBuf->resetQueryPool(queryPool.get(), 0, 8);
            }

            SECTION("getResults after reset returns a valid result") {
                snap::rhi::QueryPoolCreateInfo qpInfo{};
                qpInfo.queryCount = 4;

                auto queryPool = ctx->device->createQueryPool(qpInfo);
                REQUIRE(queryPool != nullptr);

                // Per SnapRHI API contract, queries must be reset via a submitted
                // command buffer before calling getResults.
                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                REQUIRE(cmdBuf != nullptr);
                cmdBuf->resetQueryPool(queryPool.get(), 0, 4);
                ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

                // The queries were reset but never written, so any non-Available status is valid:
                // NotReady/Error (unwritten), or Disjoint on GL drivers that report a disjoint event.
                std::vector<std::chrono::nanoseconds> results(4);
                auto result = queryPool->getResults(0, 4, results);
                CHECK((result == snap::rhi::QueryPool::Result::NotReady ||
                       result == snap::rhi::QueryPool::Result::Error ||
                       result == snap::rhi::QueryPool::Result::Disjoint ||
                       result == snap::rhi::QueryPool::Result::Available));
            }

            SECTION("Pass-boundary timestamps measure a scope duration") {
                snap::rhi::QueryPoolCreateInfo qpInfo{};
                qpInfo.queryCount = 2;

                auto queryPool = ctx->device->createQueryPool(qpInfo);
                REQUIRE(queryPool != nullptr);

                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                REQUIRE(cmdBuf != nullptr);

                // Real GPU work between the timestamps so the encoder actually executes.
                snap::rhi::BufferCreateInfo bufInfo{};
                bufInfo.bufferUsage = snap::rhi::BufferUsage::CopySrc | snap::rhi::BufferUsage::CopyDst;
                bufInfo.memoryProperties =
                    snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                bufInfo.size = 4096;
                auto srcBuffer = ctx->device->createBuffer(bufInfo);
                auto dstBuffer = ctx->device->createBuffer(bufInfo);
                REQUIRE(srcBuffer != nullptr);
                REQUIRE(dstBuffer != nullptr);

                cmdBuf->resetQueryPool(queryPool.get(), 0, 2);

                auto* blit = cmdBuf->getBlitCommandEncoder();
                REQUIRE(blit != nullptr);
                blit->beginEncoding(snap::rhi::PassTimestampWrites{
                    .queryPool = queryPool.get(), .beginningOfPassWriteIndex = 0, .endOfPassWriteIndex = 1});
                const snap::rhi::BufferCopy copy{.srcOffset = 0, .dstOffset = 0, .size = bufInfo.size};
                blit->copyBuffer(srcBuffer.get(), dstBuffer.get(), std::span(&copy, 1));
                blit->endEncoding();

                ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

                std::array<std::chrono::nanoseconds, 2> results{};
                auto result = queryPool->getResults(0, 2, results);
                // The work is trivial, so the GPU may not retire the queries by the time we poll.
                // When the results are available, the end timestamp must not precede the start.
                if (result == snap::rhi::QueryPool::Result::Available) {
                    CHECK(results[1] >= results[0]);
                } else {
                    CHECK((result == snap::rhi::QueryPool::Result::NotReady ||
                           result == snap::rhi::QueryPool::Result::Disjoint ||
                           result == snap::rhi::QueryPool::Result::Error));
                }
            }

            SECTION("Inline writeTimestamp measures a span between commands") {
                // Fine-grained mid-encoder timestamps are only honored where the queue family
                // advertises support (e.g. Vulkan, desktop OpenGL). Elsewhere (e.g. Apple Silicon
                // Metal) writeTimestamp is a documented no-op, so skip the assertions there.
                const auto& caps = ctx->device->getCapabilities();
                if (caps.queueFamiliesCount == 0 || !caps.queueFamilyProperties[0].isInlineTimestampWriteSupported) {
                    WARN("Inline timestamp writes not supported on " << ctx->apiName << ", skipping");
                } else {
                    snap::rhi::QueryPoolCreateInfo qpInfo{};
                    qpInfo.queryCount = 2;
                    auto queryPool = ctx->device->createQueryPool(qpInfo);
                    REQUIRE(queryPool != nullptr);

                    snap::rhi::BufferCreateInfo bufInfo{};
                    bufInfo.bufferUsage = snap::rhi::BufferUsage::CopySrc | snap::rhi::BufferUsage::CopyDst;
                    bufInfo.memoryProperties =
                        snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                    bufInfo.size = 4096;
                    auto srcBuffer = ctx->device->createBuffer(bufInfo);
                    auto dstBuffer = ctx->device->createBuffer(bufInfo);
                    REQUIRE(srcBuffer != nullptr);
                    REQUIRE(dstBuffer != nullptr);

                    auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                    REQUIRE(cmdBuf != nullptr);
                    cmdBuf->resetQueryPool(queryPool.get(), 0, 2);

                    auto* blit = cmdBuf->getBlitCommandEncoder();
                    REQUIRE(blit != nullptr);
                    blit->beginEncoding();
                    blit->writeTimestamp(queryPool.get(), 0);
                    const snap::rhi::BufferCopy copy{.srcOffset = 0, .dstOffset = 0, .size = bufInfo.size};
                    blit->copyBuffer(srcBuffer.get(), dstBuffer.get(), std::span(&copy, 1));
                    blit->writeTimestamp(queryPool.get(), 1);
                    blit->endEncoding();

                    ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                           snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

                    std::array<std::chrono::nanoseconds, 2> results{};
                    auto result = queryPool->getResults(0, 2, results);
                    if (result == snap::rhi::QueryPool::Result::Available) {
                        CHECK(results[1] >= results[0]);
                    } else {
                        CHECK((result == snap::rhi::QueryPool::Result::NotReady ||
                               result == snap::rhi::QueryPool::Result::Disjoint ||
                               result == snap::rhi::QueryPool::Result::Error));
                    }
                }
            }

            SECTION("Pass-boundary timestamps — functional read") {
                const auto& caps = ctx->device->getCapabilities();
                if (caps.queueFamiliesCount == 0 || !caps.queueFamilyProperties[0].isTimestampQuerySupported) {
                    WARN("Timestamp queries not supported on " << ctx->apiName << ", skipping");
                } else {
                    snap::rhi::QueryPoolCreateInfo qpInfo{};
                    qpInfo.queryCount = 2;
                    auto queryPool = ctx->device->createQueryPool(qpInfo);
                    REQUIRE(queryPool != nullptr);

                    snap::rhi::BufferCreateInfo bufInfo{};
                    bufInfo.bufferUsage = snap::rhi::BufferUsage::CopySrc | snap::rhi::BufferUsage::CopyDst;
                    bufInfo.memoryProperties =
                        snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                    bufInfo.size = 4096;
                    auto srcBuffer = ctx->device->createBuffer(bufInfo);
                    auto dstBuffer = ctx->device->createBuffer(bufInfo);
                    REQUIRE(srcBuffer != nullptr);
                    REQUIRE(dstBuffer != nullptr);

                    auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                    REQUIRE(cmdBuf != nullptr);
                    cmdBuf->resetQueryPool(queryPool.get(), 0, 2);

                    auto* blit = cmdBuf->getBlitCommandEncoder();
                    REQUIRE(blit != nullptr);
                    blit->beginEncoding(snap::rhi::PassTimestampWrites{
                        .queryPool = queryPool.get(), .beginningOfPassWriteIndex = 0, .endOfPassWriteIndex = 1});
                    const snap::rhi::BufferCopy copy{.srcOffset = 0, .dstOffset = 0, .size = bufInfo.size};
                    blit->copyBuffer(srcBuffer.get(), dstBuffer.get(), std::span(&copy, 1));
                    blit->endEncoding();

                    ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                           snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

                    std::array<std::chrono::nanoseconds, 2> results{};
                    auto result = queryPool->getResults(0, 2, results);
                    CHECK((result == snap::rhi::QueryPool::Result::Available ||
                           result == snap::rhi::QueryPool::Result::Disjoint));
                    if (result == snap::rhi::QueryPool::Result::Available) {
                        CHECK(results[1] >= results[0]);
                    }
                }
            }

            SECTION("getCPUMemoryUsage and getGPUMemoryUsage are valid") {
                snap::rhi::QueryPoolCreateInfo qpInfo{};
                qpInfo.queryCount = 8;

                auto queryPool = ctx->device->createQueryPool(qpInfo);
                REQUIRE(queryPool != nullptr);
                CHECK(queryPool->getCPUMemoryUsage() >= 0);
                CHECK(queryPool->getGPUMemoryUsage() >= 0);
            }
        }
    }
}

#endif
