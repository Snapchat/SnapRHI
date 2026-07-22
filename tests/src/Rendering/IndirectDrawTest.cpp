//
//  IndirectDrawTest.cpp
//  unitest-catch2
//
//  Tests for RenderCommandEncoder::drawIndirect / drawIndexedIndirect across every
//  backend that reports Capabilities::isIndirectDrawSupported. An indirect draw fetches
//  its {count, instanceCount, first, baseInstance} arguments from a GPU buffer instead
//  of from immediate call parameters; the rendered output must match the equivalent
//  direct draw with the same counts.
//
//  Two argument sources are exercised:
//    1. Host-filled args  — CPU writes the command struct into an IndirectBuffer.
//    2. Compute-written args — a compute shader writes the command struct into an
//       SSBO that is also flagged IndirectBuffer; a ComputeShaderWrite →
//       IndirectCommandRead barrier sequences the dispatch before the draw. This is
//       the GPU-driven path the feature exists for.
//
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "TestHarness/ReadbackHelper.h"
#include "TestHarness/RenderResourceHelper.h"
#include "TestHarness/ShaderHelper.h"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/ComputePipeline.hpp"
#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/RenderCommandEncoder.hpp"
#include "snap/rhi/RenderPass.hpp"
#include <array>
#include <catch2/catch.hpp>
#include <cstdint>
#include <cstring>
#include <vector>

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

namespace {

// Records the common per-draw state (pipeline, vertex buffer, UBO descriptor set) into a
// fresh command buffer, invokes `recordDraw` to issue the actual draw, submits, and returns
// the rendered 64×64 framebuffer. The render pass clears to opaque black on load, so the
// same render target may be reused across calls.
template<typename RecordDrawFn>
std::vector<test_harness::Pixel> renderToTarget(const test_harness::DeviceTestContext& ctx,
                                                test_harness::RenderTestResources& res,
                                                RecordDrawFn&& recordDraw) {
    auto cmdBuf = ctx.device->createCommandBuffer({.commandPool = ctx.commandPool.get()});
    auto* enc = cmdBuf->getRenderCommandEncoder();

    snap::rhi::RenderPassBeginInfo rpBegin{};
    rpBegin.renderPass = res.renderPass.get();
    rpBegin.framebuffer = res.framebuffer.get();
    snap::rhi::ClearValue cv{};
    cv.color.float32 = {0.0f, 0.0f, 0.0f, 1.0f};
    rpBegin.clearValues.push_back(cv);

    enc->beginEncoding(rpBegin);
    enc->setViewport({0, 0, 64, 64, 0.0f, 1.0f});
    enc->bindRenderPipeline(res.pipeline.get());
    enc->bindVertexBuffer(0, res.pipelineLayout.get(), res.vertexBuffer.get(), 0);
    enc->bindDescriptorSet(0, res.pipelineLayout.get(), res.descriptorSet.get(), {});
    recordDraw(enc);
    enc->endEncoding();

    ctx.commandQueue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
    return test_harness::readbackTexture(ctx.device.get(), ctx.commandPool.get(), res.renderTarget.get(), 64, 64);
}

// Two framebuffers match when nearly every pixel is within tolerance. A direct draw and an
// indirect draw issued with identical counts/state should be pixel-identical; the small
// slack absorbs at most a stray edge pixel.
bool framebuffersMatch(const std::vector<test_harness::Pixel>& a, const std::vector<test_harness::Pixel>& b) {
    if (a.empty() || a.size() != b.size())
        return false;
    size_t matching = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (test_harness::pixelApproxEqual(a[i], b[i], 4))
            ++matching;
    }
    return static_cast<float>(matching) / static_cast<float>(a.size()) >= 0.99f;
}

// Creates a host-visible buffer pre-filled with `bytes`, flagged for the given usage.
std::shared_ptr<snap::rhi::Buffer> makeFilledBuffer(snap::rhi::Device* device,
                                                    snap::rhi::BufferUsage usage,
                                                    const void* bytes,
                                                    size_t size) {
    snap::rhi::BufferCreateInfo info{};
    info.bufferUsage = usage;
    info.memoryProperties = snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
    info.size = size;
    auto buffer = device->createBuffer(info);
    if (buffer) {
        auto* mapped = buffer->map(snap::rhi::MemoryAccess::Write, 0, size);
        std::memcpy(mapped, bytes, size);
        buffer->unmap();
    }
    return buffer;
}

// True if any pixel in the column band [xBegin, xEnd) of the 64-wide readback is non-black. Lets a test assert
// that two spatially-separated records each rendered to their own half — x is not flipped by NDC convention
// (unlike y), so left/right column checks are backend-robust.
bool hasNonBlackInColumns(const std::vector<test_harness::Pixel>& pixels, uint32_t xBegin, uint32_t xEnd) {
    const test_harness::Pixel opaqueBlack{0, 0, 0, 255};
    for (uint32_t y = 0; y < 64; ++y) {
        for (uint32_t x = xBegin; x < xEnd; ++x) {
            if (!test_harness::pixelApproxEqual(pixels[y * 64 + x], opaqueBlack, 2)) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Host-filled indirect arguments. Runs on every backend that reports the
// capability (including desktop GL, which lacks compute) since the args come
// from the CPU rather than from a dispatch.
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Indirect draw (host-filled args)", "[api][rendering][indirect]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        if (!ctx->device->getCapabilities().isIndirectDrawSupported) {
            WARN("Indirect draw not supported on " << ctx->apiName << ", skipping");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping indirect draw test for " << ctx->apiName);
                break;
            }

            // ── drawIndirect vs draw(3, 0, 1) ──────────────────────────────
            {
                auto reference =
                    renderToTarget(*ctx, *res, [](snap::rhi::RenderCommandEncoder* enc) { enc->draw(3, 0, 1, 0); });

                // {count=3, instanceCount=1, first=0, baseInstance=0} — byte-identical across
                // VkDrawIndirectCommand / MTLDrawPrimitivesIndirectArguments / GL's
                // DrawArraysIndirectCommand.
                const std::array<uint32_t, 4> args{3u, 1u, 0u, 0u};
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto indirect = renderToTarget(
                    *ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) { enc->drawIndirect(argsBuffer.get(), 0); });

                CHECK(test_harness::hasNonBlackPixel(reference));
                CHECK(test_harness::hasNonBlackPixel(indirect));
                CHECK(test_harness::pixelApproxEqual(
                    test_harness::averageColor(indirect), test_harness::averageColor(reference), 4));
                CHECK(framebuffersMatch(indirect, reference));
            }

            // ── drawIndexedIndirect vs drawIndexed(3, 0, 1) ────────────────
            {
                const uint16_t indices[] = {0, 1, 2};
                auto indexBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndexBuffer, indices, sizeof(indices));
                REQUIRE(indexBuffer != nullptr);

                auto reference = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->drawIndexed(3, 0, 1, 0);
                });

                // {indexCount=3, instanceCount=1, firstIndex=0, baseVertex=0, baseInstance=0}.
                // baseVertex is signed in the native structs; 0 has identical bytes either way.
                const std::array<uint32_t, 5> args{3u, 1u, 0u, 0u, 0u};
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto indirect = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->drawIndexedIndirect(argsBuffer.get(), 0);
                });

                CHECK(test_harness::hasNonBlackPixel(reference));
                CHECK(test_harness::hasNonBlackPixel(indirect));
                CHECK(framebuffersMatch(indirect, reference));
            }

            ctx->commandQueue->waitIdle();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Multi-draw indirect (host-filled args). Issues drawCount draws from a single
// argument buffer in one call — supported on Vulkan + OpenGL (reported
// unsupported elsewhere). Two identical opaque records draw the same triangle
// twice, so the result must match the single direct draw pixel-for-pixel.
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Multi-draw indirect (host-filled args)", "[api][rendering][indirect][multidraw]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        if (!ctx->device->getCapabilities().isMultiDrawIndirectSupported) {
            WARN("Multi-draw indirect not supported on " << ctx->apiName << ", skipping");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping multi-draw indirect test for " << ctx->apiName);
                break;
            }

            // ── multiDrawIndirect(drawCount=2) vs draw(3, 0, 1) ────────────
            {
                auto reference =
                    renderToTarget(*ctx, *res, [](snap::rhi::RenderCommandEncoder* enc) { enc->draw(3, 0, 1, 0); });

                // Two tightly-packed {vertexCount=3, instanceCount=1, firstVertex=0, firstInstance=0} records;
                // both draw the same opaque triangle, so two draws == one draw on the framebuffer.
                const std::array<uint32_t, 8> args{3u, 1u, 0u, 0u, 3u, 1u, 0u, 0u};
                constexpr uint32_t kStride = 4u * sizeof(uint32_t);
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto multi = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->multiDrawIndirect(argsBuffer.get(), 0, 2, kStride);
                });

                CHECK(test_harness::hasNonBlackPixel(reference));
                CHECK(test_harness::hasNonBlackPixel(multi));
                CHECK(framebuffersMatch(multi, reference));
            }

            // ── multiDrawIndexedIndirect(drawCount=2) vs drawIndexed(3, 0, 1) ──
            {
                const uint16_t indices[] = {0, 1, 2};
                auto indexBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndexBuffer, indices, sizeof(indices));
                REQUIRE(indexBuffer != nullptr);

                auto reference = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->drawIndexed(3, 0, 1, 0);
                });

                // Two {indexCount=3, instanceCount=1, firstIndex=0, vertexOffset=0, firstInstance=0} records.
                const std::array<uint32_t, 10> args{3u, 1u, 0u, 0u, 0u, 3u, 1u, 0u, 0u, 0u};
                constexpr uint32_t kStride = 5u * sizeof(uint32_t);
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto multi = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->multiDrawIndexedIndirect(argsBuffer.get(), 0, 2, kStride);
                });

                CHECK(test_harness::hasNonBlackPixel(reference));
                CHECK(test_harness::hasNonBlackPixel(multi));
                CHECK(framebuffersMatch(multi, reference));
            }

            ctx->commandQueue->waitIdle();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Multi-draw indirect with DISTINCT records. Two triangles in opposite halves of
// the target, one per record (selected by firstVertex / firstIndex). A backend
// that ignored `stride` (re-reading record 0) or `drawCount` (issuing one draw)
// leaves one half black — so this, unlike identical records, actually proves both
// records are consumed at offset + i*stride. Also covers drawCount == 0 (no-op).
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Multi-draw indirect (distinct records)", "[api][rendering][indirect][multidraw]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        if (!ctx->device->getCapabilities().isMultiDrawIndirectSupported) {
            WARN("Multi-draw indirect not supported on " << ctx->apiName << ", skipping");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping distinct-record multi-draw test for " << ctx->apiName);
                break;
            }

            // Six vertices = two opaque triangles (pos.xy + color.rgba, 24-byte stride matching the harness
            // pipeline): verts 0..2 fill the LEFT half, verts 3..5 the RIGHT half.
            const float verts[] = {
                // left triangle (red), x in [-0.8, -0.2]
                -0.8f,
                -0.8f,
                1.0f,
                0.0f,
                0.0f,
                1.0f, //
                -0.2f,
                -0.8f,
                1.0f,
                0.0f,
                0.0f,
                1.0f, //
                -0.5f,
                0.8f,
                1.0f,
                0.0f,
                0.0f,
                1.0f, //
                // right triangle (blue), x in [0.2, 0.8]
                0.2f,
                -0.8f,
                0.0f,
                0.0f,
                1.0f,
                1.0f, //
                0.8f,
                -0.8f,
                0.0f,
                0.0f,
                1.0f,
                1.0f, //
                0.5f,
                0.8f,
                0.0f,
                0.0f,
                1.0f,
                1.0f, //
            };
            auto vertexBuffer =
                makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::VertexBuffer, verts, sizeof(verts));
            REQUIRE(vertexBuffer != nullptr);

            // Left columns [4,28), right columns [36,60): clear of the centre gap, and scanned over all rows so
            // the y-flip that differs across backends doesn't matter.
            constexpr uint32_t kLeftBegin = 4, kLeftEnd = 28, kRightBegin = 36, kRightEnd = 60;

            // ── multiDrawIndirect: record 0 → verts 0..2 (left), record 1 → verts 3..5 (right) ──
            {
                // {vertexCount, instanceCount, firstVertex, firstInstance} × 2, tightly packed.
                const std::array<uint32_t, 8> args{3u, 1u, 0u, 0u, 3u, 1u, 3u, 0u};
                constexpr uint32_t kStride = 4u * sizeof(uint32_t);
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->multiDrawIndirect(argsBuffer.get(), 0, 2, kStride);
                });

                INFO("multiDrawIndirect must render both records (left AND right halves)");
                CHECK(hasNonBlackInColumns(image, kLeftBegin, kLeftEnd));   // record 0, firstVertex 0
                CHECK(hasNonBlackInColumns(image, kRightBegin, kRightEnd)); // record 1, firstVertex 3 (offset + stride)
            }

            // ── multiDrawIndexedIndirect: record 0 → indices 0..2 (left), record 1 → indices 3..5 (right) ──
            {
                const uint16_t indices[] = {0, 1, 2, 3, 4, 5};
                auto indexBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndexBuffer, indices, sizeof(indices));
                REQUIRE(indexBuffer != nullptr);

                // {indexCount, instanceCount, firstIndex, vertexOffset, firstInstance} × 2, tightly packed.
                const std::array<uint32_t, 10> args{3u, 1u, 0u, 0u, 0u, 3u, 1u, 3u, 0u, 0u};
                constexpr uint32_t kStride = 5u * sizeof(uint32_t);
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->multiDrawIndexedIndirect(argsBuffer.get(), 0, 2, kStride);
                });

                INFO("multiDrawIndexedIndirect must render both records (left AND right halves)");
                CHECK(hasNonBlackInColumns(image, kLeftBegin, kLeftEnd));   // record 0, firstIndex 0
                CHECK(hasNonBlackInColumns(image, kRightBegin, kRightEnd)); // record 1, firstIndex 3 (offset + stride)
            }

            // ── drawCount == 0 records nothing (the count is actually consulted) ──
            {
                const std::array<uint32_t, 4> args{3u, 1u, 0u, 0u};
                auto argsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
                REQUIRE(argsBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->multiDrawIndirect(argsBuffer.get(), 0, 0, 4u * sizeof(uint32_t));
                });

                INFO("multiDrawIndirect with drawCount == 0 must draw nothing");
                CHECK_FALSE(test_harness::hasNonBlackPixel(image));
            }

            ctx->commandQueue->waitIdle();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Compute-written indirect arguments — the GPU-driven path. A compute shader
// writes the draw command into a StorageBuffer|IndirectBuffer, a barrier
// sequences ComputeShaderWrite → IndirectCommandRead, then the indirect draw
// consumes it. Gated on both indirect-draw and storage-buffer support, so it
// skips backends like desktop GL 4.1 that lack compute.
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Indirect draw (compute-written args)", "[api][rendering][indirect][compute]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        const auto& caps = ctx->device->getCapabilities();
        if (!caps.isIndirectDrawSupported || !caps.isShaderStorageBufferSupported) {
            WARN("Indirect draw + storage buffers not both supported on " << ctx->apiName << ", skipping");
            continue;
        }

        auto computeShaders = test_harness::createDrawArgsComputeShaders(ctx->device.get());
        if (!computeShaders) {
            WARN("Skipping compute-written indirect draw test for " << ctx->apiName);
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping compute-written indirect draw test for " << ctx->apiName);
                break;
            }

            // Reference: direct draw(3, 0, 1, 0).
            auto reference =
                renderToTarget(*ctx, *res, [](snap::rhi::RenderCommandEncoder* enc) { enc->draw(3, 0, 1, 0); });

            // Args buffer: written as an SSBO by compute, consumed as indirect args by the draw.
            // Host-visible so the test can confirm the compute output afterwards.
            constexpr uint32_t kArgsSize = 4 * sizeof(uint32_t);
            snap::rhi::BufferCreateInfo argsInfo{};
            argsInfo.bufferUsage = snap::rhi::BufferUsage::StorageBuffer | snap::rhi::BufferUsage::IndirectBuffer;
            argsInfo.memoryProperties =
                snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
            argsInfo.size = kArgsSize;
            auto argsBuffer = ctx->device->createBuffer(argsInfo);
            REQUIRE(argsBuffer != nullptr);

            // Compute pipeline that writes {3, 1, 0, 0} into the SSBO at binding 0.
            snap::rhi::DescriptorSetLayoutCreateInfo computeDsLayoutInfo{};
            computeDsLayoutInfo.bindings.push_back({
                .binding = 0,
                .descriptorType = snap::rhi::DescriptorType::StorageBuffer,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
            });
            auto computeDsLayout = ctx->device->createDescriptorSetLayout(computeDsLayoutInfo);

            snap::rhi::DescriptorSetLayout* computeLayouts[] = {computeDsLayout.get()};
            snap::rhi::PipelineLayoutCreateInfo computePlInfo{};
            computePlInfo.setLayouts = computeLayouts;
            auto computePipelineLayout = ctx->device->createPipelineLayout(computePlInfo);

            snap::rhi::ComputePipelineCreateInfo cpInfo{};
            cpInfo.pipelineLayout = computePipelineLayout.get();
            cpInfo.stage = computeShaders->computeShader.get();
            cpInfo.localThreadGroupSize = {1, 1, 1};
            if (computeShaders->glPipelineInfo) {
                cpInfo.glPipelineInfo = computeShaders->glPipelineInfo;
            }
            auto computePipeline = ctx->device->createComputePipeline(cpInfo);
            REQUIRE(computePipeline != nullptr);

            snap::rhi::DescriptorPoolCreateInfo computePoolInfo{};
            computePoolInfo.maxSets = 1;
            computePoolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::StorageBuffer)] = 1;
            auto computePool = ctx->device->createDescriptorPool(computePoolInfo);

            snap::rhi::DescriptorSetCreateInfo computeDsInfo{};
            computeDsInfo.descriptorPool = computePool.get();
            computeDsInfo.descriptorSetLayout = computeDsLayout.get();
            auto computeDs = ctx->device->createDescriptorSet(computeDsInfo);
            computeDs->bindStorageBuffer(0, argsBuffer.get());

            // Single command buffer: dispatch → barrier → indirect draw.
            auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});

            auto* computeEncoder = cmdBuf->getComputeCommandEncoder();
            computeEncoder->beginEncoding();
            computeEncoder->bindComputePipeline(computePipeline.get());
            computeEncoder->bindDescriptorSet(0, computePipelineLayout.get(), computeDs.get(), {});
            computeEncoder->dispatch(1, 1, 1);

            std::array bufBarriers = {
                snap::rhi::BufferMemoryBarrierInfo{
                    .srcAccessMask = snap::rhi::AccessFlags::ShaderWrite,
                    .dstAccessMask = snap::rhi::AccessFlags::IndirectCommandRead,
                    .buffer = argsBuffer.get(),
                    .offset = 0,
                    .size = snap::rhi::WholeSize,
                },
            };
            computeEncoder->pipelineBarrier(snap::rhi::PipelineStageBits::ComputeShaderBit,
                                            snap::rhi::PipelineStageBits::DrawIndirectBit,
                                            snap::rhi::DependencyFlags{},
                                            {},
                                            bufBarriers,
                                            {});
            computeEncoder->endEncoding();

            auto* renderEncoder = cmdBuf->getRenderCommandEncoder();
            snap::rhi::RenderPassBeginInfo rpBegin{};
            rpBegin.renderPass = res->renderPass.get();
            rpBegin.framebuffer = res->framebuffer.get();
            snap::rhi::ClearValue cv{};
            cv.color.float32 = {0.0f, 0.0f, 0.0f, 1.0f};
            rpBegin.clearValues.push_back(cv);

            renderEncoder->beginEncoding(rpBegin);
            renderEncoder->setViewport({0, 0, 64, 64, 0.0f, 1.0f});
            renderEncoder->bindRenderPipeline(res->pipeline.get());
            renderEncoder->bindVertexBuffer(0, res->pipelineLayout.get(), res->vertexBuffer.get(), 0);
            renderEncoder->bindDescriptorSet(0, res->pipelineLayout.get(), res->descriptorSet.get(), {});
            renderEncoder->drawIndirect(argsBuffer.get(), 0);
            renderEncoder->endEncoding();

            ctx->commandQueue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

            auto indirect = test_harness::readbackTexture(
                ctx->device.get(), ctx->commandPool.get(), res->renderTarget.get(), 64, 64);

            // The compute shader must have written the expected draw command.
            {
                auto* mapped =
                    reinterpret_cast<const uint32_t*>(argsBuffer->map(snap::rhi::MemoryAccess::Read, 0, kArgsSize));
                REQUIRE(mapped != nullptr);
                CHECK(mapped[0] == 3u); // count
                CHECK(mapped[1] == 1u); // instanceCount
                CHECK(mapped[2] == 0u); // first
                CHECK(mapped[3] == 0u); // baseInstance
                argsBuffer->unmap();
            }

            CHECK(test_harness::hasNonBlackPixel(reference));
            CHECK(test_harness::hasNonBlackPixel(indirect));
            CHECK(framebuffersMatch(indirect, reference));

            ctx->commandQueue->waitIdle();
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Multi-draw indirect with a GPU-sourced count (VK_KHR_draw_indirect_count). The draw count lives in a buffer and
// is clamped to maxDrawCount at GPU execution time. Two distinct records (left, right); with count == 1 only the
// left record must draw (proving the count buffer caps below maxDrawCount == 2), and with count == 2 both must.
// Gated on isDrawIndirectCountSupported, so it runs only where the feature exists (Vulkan w/ the extension / 1.2).
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Multi-draw indirect count (host-filled count buffer)",
          "[api][rendering][indirect][drawcount]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        // VK_KHR_draw_indirect_count is core in Vulkan 1.2; request the latest API so MoltenVK (a 1.x driver that
        // no longer advertises the now-core extension at the 1.0 floor) exposes it — mirroring a real client.
        auto ctx = test_harness::createTestContext(api, /*requestModernApi=*/true);
        if (!ctx)
            continue;

        if (!ctx->device->getCapabilities().isDrawIndirectCountSupported) {
            WARN("Draw-indirect-count not supported on " << ctx->apiName << ", skipping");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping draw-indirect-count test for " << ctx->apiName);
                break;
            }

            // Two opaque triangles: verts 0..2 fill the LEFT half, verts 3..5 the RIGHT half (same layout as the
            // distinct-records multi-draw test: pos.xy + color.rgba, 24-byte stride).
            const float verts[] = {
                -0.8f, -0.8f, 1.0f, 0.0f, 0.0f, 1.0f, //
                -0.2f, -0.8f, 1.0f, 0.0f, 0.0f, 1.0f, //
                -0.5f, 0.8f,  1.0f, 0.0f, 0.0f, 1.0f, //
                0.2f,  -0.8f, 0.0f, 0.0f, 1.0f, 1.0f, //
                0.8f,  -0.8f, 0.0f, 0.0f, 1.0f, 1.0f, //
                0.5f,  0.8f,  0.0f, 0.0f, 1.0f, 1.0f, //
            };
            auto vertexBuffer =
                makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::VertexBuffer, verts, sizeof(verts));
            REQUIRE(vertexBuffer != nullptr);

            constexpr uint32_t kLeftBegin = 4, kLeftEnd = 28, kRightBegin = 36, kRightEnd = 60;
            constexpr uint32_t kStride = 4u * sizeof(uint32_t);
            // Two {vertexCount, instanceCount, firstVertex, firstInstance} records: left (firstVertex 0), right (3).
            const std::array<uint32_t, 8> args{3u, 1u, 0u, 0u, 3u, 1u, 3u, 0u};
            auto argsBuffer =
                makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
            REQUIRE(argsBuffer != nullptr);

            // ── count == 1 (< maxDrawCount 2): only the left record draws ──
            {
                const uint32_t count = 1u;
                auto countBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, &count, sizeof(count));
                REQUIRE(countBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->multiDrawIndirectCount(argsBuffer.get(), 0, countBuffer.get(), 0, /*maxDrawCount=*/2, kStride);
                });

                INFO("count == 1 must draw only the left record, not all maxDrawCount records");
                CHECK(hasNonBlackInColumns(image, kLeftBegin, kLeftEnd));         // record 0 drew
                CHECK_FALSE(hasNonBlackInColumns(image, kRightBegin, kRightEnd)); // record 1 capped out
            }

            // ── count == 2 (== maxDrawCount): both records draw ──
            {
                const uint32_t count = 2u;
                auto countBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, &count, sizeof(count));
                REQUIRE(countBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->multiDrawIndirectCount(argsBuffer.get(), 0, countBuffer.get(), 0, /*maxDrawCount=*/2, kStride);
                });

                INFO("count == 2 must draw both records (left AND right halves)");
                CHECK(hasNonBlackInColumns(image, kLeftBegin, kLeftEnd));
                CHECK(hasNonBlackInColumns(image, kRightBegin, kRightEnd));
            }

            // ── indexed variant: count == 1 draws only the left record ──
            {
                const uint16_t indices[] = {0, 1, 2, 3, 4, 5};
                auto indexBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndexBuffer, indices, sizeof(indices));
                REQUIRE(indexBuffer != nullptr);

                constexpr uint32_t kIdxStride = 5u * sizeof(uint32_t);
                // Two {indexCount, instanceCount, firstIndex, vertexOffset, firstInstance} records.
                const std::array<uint32_t, 10> idxArgs{3u, 1u, 0u, 0u, 0u, 3u, 1u, 3u, 0u, 0u};
                auto idxArgsBuffer = makeFilledBuffer(
                    ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, idxArgs.data(), sizeof(idxArgs));
                REQUIRE(idxArgsBuffer != nullptr);

                const uint32_t count = 1u;
                auto countBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, &count, sizeof(count));
                REQUIRE(countBuffer != nullptr);

                auto image = renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    enc->bindIndexBuffer(indexBuffer.get(), 0, snap::rhi::IndexType::UInt16);
                    enc->multiDrawIndexedIndirectCount(
                        idxArgsBuffer.get(), 0, countBuffer.get(), 0, /*maxDrawCount=*/2, kIdxStride);
                });

                INFO("indexed count == 1 must draw only the left record");
                CHECK(hasNonBlackInColumns(image, kLeftBegin, kLeftEnd));
                CHECK_FALSE(hasNonBlackInColumns(image, kRightBegin, kRightEnd));
            }

            // ── invalid argument (misaligned countOffset) must throw, not silently drop the draw ──
            {
                const uint32_t count = 1u;
                auto countBuffer =
                    makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, &count, sizeof(count));
                REQUIRE(countBuffer != nullptr);

                // countOffset must be a multiple of 4; 1 is invalid. The throw is caught inside the callback so
                // encoding still ends cleanly.
                renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                    enc->bindVertexBuffer(0, res->pipelineLayout.get(), vertexBuffer.get(), 0);
                    CHECK_THROWS(enc->multiDrawIndirectCount(
                        argsBuffer.get(), 0, countBuffer.get(), /*countOffset=*/1, /*maxDrawCount=*/2, kStride));
                });
            }

            ctx->commandQueue->waitIdle();
        }
    }
}

// The count entry points have no CPU fallback, so a backend that reports isDrawIndirectCountSupported == false must
// fail loudly (throw), not silently drop the draw. Runs where the cap is false (Metal, OpenGL, and Vulkan without
// the feature) — the supported path is covered by the test above.
// ─────────────────────────────────────────────────────────────────────────────
TEST_CASE("RenderCommandEncoder — Multi-draw indirect count rejects unsupported backends",
          "[api][rendering][indirect][drawcount]") {
    for (const auto& api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api, /*requestModernApi=*/true);
        if (!ctx)
            continue;
        if (ctx->device->getCapabilities().isDrawIndirectCountSupported) {
            continue; // supported path is exercised by the host-filled-count-buffer test
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto res = test_harness::createRenderResources(ctx->device.get(), *ctx);
            if (!res) {
                WARN("Skipping draw-indirect-count reject test for " << ctx->apiName);
                break;
            }
            const std::array<uint32_t, 4> args{3u, 1u, 0u, 0u};
            auto argsBuffer =
                makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, args.data(), sizeof(args));
            const uint32_t count = 1u;
            auto countBuffer =
                makeFilledBuffer(ctx->device.get(), snap::rhi::BufferUsage::IndirectBuffer, &count, sizeof(count));
            REQUIRE(argsBuffer != nullptr);
            REQUIRE(countBuffer != nullptr);

            // The throws are caught inside the encoder callback, so encoding still ends cleanly.
            renderToTarget(*ctx, *res, [&](snap::rhi::RenderCommandEncoder* enc) {
                CHECK_THROWS(enc->multiDrawIndirectCount(
                    argsBuffer.get(), 0, countBuffer.get(), 0, /*maxDrawCount=*/1, 4u * sizeof(uint32_t)));
                CHECK_THROWS(enc->multiDrawIndexedIndirectCount(
                    argsBuffer.get(), 0, countBuffer.get(), 0, /*maxDrawCount=*/1, 5u * sizeof(uint32_t)));
            });

            ctx->commandQueue->waitIdle();
        }
    }
}

// The native indirect base-instance cap refines indirect-draw support: it can only be true on a backend
// that supports indirect draws at all. (A behavioral non-zero-baseInstance test would need a per-instance
// attribute and a real GLES device; this pins the cross-backend invariant.)
TEST_CASE("RenderCommandEncoder — indirect base-instance capability invariant", "[api][rendering][indirect]") {
    for (const auto& api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;
        const auto& caps = ctx->device->getCapabilities();
        INFO("backend = " << ctx->apiName);
        CHECK((!caps.isIndirectDrawBaseInstanceSupported || caps.isIndirectDrawSupported));
    }
}

#endif
