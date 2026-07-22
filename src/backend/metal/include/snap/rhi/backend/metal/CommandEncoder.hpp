#pragma once

#include "snap/rhi/CommandEncoder.h"
#include "snap/rhi/Enums.h"
#include <Metal/Metal.h>
#include <span>

namespace snap::rhi {
class BlitCommandEncoder;
class RenderCommandEncoder;
class ComputeCommandEncoder;
class CommandBuffer;
} // namespace snap::rhi

namespace snap::rhi::backend::common {
class CommandBuffer;
class ResourceResidencySet;
class ValidationLayer;
} // namespace snap::rhi::backend::common

namespace snap::rhi::backend::metal {
class Device;
class CommandBuffer;

/**
 * @brief Maps a SnapRHI query index to a Metal counter sample index.
 *
 * @ref snap::rhi::TimestampWriteUnused maps to @c MTLCounterDontSample so the corresponding boundary
 * is skipped.
 */
NSUInteger toCounterSampleIndex(uint32_t query) API_AVAILABLE(macos(11.0), ios(14.0));

/**
 * @brief Returns the counter sample buffer to attach for @p timestampWrites, or nil.
 *
 * Returns nil when no sampling is requested (null query pool) so callers can fall back to a
 * descriptor-less encoder.
 */
id<MTLCounterSampleBuffer> resolveTimestampSampleBuffer(const snap::rhi::PassTimestampWrites& timestampWrites)
    API_AVAILABLE(macos(11.0), ios(14.0));

constexpr snap::rhi::AccessFlags kBarrierWriteAccessMask =
    snap::rhi::AccessFlags::ShaderWrite | snap::rhi::AccessFlags::ColorAttachmentWrite |
    snap::rhi::AccessFlags::DepthStencilAttachmentWrite | snap::rhi::AccessFlags::TransferWrite |
    snap::rhi::AccessFlags::HostWrite | snap::rhi::AccessFlags::MemoryWrite;

constexpr bool barrierHasWriteAccess(snap::rhi::AccessFlags flags) noexcept {
    return (flags & kBarrierWriteAccessMask) != snap::rhi::AccessFlags::None;
}

/**
 * @brief Returns true when a pipeline barrier carries real memory dependencies that need a native
 * sync call on Metal.
 *
 * Metal has no concept of image layouts, so the layout-transition payload of a Vulkan-style
 * pipelineBarrier is meaningless here. We only need to issue a @c memoryBarrierWithResources /
 * @c memoryBarrierWithScope when the barrier orders a write against subsequent reads/writes — i.e.
 * when there's a global memory barrier, a buffer barrier, or any texture barrier whose access
 * masks indicate a write on either side.
 */
inline bool barrierRequiresNativeSync(
    std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
    std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
    std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) noexcept {
    if (!memoryBarriers.empty() || !bufferMemoryBarriers.empty()) {
        return true;
    }
    for (const auto& b : textureMemoryBarriers) {
        if (barrierHasWriteAccess(b.srcAccessMask) || barrierHasWriteAccess(b.dstAccessMask)) {
            return true;
        }
    }
    return false;
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
class CommandEncoder : public CommandEncoderBase {
public:
    CommandEncoder(snap::rhi::backend::metal::Device* device, snap::rhi::backend::metal::CommandBuffer* commandBuffer);
    ~CommandEncoder() override = default;

    void writeTimestamp(snap::rhi::QueryPool* queryPool, uint32_t query) final;
    void beginDebugGroup(std::string_view label) final;
    void endDebugGroup() final;

protected:
    void onBeginEncoding(const id<MTLCommandEncoder>& newEncoder) noexcept;
    void onEndEncoding() noexcept;

    snap::rhi::backend::metal::CommandBuffer* commandBuffer = nullptr;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;
    snap::rhi::backend::common::ResourceResidencySet& resourceResidencySet;
    id<MTLCommandEncoder> encoder = nil;
};

using BlitCommandEncoderBase = CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
using RenderCommandEncoderBase = CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
using ComputeCommandEncoderBase = CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
} // namespace snap::rhi::backend::metal
