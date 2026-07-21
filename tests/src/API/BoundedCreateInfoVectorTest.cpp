//
//  BoundedCreateInfoVectorTest.cpp
//  unitest-catch2
//
//  Capacity and behavior tests for inplace_vector / small_vector on CreateInfo fields.
//

#include "snap/rhi/ClearValue.h"
#include "snap/rhi/Compare.hpp"
#include "snap/rhi/DescriptorSetLayoutCreateInfo.h"
#include "snap/rhi/Enums.h"
#include "snap/rhi/FramebufferCreateInfo.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/RenderPipelineCreateInfo.h"
#include "snap/rhi/Structs.h"

#include <algorithm>
#include <catch2/catch.hpp>
#include <functional>
#include <stdexcept>

namespace {

template<typename Container, typename FillFn>
void expectCapacityOverflow(FillFn fillOne) {
    Container container;
    for (std::size_t i = 0; i < container.max_size(); ++i) {
        fillOne(container);
    }
    REQUIRE_THROWS_AS(fillOne(container), std::length_error);
}

bool bindingsSorted(const snap::rhi::DescriptorSetLayoutCreateInfo& info) {
    return std::is_sorted(info.bindings.begin(),
                          info.bindings.end(),
                          [](const snap::rhi::DescriptorSetLayoutBinding& lhs,
                             const snap::rhi::DescriptorSetLayoutBinding& rhs) { return lhs.binding < rhs.binding; });
}

} // namespace

TEST_CASE("Bounded CreateInfo — inplace_vector capacity overflow", "[api][bounded_create_info]") {
    using snap::rhi::common::inplace_vector;

    SECTION("PipelineRenderingCreateInfo::colorAttachmentFormats") {
        expectCapacityOverflow<inplace_vector<snap::rhi::PixelFormat, snap::rhi::MaxColorAttachments>>(
            [](auto& formats) { formats.push_back(snap::rhi::PixelFormat::R8G8B8A8Unorm); });
    }

    SECTION("RenderPipelineCreateInfo::stages") {
        expectCapacityOverflow<
            inplace_vector<snap::rhi::ShaderModule*, static_cast<std::size_t>(snap::rhi::ShaderStage::Count)>>(
            [](auto& stages) { stages.push_back(nullptr); });
    }

    SECTION("FramebufferCreateInfo::attachments") {
        expectCapacityOverflow<inplace_vector<snap::rhi::Texture*, snap::rhi::MaxAttachments>>(
            [](auto& attachments) { attachments.push_back(nullptr); });
    }

    SECTION("RenderingInfo::colorAttachments") {
        expectCapacityOverflow<inplace_vector<snap::rhi::RenderingAttachmentInfo, snap::rhi::MaxColorAttachments>>(
            [](auto& attachments) { attachments.push_back({}); });
    }

    SECTION("RenderPassBeginInfo::clearValues") {
        expectCapacityOverflow<inplace_vector<snap::rhi::ClearValue, snap::rhi::MaxAttachments>>(
            [](auto& clearValues) { clearValues.push_back(snap::rhi::ClearValue{}); });
    }
}

TEST_CASE("DescriptorSetLayoutCreateInfo — small_vector inline to heap", "[api][bounded_create_info]") {
    snap::rhi::DescriptorSetLayoutCreateInfo info;
    REQUIRE(info.bindings.is_small());

    const auto spillCount = snap::rhi::DescriptorSetLayoutBindingsInlineCapacity + 1u;
    for (uint32_t i = 0; i < spillCount; ++i) {
        info.bindings.push_back({
            .binding = i,
            .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
            .stageBits = snap::rhi::ShaderStageBits::VertexShaderBit,
        });
    }

    REQUIRE_FALSE(info.bindings.is_small());
    REQUIRE(info.bindings.size() == spillCount);
    REQUIRE(bindingsSorted(info));

    const snap::rhi::DescriptorSetLayoutCreateInfo copy = info;
    REQUIRE(copy.bindings == info.bindings);
    REQUIRE(std::equal_to<snap::rhi::DescriptorSetLayoutCreateInfo>{}(copy, info));
    REQUIRE(std::hash<snap::rhi::DescriptorSetLayoutCreateInfo>{}(copy) ==
            std::hash<snap::rhi::DescriptorSetLayoutCreateInfo>{}(info));
}

TEST_CASE("DescriptorSetLayoutCreateInfo — bindings must be sorted by binding index", "[api][bounded_create_info]") {
    snap::rhi::DescriptorSetLayoutCreateInfo sorted;
    sorted.bindings.push_back({.binding = 0,
                               .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                               .stageBits = snap::rhi::ShaderStageBits::VertexShaderBit});
    sorted.bindings.push_back({.binding = 2,
                               .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                               .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit});
    REQUIRE(bindingsSorted(sorted));

    snap::rhi::DescriptorSetLayoutCreateInfo unsorted;
    unsorted.bindings.push_back({.binding = 2,
                                 .descriptorType = snap::rhi::DescriptorType::SampledTexture,
                                 .stageBits = snap::rhi::ShaderStageBits::FragmentShaderBit});
    unsorted.bindings.push_back({.binding = 0,
                                 .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
                                 .stageBits = snap::rhi::ShaderStageBits::VertexShaderBit});
    REQUIRE_FALSE(bindingsSorted(unsorted));
}
