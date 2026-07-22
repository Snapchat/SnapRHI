#pragma once

#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/backend/vulkan/CommandEncoder.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;

class BlitCommandEncoder final : public BlitCommandEncoderBase {
public:
    BlitCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                       snap::rhi::backend::vulkan::CommandBuffer* commandBuffer);
    ~BlitCommandEncoder() final;

    void beginEncoding() final;
    void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) final;
    void copyBuffer(snap::rhi::Buffer* srcBuffer, snap::rhi::Buffer* dstBuffer, std::span<const BufferCopy> info) final;
    void copyBufferToTexture(snap::rhi::Buffer* srcBuffer,
                             snap::rhi::Texture* dstTexture,
                             std::span<const BufferTextureCopy> info,
                             snap::rhi::TextureLayout dstLayout) final;
    void copyTextureToBuffer(snap::rhi::Texture* srcTexture,
                             snap::rhi::Buffer* dstBuffer,
                             std::span<const BufferTextureCopy> info,
                             snap::rhi::TextureLayout srcLayout) final;
    void copyTexture(snap::rhi::Texture* srcTexture,
                     snap::rhi::Texture* dstTexture,
                     std::span<const TextureCopy> info,
                     snap::rhi::TextureLayout srcLayout,
                     snap::rhi::TextureLayout dstLayout) final;
    void generateMipmaps(snap::rhi::Texture* texture,
                         snap::rhi::TextureLayout baseLayout,
                         snap::rhi::TextureLayout finalLayout) final;
    void endEncoding() final;

private:
    snap::rhi::PassTimestampWrites timestampWrites{};
};
} // namespace snap::rhi::backend::vulkan
