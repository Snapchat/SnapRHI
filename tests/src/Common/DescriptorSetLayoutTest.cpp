//
//  DescriptorSetLayoutTest.cpp
//  unitest-catch2
//
//  Unit tests for the packed (binding, arrayElement) -> descriptor-index mapping owned by
//  backend::common::DescriptorSetLayout (built once per layout, shared by every DescriptorSet allocated from it).
//  Covers binding resolution (direct lookup, high-binding fallback, unknown-binding sentinel), array prefix-sum
//  packing, the per-set-sized unbounded tail, and the maxPerSetDescriptors rejection.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/DescriptorSetLayoutCreateInfo.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/backend/common/DescriptorSetLayout.h"
#include "snap/rhi/backend/common/DeviceContextless.h"

#include <catch2/catch.hpp>

namespace {
class TestDevice final : public snap::rhi::backend::common::DeviceContextless {
public:
    explicit TestDevice(const uint32_t maxPerSetDescriptors = snap::rhi::Unlimited)
        : snap::rhi::backend::common::DeviceContextless(snap::rhi::DeviceCreateInfo{}) {
        caps.bindlessSupport =
            snap::rhi::BindlessSupportBits::Sampler | snap::rhi::BindlessSupportBits::SampledTexture |
            snap::rhi::BindlessSupportBits::StorageTexture | snap::rhi::BindlessSupportBits::UniformBuffer |
            snap::rhi::BindlessSupportBits::StorageBuffer;
        caps.bindlessBindingFlags = snap::rhi::DescriptorBindingFlags::PostBindUpdate |
                                    snap::rhi::DescriptorBindingFlags::PartiallyBound |
                                    snap::rhi::DescriptorBindingFlags::VariableDescriptorCount;
        caps.maxPerSetDescriptors = maxPerSetDescriptors;
    }

    std::shared_ptr<snap::rhi::CommandBuffer> createCommandBuffer(const snap::rhi::CommandBufferCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::CommandPool> createCommandPool(const snap::rhi::CommandPoolCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Sampler> createSampler(const snap::rhi::SamplerCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::QueryPool> createQueryPool(const snap::rhi::QueryPoolCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Semaphore> createSemaphore(
        const snap::rhi::SemaphoreCreateInfo&, const std::shared_ptr<snap::rhi::PlatformSyncHandle>&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Fence> createFence(const snap::rhi::FenceCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Buffer> createBuffer(const snap::rhi::BufferCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Texture> createTexture(const snap::rhi::TextureCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Texture> createTexture(const std::shared_ptr<snap::rhi::TextureInterop>&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Texture> createTextureView(const snap::rhi::TextureViewCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::RenderPass> createRenderPass(const snap::rhi::RenderPassCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::Framebuffer> createFramebuffer(const snap::rhi::FramebufferCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::ShaderLibrary> createShaderLibrary(const snap::rhi::ShaderLibraryCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::ShaderModule> createShaderModule(const snap::rhi::ShaderModuleCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::DescriptorSetLayout> createDescriptorSetLayout(
        const snap::rhi::DescriptorSetLayoutCreateInfo& info) override {
        return createResource<snap::rhi::DescriptorSetLayout, snap::rhi::DescriptorSetLayout>(this, info);
    }

    std::shared_ptr<snap::rhi::DescriptorPool> createDescriptorPool(
        const snap::rhi::DescriptorPoolCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::DescriptorSet> createDescriptorSet(const snap::rhi::DescriptorSetCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::PipelineLayout> createPipelineLayout(
        const snap::rhi::PipelineLayoutCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::PipelineCache> createPipelineCache(const snap::rhi::PipelineCacheCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::RenderPipeline> createRenderPipeline(
        const snap::rhi::RenderPipelineCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::ComputePipeline> createComputePipeline(
        const snap::rhi::ComputePipelineCreateInfo&) override {
        return nullptr;
    }

    std::shared_ptr<snap::rhi::DebugMessenger> createDebugMessenger(snap::rhi::DebugMessengerCreateInfo&&) override {
        return nullptr;
    }

    snap::rhi::TextureFormatProperties getTextureFormatProperties(const snap::rhi::TextureFormatInfo&) override {
        return {};
    }
};

snap::rhi::DescriptorSetLayoutCreateInfo makeUniformBufferLayout(const uint32_t bindingCount) {
    snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
    for (uint32_t binding = 0; binding < bindingCount; ++binding) {
        layoutInfo.bindings.push_back({
            .binding = binding,
            .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
            .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
        });
    }
    return layoutInfo;
}

using CommonLayout = snap::rhi::backend::common::DescriptorSetLayout;

// Binding numbers below this use the direct lookup table; higher numbers fall back to a binary search over the
// (sorted) bindings.
constexpr uint32_t kDirectLookupTableMaxBinding = 255u;
} // namespace

TEST_CASE("DescriptorSetLayout resolves scalar binding indices", "[common][descriptor]") {
    TestDevice device;
    const auto layoutInfo = makeUniformBufferLayout(4);
    const CommonLayout layout(&device, layoutInfo);

    // Contiguous scalar bindings: binding N -> binding index N -> packed descriptor index N.
    CHECK(layout.getBindingIndex(0) == size_t{0});
    CHECK(layout.getBindingIndex(3) == size_t{3});
    CHECK(layout.getDescriptorIndex(0, 0, layout.totalDescriptorCount) == size_t{0});
    CHECK(layout.getDescriptorIndex(3, 0, layout.totalDescriptorCount) == size_t{3});
    CHECK(layout.totalDescriptorCount == size_t{4});
    CHECK_FALSE(layout.hasArrays);

    // Unknown binding resolves to the sentinel, not a wrapped/small index.
    CHECK(layout.getBindingIndex(4) == CommonLayout::InvalidIndex);
    CHECK(layout.getDescriptorIndex(4, 0, layout.totalDescriptorCount) == CommonLayout::InvalidIndex);
    // A non-zero arrayElement on a scalar binding is out of range.
    CHECK(layout.getDescriptorIndex(0, 1, layout.totalDescriptorCount) == CommonLayout::InvalidIndex);
}

TEST_CASE("DescriptorSetLayout resolves high binding numbers via fallback search", "[common][descriptor]") {
    // A binding numbered beyond the direct-lookup table must still resolve (via the binary-search fallback), and
    // gaps / in-between numbers must resolve to the sentinel rather than a stale table entry.
    const uint32_t highBinding = kDirectLookupTableMaxBinding + 45u; // 300
    TestDevice device;

    snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.bindings.push_back({
        .binding = 0,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
    });
    layoutInfo.bindings.push_back({
        .binding = highBinding,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
    });
    const CommonLayout layout(&device, layoutInfo);

    CHECK(layout.getBindingIndex(0) == size_t{0});
    CHECK(layout.getBindingIndex(highBinding) == size_t{1}); // resolved by fallback search, not the direct table
    CHECK(layout.getBindingIndex(highBinding - 1u) == CommonLayout::InvalidIndex);
    CHECK(layout.getBindingIndex(kDirectLookupTableMaxBinding) == CommonLayout::InvalidIndex);
}

TEST_CASE("DescriptorSetLayout packs array bindings by prefix sum", "[common][descriptor][bindless]") {
    // binding 0 = array of 4, binding 1 = scalar. Packed layout: [0..3] = binding 0's elements, [4] = binding 1.
    TestDevice device;
    snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.bindings.push_back({
        .binding = 0,
        .descriptorType = snap::rhi::DescriptorType::SampledTexture,
        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
        .descriptorCount = 4u,
    });
    layoutInfo.bindings.push_back({
        .binding = 1,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
    });
    const CommonLayout layout(&device, layoutInfo);

    CHECK(layout.hasArrays);
    CHECK(layout.totalDescriptorCount == size_t{5});
    CHECK(layout.getDescriptorIndex(0, 0, layout.totalDescriptorCount) == size_t{0});
    CHECK(layout.getDescriptorIndex(0, 3, layout.totalDescriptorCount) == size_t{3}); // last element of the array
    CHECK(layout.getDescriptorIndex(1, 0, layout.totalDescriptorCount) == size_t{4}); // scalar sits after the array
    // One past the array's last element must be rejected, not spill into the next binding's slot.
    CHECK(layout.getDescriptorIndex(0, 4, layout.totalDescriptorCount) == CommonLayout::InvalidIndex);
}

TEST_CASE("DescriptorSetLayout rejects a layout whose total exceeds maxPerSetDescriptors", "[common][descriptor]") {
    // The total descriptor count is checked against the device's per-set maximum at construction: a layout at or
    // below the cap builds, one over throws (past the cap the packed uint32 offsets would overrun the storage).
    const auto layoutInfo = makeUniformBufferLayout(8); // 8 scalar bindings => total 8
    TestDevice deviceAtCap(8u);
    TestDevice deviceBelowCap(7u);
    CHECK_NOTHROW(CommonLayout(&deviceAtCap, layoutInfo));
    CHECK_THROWS(CommonLayout(&deviceBelowCap, layoutInfo));
}

TEST_CASE("DescriptorSetLayout sizes an unbounded tail per set", "[common][descriptor][bindless]") {
    // binding 0 = scalar, binding 1 = unbounded tail: no fixed slots — each set passes its own storage size.
    TestDevice device;
    snap::rhi::DescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.bindings.push_back({
        .binding = 0,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
    });
    layoutInfo.bindings.push_back({
        .binding = 1,
        .descriptorType = snap::rhi::DescriptorType::SampledTexture,
        .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit,
        .descriptorCount = snap::rhi::DescriptorCountUnbounded,
        .flags = snap::rhi::DescriptorBindingFlags::VariableDescriptorCount,
    });
    const CommonLayout layout(&device, layoutInfo);

    CHECK(layout.hasUnboundedTail);
    CHECK(layout.hasArrays);
    CHECK(layout.totalDescriptorCount == size_t{1}); // fixed portion only — the tail is sized per set

    // A set allocated with variableDescriptorCount = 4 (storage = 1 fixed + 4 tail):
    constexpr size_t setStorage = 5;
    CHECK(layout.getDescriptorIndex(0, 0, setStorage) == size_t{0});
    CHECK(layout.getDescriptorIndex(1, 0, setStorage) == size_t{1}); // tail begins after the fixed portion
    CHECK(layout.getDescriptorIndex(1, 3, setStorage) == size_t{4}); // last allocated tail element
    CHECK(layout.getDescriptorIndex(1, 4, setStorage) == CommonLayout::InvalidIndex);

    // A set allocated with an empty tail (variableDescriptorCount = 0) rejects every tail element.
    CHECK(layout.getDescriptorIndex(1, 0, layout.totalDescriptorCount) == CommonLayout::InvalidIndex);
}

TEST_CASE("DescriptorSetLayout resolves a layout too large for the uint8 table via fallback", "[common][descriptor]") {
    // 256 bindings (numbers 0..255): binding 255's index cannot fit the uint8 table (it would alias the sentinel)
    // and must resolve via the fallback search; bindings 0..254 keep direct table hits.
    TestDevice device;
    const auto layoutInfo = makeUniformBufferLayout(256);
    const CommonLayout layout(&device, layoutInfo);

    CHECK(layout.totalDescriptorCount == size_t{256});
    CHECK(layout.getBindingIndex(0) == size_t{0});
    CHECK(layout.getBindingIndex(255) == size_t{255}); // would collide with the uint8 sentinel if it were cached
    CHECK(layout.getDescriptorIndex(255, 0, layout.totalDescriptorCount) == size_t{255});
    CHECK(layout.getBindingIndex(256) == CommonLayout::InvalidIndex);

    // Sparse {0, 255}: number 255 lies past the 255-slot table, so building the table must not write out of bounds
    // and the number must resolve via the fallback search.
    snap::rhi::DescriptorSetLayoutCreateInfo sparseInfo{};
    sparseInfo.bindings.push_back({
        .binding = 0,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
    });
    sparseInfo.bindings.push_back({
        .binding = kDirectLookupTableMaxBinding,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
    });
    const CommonLayout sparseLayout(&device, sparseInfo);
    CHECK(sparseLayout.getBindingIndex(kDirectLookupTableMaxBinding) == size_t{1});
    CHECK(sparseLayout.getBindingIndex(1) == CommonLayout::InvalidIndex);
}
