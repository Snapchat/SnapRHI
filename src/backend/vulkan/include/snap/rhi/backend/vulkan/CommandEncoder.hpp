#pragma once

#include "snap/rhi/CommandEncoder.h"
#include "snap/rhi/Enums.h"

namespace snap::rhi {
class BlitCommandEncoder;
class RenderCommandEncoder;
class ComputeCommandEncoder;
} // namespace snap::rhi

namespace snap::rhi::backend::common {
class CommandBuffer;
class ResourceResidencySet;
class ValidationLayer;
} // namespace snap::rhi::backend::common

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;

/**
 * @brief Records a timestamp at an encoding-scope boundary.
 *
 * Writes the start (TOP_OF_PIPE) or end (BOTTOM_OF_PIPE) query named by @p timestampWrites. A no-op
 * when no query pool is set or the relevant boundary index is @ref snap::rhi::TimestampWriteUnused.
 */
void writePassBoundaryTimestamp(snap::rhi::backend::vulkan::CommandBuffer* commandBuffer,
                                const snap::rhi::PassTimestampWrites& timestampWrites,
                                bool isStart);

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
class CommandEncoder : public CommandEncoderBase {
public:
    CommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                   snap::rhi::backend::vulkan::CommandBuffer* commandBuffer);
    ~CommandEncoder() override = default;

    void writeTimestamp(snap::rhi::QueryPool* queryPool, uint32_t query) final;
    void pipelineBarrier(snap::rhi::PipelineStageBits srcStageMask,
                         snap::rhi::PipelineStageBits dstStageMask,
                         snap::rhi::DependencyFlags dependencyFlags,
                         std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                         std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                         std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) final;
    void beginDebugGroup(std::string_view label) final;
    void endDebugGroup() final;

protected:
    void onBeginEncoding() noexcept;
    void onEndEncoding() noexcept;

    snap::rhi::backend::vulkan::CommandBuffer* commandBuffer = nullptr;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;
    snap::rhi::backend::common::ResourceResidencySet& resourceResidencySet;
};

using BlitCommandEncoderBase = CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
using RenderCommandEncoderBase = CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
using ComputeCommandEncoderBase = CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
} // namespace snap::rhi::backend::vulkan
