#include "snap/rhi/backend/vulkan/ComputeCommandEncoder.h"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/ComputePipeline.h"
#include "snap/rhi/backend/vulkan/DescriptorSet.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/PipelineLayout.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"

namespace snap::rhi::backend::vulkan {
ComputeCommandEncoder::ComputeCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                                             snap::rhi::backend::vulkan::CommandBuffer* commandBuffer)
    : ComputeCommandEncoderBase(vkDevice, commandBuffer) {}

ComputeCommandEncoder::~ComputeCommandEncoder() {}

void ComputeCommandEncoder::beginEncoding() {
    timestampWrites = {};
    ComputeCommandEncoderBase::onBeginEncoding();
}

void ComputeCommandEncoder::beginEncoding(const snap::rhi::PassTimestampWrites& passTimestampWrites) {
    timestampWrites = passTimestampWrites;
    ComputeCommandEncoderBase::onBeginEncoding();
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/true);
}

void ComputeCommandEncoder::bindDescriptorSet(uint32_t binding,
                                              snap::rhi::PipelineLayout* pipelineLayout,
                                              snap::rhi::DescriptorSet* descriptorSet,
                                              std::span<const uint32_t> dynamicOffsets) {
    bindDescriptorSets(binding, pipelineLayout, std::span(&descriptorSet, 1), dynamicOffsets);
}

void ComputeCommandEncoder::bindDescriptorSets(uint32_t firstBinding,
                                               snap::rhi::PipelineLayout* pipelineLayout,
                                               std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                               std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, firstBinding, pipelineLayout, descriptorSets, dynamicOffsets)) {
        return;
    }
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    auto* vkLayout = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::PipelineLayout>(pipelineLayout);

    std::array<VkDescriptorSet, snap::rhi::SupportedLimit::MaxBoundDescriptorSets> vkSets{};
    assert(descriptorSets.size() <= vkSets.size());
    assert(firstBinding <= vkSets.size() - descriptorSets.size());
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        auto* vkDescriptorSet =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::DescriptorSet>(descriptorSets[i]);
        vkDescriptorSet->prepareForBind(vkCmdBuffer);
        vkSets[i] = vkDescriptorSet->getVkDescriptorSet();
    }

    vkCmdBindDescriptorSets(vkCmdBuffer->getCommandBuffer(),
                            VK_PIPELINE_BIND_POINT_COMPUTE,
                            vkLayout->getPipelineLayout(),
                            firstBinding,
                            static_cast<uint32_t>(descriptorSets.size()),
                            vkSets.data(),
                            static_cast<uint32_t>(dynamicOffsets.size()),
                            dynamicOffsets.empty() ? nullptr : dynamicOffsets.data());
}

void ComputeCommandEncoder::bindComputePipeline(snap::rhi::ComputePipeline* pipeline) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();
    auto* vkPipeline = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::ComputePipeline>(pipeline);

    vkCmdBindPipeline(vkCommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, vkPipeline->getVkPipeline());
    resourceResidencySet.track(vkPipeline);
}

void ComputeCommandEncoder::dispatch(const uint32_t groupSizeX, const uint32_t groupSizeY, const uint32_t groupSizeZ) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    vkCmdDispatch(vkCmdBuffer->getCommandBuffer(), groupSizeX, groupSizeY, groupSizeZ);
}

void ComputeCommandEncoder::endEncoding() {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/false);
    ComputeCommandEncoderBase::onEndEncoding();
}
} // namespace snap::rhi::backend::vulkan
