#include "snap/rhi/backend/opengl/ComputeCommandEncoder.hpp"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/Utils.hpp"

#include "snap/rhi/backend/opengl/CommandBuffer.hpp"
#include "snap/rhi/backend/opengl/Commands.h"
#include "snap/rhi/backend/opengl/Device.hpp"

#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/ComputePipeline.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/Texture.hpp"
#include "snap/rhi/backend/opengl/DescriptorSet.hpp"

#include <algorithm>
#include <ranges>

namespace snap::rhi::backend::opengl {
ComputeCommandEncoder::ComputeCommandEncoder(snap::rhi::backend::opengl::Device* device,
                                             snap::rhi::backend::opengl::CommandBuffer* commandBuffer)
    : ComputeCommandEncoderBase(device, commandBuffer) {}

void ComputeCommandEncoder::beginEncoding() {
    timestampWrites = {};
    ComputeCommandEncoderBase::onBeginEncoding();
    commandAllocator.allocateCommand<BeginComputePassCmd>();
}

void ComputeCommandEncoder::beginEncoding(const snap::rhi::PassTimestampWrites& passTimestampWrites) {
    ComputeCommandEncoderBase::onBeginEncoding();
    commandAllocator.allocateCommand<BeginComputePassCmd>();
    timestampWrites = passTimestampWrites;
    recordTimestamp(timestampWrites, /*isStart=*/true);
}

void ComputeCommandEncoder::bindDescriptorSet(uint32_t binding,
                                              [[maybe_unused]] snap::rhi::PipelineLayout* pipelineLayout,
                                              snap::rhi::DescriptorSet* descriptorSet,
                                              std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, binding, pipelineLayout, std::span(&descriptorSet, 1), dynamicOffsets)) {
        return;
    }
    assert(descriptorSet);

    BindDescriptorSetCmd* cmd = commandAllocator.allocateCommand<BindDescriptorSetCmd>();
    cmd->binding = binding;
    cmd->descriptorSet = descriptorSet;
    cmd->dynamicOffsetCount = static_cast<uint32_t>(dynamicOffsets.size());
    assert(dynamicOffsets.size() <= cmd->dynamicOffsets.size());
    std::ranges::copy(dynamicOffsets, cmd->dynamicOffsets.begin());

    auto* glDescriptorSet = snap::rhi::backend::common::smart_cast<DescriptorSet>(descriptorSet);
    glDescriptorSet->collectReferences(commandBuffer);
    commandBuffer->preserveInteropTextures(glDescriptorSet->getInteropTextures());
}

void ComputeCommandEncoder::bindDescriptorSets(uint32_t firstBinding,
                                               snap::rhi::PipelineLayout* pipelineLayout,
                                               std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                               std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, firstBinding, pipelineLayout, descriptorSets, dynamicOffsets)) {
        return;
    }
    assert(pipelineLayout != nullptr);
    const auto& setLayouts = pipelineLayout->getCreateInfo().setLayouts;
    size_t offsetsCursor = 0;
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        const size_t setIndex = firstBinding + i;
        assert(setIndex < setLayouts.size());
        const size_t dynCount =
            snap::rhi::backend::common::countDynamicDescriptors(setLayouts[setIndex], descriptorSets[i]);
        assert(offsetsCursor + dynCount <= dynamicOffsets.size());
        auto slice = dynamicOffsets.subspan(offsetsCursor, dynCount);
        offsetsCursor += dynCount;
        bindDescriptorSet(static_cast<uint32_t>(setIndex), pipelineLayout, descriptorSets[i], slice);
    }
    assert(offsetsCursor == dynamicOffsets.size());
}

void ComputeCommandEncoder::bindComputePipeline(snap::rhi::ComputePipeline* pipeline) {
    assert(pipeline);

    BindComputePipelineCmd* cmd = commandAllocator.allocateCommand<BindComputePipelineCmd>();
    cmd->pipeline = pipeline;

    resourceResidencySet.track(pipeline);
}

void ComputeCommandEncoder::dispatch(const uint32_t groupSizeX, const uint32_t groupSizeY, const uint32_t groupSizeZ) {
    DispatchCmd* cmd = commandAllocator.allocateCommand<DispatchCmd>();
    cmd->groupSizeX = groupSizeX;
    cmd->groupSizeY = groupSizeY;
    cmd->groupSizeZ = groupSizeZ;
}

void ComputeCommandEncoder::endEncoding() {
    recordTimestamp(timestampWrites, /*isStart=*/false);
    ComputeCommandEncoderBase::onEndEncoding();
    commandAllocator.allocateCommand<EndComputePassCmd>();
}
} // namespace snap::rhi::backend::opengl
