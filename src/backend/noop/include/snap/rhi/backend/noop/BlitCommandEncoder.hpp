#pragma once

#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/backend/noop/CommandEncoder.hpp"

namespace snap::rhi::backend::noop {
class CommandBuffer;

class BlitCommandEncoder final : public BlitCommandEncoderBase {
public:
    BlitCommandEncoder(snap::rhi::backend::common::Device* device,
                       snap::rhi::backend::noop::CommandBuffer* commandBuffer);
    ~BlitCommandEncoder() override = default;

    void beginEncoding() override;
    void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) override;
    void copyBuffer(snap::rhi::Buffer* srcBuffer,
                    snap::rhi::Buffer* dstBuffer,
                    std::span<const BufferCopy> info) override;
    void copyBufferToTexture(snap::rhi::Buffer* srcBuffer,
                             snap::rhi::Texture* dstTexture,
                             std::span<const BufferTextureCopy> info,
                             snap::rhi::TextureLayout dstLayout) override;
    void copyTextureToBuffer(snap::rhi::Texture* srcTexture,
                             snap::rhi::Buffer* dstBuffer,
                             std::span<const BufferTextureCopy> info,
                             snap::rhi::TextureLayout srcLayout) override;
    void copyTexture(snap::rhi::Texture* srcTexture,
                     snap::rhi::Texture* dstTexture,
                     std::span<const TextureCopy> info,
                     snap::rhi::TextureLayout srcLayout,
                     snap::rhi::TextureLayout dstLayout) override;
    void generateMipmaps(snap::rhi::Texture* texture,
                         snap::rhi::TextureLayout baseLayout,
                         snap::rhi::TextureLayout finalLayout) override;
    void endEncoding() override;
};
} // namespace snap::rhi::backend::noop
