//
//  ComputeCommandEncoder.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 12/6/22.
//

#pragma once

#include "snap/rhi/CommandEncoder.h"

#include <span>

namespace snap::rhi {
class PipelineLayout;

/**
 * @brief Encoder for compute commands.
 *
 * A compute command encoder records compute pipeline state, descriptor bindings, and dispatches into an owning
 * `snap::rhi::CommandBuffer`.
 *
 * ## Typical usage
 * 1) `beginEncoding()`
 * 2) `bindComputePipeline()`
 * 3) `bindDescriptorSet()` (as needed)
 * 4) `dispatch()`
 * 5) `endEncoding()` (inherited from `snap::rhi::CommandEncoder`)
 */
class ComputeCommandEncoder : public snap::rhi::CommandEncoder {
public:
    ComputeCommandEncoder(Device* device, CommandBuffer* commandBuffer);
    ~ComputeCommandEncoder() override = default;

    /**
     * @brief Begins a compute encoding scope.
     *
     * After this call, compute commands can be recorded until `endEncoding()` is called.
     *
     * @note Pipeline and descriptor state bound in a previous encoding scope does not carry over; re-bind all state
     * needed by subsequent dispatches.
     */
    virtual void beginEncoding() = 0;

    /**
     * @brief Begins a compute encoding scope, recording GPU timestamps at its boundaries.
     *
     * @param timestampWrites Timestamp queries to write at the start/end of the scope. A scope with
     * a null @ref PassTimestampWrites::queryPool behaves identically to @ref beginEncoding().
     *
     * On devices without timestamp-query support, @p timestampWrites is ignored.
     */
    virtual void beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) = 0;

    /**
     * @brief Binds a descriptor set to the compute pipeline at a given set index.
     *
     * @param binding Descriptor set index (set number) within the pipeline layout.
     * @param pipelineLayout Pipeline layout the descriptor set will be bound against.
     * Must not be null and must be compatible with the descriptor set's layout
     * as well as with the pipeline that will consume the bound sets.
     * @param descriptorSet Descriptor set to bind. Must not be null.
     * @param dynamicOffsets A span of byte offsets for all dynamic buffers in this set.
     * @warning The size of this span **must exactly match** the total count of dynamic descriptors
     * in the set layout. If the set has 0 dynamic buffers, pass an empty span.
     *
     * @pre `binding < snap::rhi::SupportedLimit::MaxBoundDescriptorSets`
     *
     * @note Passing the pipeline layout explicitly decouples descriptor binding from pipeline binding
     * and allows backends to skip pipeline-derived state tracking.
     */
    virtual void bindDescriptorSet(uint32_t binding,
                                   PipelineLayout* pipelineLayout,
                                   DescriptorSet* descriptorSet,
                                   std::span<const uint32_t> dynamicOffsets) = 0;

    /**
     * @brief Binds multiple descriptor sets in a single call, starting at @p firstBinding.
     *
     * `descriptorSets[i]` is bound to slot `firstBinding + i`. `dynamicOffsets` is the flat
     * concatenation of dynamic offsets across all bound sets in set-index order, then
     * layout-binding order within each set.
     *
     * @param firstBinding First descriptor set slot to bind.
     * @param pipelineLayout Pipeline layout the bindings target. Must not be null and must be compatible with every
     *        descriptor set.
     * @param descriptorSets Descriptor sets to bind. Every entry must be non-null and compatible with its target slot.
     * @param dynamicOffsets Flat array whose size exactly matches the total dynamic-descriptor count of all sets.
     * @pre `firstBinding + descriptorSets.size() <= snap::rhi::SupportedLimit::MaxBoundDescriptorSets` and the
     *      corresponding number of slots in @p pipelineLayout.
     */
    virtual void bindDescriptorSets(uint32_t firstBinding,
                                    PipelineLayout* pipelineLayout,
                                    std::span<DescriptorSet* const> descriptorSets,
                                    std::span<const uint32_t> dynamicOffsets) = 0;

    /**
     * @brief Binds the compute pipeline state.
     *
     * @param pipeline Compute pipeline to bind. Must not be null.
     *
     * @note This must be called before `dispatch()` for the dispatch to have defined behavior.
     */
    virtual void bindComputePipeline(ComputePipeline* pipeline) = 0;

    /**
     * @brief Dispatches compute work.
     *
     * @param groupSizeX Number of workgroups to dispatch in X.
     * @param groupSizeY Number of workgroups to dispatch in Y.
     * @param groupSizeZ Number of workgroups to dispatch in Z.
     *
     * @note The *local* workgroup size (threads-per-threadgroup / local size) is defined by the bound compute pipeline.
     */
    virtual void dispatch(uint32_t groupSizeX, uint32_t groupSizeY, uint32_t groupSizeZ) = 0;

protected:
};
} // namespace snap::rhi
