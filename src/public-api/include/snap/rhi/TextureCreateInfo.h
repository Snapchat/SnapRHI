//
//  TextureCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include "snap/rhi/Enums.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/Structs.h"
#include "snap/rhi/common/HashCombine.h"
#include <compare>

namespace snap::rhi {
/**
 * @brief Component swizzle mapping for a texture view.
 *
 * Allows remapping texture channels (R/G/B/A) when sampling. Swizzle support is reported via
 * `snap::rhi::Capabilities::isTextureFormatSwizzleSupported`.
 */
struct ComponentMapping {
    /// Mapping for the red component.
    ComponentSwizzle r = ComponentSwizzle::R;
    /// Mapping for the green component.
    ComponentSwizzle g = ComponentSwizzle::G;
    /// Mapping for the blue component.
    ComponentSwizzle b = ComponentSwizzle::B;
    /// Mapping for the alpha component.
    ComponentSwizzle a = ComponentSwizzle::A;

    constexpr friend auto operator<=>(const ComponentMapping&, const ComponentMapping&) noexcept = default;
};

/**
 * @brief Default component mapping (identity swizzle: RGBA).
 */
constexpr ComponentMapping DefaultComponentMapping{
    ComponentSwizzle::R, ComponentSwizzle::G, ComponentSwizzle::B, ComponentSwizzle::A};

/**
 * @brief Texture creation parameters.
 *
 * Describes a texture resource (dimensions, type, usage, format, mip levels and MSAA sample count).
 *
 * Constraints:
 * - Cubemap textures require @ref size.width == @ref size.height.
 * - Multisampled textures do not support multiple mip levels.
 * - Supported sample counts vary per format, texture type, and usage; query the per-format capabilities in
 *   `snap::rhi::Capabilities` (e.g. `framebufferSampleCounts`, `sampledTexture2DColorSampleCounts`,
 *   `sampledTexture2DArrayColorSampleCounts`).
 *
 * ## Initial layout
 *
 * A freshly created texture starts in @ref snap::rhi::TextureLayout::Undefined. Its contents are uninitialized and
 * cannot be read until the texture has been written to (for example via @c BlitCommandEncoder::copyBufferToTexture or
 * by being used as a render-pass color/depth attachment).
 *
 * Tracking the current layout of a texture is the **caller's responsibility**:
 * - Before using a texture for an operation that requires a specific layout (sampled in a shader, storage image,
 *   color/depth attachment, copy source/destination, present source, …) the caller must transition it into that
 *   layout. Transitions are issued via @c CommandEncoder::pipelineBarrier, encoded into a render pass's
 *   @c AttachmentDescription::initialLayout / @c finalLayout, or supplied as the @p layout argument to descriptor /
 *   blit operations.
 * - The backend will not transition the texture into a layout on its own behind the caller's back; in particular,
 *   there is no implicit "default" layout applied at texture creation or at the boundary between command buffers.
 *
 * Backends that do not have a native concept of texture layouts ignore the layout fields and treat all transitions as
 * no-ops, so code that correctly tracks layouts is portable across all backends without changes.
 */
struct TextureCreateInfo {
    /**
     * @brief Texture dimensions.
     *
     * For 2D textures, depth is typically 1.
     * For 2D array textures, depth is the array layer count.
     * For 3D textures, depth is the Z dimension.
     *
     * @note By definition, the width and height of a cube texture are the same value.
     */
    Extent3D size{};

    /**
     * @brief Number of mipmap levels.
     */
    uint32_t mipLevels = 1;

    /// Texture dimensionality/type.
    TextureType textureType = TextureType::Texture2D;

    /// Usage flags defining how the texture will be used (sampled, attachment, storage, etc.).
    TextureUsage textureUsage = TextureUsage::None;

    /**
     * @brief Sample count for MSAA.
     *
     * `snap::rhi::SampleCount::Count1` means MSAA is disabled.
     *
     * @note Multisampled textures typically do not support multiple mip levels.
     */
    SampleCount sampleCount = SampleCount::Undefined;

    /// Pixel format of the texture.
    PixelFormat format = PixelFormat::Undefined;

    /**
     * @brief Component swizzle mapping.
     *
     * Used primarily for view-based channel remapping.
     */
    ComponentMapping components = DefaultComponentMapping;

    constexpr friend auto operator<=>(const TextureCreateInfo&, const TextureCreateInfo&) noexcept = default;
};
} // namespace snap::rhi

namespace std {
template<>
struct hash<snap::rhi::TextureCreateInfo> {
    /**
     * @brief Computes a hash for a texture configuration.
     *
     * Intended for use in caches and associative containers.
     */
    size_t operator()(const snap::rhi::TextureCreateInfo& textureInfo) const noexcept {
        return snap::rhi::common::hash_combine(textureInfo.size.width,
                                               textureInfo.size.height,
                                               textureInfo.size.depth,
                                               textureInfo.mipLevels,
                                               static_cast<uint32_t>(textureInfo.components.r),
                                               static_cast<uint32_t>(textureInfo.components.g),
                                               static_cast<uint32_t>(textureInfo.components.b),
                                               static_cast<uint32_t>(textureInfo.components.a),
                                               static_cast<uint32_t>(textureInfo.textureType),
                                               static_cast<uint32_t>(textureInfo.textureUsage),
                                               static_cast<uint32_t>(textureInfo.sampleCount),
                                               static_cast<uint32_t>(textureInfo.format));
    }
};
} // namespace std
