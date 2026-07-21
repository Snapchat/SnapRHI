#pragma once

#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/common/Inlining.h"
#include "snap/rhi/common/small_vector.h"

#include <cstdint>
#include <limits>

namespace snap::rhi::backend::common {
class DescriptorSetLayout : public snap::rhi::DescriptorSetLayout {
public:
    static constexpr size_t InvalidIndex = std::numeric_limits<size_t>::max();
    /// `bindingToIndex` sentinel: a gap or an index that does not fit uint8; falls through to the binary search.
    static constexpr uint8_t InvalidBindingIndex = std::numeric_limits<uint8_t>::max();
    static constexpr size_t InlineBindingCapacity = 64u;

    DescriptorSetLayout(snap::rhi::Device* device, const snap::rhi::DescriptorSetLayoutCreateInfo& info)
        : snap::rhi::DescriptorSetLayout(device, info) {
        initialize(device->getCapabilities().maxPerSetDescriptors);
    }

    /// Layout-binding index of @p binding; `InvalidIndex` if unknown.
    SNAP_RHI_ALWAYS_INLINE size_t getBindingIndex(const uint32_t binding) const {
        if (binding < bindingToIndex.size()) {
            const uint32_t index = bindingToIndex[binding];
            if (index != InvalidBindingIndex) {
                return index;
            }
        }
        return findBindingIndexSlow(binding);
    }

    /// Storage index of (binding, arrayElement) into the packed element array; `InvalidIndex` if the binding is
    /// unknown or `arrayElement` is out of the binding's block. @p totalDescriptors is the calling set's storage
    /// size — it bounds the last binding (sized per set for an unbounded tail).
    size_t getDescriptorIndex(uint32_t binding, uint32_t arrayElement, size_t totalDescriptors) const;

    /// Scalar layouts resolve directly (descriptor index == binding index); @p totalDescriptors as in
    /// getDescriptorIndex.
    SNAP_RHI_ALWAYS_INLINE size_t resolve(const uint32_t binding,
                                          const uint32_t arrayElement,
                                          const size_t totalDescriptors) const {
        return (hasArrays || arrayElement > 0) ? getDescriptorIndex(binding, arrayElement, totalDescriptors) :
                                                 getBindingIndex(binding);
    }

    /// The declared layout binding for @p binding. Precondition: the binding exists.
    [[nodiscard]] const snap::rhi::DescriptorSetLayoutBinding& getBinding(const uint32_t binding) const {
        return getCreateInfo().bindings[getBindingIndex(binding)];
    }

    snap::rhi::common::small_vector<uint8_t, InlineBindingCapacity> bindingToIndex;
    snap::rhi::common::small_vector<uint32_t, InlineBindingCapacity> perBindingDescriptorOffset;
    size_t totalDescriptorCount = 0;

    bool hasArrays = false;        ///< true if any binding owns >1 descriptor
    bool hasUnboundedTail = false; ///< last binding is unbounded; sets add their variableDescriptorCount to the total

private:
    size_t findBindingIndexSlow(uint32_t binding) const;
    void initialize(uint32_t maxPerSetDescriptors);
};
} // namespace snap::rhi::backend::common
