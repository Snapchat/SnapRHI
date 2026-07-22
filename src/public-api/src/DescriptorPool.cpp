#include "snap/rhi/DescriptorPool.hpp"

#include "snap/rhi/Capabilities.h"
#include "snap/rhi/Common.h"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/common/SafetyChecks.h"
#include "snap/rhi/common/Throw.h"

namespace snap::rhi {
DescriptorPool::DescriptorPool(Device* device, const DescriptorPoolCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::DescriptorPool), info(info) {
    if constexpr (snap::rhi::common::enableSlowSafetyChecks()) {
        if (static_cast<bool>(info.flags & snap::rhi::DescriptorPoolCreateFlags::PostBindUpdate) &&
            !snap::rhi::areBindingFlagsSupported(device->getCapabilities().bindlessBindingFlags,
                                                 snap::rhi::DescriptorBindingFlags::PostBindUpdate)) {
            snap::rhi::common::throwException(
                "[SnapRHI] DescriptorPool created with DescriptorPoolCreateFlags::PostBindUpdate, but the device does "
                "not support post-bind updates (Capabilities::bindlessBindingFlags)");
        }
    }
}
} // namespace snap::rhi
