#pragma once

#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/Limits.h"
#include "snap/rhi/backend/vulkan/CommandEncoder.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;
class ComputePipeline;

class ComputeCommandEncoder final : public ComputeCommandEncoderBase {
public:
    ComputeCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                          snap::rhi::backend::vulkan::CommandBuffer* commandBuffer);
    ~ComputeCommandEncoder() final;

    void beginEncoding() final;
    void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) final;
    void bindDescriptorSet(uint32_t binding,
                           snap::rhi::PipelineLayout* pipelineLayout,
                           snap::rhi::DescriptorSet* descriptorSet,
                           std::span<const uint32_t> dynamicOffsets) final;
    void bindDescriptorSets(uint32_t firstBinding,
                            snap::rhi::PipelineLayout* pipelineLayout,
                            std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                            std::span<const uint32_t> dynamicOffsets) final;
    void bindComputePipeline(snap::rhi::ComputePipeline* pipeline) final;
    void dispatch(const uint32_t groupSizeX, const uint32_t groupSizeY, const uint32_t groupSizeZ) final;
    void endEncoding() final;

private:
    snap::rhi::PassTimestampWrites timestampWrites{};
};
} // namespace snap::rhi::backend::vulkan
