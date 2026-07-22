#pragma once

#include "snap/rhi/CommandEncoder.h"
#include "snap/rhi/Enums.h"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/Device.hpp"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"

namespace snap::rhi {
class BlitCommandEncoder;
class RenderCommandEncoder;
class ComputeCommandEncoder;
} // namespace snap::rhi

namespace snap::rhi::backend::noop {
class CommandBuffer;

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
class CommandEncoder : public CommandEncoderBase {
public:
    CommandEncoder(snap::rhi::backend::common::Device* device, snap::rhi::backend::common::CommandBuffer* commandBuffer)
        : CommandEncoderBase(device, commandBuffer),
          commandBuffer(commandBuffer),
          validationLayer(device->getValidationLayer()) {}
    ~CommandEncoder() override = default;

    void writeTimestamp(snap::rhi::QueryPool* /*queryPool*/, uint32_t /*query*/) final {}
    void pipelineBarrier(snap::rhi::PipelineStageBits /*srcStageMask*/,
                         snap::rhi::PipelineStageBits /*dstStageMask*/,
                         snap::rhi::DependencyFlags /*dependencyFlags*/,
                         std::span<const snap::rhi::MemoryBarrierInfo> /*memoryBarriers*/,
                         std::span<const snap::rhi::BufferMemoryBarrierInfo> /*bufferMemoryBarriers*/,
                         std::span<const snap::rhi::TextureMemoryBarrierInfo> /*textureMemoryBarriers*/) final {}
    void beginDebugGroup(std::string_view /*label*/) final {}
    void endDebugGroup() final {}

protected:
    void onBeginEncoding() noexcept {
        snap::rhi::backend::common::onEncoderBegin(commandBuffer, validationLayer, ExpectedType);
    }
    void onEndEncoding() noexcept {
        snap::rhi::backend::common::onEncoderEnd(commandBuffer, validationLayer, ExpectedType);
    }

    snap::rhi::backend::common::CommandBuffer* commandBuffer = nullptr;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;
};

using BlitCommandEncoderBase = CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
using RenderCommandEncoderBase = CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
using ComputeCommandEncoderBase = CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
} // namespace snap::rhi::backend::noop
