//
//  ComputeCommandEncoder.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 12/14/22.
//

#pragma once

#include "snap/rhi/ComputeCommandEncoder.hpp"
#include "snap/rhi/backend/metal/CommandEncoder.hpp"
#include "snap/rhi/backend/metal/Context.h"
#include "snap/rhi/backend/metal/DynamicOffsetsBinder.h"

#include <Metal/Metal.h>

namespace snap::rhi::backend::metal {
class Device;
class CommandBuffer;

class ComputeCommandEncoder final : public ComputeCommandEncoderBase {
public:
    ComputeCommandEncoder(Device* mtlDevice, CommandBuffer* commandBuffer);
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
    void pipelineBarrier(snap::rhi::PipelineStageBits srcStageMask,
                         snap::rhi::PipelineStageBits dstStageMask,
                         snap::rhi::DependencyFlags dependencyFlags,
                         std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                         std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                         std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) override;
    void endEncoding() override;

private:
    Context& context;
    MTLSize threadsPerThreadgroup{};

    DynamicOffsetsBinder dynamicOffsetsBinder{};
};
} // namespace snap::rhi::backend::metal
