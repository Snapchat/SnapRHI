//
//  BindlessComputeTest.cpp
//  unitest-catch2
//
//  End-to-end functional test for bindless descriptor arrays: bind an array of N sampled textures, index it in a
//  compute shader with a non-uniform per-invocation index, and read the result back from an SSBO. This is the only
//  test that exercises the full bindless path — array-element writes, per-element residency (Metal), the prefix-sum
//  argument-buffer slot layout (Metal) / dstArrayElement (Vulkan), and non-uniform array indexing in-shader.
//
//  Runs on backends whose Capabilities::bindlessSupport covers SampledTexture + Sampler (Metal Tier-2, Vulkan w/
//  VK_EXT_descriptor_indexing).
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "TestHarness/ShaderHelper.h"
#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/Common.h"
#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/ComputePipeline.hpp"
#include "snap/rhi/CopyInfo.h"
#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/Sampler.hpp"
#include "snap/rhi/Texture.hpp"
#include <array>
#include <catch2/catch.hpp>
#include <cstdint>
#include <vector>

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

namespace {
constexpr uint32_t kArraySize = 8;

// Distinctive per-texture red byte; catches off-by-one, wrong-element, and all-same-element bugs.
constexpr uint32_t valueOf(uint32_t i) {
    return i * 30u + 10u; // 10, 40, 70, ... 220  (all < 256, exactly representable in R8Unorm)
}
} // namespace

TEST_CASE("BindlessCompute — sample texture array indexed in compute", "[api][compute][bindless]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api, /*requestModernApi=*/true);
        if (!ctx)
            continue;

        const auto& caps = ctx->device->getCapabilities();
        // The test binds two bindless arrays — sampled textures and samplers — so both bits are required.
        if (!snap::rhi::isBindlessSupported(caps.bindlessSupport, snap::rhi::DescriptorType::SampledTexture) ||
            !snap::rhi::isBindlessSupported(caps.bindlessSupport, snap::rhi::DescriptorType::Sampler)) {
            WARN("Bindless textures/samplers not supported on " << ctx->apiName << ", skipping bindless compute test");
            continue;
        }
        // The layout uses PartiallyBound + VariableDescriptorCount; require both (Capabilities::bindlessBindingFlags).
        if (!snap::rhi::areBindingFlagsSupported(caps.bindlessBindingFlags,
                                                 snap::rhi::DescriptorBindingFlags::PartiallyBound |
                                                     snap::rhi::DescriptorBindingFlags::VariableDescriptorCount)) {
            WARN("Bindless binding flags not fully supported on " << ctx->apiName
                                                                  << ", skipping bindless compute test");
            continue;
        }
        if (!caps.isShaderStorageBufferSupported) {
            WARN("StorageBuffer not supported on " << ctx->apiName << ", skipping bindless compute test");
            continue;
        }

        auto shaders = test_harness::createBindlessComputeShaders(ctx->device.get());
        if (!shaders) {
            WARN("Bindless compute shader unavailable for " << ctx->apiName << ", skipping");
            continue;
        }

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            // ---------------------------------------------------------------------------------------------------
            // Create N single-texel textures and upload a distinctive red byte into each.
            // ---------------------------------------------------------------------------------------------------
            std::array<std::shared_ptr<snap::rhi::Texture>, kArraySize> textures;
            for (uint32_t i = 0; i < kArraySize; ++i) {
                snap::rhi::TextureCreateInfo texInfo{};
                texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
                texInfo.textureType = snap::rhi::TextureType::Texture2D;
                texInfo.textureUsage = snap::rhi::TextureUsage::Sampled | snap::rhi::TextureUsage::TransferDst;
                texInfo.sampleCount = snap::rhi::SampleCount::Count1;
                texInfo.mipLevels = 1;
                texInfo.size = {1, 1, 1};
                textures[i] = ctx->device->createTexture(texInfo);
                REQUIRE(textures[i] != nullptr);
            }

            // One staging buffer holds all N RGBA texels; texture i is copied from byte offset i*4.
            snap::rhi::BufferCreateInfo stagingInfo{};
            stagingInfo.bufferUsage = snap::rhi::BufferUsage::TransferSrc | snap::rhi::BufferUsage::CopySrc;
            stagingInfo.memoryProperties =
                snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
            stagingInfo.size = kArraySize * 4u;
            auto staging = ctx->device->createBuffer(stagingInfo);
            {
                auto* mapped =
                    reinterpret_cast<uint8_t*>(staging->map(snap::rhi::MemoryAccess::Write, 0, stagingInfo.size));
                REQUIRE(mapped != nullptr);
                for (uint32_t i = 0; i < kArraySize; ++i) {
                    mapped[i * 4 + 0] = static_cast<uint8_t>(valueOf(i)); // R
                    mapped[i * 4 + 1] = 0;                                // G
                    mapped[i * 4 + 2] = 0;                                // B
                    mapped[i * 4 + 3] = 255;                              // A
                }
                staging->unmap();
            }

            {
                auto uploadCmd = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
                auto* blit = uploadCmd->getBlitCommandEncoder();
                blit->beginEncoding();

                const snap::rhi::TextureSubresourceRange subres{
                    .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};

                for (uint32_t i = 0; i < kArraySize; ++i) {
                    snap::rhi::TextureMemoryBarrierInfo toDst{
                        .srcAccessMask = snap::rhi::AccessFlags::None,
                        .dstAccessMask = snap::rhi::AccessFlags::TransferWrite,
                        .oldLayout = snap::rhi::TextureLayout::Undefined,
                        .newLayout = snap::rhi::TextureLayout::TransferDstOptimal,
                        .texture = textures[i].get(),
                        .subresourceRange = subres,
                    };
                    blit->pipelineBarrier(snap::rhi::PipelineStageBits::AllCommandsBit,
                                          snap::rhi::PipelineStageBits::TransferBit,
                                          {},
                                          {},
                                          {},
                                          {&toDst, 1});

                    snap::rhi::BufferTextureCopy region{};
                    region.bufferOffset = i * 4u;
                    region.textureExtent = {1, 1, 1};
                    blit->copyBufferToTexture(staging.get(),
                                              textures[i].get(),
                                              std::span<const snap::rhi::BufferTextureCopy>{&region, 1},
                                              snap::rhi::TextureLayout::TransferDstOptimal);

                    snap::rhi::TextureMemoryBarrierInfo toRead{
                        .srcAccessMask = snap::rhi::AccessFlags::TransferWrite,
                        .dstAccessMask = snap::rhi::AccessFlags::ShaderRead,
                        .oldLayout = snap::rhi::TextureLayout::TransferDstOptimal,
                        .newLayout = snap::rhi::TextureLayout::ShaderReadOnlyOptimal,
                        .texture = textures[i].get(),
                        .subresourceRange = subres,
                    };
                    blit->pipelineBarrier(snap::rhi::PipelineStageBits::TransferBit,
                                          snap::rhi::PipelineStageBits::AllCommandsBit,
                                          {},
                                          {},
                                          {},
                                          {&toRead, 1});
                }

                blit->endEncoding();
                ctx->commandQueue->submitCommandBuffer(uploadCmd.get(),
                                                       snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
            }

            // ---------------------------------------------------------------------------------------------------
            // Sampler array + output SSBO. (The samplers are identical; the point is to bind a second bindless
            // array and index it with a different element than the textures.)
            // ---------------------------------------------------------------------------------------------------
            std::array<std::shared_ptr<snap::rhi::Sampler>, kArraySize> samplers;
            for (uint32_t i = 0; i < kArraySize; ++i) {
                snap::rhi::SamplerCreateInfo sampInfo{};
                samplers[i] = ctx->device->createSampler(sampInfo);
                REQUIRE(samplers[i] != nullptr);
            }

            constexpr uint32_t kBufSize = kArraySize * sizeof(uint32_t);
            snap::rhi::BufferCreateInfo ssboInfo{};
            ssboInfo.bufferUsage = snap::rhi::BufferUsage::StorageBuffer;
            ssboInfo.memoryProperties =
                snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
            ssboInfo.size = kBufSize;
            auto ssbo = ctx->device->createBuffer(ssboInfo);

            // ---------------------------------------------------------------------------------------------------
            // Bindless layout: a runtime-sized sampler array, the output SSBO, and a runtime-sized sampled-texture
            // array as the LAST binding (VariableDescriptorCount). Both arrays are declared unbounded in the shader
            // (`uSamplers[]` / `uTextures[]`), exercising runtimeDescriptorArray (+ variable-count allocation for the
            // last binding) — two independent bindless arrays, not fixed-size ones.
            // ---------------------------------------------------------------------------------------------------
            snap::rhi::DescriptorSetLayoutCreateInfo dsLayoutInfo{};
            dsLayoutInfo.bindings.push_back({
                .binding = 0,
                .descriptorType = snap::rhi::DescriptorType::Sampler,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
                .descriptorCount = kArraySize, // runtime sampler array (not the variable-count binding)
            });
            dsLayoutInfo.bindings.push_back({
                .binding = 1,
                .descriptorType = snap::rhi::DescriptorType::StorageBuffer,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
            });
            dsLayoutInfo.bindings.push_back({
                .binding = 2,
                .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                .stageBits = snap::rhi::ShaderStageBits::ComputeShaderBit,
                .descriptorCount = kArraySize, // declared upper bound for the variable-count array
                .flags = snap::rhi::DescriptorBindingFlags::VariableDescriptorCount |
                         snap::rhi::DescriptorBindingFlags::PartiallyBound,
            });
            auto dsLayout = ctx->device->createDescriptorSetLayout(dsLayoutInfo);
            REQUIRE(dsLayout != nullptr);

            snap::rhi::DescriptorSetLayout* layouts[] = {dsLayout.get()};
            snap::rhi::PipelineLayoutCreateInfo plInfo{};
            plInfo.setLayouts = layouts;
            auto pipelineLayout = ctx->device->createPipelineLayout(plInfo);
            REQUIRE(pipelineLayout != nullptr);

            snap::rhi::ComputePipelineCreateInfo cpInfo{};
            cpInfo.pipelineLayout = pipelineLayout.get();
            cpInfo.stage = shaders->computeShader.get();
            cpInfo.localThreadGroupSize = {kArraySize, 1, 1};
            cpInfo.pipelineCreateFlags = snap::rhi::PipelineCreateFlags::AcquireNativeReflection;
            auto pipeline = ctx->device->createComputePipeline(cpInfo);
            REQUIRE(pipeline != nullptr);

            // Reflection must preserve the arrays' true counts: Vulkan reflects the SPIR-V runtime arrays as
            // DescriptorCountUnbounded; Metal reflects the MSL-declared fixed size (MSL has no unsized arrays).
            {
                const auto& reflection = pipeline->getReflectionInfo();
                REQUIRE(reflection.has_value());
                REQUIRE(!reflection->descriptorSetInfos.empty());
                const auto& set0 = reflection->descriptorSetInfos[0];
                REQUIRE(set0.samplers.size() == 1);
                REQUIRE(set0.sampledTextures.size() == 1);
                // Metal reflects flattened argument-buffer ids (samplers 0..7, outData 8, textures 9..) and the
                // MSL-declared fixed size; Vulkan reflects the GLSL binding numbers and the unbounded sentinel.
                const bool isMetal = ctx->device->getCapabilities().apiDescription.isAnyMetal();
                CHECK(set0.samplers[0].binding == 0u);
                CHECK(set0.sampledTextures[0].binding == (isMetal ? kArraySize + 1u : 2u));
                const uint32_t expectedCount = isMetal ? kArraySize : snap::rhi::DescriptorCountUnbounded;
                CHECK(set0.samplers[0].descriptorCount == expectedCount);
                CHECK(set0.sampledTextures[0].descriptorCount == expectedCount);
            }

            // ---------------------------------------------------------------------------------------------------
            // Pool + set: array binding consumes `kArraySize` sampled-texture descriptors.
            // ---------------------------------------------------------------------------------------------------
            snap::rhi::DescriptorPoolCreateInfo poolInfo{};
            poolInfo.maxSets = 1;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::SampledTexture)] = kArraySize;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::Sampler)] = kArraySize;
            poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::StorageBuffer)] = 1;
            auto pool = ctx->device->createDescriptorPool(poolInfo);
            REQUIRE(pool != nullptr);

            snap::rhi::DescriptorSetCreateInfo dsInfo{};
            dsInfo.descriptorPool = pool.get();
            dsInfo.descriptorSetLayout = dsLayout.get();
            auto ds = ctx->device->createDescriptorSet(dsInfo);
            REQUIRE(ds != nullptr);

            ds->bindStorageBuffer(1, ssbo.get());
            for (uint32_t i = 0; i < kArraySize; ++i) {
                ds->bindSampler(0, samplers[i].get(), i);
            }
            std::vector<snap::rhi::Descriptor> textureWrites;
            textureWrites.reserve(kArraySize);
            for (uint32_t i = 0; i < kArraySize; ++i) {
                textureWrites.push_back(
                    {.binding = 2,
                     .arrayElement = i,
                     .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                     .sampledTextureInfo = {.texture = textures[i].get(),
                                            .layout = snap::rhi::TextureLayout::ShaderReadOnlyOptimal}});
            }
            ds->updateDescriptorSet(textureWrites);

            // ---------------------------------------------------------------------------------------------------
            // Dispatch one workgroup of kArraySize threads; each samples textures[i] and writes data[i].
            // ---------------------------------------------------------------------------------------------------
            auto cmdBuf = ctx->device->createCommandBuffer({.commandPool = ctx->commandPool.get()});
            auto* computeEncoder = cmdBuf->getComputeCommandEncoder();
            computeEncoder->beginEncoding();
            computeEncoder->bindComputePipeline(pipeline.get());
            computeEncoder->bindDescriptorSet(0, pipelineLayout.get(), ds.get(), {});
            computeEncoder->dispatch(1, 1, 1);
            computeEncoder->endEncoding();
            ctx->commandQueue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::WaitUntilCompleted);

            // ---------------------------------------------------------------------------------------------------
            // Verify each element was read from its own (resident) texture.
            // ---------------------------------------------------------------------------------------------------
            auto* mapped = reinterpret_cast<const uint32_t*>(ssbo->map(snap::rhi::MemoryAccess::Read, 0, kBufSize));
            REQUIRE(mapped != nullptr);
            for (uint32_t i = 0; i < kArraySize; ++i) {
                const uint32_t expected = valueOf(i);
                if (mapped[i] != expected) {
                    ssbo->unmap();
                    FAIL("Bindless array element " << i << ": expected " << expected << " got " << mapped[i]);
                }
            }
            ssbo->unmap();
        }
    }
}

#endif
