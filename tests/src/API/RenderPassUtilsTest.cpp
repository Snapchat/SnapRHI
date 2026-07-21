//
//  RenderPassUtilsTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::Utils::buildRenderPassCreateInfo and
//  snap::rhi::backend::common::convertToPipelineRenderingCreateInfo. Both
//  helpers consume a RenderPassCreateInfo (or RenderingInfo) and feed into
//  hot-path backend creation routines; contract regressions here surface as
//  obscure backend crashes rather than clean failures, so it's worth
//  pinning the contracts at the helper layer.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "snap/rhi/RenderPassCreateInfo.h"
#include "snap/rhi/Structs.h"
#include "snap/rhi/Texture.hpp"
#include "snap/rhi/Utils/Utils.hpp"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/common/Throw.h"

#include <catch2/catch.hpp>

// ============================================================================
// convertToPipelineRenderingCreateInfo: subpass count contract
// ============================================================================

// Backend consumers of RenderPassCreateInfo unconditionally dereference
// `subpasses[0]`, so the helper rejects any input that does not have exactly
// one subpass.

TEST_CASE("convertToPipelineRenderingCreateInfo throws when subpasses is empty", "[api][render-pass][utils]") {
    snap::rhi::RenderPassCreateInfo info{};
    REQUIRE_THROWS_AS(snap::rhi::backend::common::convertToPipelineRenderingCreateInfo(info, /*stencilEnable=*/false),
                      snap::rhi::common::Exception);
}

// ============================================================================
// buildRenderPassCreateInfo: resolveAttachments index alignment
// ============================================================================

// Backends iterate `resolveAttachments[i]` in lockstep with `colorAttachments[i]`,
// matching the Vulkan VkSubpassDescription::pResolveAttachments contract
// ("either NULL, or has colorAttachmentCount elements"). When some colors
// have resolves and others don't, the helper must pad the resolve collection
// so the index alignment holds — slots without a resolve carry the
// default-constructed `{.attachment = AttachmentUnused}`. The "no resolves
// anywhere" case keeps the collection empty so backends' nullptr-fast-path
// stays reachable.

#if SNAP_RHI_OS_MACOS() || SNAP_RHI_OS_WINDOWS() || SNAP_RHI_OS_LINUX_BASED() || SNAP_RHI_OS_IOS() ||                  \
    SNAP_RHI_OS_ANDROID()

namespace {

// Smallest ColorAttachment texture the test needs. Sample counts are
// deliberately Count1 throughout: the helper does not validate that resolve
// sources are multisampled — it just forwards the texture's CreateInfo
// fields into the output — so the structural-alignment contract this file
// tests is independent of MSAA support on a given backend.
std::shared_ptr<snap::rhi::Texture> makeColorAttachmentTexture(snap::rhi::Device* device) {
    snap::rhi::TextureCreateInfo info{};
    info.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
    info.textureType = snap::rhi::TextureType::Texture2D;
    info.textureUsage = snap::rhi::TextureUsage::ColorAttachment;
    info.sampleCount = snap::rhi::SampleCount::Count1;
    info.mipLevels = 1;
    info.size = {32, 32, 1};
    return device->createTexture(info);
}

} // namespace

TEST_CASE("buildRenderPassCreateInfo pads resolveAttachments when intermediate colors have no resolve",
          "[api][render-pass][utils]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto color0 = makeColorAttachmentTexture(ctx->device.get());
            auto color1 = makeColorAttachmentTexture(ctx->device.get());
            auto color2 = makeColorAttachmentTexture(ctx->device.get());
            auto resolve1 = makeColorAttachmentTexture(ctx->device.get());
            REQUIRE(color0);
            REQUIRE(color1);
            REQUIRE(color2);
            REQUIRE(resolve1);

            // Three colors where only the middle one requests a resolve.
            snap::rhi::RenderingInfo renderingInfo{};
            snap::rhi::RenderingAttachmentInfo c0{};
            c0.attachment.texture = color0.get();
            renderingInfo.colorAttachments.push_back(c0);

            snap::rhi::RenderingAttachmentInfo c1{};
            c1.attachment.texture = color1.get();
            c1.resolveAttachment.texture = resolve1.get();
            renderingInfo.colorAttachments.push_back(c1);

            snap::rhi::RenderingAttachmentInfo c2{};
            c2.attachment.texture = color2.get();
            renderingInfo.colorAttachments.push_back(c2);

            const auto rpInfo = snap::rhi::Utils::buildRenderPassCreateInfo(renderingInfo);
            REQUIRE(rpInfo.subpasses.size() == 1);
            const auto& subpass = rpInfo.subpasses[0];

            REQUIRE(subpass.colorAttachments.size() == 3);
            REQUIRE(subpass.resolveAttachments.size() == 3);

            // The two colors without a resolve get sentinel slots so index N
            // in resolveAttachments still refers to "the resolve of color N".
            CHECK(subpass.resolveAttachments[0].attachment == snap::rhi::AttachmentUnused);
            CHECK(subpass.resolveAttachments[1].attachment != snap::rhi::AttachmentUnused);
            CHECK(subpass.resolveAttachments[2].attachment == snap::rhi::AttachmentUnused);

            // The real resolve index must point inside the attachments table.
            // The helper packs entries in declaration order (color0, color1,
            // resolve1, color2), so attachments.size() == 4.
            REQUIRE(rpInfo.attachments.size() == 4);
            CHECK(subpass.resolveAttachments[1].attachment < rpInfo.attachments.size());
        }
    }
}

TEST_CASE("buildRenderPassCreateInfo leaves resolveAttachments empty when no color requests a resolve",
          "[api][render-pass][utils]") {
    auto apis = test_harness::getAvailableAPIs();
    for (const auto& api : apis) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx)
            continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto color0 = makeColorAttachmentTexture(ctx->device.get());
            auto color1 = makeColorAttachmentTexture(ctx->device.get());
            REQUIRE(color0);
            REQUIRE(color1);

            snap::rhi::RenderingInfo renderingInfo{};
            snap::rhi::RenderingAttachmentInfo c0{};
            c0.attachment.texture = color0.get();
            renderingInfo.colorAttachments.push_back(c0);
            snap::rhi::RenderingAttachmentInfo c1{};
            c1.attachment.texture = color1.get();
            renderingInfo.colorAttachments.push_back(c1);

            const auto rpInfo = snap::rhi::Utils::buildRenderPassCreateInfo(renderingInfo);
            REQUIRE(rpInfo.subpasses.size() == 1);
            const auto& subpass = rpInfo.subpasses[0];
            REQUIRE(subpass.colorAttachments.size() == 2);

            // Backend consumers gate their resolve-handling on
            // `resolveAttachments.size() > 0` and pass nullptr to the native
            // API when there are no resolves. Keep that fast-path reachable
            // by leaving the collection empty when nobody needs it.
            CHECK(subpass.resolveAttachments.empty());
        }
    }
}

#endif // SNAP_RHI_OS_* gate
