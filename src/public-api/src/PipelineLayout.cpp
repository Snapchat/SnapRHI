#include "snap/rhi/PipelineLayout.hpp"

#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/common/Throw.h"

namespace snap::rhi {
PipelineLayout::PipelineLayout(Device* device, const PipelineLayoutCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::PipelineLayout),
      setLayoutPointers(info.setLayouts.begin(), info.setLayouts.end()),
      info(info) {
    if (info.setLayouts.size() > snap::rhi::SupportedLimit::MaxBoundDescriptorSets) {
        snap::rhi::common::throwException(
            "[SnapRHI] PipelineLayoutCreateInfo::setLayouts exceeds MaxBoundDescriptorSets");
    }
    for (const auto* setLayout : info.setLayouts) {
        if (setLayout == nullptr) {
            snap::rhi::common::throwException("[SnapRHI] PipelineLayoutCreateInfo::setLayouts must not contain null");
        }
        if (setLayout->getDevice() != device) {
            snap::rhi::common::throwException(
                "[SnapRHI] PipelineLayoutCreateInfo::setLayouts must belong to the creating device");
        }
    }
    this->info.setLayouts = setLayoutPointers;
}
} // namespace snap::rhi
