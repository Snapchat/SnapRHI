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

namespace snap::rhi::backend::opengl {
class Device;
class CommandBuffer;
class CommandAllocator;

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
class CommandEncoder : public CommandEncoderBase {
public:
    CommandEncoder(snap::rhi::backend::opengl::Device* device,
                   snap::rhi::backend::opengl::CommandBuffer* commandBuffer);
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

    /**
     * @brief Records a deferred timestamp write for the start/end boundary of the current scope.
     *
     * No-op when @p writes has no query pool or the relevant boundary index is
     * @ref snap::rhi::TimestampWriteUnused. The write executes (via @c glQueryCounter) when the
     * command buffer is replayed.
     */
    void recordTimestamp(const snap::rhi::PassTimestampWrites& writes, bool isStart);

    snap::rhi::backend::opengl::CommandBuffer* commandBuffer = nullptr;
    snap::rhi::backend::opengl::CommandAllocator& commandAllocator;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;
    snap::rhi::backend::common::ResourceResidencySet& resourceResidencySet;
    snap::rhi::PassTimestampWrites timestampWrites{};
};

using BlitCommandEncoderBase = CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
using RenderCommandEncoderBase = CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
using ComputeCommandEncoderBase = CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
} // namespace snap::rhi::backend::opengl
