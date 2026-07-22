#include "snap/rhi/backend/noop/BlitCommandEncoder.hpp"
#include "snap/rhi/backend/noop/CommandBuffer.hpp"

namespace snap::rhi::backend::noop {
BlitCommandEncoder::BlitCommandEncoder(snap::rhi::backend::common::Device* device,
                                       snap::rhi::backend::noop::CommandBuffer* commandBuffer)
    : BlitCommandEncoderBase(device, commandBuffer) {}

void BlitCommandEncoder::beginEncoding() {
    onBeginEncoding();
}

void BlitCommandEncoder::beginEncoding([[maybe_unused]] const snap::rhi::PassTimestampWrites& timestampWrites) {
    onBeginEncoding();
}

void BlitCommandEncoder::copyBuffer(snap::rhi::Buffer* /*srcBuffer*/,
                                    snap::rhi::Buffer* /*dstBuffer*/,
                                    std::span<const BufferCopy> /*info*/) {}

void BlitCommandEncoder::copyBufferToTexture(snap::rhi::Buffer* /*srcBuffer*/,
                                             snap::rhi::Texture* /*dstTexture*/,
                                             std::span<const BufferTextureCopy> /*info*/,
                                             snap::rhi::TextureLayout /*dstLayout*/) {}

void BlitCommandEncoder::copyTextureToBuffer(snap::rhi::Texture* /*srcTexture*/,
                                             snap::rhi::Buffer* /*dstBuffer*/,
                                             std::span<const BufferTextureCopy> /*info*/,
                                             snap::rhi::TextureLayout /*srcLayout*/) {}

void BlitCommandEncoder::copyTexture(snap::rhi::Texture* /*srcTexture*/,
                                     snap::rhi::Texture* /*dstTexture*/,
                                     std::span<const TextureCopy> /*info*/,
                                     snap::rhi::TextureLayout /*srcLayout*/,
                                     snap::rhi::TextureLayout /*dstLayout*/) {}

void BlitCommandEncoder::generateMipmaps(snap::rhi::Texture* /*texture*/,
                                         snap::rhi::TextureLayout /*baseLayout*/,
                                         snap::rhi::TextureLayout /*finalLayout*/) {}

void BlitCommandEncoder::endEncoding() {
    onEndEncoding();
}
} // namespace snap::rhi::backend::noop
