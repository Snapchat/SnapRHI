//
//  RenderCommandEncoder.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <cstdint>

#include "snap/rhi/ClearValue.h"
#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/Structs.h"
#include <span>

#include "snap/rhi/CommandEncoder.h"
#include <functional>
#include <string_view>

namespace snap::rhi {
class Device;
class CommandBuffer;
class RenderPipeline;
class Buffer;
class Framebuffer;
class Texture;
class Sampler;
class DescriptorSet;
class PipelineLayout;

/**
 * @brief Encoder used to record graphics (render) commands into a `snap::rhi::CommandBuffer`.
 *
 * A RenderCommandEncoder is created by a `snap::rhi::CommandBuffer` and is used to record render pass / dynamic
 * rendering commands (binding a render pipeline, binding resources, setting dynamic state, and issuing draw calls).
 *
 * @note The exact validation behavior depends on the enabled validation tags.
 */
class RenderCommandEncoder : public snap::rhi::CommandEncoder {
public:
    RenderCommandEncoder(Device* device, CommandBuffer* commandBuffer);
    ~RenderCommandEncoder() override = default;

    /**
     * @brief Begins an encoding scope using a traditional render pass + framebuffer.
     *
     * @param renderPassBeginInfo Render pass begin parameters (render pass, framebuffer, and clear values).
     *
     * @note If the render pass specifies a load operation of `AttachmentLoadOp::Clear` for an attachment, a
     * corresponding clear value must be provided.
     */
    virtual void beginEncoding(const RenderPassBeginInfo& renderPassBeginInfo) = 0;

    /**
     * @brief Begins an encoding scope using dynamic rendering-style attachments.
     *
     * @param renderingInfo Description of color/depth/stencil attachments, load/store operations, and clear values.
     */
    virtual void beginEncoding(const RenderingInfo& renderingInfo) = 0;

    /**
     * @brief Sets the viewport (and scissor, when applicable) for subsequent draw calls.
     *
     * Backends may also update the scissor rectangle to match the viewport extents.
     *
     * @param viewport Viewport rectangle and depth range.
     */
    virtual void setViewport(const Viewport& viewport) = 0;

    /**
     * @brief Binds a render pipeline for subsequent draw calls.
     *
     * The pipeline defines shader stages and fixed-function render state.
     *
     * @param pipeline Render pipeline to bind. Must not be null.
     */
    virtual void bindRenderPipeline(RenderPipeline* pipeline) = 0;

    /**
     * @brief Binds a descriptor set (resource group) to a specific slot for the current pipeline.
     *
     * @details
     * This binds a collection of resources (textures, samplers, UBOs, SSBOs) to the pipeline
     * so they can be accessed by shaders.
     *
     * ## Handling Dynamic Buffers
     * If the `descriptorSet` layout contains **Dynamic Buffers** (e.g., UniformBufferDynamic),
     * you must provide the specific byte offsets for this draw call via `dynamicOffsets`.
     *
     * ### Offset Ordering Rule
     * The values in `dynamicOffsets` must be strictly ordered as follows:
     * 1. **By Binding Index** (ascending order) defined in the layout.
     * 2. **By Array Element** (ascending order) if the binding is an array.
     *
     * **Example:**
     * - Binding 0: UniformBufferDynamic (Single)
     * - Binding 1: StorageBuffer (Static)
     * - Binding 2: UniformBufferDynamic (Array[2])
     *
     * The `dynamicOffsets` span must contain 3 values in this exact order:
     * `[Offset_Bind0, Offset_Bind2_Elem0, Offset_Bind2_Elem1]`
     *
     * ## Effective Offset
     * Each dynamic offset is added to the base offset recorded in the descriptor write: shaders read the
     * buffer at `descriptorBaseOffset + dynamicOffset`.
     *
     * @param binding The logical slot index to bind this set to.
     * @note Must be less than `snap::rhi::SupportedLimit::MaxBoundDescriptorSets`.
     *
     * @param pipelineLayout Pipeline layout the descriptor set is bound against.
     * @warning Must not be null. Must be compatible with both the descriptor set's layout
     * and the pipeline that will consume the bound sets.
     *
     * @param descriptorSet Pointer to the descriptor set to bind.
     * @warning Must not be null. The set's layout must be compatible with `pipelineLayout`.
     *
     * @param dynamicOffsets A span of byte offsets for all dynamic buffers in this set.
     * @warning The size of this span **must exactly match** the total count of dynamic descriptors
     * in the set layout. If the set has 0 dynamic buffers, pass an empty span.
     *
     * @note Passing the pipeline layout explicitly decouples descriptor binding from pipeline binding
     * and lets backends skip pipeline-derived state tracking.
     */
    virtual void bindDescriptorSet(uint32_t binding,
                                   PipelineLayout* pipelineLayout,
                                   DescriptorSet* descriptorSet,
                                   std::span<const uint32_t> dynamicOffsets) = 0;

    /**
     * @brief Binds multiple descriptor sets in a single call, starting at @p firstBinding.
     *
     * `descriptorSets[i]` is bound to slot `firstBinding + i`. `dynamicOffsets` is the flat
     * concatenation of dynamic offsets for every dynamic descriptor across all bound sets,
     * ordered by set index then by binding/element within each set's layout.
     *
     * @param firstBinding First set slot to bind to.
     * @param pipelineLayout Pipeline layout the bindings target. Must not be null and must be
     *        compatible with every set's layout.
     * @param descriptorSets Descriptor sets to bind. Each entry must be non-null and compatible
     *        with the matching set layout in @p pipelineLayout.
     * @param dynamicOffsets Flat array of dynamic offsets. Its length must equal the sum of
     *        dynamic-descriptor counts across all `descriptorSets`. Pass an empty span if no
     *        bound set has dynamic descriptors.
     * @pre `firstBinding + descriptorSets.size() <= snap::rhi::SupportedLimit::MaxBoundDescriptorSets` and the
     *      corresponding number of slots in @p pipelineLayout.
     */
    virtual void bindDescriptorSets(uint32_t firstBinding,
                                    PipelineLayout* pipelineLayout,
                                    std::span<DescriptorSet* const> descriptorSets,
                                    std::span<const uint32_t> dynamicOffsets) = 0;

    /**
     * @brief Binds multiple vertex buffers starting at the given binding index.
     *
     * Each entry in `buffers` is bound at `firstBinding + i` with the corresponding byte `offsets[i]`.
     *
     * @param firstBinding Index of the first vertex buffer binding slot.
     * @param pipelineLayout Pipeline layout the buffers are bound against.
     * @warning Must not be null. Must match the layout used by the bound render pipeline.
     *
     * @param buffers Vertex buffers to bind.
     * @param offsets Byte offsets into each buffer.
     *
     * @note `offsets.size()` must be greater than or equal to `buffers.size()`.
     * @pre `firstBinding + buffers.size() <= snap::rhi::MaxVertexBuffers`.
     * @note Each buffer should be created with `snap::rhi::BufferUsage::VertexBuffer`.
     */
    virtual void bindVertexBuffers(uint32_t firstBinding,
                                   PipelineLayout* pipelineLayout,
                                   std::span<snap::rhi::Buffer* const> buffers,
                                   std::span<const uint32_t> offsets) = 0;

    /**
     * @brief Convenience overload to bind a single vertex buffer.
     *
     * @param binding Vertex buffer binding slot.
     * @param pipelineLayout Pipeline layout the buffer is bound against.
     * @warning Must not be null. Must match the layout used by the bound render pipeline.
     *
     * @param buffer Vertex buffer to bind. Must not be null.
     * @param offset Byte offset into `buffer`.
     *
     * @note The buffer should be created with `snap::rhi::BufferUsage::VertexBuffer`.
     */
    virtual void bindVertexBuffer(uint32_t binding,
                                  PipelineLayout* pipelineLayout,
                                  snap::rhi::Buffer* buffer,
                                  uint32_t offset) = 0;

    /**
     * @brief Binds an index buffer for indexed drawing.
     *
     * @param indexBuffer Index buffer to bind. Must not be null.
     * @param offset Byte offset into the index buffer.
     * @param indexType Index element type.
     *
     * @note `offset` must be aligned to the index element size; some devices additionally require 4-byte
     * alignment, so use 4-byte-aligned offsets for portable behavior.
     */
    virtual void bindIndexBuffer(Buffer* indexBuffer, uint32_t offset, IndexType indexType) = 0;

    /**
     * @brief Issues a non-indexed draw call.
     *
     * Per-instance vertex attribute fetches read from `(instanceID + baseInstance) / divisor`.
     * Non-zero `baseInstance` requires `Capabilities::isBaseInstanceSupported`.
     *
     * @param vertexCount Number of vertices to draw.
     * @param firstVertex First vertex index within the bound vertex buffers.
     * @param instanceCount Number of instances to draw.
     * @param baseInstance Index of the first instance to draw. Pass 0 for the standard non-ranged behavior.
     */
    virtual void draw(uint32_t vertexCount, uint32_t firstVertex, uint32_t instanceCount, uint32_t baseInstance) = 0;

    /**
     * @brief Issues an indexed draw call.
     *
     * `bindIndexBuffer()` must be called beforehand. See `draw()` for `baseInstance` semantics.
     *
     * @param indexCount Number of indices to draw.
     * @param firstIndex First index within the bound index buffer.
     * @param instanceCount Number of instances to draw.
     * @param baseInstance Index of the first instance to draw. Pass 0 for the standard non-ranged behavior.
     */
    virtual void drawIndexed(uint32_t indexCount,
                             uint32_t firstIndex,
                             uint32_t instanceCount,
                             uint32_t baseInstance) = 0;

    /**
     * @brief Issues a non-indexed draw whose arguments are read by the GPU from a buffer.
     *
     * The buffer must be created with `snap::rhi::BufferUsage::IndirectBuffer`. At `offset`, it must contain a
     * tightly packed argument record of `{vertexCount, instanceCount, firstVertex, firstInstance}` (four
     * `uint32_t`).
     *
     * When the arguments are produced by a compute shader, insert a barrier from `ShaderWrite` to
     * `IndirectCommandRead` before this draw so the writes are visible to the indirect-command fetch.
     *
     * @param argsBuffer Buffer holding the draw arguments. Must not be null.
     * @param offset Byte offset of the argument record within `argsBuffer`. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`. Any stride between packed argument records must likewise be a
     *        multiple of this alignment.
     *
     * @note Only available when `snap::rhi::Capabilities::isIndirectDrawSupported` is true.
     * @note Whether a non-zero `firstInstance` in the args record is honored is reported by
     *       `Capabilities::isIndirectDrawBaseInstanceSupported` (distinct from `isBaseInstanceSupported`,
     *       which applies only to direct draws). Where it is false, set `firstInstance` to 0.
     */
    virtual void drawIndirect(Buffer* argsBuffer, uint64_t offset) = 0;

    /**
     * @brief Issues an indexed draw whose arguments are read by the GPU from a buffer.
     *
     * `bindIndexBuffer()` must be called beforehand. The buffer must be created with
     * `snap::rhi::BufferUsage::IndirectBuffer`. At `offset`, it must contain a tightly packed argument record of
     * `{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance}` — four `uint32_t` plus a signed
     * `int32_t` `vertexOffset`.
     *
     * When the arguments are produced by a compute shader, insert a barrier from `ShaderWrite` to
     * `IndirectCommandRead` before this draw so the writes are visible to the indirect-command fetch.
     *
     * @param argsBuffer Buffer holding the draw arguments. Must not be null.
     * @param offset Byte offset of the argument record within `argsBuffer`. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`. Any stride between packed argument records must likewise be a
     *        multiple of this alignment.
     *
     * @note Only available when `snap::rhi::Capabilities::isIndirectDrawSupported` is true.
     * @note Whether a non-zero `firstInstance` in the args record is honored is reported by
     *       `Capabilities::isIndirectDrawBaseInstanceSupported` (distinct from `isBaseInstanceSupported`,
     *       which applies only to direct draws). Where it is false, set `firstInstance` to 0.
     * @note The index buffer must be bound at offset 0 for indexed indirect draws; the per-draw element
     *       offset comes from the argument record's `firstIndex`, not from the `bindIndexBuffer` offset.
     */
    virtual void drawIndexedIndirect(Buffer* argsBuffer, uint64_t offset) = 0;

    /**
     * @brief Issues @p drawCount non-indexed indirect draws from consecutive argument records in a buffer.
     *
     * Equivalent to calling `drawIndirect()` once per record at `offset + i * stride` (for `i` in
     * `[0, drawCount)`), but expressed as one call so it can be lowered to a single native multi-draw command
     * where available. Each record has the same
     * `{vertexCount, instanceCount, firstVertex, firstInstance}` layout as `drawIndirect()`.
     *
     * @param argsBuffer Buffer holding the argument records. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param offset Byte offset of the first record within `argsBuffer`. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`.
     * @param drawCount Number of records (draws) to issue. A count of 0 records nothing.
     * @param stride Byte distance between consecutive records. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`; for tightly packed records pass the size of one
     *        record (`4 * sizeof(uint32_t)`).
     *
     * @note Only available when `snap::rhi::Capabilities::isMultiDrawIndirectSupported` is true. A non-zero
     *       per-record `firstInstance` follows the same `Capabilities::isIndirectDrawBaseInstanceSupported`
     *       rule as `drawIndirect()`.
     */
    virtual void multiDrawIndirect(Buffer* argsBuffer, uint64_t offset, uint32_t drawCount, uint32_t stride) = 0;

    /**
     * @brief Issues @p drawCount indexed indirect draws from consecutive argument records in a buffer.
     *
     * Indexed analogue of `multiDrawIndirect()`. `bindIndexBuffer()` must be called beforehand. Each record
     * has the same `{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance}` layout as
     * `drawIndexedIndirect()`.
     *
     * @param argsBuffer Buffer holding the argument records. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param offset Byte offset of the first record within `argsBuffer`. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`.
     * @param drawCount Number of records (draws) to issue. A count of 0 records nothing.
     * @param stride Byte distance between consecutive records. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`; for tightly packed records pass the size of one
     *        record (`5 * sizeof(uint32_t)`).
     *
     * @note Only available when `snap::rhi::Capabilities::isMultiDrawIndirectSupported` is true. A non-zero
     *       per-record `firstInstance` follows the same `Capabilities::isIndirectDrawBaseInstanceSupported`
     *       rule as `drawIndexedIndirect()`. The index buffer must be bound at offset 0; per-draw element
     *       offsets come from each record's `firstIndex`.
     */
    virtual void multiDrawIndexedIndirect(Buffer* argsBuffer, uint64_t offset, uint32_t drawCount, uint32_t stride) = 0;

    /**
     * @brief Issues up to @p maxDrawCount non-indexed indirect draws, with the actual draw count read from a GPU
     * buffer.
     *
     * Like `multiDrawIndirect()`, but the number of records to draw is fetched at GPU execution time from
     * @p countBuffer (a single `uint32_t` at @p countOffset) and clamped to @p maxDrawCount. Each argument record
     * has the same `{vertexCount, instanceCount, firstVertex, firstInstance}` layout as `drawIndirect()`.
     *
     * When the count and/or arguments are produced by a compute shader, insert a barrier from `ShaderWrite` to
     * `IndirectCommandRead` before this draw so the writes are visible to the indirect-command fetch.
     *
     * @param argsBuffer Buffer holding the argument records. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param offset Byte offset of the first record within @p argsBuffer. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`.
     * @param countBuffer Buffer holding the `uint32_t` draw count. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param countOffset Byte offset of the count within @p countBuffer. Must be a multiple of 4.
     * @param maxDrawCount Upper bound on the number of records read (sizes the args buffer); the GPU draws
     *        `min(countBuffer[countOffset], maxDrawCount)` records.
     * @param stride Byte distance between consecutive records. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`; for tightly packed records pass `4 * sizeof(uint32_t)`.
     *
     * @note Only available when `snap::rhi::Capabilities::isDrawIndirectCountSupported` is true. There is no
     *       CPU fallback (the count lives on the GPU), so callers must check the capability first. The default
     *       implementation throws `snap::rhi::UnsupportedOperationException`; backends that support it override.
     */
    virtual void multiDrawIndirectCount(Buffer* argsBuffer,
                                        uint64_t offset,
                                        Buffer* countBuffer,
                                        uint64_t countOffset,
                                        uint32_t maxDrawCount,
                                        uint32_t stride);

    /**
     * @brief Issues up to @p maxDrawCount indexed indirect draws, with the actual draw count read from a GPU buffer.
     *
     * Indexed analogue of `multiDrawIndirectCount()`. `bindIndexBuffer()` must be called beforehand. Each record
     * has the same `{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance}` layout as
     * `drawIndexedIndirect()`.
     *
     * @param argsBuffer Buffer holding the argument records. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param offset Byte offset of the first record within @p argsBuffer. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`.
     * @param countBuffer Buffer holding the `uint32_t` draw count. Must be created with
     *        `snap::rhi::BufferUsage::IndirectBuffer`. Must not be null.
     * @param countOffset Byte offset of the count within @p countBuffer. Must be a multiple of 4.
     * @param maxDrawCount Upper bound on the number of records read; the GPU draws
     *        `min(countBuffer[countOffset], maxDrawCount)` records.
     * @param stride Byte distance between consecutive records. Must be a multiple of
     *        `snap::rhi::IndirectArgsOffsetAlignment`; for tightly packed records pass `5 * sizeof(uint32_t)`.
     *
     * @note Only available when `snap::rhi::Capabilities::isDrawIndirectCountSupported` is true. There is no
     *       CPU fallback (the count lives on the GPU), so callers must check the capability first. The index
     *       buffer must be bound at offset 0; per-draw element offsets come from each record's `firstIndex`.
     *       The default implementation throws `snap::rhi::UnsupportedOperationException`; backends that support
     *       it override.
     */
    virtual void multiDrawIndexedIndirectCount(Buffer* argsBuffer,
                                               uint64_t offset,
                                               Buffer* countBuffer,
                                               uint64_t countOffset,
                                               uint32_t maxDrawCount,
                                               uint32_t stride);

    /**
     * @brief Sets depth bias parameters used by rasterization.
     *
     * The effect depends on whether the currently bound pipeline enables depth bias.
     *
     * @param depthBiasConstantFactor Constant depth bias factor.
     * @param depthBiasSlopeFactor Slope-scaled depth bias factor.
     * @param depthBiasClamp Optional clamp for the depth bias.
     *
     * @note Support for depth-bias clamp may be device-dependent (see device capabilities).
     */
    virtual void setDepthBias(float depthBiasConstantFactor, float depthBiasSlopeFactor, float depthBiasClamp) = 0;

    /**
     * @brief Sets the stencil reference value used for stencil testing.
     *
     * @param face Faces affected by the reference value.
     * @param reference Stencil reference value.
     */
    virtual void setStencilReference(StencilFace face, uint32_t reference) = 0;

    /**
     * @brief Sets the constant blend color.
     *
     * The blend constant is used by blend factors that reference a constant color.
     *
     * @param r Red component.
     * @param g Green component.
     * @param b Blue component.
     * @param a Alpha component.
     */
    virtual void setBlendConstants(float r, float g, float b, float a) = 0;

    /**
     * @brief Schedules a custom callback to be executed when the command buffer is executed.
     *
     * This is intended for legacy/debug use. Backends may execute the callback immediately at encode time or later
     * during command buffer playback.
     *
     * @warning **LIFETIME HAZARD**: The user is responsible for keeping the
     * 'callback' object alive until the command buffer has finished execution.
     * SnapRHI DOES NOT copy or own this object. Passing a stack-allocated
     * variable that goes out of scope before GPU execution completes will cause a crash.
     */
    [[deprecated]] virtual void invokeCustomCallback(std::function<void()>* callback) = 0;

protected:
};
} // namespace snap::rhi
