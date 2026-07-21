//
//  RenderPassCreateInfoTest.cpp
//  unitest-catch2
//
//  Tests for the snap::rhi::RenderPassCreateInfo struct contracts: hash
//  output stability and equality semantics over the active prefix of each
//  attached collection.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/RenderPassCreateInfo.h"

#include <catch2/catch.hpp>

#include <cstddef>
#include <functional>

namespace {

// Deterministic fixture used by both hash- and equality-related tests.
//
// Two attachments (one color, one depth-stencil), a single subpass that
// references attachment 0 as a color target and attachment 1 as the
// depth-stencil target, and no dependencies (the dependencies collection is
// intentionally left empty).
[[nodiscard]] snap::rhi::RenderPassCreateInfo makeFixture() {
    snap::rhi::RenderPassCreateInfo info{};

    snap::rhi::AttachmentDescription color{};
    color.loadOp = snap::rhi::AttachmentLoadOp::Clear;
    color.storeOp = snap::rhi::AttachmentStoreOp::Store;
    color.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
    color.samples = snap::rhi::SampleCount::Count1;
    info.attachments.push_back(color);

    snap::rhi::AttachmentDescription depth{};
    depth.loadOp = snap::rhi::AttachmentLoadOp::Clear;
    depth.storeOp = snap::rhi::AttachmentStoreOp::DontCare;
    depth.stencilLoadOp = snap::rhi::AttachmentLoadOp::Clear;
    depth.stencilStoreOp = snap::rhi::AttachmentStoreOp::DontCare;
    depth.format = snap::rhi::PixelFormat::DepthStencil;
    depth.samples = snap::rhi::SampleCount::Count1;
    info.attachments.push_back(depth);

    snap::rhi::SubpassDescription subpass{};
    subpass.colorAttachments.push_back(snap::rhi::AttachmentReference{0});
    subpass.depthStencilAttachment = snap::rhi::AttachmentReference{1};
    subpass.viewMask = 0;
    info.subpasses.push_back(subpass);

    return info;
}

} // namespace

// ---------------------------------------------------------------------------
// Hash stability
// ---------------------------------------------------------------------------

// The std::hash<RenderPassCreateInfo> output is a stable identity used by
// downstream pipeline / render-pass caches. Any change to the hash mixin shape
// would silently invalidate every cached entry on the next consumer rebuild.
// This test pins down the exact hash value produced by a known fixture so
// accidental drift fails loudly at unit-test time, before reaching shipping
// caches.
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
TEST_CASE("RenderPassCreateInfo — std::hash is stable for a known fixture", "[api][render-pass][hash]") {
    const auto info = makeFixture();
    const std::size_t actual = std::hash<snap::rhi::RenderPassCreateInfo>{}(info);
#if defined(_LIBCPP_VERSION) || defined(__GLIBCXX__)
    if constexpr (sizeof(std::size_t) == 8) {
        constexpr std::size_t golden = 0xa40757da369ba88dull;
        REQUIRE(actual == golden);
    } else {
        constexpr std::size_t golden = 0x34c4d5eau;
        REQUIRE(actual == golden);
    }
#elif defined(_MSC_VER)
    static_assert(sizeof(std::size_t) == 8, "MSVC golden hash value is only pinned for 64-bit std::size_t");
    constexpr std::size_t golden = 0xc275670f37f7f9c8ull;
    REQUIRE(actual == golden);
#else
#error "Unsupported standard library — golden hash test cannot pin a value for this platform"
#endif
}

// Sanity companion: re-hashing the same fixture must produce the same value.
TEST_CASE("RenderPassCreateInfo — std::hash is deterministic across invocations", "[api][render-pass][hash]") {
    const auto first = std::hash<snap::rhi::RenderPassCreateInfo>{}(makeFixture());
    const auto second = std::hash<snap::rhi::RenderPassCreateInfo>{}(makeFixture());
    CHECK(first == second);
}
