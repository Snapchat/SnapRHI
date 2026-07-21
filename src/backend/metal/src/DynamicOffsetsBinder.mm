#include "snap/rhi/backend/metal/DynamicOffsetsBinder.h"

#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/metal/PipelineLayoutInfo.h"

#include <cassert>

namespace snap::rhi::backend::metal {
namespace {
using Offsets = DynamicOffsetsBinder::Offsets;
using Aggregated =
    std::array<uint32_t,
               snap::rhi::SupportedLimit::MaxBoundDescriptorSets * snap::rhi::MaxDynamicOffsetsPerDescriptorSet>;

size_t aggregate(const std::array<Offsets, snap::rhi::SupportedLimit::MaxBoundDescriptorSets>& perSet,
                 Aggregated& out) {
    size_t n = 0;
    for (const auto& set : perSet) {
        for (uint32_t v : set) {
            out[n++] = v;
        }
    }
    return n;
}
} // namespace

void DynamicOffsetsBinder::assign(uint32_t binding,
                                  snap::rhi::PipelineLayout* pipelineLayout,
                                  std::span<const uint32_t> dynamicOffsets) {
    assert(binding < MaxSets);
    assert(pipelineLayout != nullptr);

    const auto& mtlLayoutInfo = pipelineLayout->getCreateInfo().mtlPipelineLayoutInfo;
    const uint32_t nextAuxiliaryBinding =
        mtlLayoutInfo ? mtlLayoutInfo->auxiliaryDynamicOffsetsBinding : snap::rhi::Undefined;
    if (nextAuxiliaryBinding != auxiliaryBinding) {
        auxiliaryBinding = nextAuxiliaryBinding;
        // Aux slot changed: every previously-bound set's payload must be re-uploaded to the new slot.
        dirty.set();
    }

    Offsets next{dynamicOffsets.begin(), dynamicOffsets.end()};
    if (perSet[binding] != next) {
        perSet[binding] = std::move(next);
        dirty.set(binding);
    }
}

void DynamicOffsetsBinder::bind(id<MTLRenderCommandEncoder> encoder) {
    if (!dirty.any() || auxiliaryBinding == snap::rhi::Undefined) {
        return;
    }

    Aggregated buf{};
    const size_t n = aggregate(perSet, buf);
    if (n != 0) {
        const size_t lengthBytes = n * sizeof(uint32_t);
        [encoder setVertexBytes:buf.data() length:lengthBytes atIndex:auxiliaryBinding];
        [encoder setFragmentBytes:buf.data() length:lengthBytes atIndex:auxiliaryBinding];
    }
    dirty.reset();
}

void DynamicOffsetsBinder::bind(id<MTLComputeCommandEncoder> encoder) {
    if (!dirty.any() || auxiliaryBinding == snap::rhi::Undefined) {
        return;
    }

    Aggregated buf{};
    const size_t n = aggregate(perSet, buf);
    if (n != 0) {
        [encoder setBytes:buf.data() length:n * sizeof(uint32_t) atIndex:auxiliaryBinding];
    }
    dirty.reset();
}

void DynamicOffsetsBinder::clear() {
    for (auto& set : perSet) {
        set.clear();
    }
    dirty.reset();
    auxiliaryBinding = snap::rhi::Undefined;
}
} // namespace snap::rhi::backend::metal
