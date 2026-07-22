//
//  snap::rhi::FramebufferCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <memory>

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/RenderPassCreateInfo.h"
#include "snap/rhi/common/inplace_vector.h"

namespace snap::rhi {
class RenderPass;
class Texture;

/**
 * @brief Attachment *description* for an imageless framebuffer (see
 * FramebufferCreateInfo::imageless).
 *
 * Describes an attachment slot without binding a texture: any texture later bound at this slot
 * via RenderPassBeginInfo::imagelessAttachments must have been created with exactly this usage,
 * format, type, dimensions and layer count.
 */
struct FramebufferAttachmentImageInfo {
    TextureUsage usage = TextureUsage::None;
    PixelFormat format = PixelFormat::Undefined;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t layerCount = 1;
    /// Type of any texture later bound at this slot.
    TextureType textureType = TextureType::Texture2D;
};

/**
 * @brief Framebuffer creation parameters.
 *
 * A framebuffer binds a @ref snap::rhi::RenderPass to a concrete set of attachment textures and defines the render area
 * dimensions used by render pass encoding.
 *
 * @note **Depth-stencil constraint:** When depth and stencil use the same combined texture (e.g.
 * `D32_SFLOAT_S8_UINT`), that texture must appear **once** in @ref attachments. A combined depth-stencil format
 * counts as a single attachment; listing the same texture twice will cause an attachment count mismatch with the
 * render pass. Separate depth and stencil textures are only supported via dynamic rendering (`RenderingInfo`).
 */
struct FramebufferCreateInfo {
    /**
     * @brief Render pass describing attachment formats, load/store ops, and subpasses.
     *
     * The referenced render pass must outlive the framebuffer and any GPU work that uses it.
     */
    snap::rhi::RenderPass* renderPass = nullptr;

    /**
     * @brief Attachment textures used by the framebuffer.
     *
     * Attachment ordering must match the render pass attachment descriptions:
     * `attachments[i]` corresponds to `renderPass->getCreateInfo().attachments[i]`.
     *
     * @note The framebuffer does not take ownership of the textures.
     */
    snap::rhi::common::inplace_vector<snap::rhi::Texture*, MaxAttachments> attachments{};

    /**
     * @brief Framebuffer width in pixels.
     *
     * Backends use this to define the render area / target extent.
     */
    uint32_t width = 0;

    /**
     * @brief Framebuffer height in pixels.
     *
     * Backends use this to define the render area / target extent.
     */
    uint32_t height = 0;

    /**
     * @brief Create the framebuffer without binding attachment textures (imageless).
     *
     * Requires Capabilities::isImagelessFramebufferSupported. When set, @ref attachments must be
     * empty and @ref attachmentImageInfos describes each attachment slot instead; the concrete
     * textures are supplied per render pass via RenderPassBeginInfo::imagelessAttachments. Lets a
     * single framebuffer be reused across render targets whose backing textures change per frame
     * (no per-configuration framebuffer creation).
     */
    bool imageless = false;

    /**
     * @brief Per-slot attachment descriptions for imageless mode (order matches the render pass
     * attachment descriptions). Ignored unless @ref imageless is set.
     */
    snap::rhi::common::inplace_vector<FramebufferAttachmentImageInfo, MaxAttachments> attachmentImageInfos{};

    /**
     * @brief Number of layers rendered by this framebuffer.
     *
     * - If @ref layers is `1`, the framebuffer targets a *single* layer/slice of each attachment as specified by the
     *   render pass attachment description (`AttachmentDescription::layer`).
     * - If @ref layers is greater than `1`, layered rendering is enabled and the framebuffer targets a contiguous
     *   layer range starting at `AttachmentDescription::layer` with length @ref layers.
     *
     * @note For 2D-array and cubemap textures, layers correspond to array layers / cubemap faces.
     * For 3D textures, depth slices are not addressed as layers: the attachment is treated as a single layer, and
     * layered rendering across depth slices is not supported.
     *
     * @warning All attachment textures must be compatible with this layer count (sufficient array layers/faces).
     */
    uint32_t layers = 1;
};
} // namespace snap::rhi
