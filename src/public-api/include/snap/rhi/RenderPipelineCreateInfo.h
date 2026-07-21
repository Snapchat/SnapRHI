#pragma once

#include "snap/rhi/common/HashCombine.h"
#include "snap/rhi/common/inplace_vector.h"
#include <compare>
#include <cstdint>
#include <optional>
#include <string>

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/VertexAttributeFormat.h"
#include "snap/rhi/opengl/RenderPipelineInfo.h"
#include "snap/rhi/reflection/RenderPipelineInfo.h"

namespace snap::rhi {
class ShaderModule;
class PipelineCache;
class RenderPipeline;
class RenderPass;
class PipelineLayout;

/**
 * @brief Stencil operations and masks for a single face.
 *
 * Selects which operation to apply on each stencil/depth test outcome and which stencil bits are readable/writable.
 */
struct StencilOpState {
    /// Operation applied when the stencil test fails.
    StencilOp failOp = StencilOp::Keep;
    /// Operation applied when both stencil and depth tests pass.
    StencilOp passOp = StencilOp::Keep;
    /// Operation applied when stencil passes but depth fails.
    StencilOp depthFailOp = StencilOp::Keep;

    /// Comparison function used for the stencil test.
    CompareFunction stencilFunc = CompareFunction::Always;

    /// Bitmask selecting the stencil bits that are compared.
    StencilMask readMask = StencilMask::None;
    /// Bitmask selecting the stencil bits that may be written.
    StencilMask writeMask = StencilMask::None;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const StencilOpState&, const StencilOpState&) noexcept = default;
};

/**
 * @brief Depth/stencil state for a render pipeline.
 */
struct DepthStencilStateCreateInfo {
    /**
     *  If we do not need depth testing, but do need depth writing, we should use all:
     *      - depthFunc = CompareFunction::Always;
     *      - depthTest = true;
     *      - depthWrite = true;
     *
     *  When depth testing is disabled, writes to the depth buffer are also disabled.
     */
    bool depthTest = false;
    /// Enables writing to the depth buffer.
    bool depthWrite = false;
    /// Depth comparison function.
    CompareFunction depthFunc = CompareFunction::Always;

    /// Enables stencil testing.
    bool stencilEnable = false;

    /// Stencil state for front-facing primitives.
    StencilOpState stencilFront;
    /// Stencil state for back-facing primitives.
    StencilOpState stencilBack;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const DepthStencilStateCreateInfo&,
                                      const DepthStencilStateCreateInfo&) noexcept = default;
};

/**
 * @brief Per-attachment color blend state.
 */
struct RenderPipelineColorBlendAttachmentState {
    /// Enables blending for this attachment.
    bool blendEnable = false;

    BlendFactor srcColorBlendFactor = BlendFactor::One;
    BlendFactor dstColorBlendFactor = BlendFactor::Zero;
    BlendOp colorBlendOp = BlendOp::Add;
    BlendFactor srcAlphaBlendFactor = BlendFactor::One;
    BlendFactor dstAlphaBlendFactor = BlendFactor::Zero;
    BlendOp alphaBlendOp = BlendOp::Add;

    /// Color component write mask.
    ColorMask colorWriteMask = ColorMask::None;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const RenderPipelineColorBlendAttachmentState&,
                                      const RenderPipelineColorBlendAttachmentState&) noexcept = default;
};

/**
 * @brief Global color blend state.
 */
struct ColorBlendStateCreateInfo {
    /// Blend state for each color attachment.
    common::inplace_vector<snap::rhi::RenderPipelineColorBlendAttachmentState, MaxColorAttachments>
        colorAttachmentsBlendState;
};

/**
 * @brief Rasterization state.
 */
struct RasterizationStateCreateInfo {
    /// Enables rasterization. When disabled, primitives are discarded.
    bool rasterizationEnabled = false;

    PolygonMode polygonMode = PolygonMode::Fill;
    CullMode cullMode = CullMode::Back;
    Winding windingMode = Winding::CCW;

    /// Enables depth bias when supported by the active backend/device.
    bool depthBiasEnable = false;

    /**
     * Number of user-defined half-spaces that geometry is clipped against. The vertex stage must write a clip
     * distance for each enabled plane. Must be less or equal snap::rhi::Capabilities::maxClipDistances.
     */
    uint32_t clipDistancePlaneCount = 0;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const RasterizationStateCreateInfo&,
                                      const RasterizationStateCreateInfo&) noexcept = default;
};

/**
 * @brief Multisampling state.
 */
struct MultisampleStateCreateInfo {
    /**
     * @brief Sample count.
     *
     * `snap::rhi::SampleCount::Count1` means MSAA is disabled.
     */
    snap::rhi::SampleCount samples = snap::rhi::SampleCount::Count1;

    bool alphaToCoverageEnable = false;
    bool alphaToOneEnable = false;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const MultisampleStateCreateInfo&,
                                      const MultisampleStateCreateInfo&) noexcept = default;
};

/**
 * @brief Description of a single vertex attribute.
 */
struct VertexInputAttributeDescription {
    /**
     * @location is the attribute location.
     * Must be in [0; snap::rhi::Capabilities::maxVertexInputAttributes - 1].
     */
    uint32_t location = Undefined;

    /**
     * @binding is the binding number which this attribute takes its data from.
     * Must be in [0; snap::rhi::Capabilities::maxVertexInputBindings - 1].
     */
    uint32_t binding = 0;

    /**
     * @offset is a byte offset of this attribute relative to the start of an element in the vertex input binding.
     * The @offset value must be a multiple of 4 bytes.
     */
    uint32_t offset = 0;

    VertexAttributeFormat format =
        VertexAttributeFormat::Undefined; // format is the size and type of the vertex attribute data.

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const VertexInputAttributeDescription&,
                                      const VertexInputAttributeDescription&) noexcept = default;
};

/**
 * @brief Description of a single vertex buffer binding.
 */
struct VertexInputBindingDescription {
    /**
     * @binding is the binding number which this attribute takes its data from.
     * Must be in [0; snap::rhi::Capabilities::maxVertexInputBindings - 1].
     */
    uint32_t binding = 0;

    /**
     * @divisor is the number of successive instances that will use the same value of the vertex attribute
     * when instanced rendering is enabled. For example, if the divisor is N,
     * the same vertex attribute will be applied to N successive instances before moving on to the next vertex
     * attribute.
     *
     * The maximum value of divisor is implementation-dependent and can be queried using
     * Capabilities::maxVertexAttribDivisor.
     *
     * A value of 0 is unsupported value.
     */
    uint32_t divisor = 1;

    /**
     * @stride is the distance, in bytes, between the attribute data of two vertices in the buffer.
     * @stride should be at least 1 and must be a multiple of 4 bytes.
     */
    uint32_t stride = Undefined;

    /**
     * If @inputRate is VertexInputRate::Constant, only float attributes always supported.
     * Other attribute format support should be verified with @Capabilities::constantInputRateSupportingBits.
     */
    VertexInputRate inputRate = VertexInputRate::PerVertex;

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const VertexInputBindingDescription&,
                                      const VertexInputBindingDescription&) noexcept = default;
};

/**
 * @brief Input assembly state.
 */
struct InputAssemblyStateCreateInfo {
    Topology primitiveTopology = Topology::Triangles;
    /**
     * @note Primitive restart is not configurable per pipeline: when the device supports it, it is always enabled
     * for indexed draws with non-"list" topologies, and the restart index is the maximum value of the index type
     * (0xFF, 0xFFFF, or 0xFFFFFFFF). Do not rely on disabling it. Query
     * snap::rhi::Capabilities::isPrimitiveRestartIndexEnabled for availability.
     */

    /**
     * @brief Three-way comparison.
     */
    constexpr friend auto operator<=>(const InputAssemblyStateCreateInfo&,
                                      const InputAssemblyStateCreateInfo&) noexcept = default;
};

/**
 * @brief Vertex input state (attributes + buffer bindings).
 */
struct VertexInputStateCreateInfo {
    common::inplace_vector<VertexInputAttributeDescription, MaxVertexAttributes> attributeDescription;
    common::inplace_vector<VertexInputBindingDescription, MaxVertexBuffers> bindingDescription;
};

/**
 * @brief Pipeline rendering state for dynamic rendering.
 *
 * This is used when a backend supports dynamic rendering and `RenderPipelineCreateInfo::renderPass` is null.
 */
struct PipelineRenderingCreateInfo {
    /// Bitmask indicating which views are active for multiview rendering. 0 disables multiview.
    uint32_t viewMask = 0;
    /// Color attachment formats in draw order.
    snap::rhi::common::inplace_vector<snap::rhi::PixelFormat, MaxColorAttachments> colorAttachmentFormats;
    /// Depth attachment format, or `PixelFormat::Undefined` if unused.
    snap::rhi::PixelFormat depthAttachmentFormat = snap::rhi::PixelFormat::Undefined;
    /// Stencil attachment format, or `PixelFormat::Undefined` if unused.
    snap::rhi::PixelFormat stencilAttachmentFormat = snap::rhi::PixelFormat::Undefined;

    /**
     * @brief Equality comparison.
     */
    constexpr friend bool operator==(const PipelineRenderingCreateInfo& l,
                                     const PipelineRenderingCreateInfo& r) noexcept = default;
};

/**
 * @brief Render pipeline creation parameters.
 *
 * This structure describes shader stages and fixed-function state for a graphics pipeline.
 *
 * Render target compatibility:
 * - When using a render pass based backend, set @ref renderPass and @ref subpass.
 * - When using dynamic rendering (when supported), @ref renderPass may be null and attachment formats must be provided
 *   via @ref pipelineRenderingCreateInfo.
 */
struct RenderPipelineCreateInfo {
    PipelineCreateFlags pipelineCreateFlags = PipelineCreateFlags::None;

    /*
     * Each shader module — and the `ShaderLibrary` it was created from — must be alive when the render pipeline is
     * created. Neither is retained by this call.
     */
    snap::rhi::common::inplace_vector<ShaderModule*, static_cast<std::size_t>(ShaderStage::Count)> stages{};
    VertexInputStateCreateInfo vertexInputState{};
    InputAssemblyStateCreateInfo inputAssemblyState{};
    RasterizationStateCreateInfo rasterizationState{};
    MultisampleStateCreateInfo multisampleState{};
    DepthStencilStateCreateInfo depthStencilState{};
    ColorBlendStateCreateInfo colorBlendState{};

    /*
     * The render pass object must be alive
     * as long as any renderpipeline created from it is still in use.
     *
     * A pipeline created against one render pass may be used with another render pass only if the two are
     * compatible. Two render passes are compatible if:
     *
     * - They have the same number of attachments.
     * - The formats of corresponding attachments are identical or compatible.
     * - The number of subpasses is the same.
     * - The formats and sample counts of attachments used in subpasses match.
     * - Subpass dependencies must be the same.
     * - Attachment load/store operations do not have to match. (This allows minor differences in behavior without
     * requiring pipeline recreation.)
     *
     * See snap::rhi::RenderPassCreateInfo::isPipelineCompatible.
     */
    RenderPass* renderPass = nullptr;
    uint32_t subpass = 0;

    /*
     * If DynamicRendering is supported, renderPass may be nullptr, and the user may instead fill in a
     * PipelineRenderingCreateInfo structure.
     */
    PipelineRenderingCreateInfo pipelineRenderingCreateInfo{};

    RenderPipeline* basePipeline = nullptr;
    PipelineCache* pipelineCache = nullptr;
    PipelineLayout* pipelineLayout = nullptr;

    /**
     * @brief Optional OpenGL-specific pipeline metadata.
     *
     * OpenGL configurations require extra information to bind resources correctly.
     * When provided, this data is consumed only by the OpenGL backend.
     */
    std::optional<snap::rhi::opengl::RenderPipelineInfo> glRenderPipelineInfo = std::nullopt;
};
} // namespace snap::rhi

namespace std {
template<>
struct hash<snap::rhi::StencilOpState> {
    size_t operator()(const snap::rhi::StencilOpState& info) const noexcept {
        return snap::rhi::common::hash_combine(
            info.failOp, info.passOp, info.depthFailOp, info.stencilFunc, info.readMask, info.writeMask);
    }
};

template<>
struct hash<snap::rhi::DepthStencilStateCreateInfo> {
    size_t operator()(const snap::rhi::DepthStencilStateCreateInfo& info) const noexcept {
        return snap::rhi::common::hash_combine(info.depthTest,
                                               info.depthWrite,
                                               info.depthFunc,
                                               info.stencilEnable,
                                               std::hash<snap::rhi::StencilOpState>()(info.stencilFront),
                                               std::hash<snap::rhi::StencilOpState>()(info.stencilBack));
    }
};

template<>
struct hash<snap::rhi::RenderPipelineColorBlendAttachmentState> {
    size_t operator()(const snap::rhi::RenderPipelineColorBlendAttachmentState& info) const noexcept {
        return snap::rhi::common::hash_combine(info.blendEnable,
                                               info.srcColorBlendFactor,
                                               info.dstColorBlendFactor,
                                               info.colorBlendOp,
                                               info.srcAlphaBlendFactor,
                                               info.dstAlphaBlendFactor,
                                               info.alphaBlendOp,
                                               info.colorWriteMask);
    }
};

template<>
struct hash<snap::rhi::ColorBlendStateCreateInfo> {
    size_t operator()(const snap::rhi::ColorBlendStateCreateInfo& info) const noexcept {
        size_t result = info.colorAttachmentsBlendState.size();
        for (const auto& attachmentBlendState : info.colorAttachmentsBlendState) {
            result = snap::rhi::common::hash_combine(
                result, std::hash<snap::rhi::RenderPipelineColorBlendAttachmentState>()(attachmentBlendState));
        }
        return result;
    }
};

template<>
struct hash<snap::rhi::RasterizationStateCreateInfo> {
    size_t operator()(const snap::rhi::RasterizationStateCreateInfo& info) const noexcept {
        return snap::rhi::common::hash_combine(info.rasterizationEnabled,
                                               info.polygonMode,
                                               info.cullMode,
                                               info.windingMode,
                                               info.depthBiasEnable,
                                               info.clipDistancePlaneCount);
    }
};

template<>
struct hash<snap::rhi::MultisampleStateCreateInfo> {
    size_t operator()(const snap::rhi::MultisampleStateCreateInfo& info) const noexcept {
        return snap::rhi::common::hash_combine(info.samples, info.alphaToCoverageEnable, info.alphaToOneEnable);
    }
};

template<>
struct hash<snap::rhi::VertexInputAttributeDescription> {
    size_t operator()(const snap::rhi::VertexInputAttributeDescription& info) const noexcept {
        return snap::rhi::common::hash_combine(info.location, info.binding, info.offset, info.format);
    }
};

template<>
struct hash<snap::rhi::VertexInputBindingDescription> {
    size_t operator()(const snap::rhi::VertexInputBindingDescription& info) const noexcept {
        return snap::rhi::common::hash_combine(info.binding, info.divisor, info.stride, info.inputRate);
    }
};

template<>
struct hash<snap::rhi::InputAssemblyStateCreateInfo> {
    size_t operator()(const snap::rhi::InputAssemblyStateCreateInfo& info) const noexcept {
        return snap::rhi::common::hash_combine(0, info.primitiveTopology);
    }
};

template<>
struct hash<snap::rhi::VertexInputStateCreateInfo> {
    size_t operator()(const snap::rhi::VertexInputStateCreateInfo& info) const noexcept {
        size_t result =
            snap::rhi::common::hash_combine(info.bindingDescription.size(), info.attributeDescription.size());
        for (const auto& attribute : info.attributeDescription) {
            result = snap::rhi::common::hash_combine(
                result, std::hash<snap::rhi::VertexInputAttributeDescription>()(attribute));
        }

        for (const auto& binding : info.bindingDescription) {
            result =
                snap::rhi::common::hash_combine(result, std::hash<snap::rhi::VertexInputBindingDescription>()(binding));
        }
        return result;
    }
};

template<>
struct hash<snap::rhi::PipelineRenderingCreateInfo> {
    size_t operator()(const snap::rhi::PipelineRenderingCreateInfo& info) const noexcept {
        size_t result =
            snap::rhi::common::hash_combine(info.viewMask, info.depthAttachmentFormat, info.stencilAttachmentFormat);
        for (uint32_t i = 0; i < info.colorAttachmentFormats.size(); ++i) {
            result = snap::rhi::common::hash_combine(result, info.colorAttachmentFormats[i]);
        }
        return result;
    }
};

template<>
struct hash<snap::rhi::RenderPipelineCreateInfo> {
    size_t operator()(const snap::rhi::RenderPipelineCreateInfo& info) const noexcept {
        size_t result = 0;
        for (auto stage : info.stages) {
            result = snap::rhi::common::hash_combine(result, stage);
        }

        return snap::rhi::common::hash_combine(
            result,
            static_cast<uint32_t>(info.pipelineCreateFlags),
            std::hash<snap::rhi::VertexInputStateCreateInfo>()(info.vertexInputState),
            std::hash<snap::rhi::InputAssemblyStateCreateInfo>()(info.inputAssemblyState),
            std::hash<snap::rhi::RasterizationStateCreateInfo>()(info.rasterizationState),
            std::hash<snap::rhi::MultisampleStateCreateInfo>()(info.multisampleState),
            std::hash<snap::rhi::DepthStencilStateCreateInfo>()(info.depthStencilState),
            std::hash<snap::rhi::ColorBlendStateCreateInfo>()(info.colorBlendState),
            info.renderPass,
            info.subpass,
            info.basePipeline,
            info.pipelineCache);
    }
};
} // namespace std
