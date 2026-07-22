#include "snap/rhi/backend/noop/ComputeCommandEncoder.hpp"
#include "snap/rhi/backend/noop/CommandBuffer.hpp"

#include <cassert>

namespace snap::rhi::backend::noop {
ComputeCommandEncoder::ComputeCommandEncoder(snap::rhi::backend::common::Device* device,
                                             snap::rhi::backend::noop::CommandBuffer* commandBuffer)
    : ComputeCommandEncoderBase(device, commandBuffer) {}

void ComputeCommandEncoder::beginEncoding() {
    onBeginEncoding();
}

void ComputeCommandEncoder::beginEncoding([[maybe_unused]] const snap::rhi::PassTimestampWrites& timestampWrites) {
    onBeginEncoding();
}

void ComputeCommandEncoder::bindDescriptorSet(uint32_t /*binding*/,
                                              snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                              snap::rhi::DescriptorSet* descriptorSet,
                                              std::span<const uint32_t> /*dynamicOffsets*/) {
    assert(descriptorSet);
}

void ComputeCommandEncoder::bindDescriptorSets(uint32_t /*firstBinding*/,
                                               snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                               std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                               std::span<const uint32_t> /*dynamicOffsets*/) {
    for ([[maybe_unused]] auto* ds : descriptorSets) {
        assert(ds);
    }
}

void ComputeCommandEncoder::bindComputePipeline(snap::rhi::ComputePipeline* pipeline) {
    assert(pipeline);
}

void ComputeCommandEncoder::dispatch(const uint32_t /*groupSizeX*/,
                                     const uint32_t /*groupSizeY*/,
                                     const uint32_t /*groupSizeZ*/) {}

void ComputeCommandEncoder::endEncoding() {
    onEndEncoding();
}
} // namespace snap::rhi::backend::noop
