#include "snap/rhi/backend/vulkan/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/common/small_vector.h"

#include <algorithm>

namespace {
VkDescriptorSetLayoutBinding buildDescriptorSetLayoutBinding(const snap::rhi::DescriptorSetLayoutBinding& info) {
    VkDescriptorSetLayoutBinding result{.binding = info.binding,
                                        .descriptorType =
                                            snap::rhi::backend::vulkan::getDescriptorType(info.descriptorType),
                                        .descriptorCount = info.effectiveDescriptorCount(),
                                        .stageFlags = snap::rhi::backend::vulkan::getShaderStageFlags(info.stageBits),
                                        .pImmutableSamplers = nullptr};

    return result;
}

uint32_t deriveUnboundedTailBound(const snap::rhi::Capabilities& caps, const uint64_t fixedDescriptors) {
    constexpr uint32_t PracticalBindlessCeiling = 1u << 20;
    const uint64_t cap = std::min<uint64_t>(caps.maxPerSetDescriptors, PracticalBindlessCeiling);
    return cap > fixedDescriptors ? static_cast<uint32_t>(cap - fixedDescriptors) : 1u;
}

VkDescriptorBindingFlags toVkDescriptorBindingFlags(snap::rhi::DescriptorBindingFlags flags) {
    VkDescriptorBindingFlags result = 0;
    if (static_cast<bool>(flags & snap::rhi::DescriptorBindingFlags::PostBindUpdate)) {
        result |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
    }
    if (static_cast<bool>(flags & snap::rhi::DescriptorBindingFlags::PartiallyBound)) {
        result |= VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
    }
    if (static_cast<bool>(flags & snap::rhi::DescriptorBindingFlags::VariableDescriptorCount)) {
        result |= VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT;
    }
    return result;
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
DescriptorSetLayout::DescriptorSetLayout(Device* device, const snap::rhi::DescriptorSetLayoutCreateInfo& info)
    : snap::rhi::backend::common::DescriptorSetLayout(device, info), vkDevice(device->getVkLogicalDevice()) {
    const auto& validationLayer = device->getValidationLayer();

    {
        VkDescriptorSetLayoutCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        createInfo.pNext = nullptr;

        /**
         * https://registry.khronos.org/vulkan/specs/latest/man/html/VkDescriptorSetLayoutCreateFlagBits.html
         * **/
        createInfo.flags = 0;

        createInfo.bindingCount = static_cast<uint32_t>(info.bindings.size());

        snap::rhi::common::small_vector<VkDescriptorSetLayoutBinding, 16> bindings;
        bindings.resize(info.bindings.size());
        size_t unboundedIndex = bindings.size();
        uint64_t fixedDescriptors = 0;
        for (size_t i = 0; i < bindings.size(); ++i) {
            bindings[i] = buildDescriptorSetLayoutBinding(info.bindings[i]);
            if (info.bindings[i].isUnboundedArray()) {
                unboundedIndex = i;
            } else {
                fixedDescriptors += info.bindings[i].effectiveDescriptorCount();
            }
        }
        if (unboundedIndex < bindings.size()) {
            bindings[unboundedIndex].descriptorCount =
                deriveUnboundedTailBound(device->getCapabilities(), fixedDescriptors);
        }
        for (size_t i = 0; i < bindings.size(); ++i) {
            if (info.bindings[i].withVariableDescriptorCount()) {
                declaredVariableDescriptorCount = bindings[i].descriptorCount;
                break;
            }
        }
        createInfo.pBindings = bindings.data();

        snap::rhi::common::small_vector<VkDescriptorBindingFlags, 16> bindingFlags;
        bindingFlags.resize(info.bindings.size());
        VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlagsInfo{};
        bool anyFlags = false;
        bool anyPostBindUpdate = false;

        for (size_t i = 0; i < info.bindings.size(); ++i) {
            bindingFlags[i] = toVkDescriptorBindingFlags(info.bindings[i].flags);
            anyFlags = anyFlags || (bindingFlags[i] != 0);
            anyPostBindUpdate =
                anyPostBindUpdate || ((bindingFlags[i] & VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT) != 0);
        }

        if (anyFlags) {
            bindingFlagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
            bindingFlagsInfo.bindingCount = static_cast<uint32_t>(bindingFlags.size());
            bindingFlagsInfo.pBindingFlags = bindingFlags.data();
            createInfo.pNext = &bindingFlagsInfo;
        }

        if (anyPostBindUpdate) {
            createInfo.flags |= VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        }

        VkResult result = vkCreateDescriptorSetLayout(this->vkDevice, &createInfo, nullptr, &setLayout);
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::DescriptorSetLayoutOp,
                          "[Vulkan::DescriptorSetLayout] cannot create DescriptorSetLayout (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }
}

DescriptorSetLayout::~DescriptorSetLayout() {
    if (setLayout == VK_NULL_HANDLE) {
        return;
    }

    vkDestroyDescriptorSetLayout(vkDevice, setLayout, nullptr);
    setLayout = VK_NULL_HANDLE;
}

void DescriptorSetLayout::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, reinterpret_cast<uint64_t>(setLayout), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
