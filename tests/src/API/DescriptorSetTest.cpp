//
//  DescriptorSetTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::DescriptorSetLayout, DescriptorPool, DescriptorSet, PipelineLayout.
//  Covers: creation, binding UBO/SSBO/textures/samplers, reset, updateDescriptorSet.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/Common.h"
#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/Descriptor.h"
#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/Sampler.hpp"
#include "snap/rhi/Texture.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/common/SafetyChecks.h"
#include <catch2/catch.hpp>

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

namespace {
constexpr bool DescriptorSetValidationCompiled = snap::rhi::backend::common::ValidationLayer::isValidationCompiled(
    snap::rhi::ReportLevel::Error, snap::rhi::ValidationTag::DescriptorSetOp);
constexpr bool CommandBufferValidationCompiled = snap::rhi::backend::common::ValidationLayer::isValidationCompiled(
    snap::rhi::ReportLevel::Error, snap::rhi::ValidationTag::CommandBufferOp);
constexpr bool SlowSafetyChecksEnabled = snap::rhi::common::enableSlowSafetyChecks();
} // namespace

TEST_CASE("DescriptorSetLayout — Creation", "[api][descriptor]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            SECTION("Empty layout") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("Layout with uniform buffer binding") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits =
                        snap::rhi::ShaderStageBits::VertexShaderBit | snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("Layout with multiple binding types") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
                });
                layoutInfo.bindings.push_back({
                    .binding = 1,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                layoutInfo.bindings.push_back({
                    .binding = 2,
                    .descriptorType = snap::rhi::DescriptorType::Sampler,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("Layout with storage buffer") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::StorageBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("Layout with storage texture") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::StorageTexture,
                    .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }
        }
    }
}

TEST_CASE("PipelineLayout — Creation", "[api][descriptor]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            SECTION("Single set layout") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
                });
                auto setLayout = ctx->device->createDescriptorSetLayout(layoutInfo);

                snap::rhi::DescriptorSetLayout* layouts[] = {setLayout.get()};
                snap::rhi::PipelineLayoutCreateInfo pipeLayoutInfo{};
                pipeLayoutInfo.setLayouts = layouts;

                auto pipelineLayout = ctx->device->createPipelineLayout(pipeLayoutInfo);
                REQUIRE(pipelineLayout != nullptr);
            }

            SECTION("Multiple set layouts with gaps") {
                snap::rhi::DescriptorSetLayoutCreateInfo emptyLayoutInfo{};
                auto emptyLayout = ctx->device->createDescriptorSetLayout(emptyLayoutInfo);

                snap::rhi::DescriptorSetLayoutCreateInfo uboLayoutInfo{};
                uboLayoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
                });
                auto uboLayout = ctx->device->createDescriptorSetLayout(uboLayoutInfo);

                // Set 0 = empty, Set 1 = UBO
                snap::rhi::DescriptorSetLayout* layouts[] = {emptyLayout.get(), uboLayout.get()};
                snap::rhi::PipelineLayoutCreateInfo pipeLayoutInfo{};
                pipeLayoutInfo.setLayouts = layouts;

                auto pipelineLayout = ctx->device->createPipelineLayout(pipeLayoutInfo);
                REQUIRE(pipelineLayout != nullptr);
            }
        }
    }
}

TEST_CASE("DescriptorPool — Creation and allocation", "[api][descriptor]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            SECTION("Create pool and allocate descriptor set") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 4;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBuffer)] = 4;
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                auto ds = ctx->device->createDescriptorSet(dsInfo);
                REQUIRE(ds != nullptr);
            }

            SECTION("Null descriptorSetLayout is rejected") {
                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBuffer)] = 1;
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = nullptr;
                CHECK_THROWS(ctx->device->createDescriptorSet(dsInfo));
            }

            SECTION("Null descriptorPool is rejected") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorSetLayout = layout.get();
                dsInfo.descriptorPool = nullptr;
                CHECK_THROWS(ctx->device->createDescriptorSet(dsInfo));
            }

            SECTION("Allocate multiple descriptor sets") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                    .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 8;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBuffer)] = 8;
                auto pool = ctx->device->createDescriptorPool(poolInfo);

                std::vector<std::shared_ptr<snap::rhi::DescriptorSet>> sets;
                for (int i = 0; i < 8; ++i) {
                    snap::rhi::DescriptorSetCreateInfo dsInfo{};
                    dsInfo.descriptorPool = pool.get();
                    dsInfo.descriptorSetLayout = layout.get();
                    auto ds = ctx->device->createDescriptorSet(dsInfo);
                    REQUIRE(ds != nullptr);
                    sets.push_back(ds);
                }
                CHECK(sets.size() == 8);
            }

            SECTION("Pool whose argument-buffer size overflows uint32 fails cleanly, not with a crash") {
                if (ctx->api == snap::rhi::API::Metal) {
                    snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                    poolInfo.maxSets = 0xFFFFFFFFu; // * 256-byte blocks overflows uint32
                    CHECK_THROWS(ctx->device->createDescriptorPool(poolInfo));
                }
            }
        }
    }
}

TEST_CASE("DescriptorSet — Bind resources", "[api][descriptor]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            // Create a layout with all resource types
            snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
            layoutInfo.bindings.push_back({
                .binding = 0,
                .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
            });
            layoutInfo.bindings.push_back({
                .binding = 1,
                .descriptorType = snap::rhi::DescriptorType::StorageBuffer,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
            });
            layoutInfo.bindings.push_back({
                .binding = 2,
                .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
            });
            layoutInfo.bindings.push_back({
                .binding = 3,
                .descriptorType = snap::rhi::DescriptorType::Sampler,
                .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
            });
            auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);

            snap::rhi::DescriptorPoolCreateInfo poolInfo{};
            poolInfo.maxSets = 4;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBuffer)] = 4;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::StorageBuffer)] = 4;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = 4;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::Sampler)] = 4;
            auto pool = ctx->device->createDescriptorPool(poolInfo);

            snap::rhi::DescriptorSetCreateInfo dsInfo{};
            dsInfo.descriptorPool = pool.get();
            dsInfo.descriptorSetLayout = layout.get();
            auto ds = ctx->device->createDescriptorSet(dsInfo);
            REQUIRE(ds != nullptr);

            SECTION("bindUniformBuffer") {
                snap::rhi::BufferCreateInfo bufInfo{};
                bufInfo.bufferUsage = snap::rhi::BufferUsage::UniformBuffer;
                bufInfo.memoryProperties =
                    snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                bufInfo.size = 64;
                auto ubo = ctx->device->createBuffer(bufInfo);
                ds->bindUniformBuffer(0, ubo.get());
            }

            SECTION("bindStorageBuffer") {
                if (ctx->device->getCapabilities().isShaderStorageBufferSupported) {
                    snap::rhi::BufferCreateInfo bufInfo{};
                    bufInfo.bufferUsage = snap::rhi::BufferUsage::StorageBuffer;
                    bufInfo.memoryProperties =
                        snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                    bufInfo.size = 256;
                    auto ssbo = ctx->device->createBuffer(bufInfo);
                    ds->bindStorageBuffer(1, ssbo.get());
                }
            }

            SECTION("bindTexture") {
                snap::rhi::TextureCreateInfo texInfo{};
                texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                texInfo.textureType = snap::rhi::TextureType::Texture2D;
                texInfo.textureUsage = snap::rhi::TextureUsage::Sampled;
                texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                texInfo.mipLevels = 1;
                texInfo.size = {32, 32, 1};
                auto tex = ctx->device->createTexture(texInfo);
                ds->bindTexture(2, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal);
            }

            SECTION("bindSampler") {
                snap::rhi::SamplerCreateInfo sampInfo{};
                auto sampler = ctx->device->createSampler(sampInfo);
                ds->bindSampler(3, sampler.get());
            }

            SECTION("updateDescriptorSet batch") {
                snap::rhi::BufferCreateInfo bufInfo{};
                bufInfo.bufferUsage = snap::rhi::BufferUsage::UniformBuffer;
                bufInfo.memoryProperties =
                    snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                bufInfo.size = 64;
                auto ubo = ctx->device->createBuffer(bufInfo);

                snap::rhi::SamplerCreateInfo sampInfo{};
                auto sampler = ctx->device->createSampler(sampInfo);

                std::vector<snap::rhi::Descriptor> writes = {
                    {.binding = 0,
                     .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                     .bufferInfo = {.buffer = ubo.get(), .offset = 0, .range = snap::rhi::WholeSize}},
                    {.binding = 3,
                     .descriptorType = snap::rhi::DescriptorType::Sampler,
                     .samplerInfo = {.sampler = sampler.get()}},
                };
                ds->updateDescriptorSet(writes);
            }

            SECTION("Non-zero arrayElement on a scalar binding is rejected on every backend") {
                // Scalar bindings own exactly one element, so any non-zero arrayElement must be bounds-rejected
                // with a validation error on ALL backends — never silently redirected to element 0.
                snap::rhi::TextureCreateInfo texInfo{};
                texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                texInfo.textureType = snap::rhi::TextureType::Texture2D;
                texInfo.textureUsage = snap::rhi::TextureUsage::Sampled;
                texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                texInfo.mipLevels = 1;
                texInfo.size = {1, 1, 1};
                auto tex = ctx->device->createTexture(texInfo);
                REQUIRE(tex != nullptr);
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->bindTexture(2, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, 1u));
                }

                snap::rhi::BufferCreateInfo bufInfo{};
                bufInfo.bufferUsage = snap::rhi::BufferUsage::UniformBuffer;
                bufInfo.memoryProperties =
                    snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
                bufInfo.size = 64;
                auto ubo = ctx->device->createBuffer(bufInfo);
                REQUIRE(ubo != nullptr);
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->bindUniformBuffer(0, ubo.get(), 0, snap::rhi::WholeSize, 5u));
                }

                snap::rhi::SamplerCreateInfo sampInfo{};
                auto sampler = ctx->device->createSampler(sampInfo);
                REQUIRE(sampler != nullptr);
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->bindSampler(3, sampler.get(), 1u));
                }
            }

            SECTION("reset") {
                ds->reset();
                // Should not crash and set should be reusable
            }
        }
    }
}

TEST_CASE("DescriptorSet — Dynamic offset count is exact", "[api][descriptor][dynamic-offset]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
            layoutInfo.bindings.push_back({
                .binding = 0,
                .descriptorType = snap::rhi::DescriptorType::UniformBufferDynamic,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
            });
            auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
            REQUIRE(layout != nullptr);

            snap::rhi::DescriptorPoolCreateInfo poolInfo{};
            poolInfo.maxSets = 1;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBufferDynamic)] = 1;
            auto pool = ctx->device->createDescriptorPool(poolInfo);
            REQUIRE(pool != nullptr);

            auto descriptorSet = ctx->device->createDescriptorSet({
                .descriptorSetLayout = layout.get(),
                .descriptorPool = pool.get(),
            });
            REQUIRE(descriptorSet != nullptr);

            snap::rhi::BufferCreateInfo bufferInfo{};
            bufferInfo.bufferUsage = snap::rhi::BufferUsage::UniformBuffer;
            bufferInfo.memoryProperties =
                snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
            bufferInfo.size = 256;
            auto buffer = ctx->device->createBuffer(bufferInfo);
            REQUIRE(buffer != nullptr);
            descriptorSet->bindUniformBuffer(0, buffer.get());

            snap::rhi::DescriptorSetLayout* layouts[] = {layout.get()};
            auto pipelineLayout = ctx->device->createPipelineLayout({.setLayouts = layouts});
            REQUIRE(pipelineLayout != nullptr);

            auto commandBuffer = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
            REQUIRE(commandBuffer != nullptr);
            auto* encoder = commandBuffer->getComputeCommandEncoder();
            encoder->beginEncoding();

            const std::array<uint32_t, 1> validOffsets{0};
            CHECK_NOTHROW(encoder->bindDescriptorSet(0, pipelineLayout.get(), descriptorSet.get(), validOffsets));
            if constexpr (CommandBufferValidationCompiled) {
                CHECK_THROWS(encoder->bindDescriptorSet(0, pipelineLayout.get(), descriptorSet.get(), {}));
                const std::array<uint32_t, 2> excessOffsets{0, 0};
                CHECK_THROWS(encoder->bindDescriptorSet(0, pipelineLayout.get(), descriptorSet.get(), excessOffsets));
            }

            encoder->endEncoding();
        }
    }
}

TEST_CASE("DescriptorSet — Bindless arrays", "[api][descriptor][bindless]") {
    constexpr uint32_t kArraySize = 8;
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api, /*requestModernApi=*/true);
        if (!ctx)
            continue;

        // Every section below builds SampledTexture arrays, so gate on that type's bindless bit.
        if (!snap::rhi::isBindlessSupported(ctx->device->getCapabilities().bindlessSupport,
                                            snap::rhi::DescriptorType::SampledTexture)) {
            WARN("Bindless sampled textures not supported on " << ctx->apiName
                                                               << ", skipping bindless descriptor tests");
            continue;
        }
        // Sections use PostBindUpdate / PartiallyBound / VariableDescriptorCount; a device may support arrays with
        // only a subset of the flags (Capabilities::bindlessBindingFlags), so require them all.
        if (!snap::rhi::areBindingFlagsSupported(ctx->device->getCapabilities().bindlessBindingFlags,
                                                 snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                                                     snap::rhi::DescriptorBindingFlags::PartiallyBound |
                                                     snap::rhi::DescriptorBindingFlags::VariableDescriptorCount)) {
            WARN("Bindless binding flags not fully supported on " << ctx->apiName
                                                                  << ", skipping bindless descriptor tests");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            SECTION("Array layout with post-bind-update + partially-bound") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = kArraySize,
                    .flags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                             snap::rhi::DescriptorBindingFlags::PartiallyBound,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("PostBindUpdate layout that also contains a dynamic-offset buffer is rejected") {
                // Vulkan forbids mixing a post-bind-update binding with a dynamic-offset buffer in the same layout
                // (VUID-VkDescriptorSetLayoutCreateInfo-descriptorType-03001). The shared DescriptorSetLayout ctor
                // enforces this uniformly across backends, so a UAB texture array alongside a UniformBufferDynamic (or
                // StorageBufferDynamic) binding must throw at layout creation.
                for (const auto dynamicType : {snap::rhi::DescriptorType::UniformBufferDynamic,
                                               snap::rhi::DescriptorType::StorageBufferDynamic}) {
                    snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                    layoutInfo.bindings.push_back({
                        .binding = 0,
                        .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                        .descriptorCount = kArraySize,
                        .flags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                                 snap::rhi::DescriptorBindingFlags::PartiallyBound,
                    });
                    layoutInfo.bindings.push_back({
                        .binding = 1,
                        .descriptorType = dynamicType,
                        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    });
                    if constexpr (SlowSafetyChecksEnabled) {
                        CHECK_THROWS(ctx->device->createDescriptorSetLayout(layoutInfo));
                    }
                }
            }

            SECTION("Layout whose total descriptorCount overflows uint32 is rejected") {
                // Two bindings summing past 2^32 must be rejected at layout creation — otherwise the packed
                // uint32 prefix sum wraps, undersizes the descriptor storage, and the wrapped offsets defeat the
                // bounds checks (heap OOB). The throw comes from the layout ctor before any device resource /
                // giant allocation is created.
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = 0x80000000u,
                    .flags = snap::rhi::DescriptorBindingFlags::PartiallyBound,
                });
                layoutInfo.bindings.push_back({
                    .binding = 1,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = 0x80000000u,
                    .flags = snap::rhi::DescriptorBindingFlags::PartiallyBound,
                });
                CHECK_THROWS(ctx->device->createDescriptorSetLayout(layoutInfo));
            }

            SECTION("Non-zero arrayElement on a scalar binding is rejected") {
                // A scalar binding has only element 0: a non-zero arrayElement must be bounds-rejected (a thrown
                // DescriptorSetOp error with validation enabled), never a silent overwrite of element 0.
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = 1;
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                auto ds = ctx->device->createDescriptorSet(dsInfo);
                REQUIRE(ds != nullptr);

                snap::rhi::TextureCreateInfo texInfo{};
                texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                texInfo.textureType = snap::rhi::TextureType::Texture2D;
                texInfo.textureUsage = snap::rhi::TextureUsage::Sampled;
                texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                texInfo.mipLevels = 1;
                texInfo.size = {1, 1, 1};
                auto tex = ctx->device->createTexture(texInfo);
                REQUIRE(tex != nullptr);

                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->bindTexture(0, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, 1u));
                    CHECK_THROWS(
                        ds->bindTexture(0, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, 0xFFFFFFFFu));
                }
                CHECK_NOTHROW(ds->bindTexture(0, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, 0u));
            }

            SECTION("Variable-descriptor-count last binding") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::Sampler,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                layoutInfo.bindings.push_back({
                    .binding = 1,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = kArraySize,
                    .flags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                             snap::rhi::DescriptorBindingFlags::PartiallyBound |
                             snap::rhi::DescriptorBindingFlags::VariableDescriptorCount,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);
            }

            SECTION("Unbounded (DescriptorCountUnbounded) tail binding is sized per set") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::Sampler,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                layoutInfo.bindings.push_back({
                    .binding = 1,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = snap::rhi::DescriptorCountUnbounded,
                    .flags = snap::rhi::DescriptorBindingFlags::PartiallyBound |
                             snap::rhi::DescriptorBindingFlags::VariableDescriptorCount,
                });

                // Unbounded requires VariableDescriptorCount.
                {
                    auto invalidInfo = layoutInfo;
                    invalidInfo.bindings[1].flags = snap::rhi::DescriptorBindingFlags::PartiallyBound;
                    if constexpr (SlowSafetyChecksEnabled) {
                        CHECK_THROWS(ctx->device->createDescriptorSetLayout(invalidInfo));
                    }
                }

                // At most one unbounded binding per set (VariableDescriptorCount only on the largest binding number).
                {
                    snap::rhi::DescriptorSetLayoutCreateInfo twoTailsInfo{};
                    for (uint32_t b = 0; b < 2; ++b) {
                        twoTailsInfo.bindings.push_back({
                            .binding = b,
                            .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                            .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                            .descriptorCount = snap::rhi::DescriptorCountUnbounded,
                            .flags = snap::rhi::DescriptorBindingFlags::VariableDescriptorCount,
                        });
                    }
                    if constexpr (SlowSafetyChecksEnabled) {
                        CHECK_THROWS(ctx->device->createDescriptorSetLayout(twoTailsInfo));
                    }
                }

                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                constexpr uint32_t kTailCapacity = 4;
                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::Sampler)] = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] =
                    kTailCapacity;
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                dsInfo.variableDescriptorCount = kTailCapacity;
                auto ds = ctx->device->createDescriptorSet(dsInfo);
                REQUIRE(ds != nullptr);

                snap::rhi::TextureCreateInfo texInfo{};
                texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                texInfo.textureType = snap::rhi::TextureType::Texture2D;
                texInfo.textureUsage = snap::rhi::TextureUsage::Sampled;
                texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                texInfo.mipLevels = 1;
                texInfo.size = {1, 1, 1};
                auto tex = ctx->device->createTexture(texInfo);
                REQUIRE(tex != nullptr);

                // Every allocated tail element binds; one past the allocated capacity is bounds-rejected.
                for (uint32_t e = 0; e < kTailCapacity; ++e) {
                    CHECK_NOTHROW(ds->bindTexture(1, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, e));
                }
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(
                        ds->bindTexture(1, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, kTailCapacity));
                }
            }

            SECTION("variableDescriptorCount without an unbounded binding is rejected") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = 1;
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                dsInfo.variableDescriptorCount = 1;
                if constexpr (SlowSafetyChecksEnabled) {
                    CHECK_THROWS(ctx->device->createDescriptorSet(dsInfo));
                }
            }

            SECTION("VariableDescriptorCount must sit on the largest binding number") {
                // The VariableDescriptorCount rule is by binding *number*: the flag on binding 0 while binding 1
                // exists must be rejected. Enforced uniformly for every backend by the shared DescriptorSetLayout
                // ctor (this section only runs on bindless-capable backends, so the flag is otherwise legal).
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = kArraySize,
                    .flags = snap::rhi::DescriptorBindingFlags::PartiallyBound |
                             snap::rhi::DescriptorBindingFlags::VariableDescriptorCount,
                });
                layoutInfo.bindings.push_back({
                    .binding = 1,
                    .descriptorType = snap::rhi::DescriptorType::Sampler,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                });
                if constexpr (SlowSafetyChecksEnabled) {
                    CHECK_THROWS(ctx->device->createDescriptorSetLayout(layoutInfo));
                }
            }

            SECTION("PostBindUpdate layout requires a post-bind-update pool") {
                // Enforced once for every backend in the shared snap::rhi::DescriptorSet ctor: a PostBindUpdate
                // layout allocated from a pool without DescriptorPoolCreateFlags::PostBindUpdate must throw.
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = kArraySize,
                    .flags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                             snap::rhi::DescriptorBindingFlags::PartiallyBound,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = kArraySize;
                // PostBindUpdate flag deliberately left unset — descriptor set creation must throw.
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                if constexpr (SlowSafetyChecksEnabled) {
                    CHECK_THROWS(ctx->device->createDescriptorSet(dsInfo));
                }
            }

            SECTION("Allocate bindless set from post-bind-update pool and write array elements") {
                snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
                layoutInfo.bindings.push_back({
                    .binding = 0,
                    .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                    .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
                    .descriptorCount = kArraySize,
                    .flags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                             snap::rhi::DescriptorBindingFlags::PartiallyBound,
                });
                auto layout = ctx->device->createDescriptorSetLayout(layoutInfo);
                REQUIRE(layout != nullptr);

                snap::rhi::DescriptorPoolCreateInfo poolInfo{};
                poolInfo.maxSets = 1;
                poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = kArraySize;
                poolInfo.flags = snap::rhi::DescriptorPoolCreateFlags::PostBindUpdate; // required for the layout above
                auto pool = ctx->device->createDescriptorPool(poolInfo);
                REQUIRE(pool != nullptr);

                snap::rhi::DescriptorSetCreateInfo dsInfo{};
                dsInfo.descriptorPool = pool.get();
                dsInfo.descriptorSetLayout = layout.get();
                auto ds = ctx->device->createDescriptorSet(dsInfo);
                REQUIRE(ds != nullptr);

                std::vector<std::shared_ptr<snap::rhi::Texture>> textures;
                for (uint32_t i = 0; i < kArraySize; ++i) {
                    snap::rhi::TextureCreateInfo texInfo{};
                    texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                    texInfo.textureType = snap::rhi::TextureType::Texture2D;
                    texInfo.textureUsage = snap::rhi::TextureUsage::Sampled;
                    texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                    texInfo.mipLevels = 1;
                    texInfo.size = {1, 1, 1};
                    auto tex = ctx->device->createTexture(texInfo);
                    REQUIRE(tex != nullptr);
                    ds->bindTexture(0, tex.get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, i);
                    textures.push_back(tex);
                }

                // Partially-bound: writing only a subset (here, element 0 again via the batch path) must be valid.
                std::vector<snap::rhi::Descriptor> writes = {
                    {.binding = 0,
                     .arrayElement = 0,
                     .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                     .sampledTextureInfo = {.texture = textures[0].get(),
                                            .layout = snap::rhi::TextureLayout::ShaderReadOnlyOptimal}},
                };
                ds->updateDescriptorSet(writes);

                // An out-of-range arrayElement must be bounds-rejected (thrown with validation enabled), not written
                // past the binding's block. Covers one-past-the-end, a large value, and the 32-bit-overflow
                // boundary, on both the single-bind and the batch updateDescriptorSet paths.
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->bindTexture(
                        0, textures[0].get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, kArraySize));
                    CHECK_THROWS(ds->bindTexture(
                        0, textures[0].get(), snap::rhi::TextureLayout::ShaderReadOnlyOptimal, 0xFFFFFFFFu));
                }

                std::vector<snap::rhi::Descriptor> outOfRangeWrites = {
                    {.binding = 0,
                     .arrayElement = kArraySize, // one past the array — the batch must reject, not submit it
                     .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                     .sampledTextureInfo = {.texture = textures[0].get(),
                                            .layout = snap::rhi::TextureLayout::ShaderReadOnlyOptimal}},
                };
                if constexpr (DescriptorSetValidationCompiled) {
                    CHECK_THROWS(ds->updateDescriptorSet(outOfRangeWrites));
                }
            }
        }
    }
}

#endif
