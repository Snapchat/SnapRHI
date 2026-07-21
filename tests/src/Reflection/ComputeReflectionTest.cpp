//
//  ComputeReflectionTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::Utils::buildOpenGLComputeCreateInfoReflection — the compute analogue of
//  buildOpenGLCreateInfoReflection. Pure unit tests over reflection structs; no device required.
//
//  Builds only when utils-api-specific is in the build: tests/CMakeLists.txt drops this file when
//  SNAP_RHI_WITH_UTILS is off, and the internal unitest-catch2 harness always links utils.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/Limits.h"
#include "snap/rhi/Utils/PipelineUtils.hpp"
#include "snap/rhi/Utils/Reflection/SCCStringReflection.hpp"
#include "snap/rhi/Utils/Utils.hpp"
#include <algorithm>
#include <catch2/catch.hpp>

namespace {
// A compute reflection exercising every resource category the builder maps, across two descriptor sets.
snap::rhi::reflection::ComputePipelineInfo makeComputeReflection() {
    snap::rhi::reflection::ComputePipelineInfo reflection;

    snap::rhi::reflection::DescriptorSetInfo set0;
    set0.binding = 0;
    set0.uniformBuffers.push_back({.name = "Params", .binding = 0});
    set0.storageBuffers.push_back({.name = "InOut", .binding = 1});
    set0.storageTextures.push_back({.name = "u_Output", .binding = 2});
    set0.sampledTextures.push_back({.name = "u_Source", .binding = 200});
    set0.samplers.push_back({.name = "u_SourceSampler", .binding = 300});

    snap::rhi::reflection::DescriptorSetInfo set1;
    set1.binding = 1;
    set1.uniformBuffers.push_back({.name = "Globals", .binding = 0});

    reflection.descriptorSetInfos = {set0, set1};
    return reflection;
}
} // namespace

TEST_CASE("buildOpenGLComputeCreateInfoReflection maps a compute reflection to opengl::PipelineInfo",
          "[utils][reflection][compute][opengl]") {
    using snap::rhi::DescriptorType;

    const auto reflection = makeComputeReflection();
    const auto pipelineInfo = snap::rhi::Utils::buildOpenGLComputeCreateInfoReflection(reflection);

    SECTION("resources follow the builder's per-set processing order and carry the right type/binding") {
        REQUIRE(pipelineInfo.resources.size() == 6);

        // Set 0 is emitted as: uniform buffer, storage buffer, storage texture, sampled texture, sampler.
        CHECK(pipelineInfo.resources[0].name == "Params");
        CHECK(pipelineInfo.resources[0].descriptorType == DescriptorType::UniformBuffer);
        CHECK(pipelineInfo.resources[0].binding.descriptorSet == 0u);
        CHECK(pipelineInfo.resources[0].binding.binding == 0u);

        CHECK(pipelineInfo.resources[1].name == "InOut");
        CHECK(pipelineInfo.resources[1].descriptorType == DescriptorType::StorageBuffer);
        CHECK(pipelineInfo.resources[1].binding.binding == 1u);

        CHECK(pipelineInfo.resources[2].name == "u_Output");
        CHECK(pipelineInfo.resources[2].descriptorType == DescriptorType::StorageTexture);

        CHECK(pipelineInfo.resources[3].name == "u_Source");
        CHECK(pipelineInfo.resources[3].descriptorType == DescriptorType::SampledTexture);
        CHECK(pipelineInfo.resources[3].binding.binding == 200u);

        CHECK(pipelineInfo.resources[4].name == "u_SourceSampler");
        CHECK(pipelineInfo.resources[4].descriptorType == DescriptorType::Sampler);

        // Set 1 follows set 0 and carries its own descriptor-set index.
        CHECK(pipelineInfo.resources[5].name == "Globals");
        CHECK(pipelineInfo.resources[5].descriptorType == DescriptorType::UniformBuffer);
        CHECK(pipelineInfo.resources[5].binding.descriptorSet == 1u);
    }

    SECTION("one texture<->sampler pairing is produced per sampled texture") {
        REQUIRE(pipelineInfo.combinedTextureSamplerInfos.size() == 1);

        const auto& pair = pipelineInfo.combinedTextureSamplerInfos.front();
        CHECK(pair.textureBinding.descriptorSet == 0u);
        CHECK(pair.textureBinding.binding == 200u);
        CHECK(pair.samplerBinding.descriptorSet == 0u);
        // The sampler binding is derived from the texture binding via the GL legacy rebasing, so it must
        // differ from the texture binding (otherwise the texture and sampler would collide on a unit).
        CHECK(pair.samplerBinding.binding != pair.textureBinding.binding);
    }

    SECTION("output is symmetric with the render builder for the same descriptor sets") {
        // Compute is the render path minus vertex input, so the resource map and the texture<->sampler
        // pairings must be identical to what buildOpenGLCreateInfoReflection produces for the same sets.
        snap::rhi::reflection::RenderPipelineInfo renderReflection;
        renderReflection.descriptorSetInfos = reflection.descriptorSetInfos;

        const auto renderInfo = snap::rhi::Utils::buildOpenGLCreateInfoReflection(renderReflection);

        CHECK(pipelineInfo.resources == renderInfo.resources);
        CHECK(pipelineInfo.combinedTextureSamplerInfos == renderInfo.combinedTextureSamplerInfos);
    }

    SECTION("an empty reflection yields an empty pipeline info") {
        const auto empty = snap::rhi::Utils::buildOpenGLComputeCreateInfoReflection({});
        CHECK(empty.resources.empty());
        CHECK(empty.combinedTextureSamplerInfos.empty());
    }
}

TEST_CASE("buildOpenGLComputeCreateInfoReflection(SCCStringReflection) uses the reflection's real "
          "texture<->sampler pairings",
          "[utils][reflection][compute][opengl]") {
    namespace refl = snap::rhi::Utils::Reflection;
    using snap::rhi::DescriptorType;

    // Separate texture2D + sampler layout: textures at bindings 0/1/2, samplers at 3/4/5, paired
    // 0<->3 / 1<->4 / 2<->5. The sampler bindings are deliberately NOT texture + 32, so a builder that
    // derived them (yielding 32/33/34) would be caught here.
    const std::string reflectionStr = R"(//SG_REFLECTION_BEGIN(200)
//sampler sampler centerSmp 0:3
//sampler sampler delta1Smp 0:4
//sampler sampler delta2Smp 0:5
//texture texture2D centerTex 0:0:0:3
//texture texture2D delta1Tex 0:1:0:4
//texture texture2D delta2Tex 0:2:0:5
//SG_REFLECTION_END
)";

    const auto reflection = refl::readReflection(reflectionStr);
    const auto pipelineInfo = refl::buildOpenGLComputeCreateInfoReflection(reflection);

    SECTION("pairings are the reflection's real ones, not a texture + 32 derivation") {
        REQUIRE(pipelineInfo.combinedTextureSamplerInfos.size() == 3);
        // The builder must copy the parsed pairings verbatim.
        CHECK(pipelineInfo.combinedTextureSamplerInfos == reflection.textureSamplerIDs);

        for (const auto& pair : pipelineInfo.combinedTextureSamplerInfos) {
            // A derived binding would be textureBinding + 32 (the combined-sampler2D convention); this
            // separate layout pairs them otherwise, so none should match the derivation.
            CHECK(pair.samplerBinding.binding != pair.textureBinding.binding + 32u);
        }

        // texture {set 0, binding 0} is paired with sampler {set 0, binding 3} (its declared binding).
        const auto& pairs = pipelineInfo.combinedTextureSamplerInfos;
        const auto it = std::find_if(pairs.begin(), pairs.end(), [](const auto& pair) {
            return pair.textureBinding.descriptorSet == 0u && pair.textureBinding.binding == 0u;
        });
        REQUIRE(it != pairs.end());
        CHECK(it->samplerBinding.descriptorSet == 0u);
        CHECK(it->samplerBinding.binding == 3u);
    }

    SECTION("resources carry the sampled textures and samplers at their declared bindings") {
        const auto& resources = pipelineInfo.resources;
        const auto hasResource = [&](const std::string& name, DescriptorType type, uint32_t binding) {
            return std::find_if(resources.begin(), resources.end(), [&](const auto& res) {
                       return res.name == name && res.descriptorType == type && res.binding.descriptorSet == 0u &&
                              res.binding.binding == binding;
                   }) != resources.end();
        };
        CHECK(hasResource("centerTex", DescriptorType::SampledTexture, 0u));
        CHECK(hasResource("centerSmp", DescriptorType::Sampler, 3u));
    }
}

TEST_CASE("buildDescriptorSetLayoutCreateInfo preserves reflected descriptor counts", "[utils][reflection][bindless]") {
    // Scalars and fixed arrays pass through; an unbounded runtime array keeps its DescriptorCountUnbounded
    // sentinel and gains the VariableDescriptorCount flag the layout requires for it.
    snap::rhi::reflection::DescriptorSetInfo setInfo;
    setInfo.binding = 0;
    setInfo.samplers.push_back(
        {.name = "uSamplers", .binding = 0, .descriptorCount = snap::rhi::DescriptorCountUnbounded});
    setInfo.storageBuffers.push_back({.name = "OutBuf", .binding = 1}); // scalar (defaults to 1)
    setInfo.sampledTextures.push_back(
        {.name = "uTextures", .binding = 2, .descriptorCount = snap::rhi::DescriptorCountUnbounded});
    setInfo.sampledTextures.push_back({.name = "uFixed", .binding = 3, .descriptorCount = 4});

    const auto layoutInfo =
        snap::rhi::Utils::buildDescriptorSetLayoutCreateInfo(setInfo, /*dynamicUniformBuffers=*/false);
    REQUIRE(layoutInfo.bindings.size() == 4); // sorted by binding number

    CHECK(layoutInfo.bindings[0].isUnboundedArray());
    CHECK(layoutInfo.bindings[0].withVariableDescriptorCount());

    CHECK(layoutInfo.bindings[1].descriptorCount == 1u);
    CHECK_FALSE(layoutInfo.bindings[1].withVariableDescriptorCount());

    CHECK(layoutInfo.bindings[2].isUnboundedArray());
    CHECK(layoutInfo.bindings[2].withVariableDescriptorCount());

    CHECK(layoutInfo.bindings[3].descriptorCount == 4u); // fixed array is not rewritten
    CHECK_FALSE(layoutInfo.bindings[3].withVariableDescriptorCount());
}
