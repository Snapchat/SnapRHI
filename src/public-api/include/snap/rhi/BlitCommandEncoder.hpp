//
//  BlitCommandEncoder.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include "snap/rhi/CommandEncoder.h"
#include "snap/rhi/CopyInfo.h"
#include "snap/rhi/Enums.h"
#include <span>

namespace snap::rhi {

/**
 * @brief Command encoder used to record transfer (blit/copy) operations into a command buffer.
 *
 * Blit encoders are used for GPU-side data movement:
 * - buffer-to-buffer copies
 * - buffer-to-texture uploads
 * - texture-to-buffer readbacks
 * - texture-to-texture copies
 * - mipmap generation
 *
 * ## Thread-safety
 * Not thread-safe. Recording must be externally synchronized and typically happens from a single thread.
 */
class BlitCommandEncoder : public snap::rhi::CommandEncoder {
public:
    BlitCommandEncoder(Device* device, CommandBuffer* commandBuffer);
    ~BlitCommandEncoder() override = default;

    /**
     * @brief Begins a blit encoding scope.
     *
     * Must be called exactly once before recording any blit commands.
     */
    virtual void beginEncoding() = 0;

    /**
     * @brief Begins a blit encoding scope, recording GPU timestamps at its boundaries.
     *
     * @param timestampWrites Timestamp queries to write at the start/end of the scope. A scope with
     * a null @ref PassTimestampWrites::queryPool behaves identically to @ref beginEncoding().
     *
     * Backends that do not support timestamp queries ignore @p timestampWrites.
     */
    virtual void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) = 0;

    /**
     * @brief Copies one or more regions from a source buffer into a destination buffer.
     *
     * @param srcBuffer Buffer providing the source bytes. Must cover all source ranges described by `info`.
     * @param dstBuffer Buffer receiving the copied bytes. Must be large enough to fit all destination ranges described
     *        by `info`.
     * @param info Copy regions expressed in bytes (offsets and sizes) in the source and destination buffers.
     *
     * @note Source and destination buffers may be the same buffer, but regions must not overlap unless the backend
     * explicitly supports it.
     */
    virtual void copyBuffer(snap::rhi::Buffer* srcBuffer,
                            snap::rhi::Buffer* dstBuffer,
                            std::span<const snap::rhi::BufferCopy> info) = 0;

    /**
     * @brief Copies one or more regions from a buffer into a texture (upload).
     *
     * Direct copy/blit/clear/resolve commands access the texture outside of a shader and therefore require the texture
     * to be in a layout that supports the operation. This method takes the destination layout the texture is currently
     * in when the copy executes; the texture must already have been transitioned into this layout by prior commands
     * (e.g. via @ref CommandEncoder::pipelineBarrier or the previous render pass `finalLayout`).
     *
     * For optimal performance the destination should be in @ref snap::rhi::TextureLayout::TransferDstOptimal.
     * @ref snap::rhi::TextureLayout::General is also valid but typically less efficient.
     *
     * @param srcBuffer Buffer containing the texel data to upload (typically a staging/upload buffer).
     * @param dstTexture Texture subresources to receive the uploaded data.
     * @param info Regions describing how bytes in @p srcBuffer map to texture subresources in @p dstTexture.
     * @param dstLayout Layout @p dstTexture must be in for the copy to execute.
     *
     * @note Backends without a native layout concept ignore @p dstLayout.
     * @note Backends may impose alignment requirements. For example, `BufferTextureCopy::bufferOffset` may need to be a
     * multiple of 4 bytes (validated by the implementation).
     * @note When `dstTexture` wraps an external/native texture (interop), implementations may need to preserve it for
     * the duration of the command buffer execution.
     */
    virtual void copyBufferToTexture(snap::rhi::Buffer* srcBuffer,
                                     snap::rhi::Texture* dstTexture,
                                     std::span<const snap::rhi::BufferTextureCopy> info,
                                     snap::rhi::TextureLayout dstLayout) = 0;

    /**
     * @brief Copies one or more regions from a texture into a buffer (readback).
     *
     * Direct copy/blit/clear/resolve commands access the texture outside of a shader and therefore require the texture
     * to be in a layout that supports the operation. This method takes the source layout the texture is currently in
     * when the copy executes.
     *
     * For optimal performance the source should be in @ref snap::rhi::TextureLayout::TransferSrcOptimal.
     * @ref snap::rhi::TextureLayout::General is also valid but typically less efficient.
     *
     * @param srcTexture Texture subresources providing the texel data to read back.
     * @param dstBuffer Buffer receiving the copied texel data (typically a readback buffer).
     * @param info Regions describing how texture subresources in @p srcTexture map to byte ranges in @p dstBuffer.
     * @param srcLayout Layout @p srcTexture must be in for the copy to execute.
     *
     * @note Backends without a native layout concept ignore @p srcLayout.
     * @note Backends may impose alignment requirements. For example, `BufferTextureCopy::bufferOffset` may need to be a
     * multiple of 4 bytes (validated by the implementation).
     * @note When `srcTexture` wraps an external/native texture (interop), implementations may need to preserve it for
     * the duration of the command buffer execution.
     */
    virtual void copyTextureToBuffer(snap::rhi::Texture* srcTexture,
                                     snap::rhi::Buffer* dstBuffer,
                                     std::span<const snap::rhi::BufferTextureCopy> info,
                                     snap::rhi::TextureLayout srcLayout) = 0;

    /**
     * @brief Copies one or more regions from a source texture into a destination texture.
     *
     * Direct copy/blit/clear/resolve commands access both textures outside of a shader and therefore require each
     * texture to be in a layout that supports the operation. Pass the current layout of each texture.
     *
     * For optimal performance use @ref snap::rhi::TextureLayout::TransferSrcOptimal and
     * @ref snap::rhi::TextureLayout::TransferDstOptimal. @ref snap::rhi::TextureLayout::General is also valid for both
     * sides.
     *
     * @param srcTexture Texture subresources providing the source texels.
     * @param dstTexture Texture subresources receiving the copied texels.
     * @param info Copy regions describing which areas/subresources are copied.
     * @param srcLayout Layout @p srcTexture must be in for the copy to execute.
     * @param dstLayout Layout @p dstTexture must be in for the copy to execute.
     *
     * @note Backends without a native layout concept ignore @p srcLayout and @p dstLayout.
     * @note When either texture wraps an external/native texture (interop), implementations may need to preserve it
     * for the duration of the command buffer execution.
     */
    virtual void copyTexture(snap::rhi::Texture* srcTexture,
                             snap::rhi::Texture* dstTexture,
                             std::span<const snap::rhi::TextureCopy> info,
                             snap::rhi::TextureLayout srcLayout,
                             snap::rhi::TextureLayout dstLayout) = 0;

    /**
     * @brief Generates mipmaps for a texture.
     *
     * Mipmap generation walks the mip chain, blitting each smaller mip from the previous, larger one. Each step uses
     * @ref snap::rhi::TextureLayout::TransferSrcOptimal for the source mip and
     * @ref snap::rhi::TextureLayout::TransferDstOptimal for the destination mip; the implementation transitions
     * subresources between the two internally as it advances. The caller does not need to specify the layout of every
     * mip — only the seed mip (mip 0), which holds the source data, has a meaningful pre-existing layout. The other
     * mips are overwritten before being read, so their incoming layout is treated as undefined.
     *
     * @param texture Texture to generate mipmaps for.
     * @param baseLayout Layout that mip 0 of @p texture is in when @c generateMipmaps is called. The implementation
     *                   transitions mip 0 from this layout to the internal working layout before reading it. Use the
     *                   layout the most recent write to mip 0 left it in (for example,
     *                   @ref snap::rhi::TextureLayout::TransferDstOptimal right after an upload, or
     *                   @ref snap::rhi::TextureLayout::ColorAttachmentOptimal right after a render pass that drew into
     *                   mip 0).
     * @param finalLayout Layout the entire texture (all mip levels) should be left in after mipmap generation
     *                    completes. Set to the layout the next consumer expects (commonly
     *                    @ref snap::rhi::TextureLayout::ShaderReadOnlyOptimal).
     *
     * @warning The texture must have `mipLevels > 1`.
     *
     * @note Mipmap generation usually requires that the format is filterable. Implementations select a linear filter
     * only if the format reports `FormatFeatures::SampledFilterLinear`; otherwise nearest filtering is used.
     * @note When `texture` wraps an external/native texture (interop), implementations may need to preserve it for
     * the duration of the command buffer execution.
     * @note Backends without a native layout concept ignore @p baseLayout and @p finalLayout.
     */
    virtual void generateMipmaps(snap::rhi::Texture* texture,
                                 snap::rhi::TextureLayout baseLayout,
                                 snap::rhi::TextureLayout finalLayout) = 0;

protected:
};
} // namespace snap::rhi
