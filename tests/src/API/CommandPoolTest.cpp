//
//  CommandPoolTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::CommandPool.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/CommandPool.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include <catch2/catch.hpp>

#include <cstring>

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

namespace {
constexpr bool kCommandBufferValidationCompiled = snap::rhi::backend::common::ValidationLayer::isValidationCompiled(
    snap::rhi::ReportLevel::Error, snap::rhi::ValidationTag::CommandBufferOp);

std::shared_ptr<snap::rhi::Buffer> createHostVisibleBuffer(snap::rhi::Device& device,
                                                           snap::rhi::BufferUsage usage,
                                                           uint32_t size) {
    snap::rhi::BufferCreateInfo info{};
    info.bufferUsage = usage;
    info.memoryProperties = snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
    info.size = size;
    return device.createBuffer(info);
}
} // namespace

TEST_CASE("CommandPool — Creation and validation", "[api][command-pool]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            SECTION("Create command pool") {
                auto pool = ctx->device->createCommandPool({
                    .commandQueue = ctx->commandQueue,
                    .maxCommandBuffers = 2,
                });
                REQUIRE(pool != nullptr);
                CHECK(pool->getCreateInfo().commandQueue == ctx->commandQueue);
                CHECK(pool->getCreateInfo().maxCommandBuffers == 2);
            }

            // Depending on the validation configuration, rejection surfaces either as a thrown error report or as a
            // nullptr result (validation compiled out).
            SECTION("Null commandQueue is rejected") {
                std::shared_ptr<snap::rhi::CommandPool> pool;
                try {
                    pool = ctx->device->createCommandPool({
                        .commandQueue = nullptr,
                        .maxCommandBuffers = 2,
                    });
                } catch (const std::exception&) {
                }
                CHECK(pool == nullptr);
            }

            SECTION("Zero maxCommandBuffers is rejected") {
                std::shared_ptr<snap::rhi::CommandPool> pool;
                try {
                    pool = ctx->device->createCommandPool({
                        .commandQueue = ctx->commandQueue,
                        .maxCommandBuffers = 0,
                    });
                } catch (const std::exception&) {
                }
                CHECK(pool == nullptr);
            }

            SECTION("Queue from another device is rejected") {
                auto otherCtx = test_harness::createTestContext(api);
                REQUIRE(otherCtx);

                std::shared_ptr<snap::rhi::CommandPool> pool;
                try {
                    pool = ctx->device->createCommandPool({
                        .commandQueue = otherCtx->commandQueue,
                        .maxCommandBuffers = 1,
                    });
                } catch (const std::exception&) {
                }
                CHECK(pool == nullptr);
            }

            SECTION("Unknown creation flags are rejected") {
                std::shared_ptr<snap::rhi::CommandPool> pool;
                try {
                    pool = ctx->device->createCommandPool({
                        .commandQueue = ctx->commandQueue,
                        .maxCommandBuffers = 1,
                        .commandPoolCreateFlags = static_cast<snap::rhi::CommandPoolCreateFlags>(1u << 31u),
                    });
                } catch (const std::exception&) {
                }
                CHECK(pool == nullptr);
            }
        }
    }
}

TEST_CASE("CommandPool — Allocation, exhaustion and recycling", "[api][command-pool]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto pool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 2,
            });
            REQUIRE(pool != nullptr);

            SECTION("Allocate from pool") {
                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(cmdBuf != nullptr);
                CHECK(cmdBuf->getRenderCommandEncoder() != nullptr);
                CHECK(cmdBuf->getBlitCommandEncoder() != nullptr);
                CHECK(cmdBuf->getComputeCommandEncoder() != nullptr);
                CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Initial);
            }

            SECTION("Allocated command buffer reports the pool's queue") {
                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(cmdBuf != nullptr);
                CHECK(cmdBuf->getCommandQueue() == ctx->commandQueue);
            }

            // Depending on the validation configuration, rejection surfaces either as a thrown error report or as a
            // nullptr result (validation compiled out).
            SECTION("Null commandPool is rejected") {
                std::shared_ptr<snap::rhi::CommandBuffer> cmdBuf;
                try {
                    cmdBuf = ctx->device->createCommandBuffer({.commandPool = nullptr});
                } catch (const std::exception&) {
                }
                CHECK(cmdBuf == nullptr);
            }

            SECTION("Pool from another device is rejected") {
                auto otherCtx = test_harness::createTestContext(api);
                REQUIRE(otherCtx);

                std::shared_ptr<snap::rhi::CommandBuffer> cmdBuf;
                try {
                    cmdBuf = ctx->device->createCommandBuffer({.commandPool = otherCtx->commandPool.get()});
                } catch (const std::exception&) {
                }
                CHECK(cmdBuf == nullptr);
            }

            SECTION("Exhausted pool returns nullptr; releasing recycles") {
                auto first = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                auto second = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(first != nullptr);
                REQUIRE(second != nullptr);

                auto third = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                CHECK(third == nullptr);

                first.reset();
                auto recycled = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                CHECK(recycled != nullptr);
            }

            SECTION("Pooled recording storage is accounted once") {
                const uint64_t poolMemory = pool->getCPUMemoryUsage();
                const uint64_t deviceMemoryBeforeAllocation = ctx->device->getCPUMemoryUsage();

                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(cmdBuf != nullptr);

                CHECK(pool->getCPUMemoryUsage() == poolMemory);
                CHECK(ctx->device->getCPUMemoryUsage() == deviceMemoryBeforeAllocation);
            }

#if SNAP_RHI_ENABLE_DEBUG_LABELS
            SECTION("Recycled command buffers do not inherit debug labels") {
                auto singleBufferPool = ctx->device->createCommandPool({
                    .commandQueue = ctx->commandQueue,
                    .maxCommandBuffers = 1,
                });
                REQUIRE(singleBufferPool != nullptr);

                auto first = ctx->device->createCommandBuffer({.commandPool = singleBufferPool.get()});
                REQUIRE(first != nullptr);
                first->setDebugLabel("first allocation");
                CHECK(first->getDebugLabel() == "first allocation");
                first.reset();

                auto recycled = ctx->device->createCommandBuffer({.commandPool = singleBufferPool.get()});
                REQUIRE(recycled != nullptr);
                CHECK(recycled->getDebugLabel().empty());
            }
#endif

            SECTION("Pool can be released after its command buffers") {
                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(cmdBuf != nullptr);
                cmdBuf.reset();
                pool.reset();
            }
        }
    }
}

TEST_CASE("CommandPool — Submit work and reuse without memory growth", "[api][command-pool]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            constexpr uint32_t kBufferSize = 64;
            constexpr uint32_t kIterations = 3;

            auto pool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 1,
                .commandMemorySize = 16 * 1024,
            });
            REQUIRE(pool != nullptr);

            const uint64_t initialPoolMemory = pool->getCPUMemoryUsage();

            auto srcBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopySrc, kBufferSize);
            auto dstBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopyDst, kBufferSize);
            REQUIRE(srcBuf != nullptr);
            REQUIRE(dstBuf != nullptr);

            for (uint32_t iteration = 0; iteration < kIterations; ++iteration) {
                {
                    auto* mapped = reinterpret_cast<uint8_t*>(
                        srcBuf->map(snap::rhi::MemoryAccess::Write, 0, snap::rhi::WholeSize));
                    REQUIRE(mapped != nullptr);
                    for (uint32_t i = 0; i < kBufferSize; ++i) {
                        mapped[i] = static_cast<uint8_t>(iteration * 100 + i);
                    }
                    srcBuf->unmap();
                }

                {
                    auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                    REQUIRE(cmdBuf != nullptr);

                    auto* blit = cmdBuf->getBlitCommandEncoder();
                    blit->beginEncoding();
                    snap::rhi::BufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = kBufferSize};
                    blit->copyBuffer(srcBuf.get(), dstBuf.get(), {&region, 1});
                    blit->endEncoding();

                    ctx->commandQueue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::DoNotWait);
                    ctx->commandQueue->waitIdle();
                }

                {
                    auto* mapped = reinterpret_cast<const uint8_t*>(
                        dstBuf->map(snap::rhi::MemoryAccess::Read, 0, snap::rhi::WholeSize));
                    REQUIRE(mapped != nullptr);
                    for (uint32_t i = 0; i < kBufferSize; ++i) {
                        if (mapped[i] != static_cast<uint8_t>(iteration * 100 + i)) {
                            FAIL("Copy result mismatch at index " << i << " on iteration " << iteration);
                            break;
                        }
                    }
                    dstBuf->unmap();
                }
            }

            // Reuse must not grow the pool's CPU recording storage.
            CHECK(pool->getCPUMemoryUsage() == initialPoolMemory);
        }
    }
}

namespace {
void fillBuffer(snap::rhi::Buffer& buffer, uint8_t base, uint32_t size) {
    auto* mapped = reinterpret_cast<uint8_t*>(buffer.map(snap::rhi::MemoryAccess::Write, 0, snap::rhi::WholeSize));
    REQUIRE(mapped != nullptr);
    for (uint32_t i = 0; i < size; ++i) {
        mapped[i] = static_cast<uint8_t>(base + i);
    }
    buffer.unmap();
}

void checkBuffer(snap::rhi::Buffer& buffer, uint8_t base, uint32_t size, const char* what) {
    auto* mapped = reinterpret_cast<const uint8_t*>(buffer.map(snap::rhi::MemoryAccess::Read, 0, snap::rhi::WholeSize));
    REQUIRE(mapped != nullptr);
    for (uint32_t i = 0; i < size; ++i) {
        if (mapped[i] != static_cast<uint8_t>(base + i)) {
            buffer.unmap();
            FAIL(what << ": mismatch at index " << i);
            return;
        }
    }
    buffer.unmap();
}

void recordCopy(snap::rhi::CommandBuffer& cmdBuf, snap::rhi::Buffer& src, snap::rhi::Buffer& dst, uint32_t size) {
    auto* blit = cmdBuf.getBlitCommandEncoder();
    blit->beginEncoding();
    snap::rhi::BufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = size};
    blit->copyBuffer(&src, &dst, {&region, 1});
    blit->endEncoding();
}
} // namespace

TEST_CASE("CommandPool - Unretained submissions do not extend command-buffer lifetime",
          "[api][command-pool][resource-lifetime]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            constexpr uint32_t kBufferSize = 64;

            auto pool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 1,
                .commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::UnretainedResources,
            });
            REQUIRE(pool != nullptr);

            auto srcBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopySrc, kBufferSize);
            auto dstBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopyDst, kBufferSize);
            REQUIRE(srcBuf != nullptr);
            REQUIRE(dstBuf != nullptr);

            auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
            REQUIRE(cmdBuf != nullptr);
            recordCopy(*cmdBuf, *srcBuf, *dstBuf, kBufferSize);

            ctx->commandQueue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::DoNotWait);
            CHECK(cmdBuf.use_count() == 1);

            ctx->commandQueue->waitIdle();
            cmdBuf.reset();

            auto recycled = ctx->device->createCommandBuffer({.commandPool = pool.get()});
            REQUIRE(recycled != nullptr);
            recordCopy(*recycled, *srcBuf, *dstBuf, kBufferSize);
            ctx->commandQueue->submitCommandBuffer(recycled.get(),
                                                   snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
        }
    }
}

TEST_CASE("CommandPool - Mixed submissions retain only retained command buffers",
          "[api][command-pool][resource-lifetime]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto retainedPool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 1,
            });
            auto unretainedPool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 1,
                .commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::UnretainedResources,
            });
            REQUIRE(retainedPool != nullptr);
            REQUIRE(unretainedPool != nullptr);

            auto retained = ctx->device->createCommandBuffer({.commandPool = retainedPool.get()});
            auto unretained = ctx->device->createCommandBuffer({.commandPool = unretainedPool.get()});
            REQUIRE(retained != nullptr);
            REQUIRE(unretained != nullptr);

            snap::rhi::CommandBuffer* buffers[] = {unretained.get(), retained.get()};
            ctx->commandQueue->submitCommands(
                {}, {}, buffers, {}, snap::rhi::CommandBufferWaitType::DoNotWait, nullptr);

            CHECK(unretained.use_count() == 1);
            CHECK(retained.use_count() > 1);

            ctx->commandQueue->waitIdle();
            CHECK(retained.use_count() == 1);
        }
    }
}

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
TEST_CASE("CommandPool - Slow validation observes unretained resources weakly",
          "[api][command-pool][resource-lifetime]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            constexpr uint32_t kBufferSize = 64;

            auto pool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 1,
                .commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::UnretainedResources,
            });
            REQUIRE(pool != nullptr);

            auto srcBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopySrc, kBufferSize);
            auto dstBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopyDst, kBufferSize);
            REQUIRE(srcBuf != nullptr);
            REQUIRE(dstBuf != nullptr);

            auto* srcPtr = srcBuf.get();
            auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
            REQUIRE(cmdBuf != nullptr);
            recordCopy(*cmdBuf, *srcBuf, *dstBuf, kBufferSize);

            auto* commonCmdBuf = dynamic_cast<snap::rhi::backend::common::CommandBuffer*>(cmdBuf.get());
            REQUIRE(commonCmdBuf != nullptr);
            auto snapshot = commonCmdBuf->captureResourceLifetimeSnapshot();

            auto observedSrc = snapshot.end();
            for (auto it = snapshot.begin(); it != snapshot.end(); ++it) {
                if (it->resource == srcPtr) {
                    observedSrc = it;
                    break;
                }
            }
            REQUIRE(observedSrc != snapshot.end());
            CHECK_FALSE(observedSrc->weakRef.expired());

            srcBuf.reset();
            CHECK(observedSrc->weakRef.expired());
        }
    }
}
#endif

TEST_CASE("CommandPool — Explicit reset of command buffers and pools", "[api][command-pool]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            constexpr uint32_t kBufferSize = 64;

            auto pool = ctx->device->createCommandPool({
                .commandQueue = ctx->commandQueue,
                .maxCommandBuffers = 2,
                .commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::AllowCommandBufferReset,
            });
            REQUIRE(pool != nullptr);

            auto srcBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopySrc, kBufferSize);
            auto dstBuf = createHostVisibleBuffer(*ctx->device, snap::rhi::BufferUsage::CopyDst, kBufferSize);
            REQUIRE(srcBuf != nullptr);
            REQUIRE(dstBuf != nullptr);

            SECTION("CommandBuffer::reset discards recorded commands and allows re-recording") {
                fillBuffer(*srcBuf, 10, kBufferSize);
                fillBuffer(*dstBuf, 200, kBufferSize);

                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(cmdBuf != nullptr);

                recordCopy(*cmdBuf, *srcBuf, *dstBuf, kBufferSize);
                CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Recording);

                cmdBuf->reset();
                CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Initial);

                // Submitting the reset (empty) command buffer must not apply the discarded copy.
                ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
                checkBuffer(*dstBuf, 200, kBufferSize, "dst after discarded recording");

                cmdBuf->reset();
                recordCopy(*cmdBuf, *srcBuf, *dstBuf, kBufferSize);
                ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
                checkBuffer(*dstBuf, 10, kBufferSize, "dst after re-recorded copy");
            }

            SECTION("CommandPool::reset resets every allocated command buffer") {
                fillBuffer(*srcBuf, 30, kBufferSize);
                fillBuffer(*dstBuf, 200, kBufferSize);

                auto first = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                auto second = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                REQUIRE(first != nullptr);
                REQUIRE(second != nullptr);

                recordCopy(*first, *srcBuf, *dstBuf, kBufferSize);
                recordCopy(*second, *srcBuf, *dstBuf, kBufferSize);

                pool->reset();
                CHECK(first->getStatus() == snap::rhi::CommandBufferStatus::Initial);
                CHECK(second->getStatus() == snap::rhi::CommandBufferStatus::Initial);

                recordCopy(*first, *srcBuf, *dstBuf, kBufferSize);
                ctx->commandQueue->submitCommandBuffer(first.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
                ctx->commandQueue->submitCommandBuffer(second.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
                checkBuffer(*dstBuf, 30, kBufferSize, "dst after pool reset and re-record");
            }

            SECTION("Individual reset requires AllowCommandBufferReset") {
                auto defaultPool = ctx->device->createCommandPool({
                    .commandQueue = ctx->commandQueue,
                    .maxCommandBuffers = 1,
                });
                REQUIRE(defaultPool != nullptr);
                auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = defaultPool.get()});
                REQUIRE(cmdBuf != nullptr);
                recordCopy(*cmdBuf, *srcBuf, *dstBuf, kBufferSize);

                try {
                    cmdBuf->reset();
                } catch (const std::exception&) {
                }
                CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Recording);

                // Pool-wide reset is not subject to the flag.
                defaultPool->reset();
                CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Initial);
            }

            SECTION("Transient pool releases oversized recording storage on recycle") {
                auto transientPool = ctx->device->createCommandPool({
                    .commandQueue = ctx->commandQueue,
                    .maxCommandBuffers = 1,
                    .commandMemorySize = 4 * 1024,
                    .commandPoolCreateFlags = snap::rhi::CommandPoolCreateFlags::Transient,
                });
                REQUIRE(transientPool != nullptr);
                const uint64_t baseline = transientPool->getCPUMemoryUsage();

                {
                    auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = transientPool.get()});
                    REQUIRE(cmdBuf != nullptr);
                    auto* blit = cmdBuf->getBlitCommandEncoder();
                    blit->beginEncoding();
                    snap::rhi::BufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = kBufferSize};
                    for (uint32_t i = 0; i < 512; ++i) {
                        blit->copyBuffer(srcBuf.get(), dstBuf.get(), {&region, 1});
                    }
                    blit->endEncoding();
                    ctx->commandQueue->submitCommandBuffer(cmdBuf.get(),
                                                           snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
                }

                // Storage grown beyond the reservation is released with the buffer.
                CHECK(transientPool->getCPUMemoryUsage() == baseline);
            }

            if constexpr (kCommandBufferValidationCompiled) {
                SECTION("Reset with an open encoder is rejected") {
                    auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                    REQUIRE(cmdBuf != nullptr);

                    auto* blit = cmdBuf->getBlitCommandEncoder();
                    blit->beginEncoding();
                    try {
                        cmdBuf->reset();
                    } catch (const std::exception&) {
                    }
                    CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Recording);
                    blit->endEncoding();

                    cmdBuf->reset();
                    CHECK(cmdBuf->getStatus() == snap::rhi::CommandBufferStatus::Initial);
                }

                SECTION("Pool reset with an open encoder does not partially reset") {
                    auto first = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                    auto second = ctx->device->createCommandBuffer({.commandPool = pool.get()});
                    REQUIRE(first != nullptr);
                    REQUIRE(second != nullptr);

                    auto* blit = first->getBlitCommandEncoder();
                    blit->beginEncoding();
                    recordCopy(*second, *srcBuf, *dstBuf, kBufferSize);
                    try {
                        pool->reset();
                    } catch (const std::exception&) {
                    }
                    CHECK(first->getStatus() == snap::rhi::CommandBufferStatus::Recording);
                    CHECK(second->getStatus() == snap::rhi::CommandBufferStatus::Recording);

                    blit->endEncoding();
                    pool->reset();
                }
            }
        }
    }
}

#endif
