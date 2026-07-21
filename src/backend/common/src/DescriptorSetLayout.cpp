#include "snap/rhi/backend/common/DescriptorSetLayout.h"
#include "snap/rhi/common/Throw.h"

#include <algorithm>

namespace snap::rhi::backend::common {
void DescriptorSetLayout::initialize(const uint32_t maxPerSetDescriptors) {
    const auto& bindings = getCreateInfo().bindings;
    perBindingDescriptorOffset.resize(bindings.size());
    // Sum in 64-bit: a wrapped uint32 prefix sum would undersize the storage and defeat the bounds checks (heap OOB).
    uint64_t totalElements = 0;
    size_t lutSize = 0;
    for (size_t idx = 0; idx < bindings.size(); ++idx) {
        perBindingDescriptorOffset[idx] = static_cast<uint32_t>(totalElements);
        lutSize = std::max<size_t>(lutSize, bindings[idx].binding + 1u);
        if (bindings[idx].isUnboundedArray()) {
            // Sized per set (variableDescriptorCount); validated to be last, so no later offset depends on it.
            hasUnboundedTail = true;
            hasArrays = true;
            continue;
        }
        const uint32_t count = bindings[idx].effectiveDescriptorCount();
        totalElements += count;
        hasArrays |= (count > 1);
    }
    if (totalElements > maxPerSetDescriptors) {
        snap::rhi::common::throwException(
            "[SnapRHI] DescriptorSetLayout total descriptor count exceeds the maximum supported per set "
            "(Capabilities::maxPerSetDescriptors, capped at the uint32 packed-index limit)");
    }
    totalDescriptorCount = static_cast<size_t>(totalElements);

    bindingToIndex.resize(std::min<size_t>(lutSize, InvalidBindingIndex));
    std::ranges::fill(bindingToIndex, InvalidBindingIndex); // resize default-constructs to 0, not the sentinel
    for (size_t idx = 0; idx < bindings.size(); ++idx) {
        if (bindings[idx].binding < bindingToIndex.size() && idx < InvalidBindingIndex) {
            bindingToIndex[bindings[idx].binding] = static_cast<uint8_t>(idx);
        }
    }
}

size_t DescriptorSetLayout::findBindingIndexSlow(const uint32_t binding) const {
    const auto& descriptorInfos = getCreateInfo().bindings;

    auto itr = std::lower_bound(descriptorInfos.begin(),
                                descriptorInfos.end(),
                                binding,
                                [](const auto& info, uint32_t binding) { return info.binding < binding; });
    if (itr == descriptorInfos.end()) {
        return InvalidIndex;
    }

    if (itr->binding != binding) {
        return InvalidIndex;
    }

    return itr - descriptorInfos.begin();
}

size_t DescriptorSetLayout::getDescriptorIndex(const uint32_t binding,
                                               const uint32_t arrayElement,
                                               const size_t totalDescriptors) const {
    const size_t bindingIndex = getBindingIndex(binding);
    if (bindingIndex == InvalidIndex) {
        return InvalidIndex;
    }
    const size_t base = static_cast<size_t>(perBindingDescriptorOffset[bindingIndex]);
    // The last binding's block ends at the caller's per-set storage size (an unbounded tail is sized per set).
    const size_t blockEnd = (bindingIndex + 1 < perBindingDescriptorOffset.size()) ?
                                static_cast<size_t>(perBindingDescriptorOffset[bindingIndex + 1]) :
                                totalDescriptors;
    // Compare as a subtraction (blockEnd >= base always) rather than `base + arrayElement >= blockEnd`, so the
    // check can't be defeated by a `base + arrayElement` overflow on 32-bit `size_t` (Android-32 / WASM).
    if (arrayElement >= blockEnd - base) {
        return InvalidIndex;
    }
    return base + arrayElement;
}
} // namespace snap::rhi::backend::common
