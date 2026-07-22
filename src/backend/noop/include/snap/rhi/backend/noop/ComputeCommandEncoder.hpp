#pragma once

#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/backend/noop/CommandEncoder.hpp"

namespace snap::rhi::backend::noop {
class CommandBuffer;

class ComputeCommandEncoder final : public ComputeCommandEncoderBase {
public:
    ComputeCommandEncoder(snap::rhi::backend::common::Device* device,
                          snap::rhi::backend::noop::CommandBuffer* commandBuffer);
    ~ComputeCommandEncoder() override = default;

    void beginEncoding() override;
    void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) override;
    void bindDescriptorSet(uint32_t binding,
                           snap::rhi::PipelineLayout* pipelineLayout,
                           snap::rhi::DescriptorSet* descriptorSet,
                           std::span<const uint32_t> dynamicOffsets) override;
    void bindDescriptorSets(uint32_t firstBinding,
                            snap::rhi::PipelineLayout* pipelineLayout,
                            std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                            std::span<const uint32_t> dynamicOffsets) override;
    void bindComputePipeline(snap::rhi::ComputePipeline* pipeline) override;
    void dispatch(const uint32_t groupSizeX, const uint32_t groupSizeY, const uint32_t groupSizeZ) override;
    void endEncoding() override;
};
} // namespace snap::rhi::backend::noop
