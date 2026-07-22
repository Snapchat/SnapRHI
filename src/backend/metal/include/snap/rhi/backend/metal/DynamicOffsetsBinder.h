//
//  DynamicOffsetsBinder.h
//  SnapRHI
//
//  Metal-only helper that owns the auxiliary dynamic-offsets buffer state for a render
//  or compute encoder.
//

#pragma once

#include "snap/rhi/Limits.h"
#include "snap/rhi/common/inplace_vector.h"

#include <Metal/Metal.h>
#include <array>
#include <bitset>
#include <cstdint>
#include <span>

namespace snap::rhi {
class PipelineLayout;
} // namespace snap::rhi

namespace snap::rhi::backend::metal {
/**
 * @brief Owns the auxiliary dynamic-offsets buffer payload for one Metal command encoder.
 *
 * @details
 * Metal's `setVertexBytes:` / `setFragmentBytes:` / `setBytes:` overwrite the entire bound
 * slot, so the offsets from every descriptor set that contributes dynamic descriptors must
 * be present in storage and uploaded as a single aggregated payload.
 *
 * Usage:
 * - Call @ref assign once per `bindDescriptorSet`, passing the explicit pipeline layout
 *   and the user-provided per-set offsets. The binder reads the auxiliary slot index from
 *   the layout's Metal-specific layout info and stores the offsets, flagging the set
 *   dirty only when the value actually changes.
 * - Call @ref bind on the active Metal encoder to flush the aggregated payload. If no
 *   @ref assign has modified the stored data since the last @ref bind, @ref bind is a
 *   no-op.
 * - Call @ref clear at encoder begin/end to reset state.
 */
class DynamicOffsetsBinder {
public:
    static constexpr size_t MaxSets = snap::rhi::SupportedLimit::MaxBoundDescriptorSets;
    using Offsets = snap::rhi::common::inplace_vector<uint32_t, snap::rhi::MaxDynamicOffsetsPerDescriptorSet>;

    /**
     * @brief Stores the dynamic offsets for descriptor set @p binding.
     *
     * Reads the auxiliary dynamic-offsets binding slot from
     * `pipelineLayout->getCreateInfo().mtlPipelineLayoutInfo`. Sets the dirty bit for
     * @p binding only when the stored values change.
     */
    void assign(uint32_t binding, snap::rhi::PipelineLayout* pipelineLayout, std::span<const uint32_t> dynamicOffsets);

    /**
     * @brief Uploads the aggregated payload via setVertexBytes:/setFragmentBytes:.
     *
     * No-op when no @ref assign has changed anything since the last @ref bind, or when
     * the active layout has no auxiliary dynamic-offsets slot.
     */
    void bind(id<MTLRenderCommandEncoder> encoder);

    /**
     * @brief Compute-encoder overload; uploads via setBytes:.
     */
    void bind(id<MTLComputeCommandEncoder> encoder);

    /**
     * @brief Resets all state; intended for encoder begin/end.
     */
    void clear();

private:
    std::array<Offsets, MaxSets> perSet{};
    std::bitset<MaxSets> dirty;
    uint32_t auxiliaryBinding = snap::rhi::Undefined;
};
} // namespace snap::rhi::backend::metal
