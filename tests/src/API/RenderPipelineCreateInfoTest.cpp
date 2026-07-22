//
//  RenderPipelineCreateInfoTest.cpp
//  unitest-catch2
//
//  Tests for the snap::rhi::RenderPipelineCreateInfo struct contracts: hash
//  output stability for the composed hash that spans every fixed-function
//  sub-state.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/RenderPipelineCreateInfo.h"

#include <catch2/catch.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>

namespace {

// Sentinel pointers used in place of real device objects. The hash mixes in
// the pointer value (not the pointee), so any deterministic non-null address
// produces a stable contribution. Choosing distinct, recognisable bit patterns
// makes the captured golden value easier to reason about during review.
snap::rhi::ShaderModule* const kVertexStage =
    reinterpret_cast<snap::rhi::ShaderModule*>(static_cast<std::uintptr_t>(0x10001));
snap::rhi::ShaderModule* const kFragmentStage =
    reinterpret_cast<snap::rhi::ShaderModule*>(static_cast<std::uintptr_t>(0x10002));
snap::rhi::RenderPass* const kRenderPass =
    reinterpret_cast<snap::rhi::RenderPass*>(static_cast<std::uintptr_t>(0x20001));

// Deterministic RenderPipelineCreateInfo fixture that exercises every
// fixed-function sub-state contributing to the composed hash. Values are
// deliberately non-default where possible so that an accidental field being
// dropped from the hash would change the result.
[[nodiscard]] snap::rhi::RenderPipelineCreateInfo makeFixture() {
    snap::rhi::RenderPipelineCreateInfo info{};

    info.pipelineCreateFlags = snap::rhi::PipelineCreateFlags::AllowAsyncCreation;
    info.stages = {kVertexStage, kFragmentStage};

    info.vertexInputState.attributeDescription.push_back(
        {.location = 0, .binding = 0, .offset = 0, .format = snap::rhi::VertexAttributeFormat::Float3});
    info.vertexInputState.attributeDescription.push_back(
        {.location = 1, .binding = 0, .offset = 12, .format = snap::rhi::VertexAttributeFormat::Float2});
    info.vertexInputState.bindingDescription.push_back(
        {.binding = 0, .divisor = 1, .stride = 20, .inputRate = snap::rhi::VertexInputRate::PerVertex});

    info.inputAssemblyState.primitiveTopology = snap::rhi::Topology::Triangles;

    info.rasterizationState.rasterizationEnabled = true;
    info.rasterizationState.polygonMode = snap::rhi::PolygonMode::Fill;
    info.rasterizationState.cullMode = snap::rhi::CullMode::Back;
    info.rasterizationState.windingMode = snap::rhi::Winding::CCW;
    info.rasterizationState.depthBiasEnable = false;
    info.rasterizationState.clipDistancePlaneCount = 0;

    info.multisampleState.samples = snap::rhi::SampleCount::Count4;
    info.multisampleState.alphaToCoverageEnable = true;
    info.multisampleState.alphaToOneEnable = false;

    info.depthStencilState.depthTest = true;
    info.depthStencilState.depthWrite = true;
    info.depthStencilState.depthFunc = snap::rhi::CompareFunction::LessEqual;
    info.depthStencilState.stencilEnable = false;

    info.colorBlendState.colorAttachmentsBlendState.push_back({
        .blendEnable = true,
        .srcColorBlendFactor = snap::rhi::BlendFactor::SrcAlpha,
        .dstColorBlendFactor = snap::rhi::BlendFactor::OneMinusSrcAlpha,
        .colorBlendOp = snap::rhi::BlendOp::Add,
        .srcAlphaBlendFactor = snap::rhi::BlendFactor::One,
        .dstAlphaBlendFactor = snap::rhi::BlendFactor::Zero,
        .alphaBlendOp = snap::rhi::BlendOp::Add,
        .colorWriteMask = snap::rhi::ColorMask::All,
    });

    info.renderPass = kRenderPass;
    info.subpass = 0;
    info.basePipeline = nullptr;
    info.pipelineCache = nullptr;

    return info;
}

} // namespace

// ---------------------------------------------------------------------------
// Hash stability
// ---------------------------------------------------------------------------

// The std::hash<RenderPipelineCreateInfo> output keys downstream Vulkan /
// Metal pipeline caches. A silent drift in the hash mixin shape would
// invalidate every cached pipeline on the next consumer rebuild, forcing a
// cold recompile storm on shipping app launches. This test pins down the
// exact hash value produced by a known fixture so accidental drift fails
// loudly at unit-test time, before reaching shipping caches.
//
// The golden value depends on two platform properties:
//   1. The width of `std::size_t` — hash_combine mixes seeds at the platform's
//      native pointer width, so 32-bit and 64-bit platforms produce different
//      results.
//   2. The standard library's `std::hash<integral_t>` implementation — libc++
//      (macOS, iOS, Android NDK, Emscripten) and libstdc++ (Linux) both use
//      the identity transform; MSVC's STL (Windows) uses FNV-1a. Same fixture,
//      completely different value.
// The migration preserves continuity within each (stdlib, width) combination
// independently, so we pin one golden per shipping combination.
TEST_CASE("RenderPipelineCreateInfo — std::hash is stable for a known fixture", "[api][render-pipeline][hash]") {
    const auto info = makeFixture();
    const std::size_t actual = std::hash<snap::rhi::RenderPipelineCreateInfo>{}(info);
#if defined(_LIBCPP_VERSION) || defined(__GLIBCXX__)
    if constexpr (sizeof(std::size_t) == 8) {
        constexpr std::size_t golden = 0xf817b51ee3f47497ull;
        REQUIRE(actual == golden);
    } else {
        constexpr std::size_t golden = 0x0a92ed3au;
        REQUIRE(actual == golden);
    }
#elif defined(_MSC_VER)
    static_assert(sizeof(std::size_t) == 8, "MSVC golden hash value is only pinned for 64-bit std::size_t");
    constexpr std::size_t golden = 0xeefea67ca228a32cull;
    REQUIRE(actual == golden);
#else
#error "Unsupported standard library — golden hash test cannot pin a value for this platform"
#endif
}

// Sanity companion: re-hashing the same fixture must produce the same value.
TEST_CASE("RenderPipelineCreateInfo — std::hash is deterministic across invocations", "[api][render-pipeline][hash]") {
    const auto first = std::hash<snap::rhi::RenderPipelineCreateInfo>{}(makeFixture());
    const auto second = std::hash<snap::rhi::RenderPipelineCreateInfo>{}(makeFixture());
    CHECK(first == second);
}
