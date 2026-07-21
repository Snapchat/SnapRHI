#pragma once

#include "snap/rhi/backend/common/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;

class DescriptorSetLayout final : public snap::rhi::backend::common::DescriptorSetLayout {
public:
    explicit DescriptorSetLayout(Device* device, const snap::rhi::DescriptorSetLayoutCreateInfo& info);
    ~DescriptorSetLayout() override;

    void setDebugLabel(std::string_view label) override;

    VkDescriptorSetLayout getVkDescriptorSetLayout() const {
        return setLayout;
    }

    /// Declared descriptorCount of the binding carrying VariableDescriptorCount — the Vulkan-side upper bound for
    /// variable-count allocation (VUID-...-03046); 0 when the layout has no such binding.
    uint32_t getDeclaredVariableDescriptorCount() const {
        return declaredVariableDescriptorCount;
    }

private:
    uint32_t declaredVariableDescriptorCount = 0;
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
};
} // namespace snap::rhi::backend::vulkan
