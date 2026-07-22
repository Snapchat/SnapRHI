#include "snap/rhi/backend/vulkan/DescriptorPool.h"
#include "snap/rhi/backend/vulkan/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include <algorithm>

namespace snap::rhi::backend::vulkan {
DescriptorPool::DescriptorPool(snap::rhi::backend::vulkan::Device* device,
                               const snap::rhi::DescriptorPoolCreateInfo& info)
    : snap::rhi::DescriptorPool(device, info),
      vkDevice(device->getVkLogicalDevice()),
      validationLayer(device->getValidationLayer()) {
    std::ranges::fill(availableDescriptorTypeCount, 0);
    std::vector<VkDescriptorPoolSize> poolSizes;
    poolSizes.reserve(info.descriptorCount.size());
    for (size_t i = 0; i < info.descriptorCount.size(); ++i) {
        const auto descriptorType = static_cast<snap::rhi::DescriptorType>(i);
        if (descriptorType == snap::rhi::DescriptorType::Undefined || info.descriptorCount[i] == 0) {
            continue;
        }

        availableDescriptorTypeCount[i] += info.descriptorCount[i];
        poolSizes.push_back(VkDescriptorPoolSize{.type = getDescriptorType(descriptorType),
                                                 .descriptorCount = info.descriptorCount[i]});
    }

    availableSetCount = info.maxSets;

    VkDescriptorPoolCreateFlags poolFlags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    if (static_cast<bool>(info.flags & snap::rhi::DescriptorPoolCreateFlags::PostBindUpdate)) {
        poolFlags |= VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    }

    const VkDescriptorPoolCreateInfo createInfo{
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .pNext = nullptr,
        /**
         * https://registry.khronos.org/vulkan/specs/latest/man/html/VkDescriptorPoolCreateFlagBits.html
         * **/
        .flags = poolFlags,
        .maxSets = info.maxSets,
        .poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
        .pPoolSizes = poolSizes.data(),
    };

    const VkResult result = vkCreateDescriptorPool(vkDevice, &createInfo, nullptr, &descriptorPool);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::DescriptorPoolOp,
                      "[Vulkan::DescriptorPool] Cannot create DescriptorPool (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

DescriptorPool::~DescriptorPool() {
    if (descriptorPool == VK_NULL_HANDLE) {
        return;
    }

    vkDestroyDescriptorPool(vkDevice, descriptorPool, nullptr);
    descriptorPool = VK_NULL_HANDLE;
}

DescriptorSetHandle DescriptorPool::allocateDescriptorSet(snap::rhi::backend::vulkan::DescriptorSetLayout* layout,
                                                          const uint32_t variableDescriptorCount) const {
    const auto& descriptorSetLayoutInfo = layout->getCreateInfo();
    auto descriptorSetLayout = layout->getVkDescriptorSetLayout();

    if (availableSetCount == 0) {
        SNAP_RHI_REPORT(validationLayer,
                        snap::rhi::ReportLevel::Warning,
                        snap::rhi::ValidationTag::DescriptorPoolOp,
                        "[Vulkan::DescriptorPool] Cannot allocate DescriptorSet, not enough sets");
        return {};
    }

    DescriptorTypeCount acquiredDescriptorTypeCount{};
    for (const auto& binding : descriptorSetLayoutInfo.bindings) {
        // An array binding consumes `descriptorCount` descriptors; an unbounded tail consumes what this allocation
        // requests (variableDescriptorCount).
        acquiredDescriptorTypeCount[static_cast<size_t>(binding.descriptorType)] +=
            binding.isUnboundedArray() ? variableDescriptorCount : binding.effectiveDescriptorCount();
    }

    for (size_t i = 0; i < acquiredDescriptorTypeCount.size(); ++i) {
        if (acquiredDescriptorTypeCount[i] > availableDescriptorTypeCount[i]) {
            SNAP_RHI_REPORT(validationLayer,
                            snap::rhi::ReportLevel::Warning,
                            snap::rhi::ValidationTag::DescriptorPoolOp,
                            "[Vulkan::DescriptorPool] Cannot allocate DescriptorSet, not enough descriptors{%d}",
                            i);
            return {};
        }
    }

    // The requested count must not exceed the layout's declared bound
    // (VUID-VkDescriptorSetVariableDescriptorCountAllocateInfo-pSetLayouts-03046).
    uint32_t variableCount = 0;
    const void* allocPNext = nullptr;
    VkDescriptorSetVariableDescriptorCountAllocateInfo variableCountInfo{};
    if (const uint32_t declaredVariableCount = layout->getDeclaredVariableDescriptorCount();
        declaredVariableCount > 0) {
        variableCount = layout->hasUnboundedTail ? variableDescriptorCount : declaredVariableCount;
        if (variableCount > declaredVariableCount) {
            SNAP_RHI_REPORT(validationLayer,
                            snap::rhi::ReportLevel::Error,
                            snap::rhi::ValidationTag::DescriptorPoolOp,
                            "[Vulkan::DescriptorPool] variableDescriptorCount (%u) exceeds the layout's declared "
                            "bound (%u)",
                            variableCount,
                            declaredVariableCount);
            return {};
        }
        variableCountInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
        variableCountInfo.descriptorSetCount = 1u;
        variableCountInfo.pDescriptorCounts = &variableCount;
        allocPNext = &variableCountInfo;
    }

    const VkDescriptorSetAllocateInfo createInfo{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                                 .pNext = allocPNext,
                                                 .descriptorPool = descriptorPool,
                                                 .descriptorSetCount = 1u,
                                                 .pSetLayouts = &descriptorSetLayout};
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    const VkResult result = vkAllocateDescriptorSets(vkDevice, &createInfo, &descriptorSet);
    if (result != VK_SUCCESS) {
        SNAP_RHI_REPORT(validationLayer,
                        snap::rhi::ReportLevel::Warning,
                        snap::rhi::ValidationTag::DescriptorPoolOp,
                        "[Vulkan::DescriptorPool] Cannot allocate DescriptorSet (VkResult=%d, %s)",
                        static_cast<int>(result),
                        vkResultToString(result));
        return {};
    }

    // Commit the slot only on success — keeps the pool accounting consistent if allocation fails.
    --availableSetCount;
    for (size_t i = 0; i < acquiredDescriptorTypeCount.size(); ++i) {
        availableDescriptorTypeCount[i] -= acquiredDescriptorTypeCount[i];
    }

    return DescriptorSetHandle{this, descriptorSet, acquiredDescriptorTypeCount};
}

void DescriptorPool::freeDescriptorSet(VkDescriptorSet descriptorSet,
                                       const DescriptorTypeCount& typeCounts) const noexcept {
    ++availableSetCount;
    for (size_t i = 0; i < typeCounts.size(); ++i) {
        availableDescriptorTypeCount[i] += typeCounts[i];
    }
    vkFreeDescriptorSets(vkDevice, descriptorPool, 1, &descriptorSet);
}
} // namespace snap::rhi::backend::vulkan
