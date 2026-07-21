#include "snap/rhi/DescriptorSet.hpp"

#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/common/SafetyChecks.h"
#include "snap/rhi/common/Throw.h"

#include <algorithm>

namespace snap::rhi {
DescriptorSet::DescriptorSet(Device* device, const DescriptorSetCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::DescriptorSet), info(info) {
    if (info.descriptorSetLayout == nullptr) {
        snap::rhi::common::throwException("[SnapRHI] DescriptorSetCreateInfo::descriptorSetLayout must not be null");
    }
    if (info.descriptorPool == nullptr) {
        snap::rhi::common::throwException("[SnapRHI] DescriptorSetCreateInfo::descriptorPool must not be null");
    }
    if (info.descriptorSetLayout->getDevice() != device || info.descriptorPool->getDevice() != device) {
        snap::rhi::common::throwException(
            "[SnapRHI] DescriptorSetCreateInfo resources must belong to the creating device");
    }
    if constexpr (snap::rhi::common::enableSlowSafetyChecks()) {
        if (info.descriptorPool != nullptr) {
            const auto& bindings = info.descriptorSetLayout->getCreateInfo().bindings;
            const bool anyPostBindUpdate = std::any_of(
                bindings.begin(), bindings.end(), [](const auto& binding) { return binding.withPostBindUpdate(); });
            const bool poolAllowsPostBindUpdate = static_cast<bool>(
                info.descriptorPool->getCreateInfo().flags & snap::rhi::DescriptorPoolCreateFlags::PostBindUpdate);
            if (anyPostBindUpdate && !poolAllowsPostBindUpdate) {
                snap::rhi::common::throwException(
                    "[SnapRHI] DescriptorSet whose layout has a PostBindUpdate binding must be allocated from a "
                    "DescriptorPool created with DescriptorPoolCreateFlags::PostBindUpdate");
            }

            if (info.variableDescriptorCount > 0 &&
                std::none_of(
                    bindings.begin(), bindings.end(), [](const auto& binding) { return binding.isUnboundedArray(); })) {
                snap::rhi::common::throwException(
                    "[SnapRHI] DescriptorSetCreateInfo::variableDescriptorCount is only valid for a layout with an "
                    "unbounded (DescriptorCountUnbounded) array binding");
            }
        }
    }
}
} // namespace snap::rhi
