#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/Capabilities.h"
#include "snap/rhi/Common.h"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/common/SafetyChecks.h"
#include "snap/rhi/common/Throw.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <ranges>

namespace snap::rhi {
DescriptorSetLayout::DescriptorSetLayout(Device* device, const snap::rhi::DescriptorSetLayoutCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::DescriptorSetLayout), info(info) {
    if constexpr (snap::rhi::common::enableSlowSafetyChecks()) {
        const snap::rhi::Capabilities& caps = device->getCapabilities();
        uint32_t maxBindingNumber = 0;
        for (const auto& binding : info.bindings) {
            maxBindingNumber = std::max(maxBindingNumber, binding.binding);
        }
        bool anyPostBindUpdate = false;
        bool anyDynamicBuffer = false;
        for (const auto& binding : info.bindings) {
            if (binding.usesBindless() &&
                !snap::rhi::isBindlessSupported(caps.bindlessSupport, binding.descriptorType)) {
                snap::rhi::common::throwException(
                    "[SnapRHI] DescriptorSetLayout binding uses a descriptor array / binding flags, but the device "
                    "does not support bindless for that descriptor type (Capabilities::bindlessSupport)");
            }
            if (!snap::rhi::areBindingFlagsSupported(caps.bindlessBindingFlags, binding.flags)) {
                snap::rhi::common::throwException(
                    "[SnapRHI] DescriptorSetLayout binding uses DescriptorBindingFlags the device does not support "
                    "(Capabilities::bindlessBindingFlags)");
            }
            if (binding.withVariableDescriptorCount() && binding.binding != maxBindingNumber) {
                snap::rhi::common::throwException("[SnapRHI] DescriptorSetLayout VariableDescriptorCount flag is only "
                                                  "allowed on the binding with the "
                                                  "largest binding number");
            }
            if (binding.isUnboundedArray() && !binding.withVariableDescriptorCount()) {
                snap::rhi::common::throwException(
                    "[SnapRHI] DescriptorSetLayout binding with descriptorCount == DescriptorCountUnbounded requires "
                    "DescriptorBindingFlags::VariableDescriptorCount");
            }
            anyPostBindUpdate = anyPostBindUpdate || binding.withPostBindUpdate();
            anyDynamicBuffer = anyDynamicBuffer ||
                               binding.descriptorType == snap::rhi::DescriptorType::UniformBufferDynamic ||
                               binding.descriptorType == snap::rhi::DescriptorType::StorageBufferDynamic;
        }
        if (anyPostBindUpdate && anyDynamicBuffer) {
            snap::rhi::common::throwException(
                "[SnapRHI] DescriptorSetLayout with a PostBindUpdate binding must not also contain a dynamic-offset "
                "(UniformBufferDynamic / StorageBufferDynamic) binding");
        }

        auto bindings = info.bindings;
        std::ranges::sort(bindings, [](const auto& lhs, const auto& rhs) { return lhs.binding < rhs.binding; });
        bindings.resize(std::unique(bindings.begin(),
                                    bindings.end(),
                                    [](const auto& lhs, const auto& rhs) { return lhs.binding == rhs.binding; }) -
                        bindings.begin());
        if (bindings != info.bindings) {
            snap::rhi::common::throwException(
                "[SnapRHI] DescriptorSetLayout bindings must be sorted by binding index and contain no duplicates");
        }
    }
}
} // namespace snap::rhi
