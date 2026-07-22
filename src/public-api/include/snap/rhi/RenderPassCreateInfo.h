//
//  snap::rhi::RenderPassCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include "snap/rhi/common/HashCombine.h"
#include "snap/rhi/common/inplace_vector.h"
#include <memory>
#include <vector>

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/Structs.h"

namespace snap::rhi {

/**
 * @brief Describes a render pass attachment.
 *
 * An attachment describes the format, sample count, and load/store behavior for a render target used by a render pass.
 * Attachment instances are referenced by index from `snap::rhi::SubpassDescription`.
 */
struct AttachmentDescription {
    /// Load operation applied when the attachment is first used.
    snap::rhi::AttachmentLoadOp loadOp = snap::rhi::AttachmentLoadOp::DontCare;
    /// Store operation applied when the attachment is no longer needed.
    snap::rhi::AttachmentStoreOp storeOp = snap::rhi::AttachmentStoreOp::DontCare;

    /// Stencil load operation (only relevant for depth-stencil formats).
    snap::rhi::AttachmentLoadOp stencilLoadOp = snap::rhi::AttachmentLoadOp::DontCare;
    /// Stencil store operation (only relevant for depth-stencil formats).
    snap::rhi::AttachmentStoreOp stencilStoreOp = snap::rhi::AttachmentStoreOp::DontCare;

    /// Pixel format of the attachment.
    PixelFormat format = PixelFormat::R8G8B8A8Unorm;

    /**
     * @brief Sample count for the attachment.
     */
    snap::rhi::SampleCount samples = snap::rhi::SampleCount::Count1;

    /**
     * Specifies the number of autoresolved samples of the texture.
     *
     * The actual attachment can be a non-multisample texture (samples == 1), but the rendering will be done to an
     * intermediate multisample texture managed by the GPU driver. At the end of the render pass, or on the next
     * first usage (e.g., copy, sampling or reading), the GPU resolves the contents of the multisample texture and
     * writes the results into the attachment. The point at which the resolve happens is implementation-defined.
     *
     * @see snap::rhi::Capabilities::isMultiviewMSAAImplicitResolveEnabled
     */
    std::optional<AutoresolvedAttachmentDescription> autoresolvedAttachment;

    /**
     *  Mip level of the texture that the render pass renders into. An attachment always targets exactly one mip
     *  level.
     */
    uint32_t mipLevel = 0;

    /**
     *  Layer index within an array texture that the render pass renders into. Each attachment references a single
     *  mip level and layer.
     */
    uint32_t layer = 0;

    /**
     * @brief Layout the attachment is expected to be in when the render pass begins.
     *
     * The attachment must already be in this layout when the pass starts; the render pass will not transition it
     * implicitly. Use @ref snap::rhi::TextureLayout::Undefined to indicate that the previous contents are not needed
     * (typical when @ref loadOp is @ref snap::rhi::AttachmentLoadOp::Clear or
     * @ref snap::rhi::AttachmentLoadOp::DontCare).
     *
     * @note Backends without an explicit layout concept ignore this field. When left at
     * @ref snap::rhi::TextureLayout::Undefined, backends with a native layout concept will choose a sensible default
     * based on the attachment's format.
     */
    snap::rhi::TextureLayout initialLayout = snap::rhi::TextureLayout::Undefined;

    /**
     * @brief Layout the attachment will be in when the render pass ends.
     *
     * The render pass transitions the attachment into this layout as part of pass exit. Set this to the layout the next
     * consumer of the attachment expects (for example @ref snap::rhi::TextureLayout::ShaderReadOnlyOptimal when the
     * attachment will next be sampled, or @ref snap::rhi::TextureLayout::PresentSrc for swapchain images).
     *
     * @note Backends without an explicit layout concept ignore this field. When left at
     * @ref snap::rhi::TextureLayout::Undefined, backends with a native layout concept will choose a sensible default
     * based on the attachment's format.
     */
    snap::rhi::TextureLayout finalLayout = snap::rhi::TextureLayout::Undefined;

    constexpr friend bool operator==(const AttachmentDescription&, const AttachmentDescription&) noexcept = default;
};

/**
 * @brief Reference to an attachment in `snap::rhi::RenderPassCreateInfo::attachments`.
 */
struct AttachmentReference {
    /**
     * @brief Attachment index.
     *
     * Use `snap::rhi::AttachmentUnused` to indicate that this reference is not used.
     */
    uint32_t attachment = AttachmentUnused;

    /**
     * @brief Layout the attachment is used in while the referencing subpass is active.
     *
     * The attachment must be transitioned into this layout before the subpass runs (typically by the render pass
     * itself, from @ref AttachmentDescription::initialLayout, or by an earlier subpass dependency).
     *
     * When left at @ref snap::rhi::TextureLayout::Undefined, backends with a native layout concept select a default
     * based on whether the attachment is a color or depth/stencil target.
     */
    snap::rhi::TextureLayout layout = snap::rhi::TextureLayout::Undefined;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const AttachmentReference&, const AttachmentReference&) noexcept = default;
};

/**
 * @brief Describes a subpass within a render pass.
 *
 * A subpass declares which attachments are used as color, resolve, and depth/stencil targets.
 * Attachment references index into `snap::rhi::RenderPassCreateInfo::attachments`.
 */
struct SubpassDescription {
    /**
     *  Resolve semantics: each resolve attachment pairs with the color attachment at the same index. Rendering
     *  commands render into the multisample color attachment; at the end of the render pass the GPU resolves its
     *  contents and writes the result into the corresponding single-sample resolve attachment.
     */

    common::inplace_vector<AttachmentReference, MaxColorAttachments> colorAttachments;

    common::inplace_vector<AttachmentReference, MaxColorAttachments> resolveAttachments;

    AttachmentReference depthStencilAttachment;

    /// Resolve target for the depth/stencil attachment. Support is device-dependent.
    AttachmentReference resolveDepthStencilAttachment;

    /**
     * Bitmask of views this subpass renders to for multiview rendering; 0 disables multiview.
     * The number of enabled views must not exceed snap::rhi::Capabilities::maxMultiviewViewCount.
     */
    uint32_t viewMask = 0;

    /**
     * @brief Equality comparison.
     *
     * Compares the active portions of the attachment reference collections along with depth/stencil references and
     * `viewMask`.
     */
    constexpr friend bool operator==(const SubpassDescription&, const SubpassDescription&) noexcept = default;
};

/**
 * @brief Describes a dependency between two subpasses.
 */
struct SubpassDependency {
    uint32_t srcSubpass = 0;
    uint32_t dstSubpass = 0;
    PipelineStageBits srcStageMask = PipelineStageBits::None;
    PipelineStageBits dstStageMask = PipelineStageBits::None;
    AccessFlags srcAccessMask = AccessFlags::None;
    AccessFlags dstAccessMask = AccessFlags::None;
    DependencyFlags dependencyFlags = DependencyFlags::ByRegion;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const SubpassDependency&, const SubpassDependency&) noexcept = default;
};

/**
 * @brief Render pass creation parameters.
 *
 * This structure is an API-agnostic description of render pass state: a list of attachments, subpasses, and explicit
 * subpass dependencies.
 *
 * @note **Depth-stencil constraint:** A render pass only supports a single combined depth-stencil attachment per
 * subpass. When both depth and stencil aspects are needed, they must be provided as a **single attachment** with a
 * combined depth-stencil format (e.g. `PixelFormat::DepthStencil`). Use `AttachmentDescription::stencilLoadOp` /
 * `stencilStoreOp` to control the stencil aspect independently. Separate depth and stencil textures are only
 * supported via dynamic rendering (`RenderingInfo`).
 */
struct RenderPassCreateInfo {
    common::inplace_vector<AttachmentDescription, MaxAttachments> attachments;
    common::inplace_vector<SubpassDescription, MaxSubpasses> subpasses;
    common::inplace_vector<SubpassDependency, MaxDependencies> dependencies;

    /**
     * @brief Equality comparison.
     */
    constexpr friend bool operator==(const RenderPassCreateInfo&, const RenderPassCreateInfo&) noexcept = default;

    /**
     * @brief Returns true if this render pass description is compatible for graphics pipeline reuse with @other.
     *
     * This predicate is intended to answer: "Can I reuse a graphics pipeline created for one render pass description
     * with another render pass description?"
     *
     * Compatibility rules (as implemented):
     * - Attachment, subpass and dependency counts must match.
     * - For each subpass: color and resolve attachment counts must match.
     * - Presence of depth/stencil and resolve depth/stencil attachments must match.
     * - For each referenced attachment within each subpass, `format` and `samples` must match.
     * - For each attachment, `format` must match.
     * - Dependencies must match.
     *
     * Intentionally ignored:
     * - Attachment load/store ops and stencil load/store ops.
     * - Attachment `mipLevel`, `layer`, and `autoresolvedAttachment`.
     *
     * @note This function does not validate that attachment reference indices are within bounds; the caller must ensure
     * all referenced attachment indices are valid.
     */
    [[nodiscard]] constexpr bool isPipelineCompatible(const RenderPassCreateInfo& other) const noexcept {
        if (attachments.size() != other.attachments.size() || subpasses.size() != other.subpasses.size() ||
            dependencies.size() != other.dependencies.size()) {
            return false;
        }

        for (uint32_t subpassIndex = 0; subpassIndex < other.subpasses.size(); ++subpassIndex) {
            const auto& l = subpasses[subpassIndex];
            const auto& r = other.subpasses[subpassIndex];

            if (l.colorAttachments.size() != r.colorAttachments.size()) {
                return false;
            }

            if (l.resolveAttachments.size() != r.resolveAttachments.size()) {
                return false;
            }

            if ((l.depthStencilAttachment.attachment != AttachmentUnused &&
                 r.depthStencilAttachment.attachment == AttachmentUnused) ||
                (r.depthStencilAttachment.attachment != AttachmentUnused &&
                 l.depthStencilAttachment.attachment == AttachmentUnused)) {
                return false;
            }

            if ((l.resolveDepthStencilAttachment.attachment != AttachmentUnused &&
                 r.resolveDepthStencilAttachment.attachment == AttachmentUnused) ||
                (r.resolveDepthStencilAttachment.attachment != AttachmentUnused &&
                 l.resolveDepthStencilAttachment.attachment == AttachmentUnused)) {
                return false;
            }

            for (uint32_t colorIndex = 0; colorIndex < l.colorAttachments.size(); ++colorIndex) {
                const auto& l_id = l.colorAttachments[colorIndex].attachment;
                const auto& r_id = r.colorAttachments[colorIndex].attachment;

                if (attachments[l_id].format != other.attachments[r_id].format) {
                    return false;
                }

                if (attachments[l_id].samples != other.attachments[r_id].samples) {
                    return false;
                }
            }

            for (uint32_t resolveIndex = 0; resolveIndex < l.resolveAttachments.size(); ++resolveIndex) {
                const auto& l_id = l.resolveAttachments[resolveIndex].attachment;
                const auto& r_id = r.resolveAttachments[resolveIndex].attachment;

                if (attachments[l_id].format != other.attachments[r_id].format) {
                    return false;
                }

                if (attachments[l_id].samples != other.attachments[r_id].samples) {
                    return false;
                }
            }

            if (l.depthStencilAttachment.attachment != AttachmentUnused) {
                const auto& l_id = l.depthStencilAttachment.attachment;
                const auto& r_id = r.depthStencilAttachment.attachment;

                if (attachments[l_id].format != other.attachments[r_id].format) {
                    return false;
                }

                if (attachments[l_id].samples != other.attachments[r_id].samples) {
                    return false;
                }
            }

            if (l.resolveDepthStencilAttachment.attachment != AttachmentUnused) {
                const auto& l_id = l.resolveDepthStencilAttachment.attachment;
                const auto& r_id = r.resolveDepthStencilAttachment.attachment;

                if (attachments[l_id].format != other.attachments[r_id].format) {
                    return false;
                }

                if (attachments[l_id].samples != other.attachments[r_id].samples) {
                    return false;
                }
            }
        }

        for (uint32_t attachmentIndex = 0; attachmentIndex < other.attachments.size(); ++attachmentIndex) {
            if (attachments[attachmentIndex].format != other.attachments[attachmentIndex].format) {
                return false;
            }
        }

        for (uint32_t dependencyIndex = 0; dependencyIndex < other.dependencies.size(); ++dependencyIndex) {
            if (dependencies[dependencyIndex] != other.dependencies[dependencyIndex]) {
                return false;
            }
        }

        return true;
    }

    /**
     * @brief Returns true if this render pass description is compatible for framebuffer reuse with @p other.
     *
     * This predicate is intended to answer: "Can I reuse the same attachment set / framebuffer configuration with a
     * different render pass description?"
     *
     * Compatibility rules (as implemented):
     * - Attachment, subpass and dependency counts must match.
     * - For each attachment, `format` and `samples` must match.
     * - Dependencies must match.
     *
     * @note Framebuffer dimensions (width/height/layers) are not represented here and therefore are not checked.
     * @note Attachment `mipLevel` and `layer` are not checked; callers must ensure framebuffer bindings match the
     * intended usage.
     */
    [[nodiscard]] constexpr bool isFramebufferCompatible(const RenderPassCreateInfo& other) const noexcept {
        if (attachments.size() != other.attachments.size() || subpasses.size() != other.subpasses.size() ||
            dependencies.size() != other.dependencies.size()) {
            return false;
        }

        for (uint32_t i = 0; i < other.attachments.size(); ++i) {
            if (attachments[i].format != other.attachments[i].format) {
                return false;
            }

            if (attachments[i].samples != other.attachments[i].samples) {
                return false;
            }
        }

        for (uint32_t i = 0; i < other.dependencies.size(); ++i) {
            if (dependencies[i] != other.dependencies[i]) {
                return false;
            }
        }

        return true;
    }
};

/**
 * Layered and multiview rendering require shader support: for layered rendering the shader selects the destination
 * layer through the shading language's layer output; for multiview rendering the shader reads the active view index
 * through the shading language's view-index input.
 */
} // namespace snap::rhi

namespace std {
template<>
struct hash<snap::rhi::AttachmentDescription> {
    size_t operator()(const snap::rhi::AttachmentDescription& info) const noexcept {
        return snap::rhi::common::hash_combine(static_cast<uint32_t>(info.loadOp),
                                               static_cast<uint32_t>(info.storeOp),
                                               static_cast<uint32_t>(info.stencilLoadOp),
                                               static_cast<uint32_t>(info.stencilStoreOp),
                                               static_cast<uint32_t>(info.format),
                                               static_cast<uint32_t>(info.samples),
                                               static_cast<uint32_t>(info.mipLevel),
                                               static_cast<uint32_t>(info.layer),
                                               static_cast<uint32_t>(info.initialLayout),
                                               static_cast<uint32_t>(info.finalLayout));
    }
};

template<>
struct hash<snap::rhi::AttachmentReference> {
    size_t operator()(const snap::rhi::AttachmentReference& info) const noexcept {
        return snap::rhi::common::hash_combine(info.attachment, static_cast<uint32_t>(info.layout));
    }
};

template<>
struct hash<snap::rhi::SubpassDescription> {
    size_t operator()(const snap::rhi::SubpassDescription& info) const noexcept {
        size_t result = 0;
        for (const auto& attachment : info.colorAttachments) {
            result = snap::rhi::common::hash_combine(result, std::hash<snap::rhi::AttachmentReference>()(attachment));
        }

        for (const auto& attachment : info.resolveAttachments) {
            result = snap::rhi::common::hash_combine(result, std::hash<snap::rhi::AttachmentReference>()(attachment));
        }

        result = snap::rhi::common::hash_combine(
            result, std::hash<snap::rhi::AttachmentReference>()(info.depthStencilAttachment));
        result = snap::rhi::common::hash_combine(
            result, std::hash<snap::rhi::AttachmentReference>()(info.resolveDepthStencilAttachment));

        result = snap::rhi::common::hash_combine(result, info.viewMask);

        return result;
    }
};

template<>
struct hash<snap::rhi::SubpassDependency> {
    size_t operator()(const snap::rhi::SubpassDependency& info) const noexcept {
        return snap::rhi::common::hash_combine(static_cast<uint32_t>(info.srcSubpass),
                                               static_cast<uint32_t>(info.dstSubpass),
                                               static_cast<uint32_t>(info.srcStageMask),
                                               static_cast<uint32_t>(info.dstStageMask),
                                               static_cast<uint32_t>(info.srcAccessMask),
                                               static_cast<uint32_t>(info.dstAccessMask),
                                               static_cast<uint32_t>(info.dependencyFlags));
    }
};

template<>
struct hash<snap::rhi::RenderPassCreateInfo> {
    size_t operator()(const snap::rhi::RenderPassCreateInfo& info) const noexcept {
        size_t result = 0;
        for (const auto& attachment : info.attachments) {
            result = snap::rhi::common::hash_combine(result, std::hash<snap::rhi::AttachmentDescription>()(attachment));
        }

        for (const auto& subpass : info.subpasses) {
            result = snap::rhi::common::hash_combine(result, std::hash<snap::rhi::SubpassDescription>()(subpass));
        }

        for (const auto& dependency : info.dependencies) {
            result = snap::rhi::common::hash_combine(result, std::hash<snap::rhi::SubpassDependency>()(dependency));
        }

        return result;
    }
};
} // namespace std
