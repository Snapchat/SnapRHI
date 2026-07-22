#include "snap/rhi/backend/vulkan/DescriptorSet.h"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/DescriptorPool.h"
#include "snap/rhi/backend/vulkan/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/ImageViewCache.h"
#include "snap/rhi/backend/vulkan/Sampler.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include <snap/rhi/common/Throw.h>

namespace snap::rhi::backend::vulkan {
DescriptorSet::DescriptorSet(snap::rhi::backend::vulkan::Device* device, const snap::rhi::DescriptorSetCreateInfo& info)
    : snap::rhi::backend::common::DescriptorSet<>(device, info),
      vkDevice(device->getVkLogicalDevice()),
      validationLayer(device->getValidationLayer()) {
    auto* pDescriptorSetLayout =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::DescriptorSetLayout>(
            info.descriptorSetLayout);
    if (info.descriptorPool == nullptr) {
        snap::rhi::common::throwException(
            "[Vulkan::DescriptorSet] DescriptorSetCreateInfo::descriptorPool must not be null");
    }
    auto pDescriptorPool =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::DescriptorPool>(info.descriptorPool);
    descriptorSet = pDescriptorPool->allocateDescriptorSet(pDescriptorSetLayout, info.variableDescriptorCount);

    const auto& layoutBindings = setLayout.getCreateInfo().bindings;
    scratchWrites.resize(layoutBindings.size());
    scratchImageInfos.resize(layoutBindings.size());
    scratchBufferInfos.resize(layoutBindings.size());
}

size_t DescriptorSet::setResource(const uint32_t binding, snap::rhi::DeviceChild* resource, uint32_t arrayElement) {
    const size_t idx = setLayout.resolve(binding, arrayElement, descriptors.size());
    SNAP_RHI_VALIDATE(validationLayer,
                      idx != InvalidIndex,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::DescriptorSetOp,
                      "[DescriptorSet::setResource] invalid binding %u or out-of-range arrayElement %u.",
                      binding,
                      arrayElement);
    if (idx == InvalidIndex) {
        return InvalidIndex;
    }

    descriptors[idx].resourcePtr = resource;
    return idx;
}

namespace {
VkWriteDescriptorSet makeDescriptorWrite(VkDescriptorSet set,
                                         uint32_t binding,
                                         VkDescriptorType type,
                                         uint32_t arrayElement = 0) noexcept {
    return VkWriteDescriptorSet{
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .pNext = nullptr,
        .dstSet = set,
        .dstBinding = binding,
        .dstArrayElement = arrayElement,
        .descriptorCount = 1u,
        .descriptorType = type,
        .pImageInfo = nullptr,
        .pBufferInfo = nullptr,
        .pTexelBufferView = nullptr,
    };
}
} // namespace

void DescriptorSet::bindUniformBuffer(const uint32_t binding,
                                      snap::rhi::Buffer* buffer,
                                      const uint64_t offset,
                                      const uint64_t range,
                                      uint32_t arrayElement) {
    auto* pBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(buffer);
    if (setResource(binding, pBuffer, arrayElement) == InvalidIndex) {
        return;
    }

    const VkDescriptorBufferInfo bufferInfo{
        .buffer = pBuffer->getVkBuffer(), .offset = offset, .range = range == WholeSize ? VK_WHOLE_SIZE : range};
    const VkDescriptorType descriptorType = getDescriptorType(setLayout.getBinding(binding).descriptorType);
    auto write = makeDescriptorWrite(getVkDescriptorSet(), binding, descriptorType, arrayElement);
    write.pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(vkDevice, 1u, &write, 0, nullptr);
}

void DescriptorSet::bindStorageBuffer(const uint32_t binding,
                                      snap::rhi::Buffer* buffer,
                                      const uint64_t offset,
                                      const uint64_t range,
                                      uint32_t arrayElement) {
    auto* pBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(buffer);
    if (setResource(binding, pBuffer, arrayElement) == InvalidIndex) {
        return;
    }

    const VkDescriptorBufferInfo bufferInfo{
        .buffer = pBuffer->getVkBuffer(), .offset = offset, .range = range == WholeSize ? VK_WHOLE_SIZE : range};
    const VkDescriptorType descriptorType = getDescriptorType(setLayout.getBinding(binding).descriptorType);
    auto write = makeDescriptorWrite(getVkDescriptorSet(), binding, descriptorType, arrayElement);
    write.pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(vkDevice, 1u, &write, 0, nullptr);
}

void DescriptorSet::bindTexture(const uint32_t binding,
                                snap::rhi::Texture* texture,
                                snap::rhi::TextureLayout layout,
                                uint32_t arrayElement) {
    auto* pTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(texture);
    tryPreserveInteropTexture(texture);
    if (setResource(binding, pTexture, arrayElement) == InvalidIndex) {
        return;
    }

    const VkDescriptorImageInfo imageInfo{
        .sampler = VK_NULL_HANDLE, .imageView = pTexture->getTexture(), .imageLayout = toVkImageLayout(layout)};
    auto write = makeDescriptorWrite(getVkDescriptorSet(), binding, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, arrayElement);
    write.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(vkDevice, 1u, &write, 0, nullptr);
}

void DescriptorSet::bindStorageTexture(const uint32_t binding,
                                       snap::rhi::Texture* texture,
                                       uint32_t mipLevel,
                                       snap::rhi::TextureLayout layout,
                                       uint32_t arrayElement) {
    auto* pTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(texture);
    tryPreserveInteropTexture(texture);
    if (setResource(binding, pTexture, arrayElement) == InvalidIndex) {
        return;
    }

    const auto& viewCreateInfo = pTexture->getViewCreateInfo();
    snap::rhi::TextureSubresourceRange range = viewCreateInfo.viewInfo.range;
    range.baseMipLevel += mipLevel;
    range.levelCount = 1;
    const VkDescriptorImageInfo imageInfo{.sampler = VK_NULL_HANDLE,
                                          .imageView = resolveImageView(pTexture, range),
                                          .imageLayout = toVkImageLayout(layout)};
    auto write = makeDescriptorWrite(getVkDescriptorSet(), binding, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, arrayElement);
    write.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(vkDevice, 1u, &write, 0, nullptr);
}

void DescriptorSet::bindSampler(const uint32_t binding, snap::rhi::Sampler* sampler, uint32_t arrayElement) {
    auto* pSampler = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Sampler>(sampler);
    if (setResource(binding, pSampler, arrayElement) == InvalidIndex) {
        return;
    }

    const VkDescriptorImageInfo imageInfo{
        .sampler = pSampler->getSampler(), .imageView = VK_NULL_HANDLE, .imageLayout = VK_IMAGE_LAYOUT_UNDEFINED};
    auto write = makeDescriptorWrite(getVkDescriptorSet(), binding, VK_DESCRIPTOR_TYPE_SAMPLER, arrayElement);
    write.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(vkDevice, 1u, &write, 0, nullptr);
}

void DescriptorSet::updateDescriptorSet(std::span<const snap::rhi::Descriptor> descriptorWrites) {
    // The scratch buffers are sized at construction to the layout's binding count, which covers
    // the common case of one write per binding. Grow them if a caller updates more entries than
    // that (e.g. the same binding written multiple times) — writing past the end would smash the
    // heap in release builds where the assert is compiled out.
    if (descriptorWrites.size() > scratchWrites.size()) {
        scratchWrites.resize(descriptorWrites.size());
        scratchImageInfos.resize(descriptorWrites.size());
        scratchBufferInfos.resize(descriptorWrites.size());
    }

    size_t writeCount = 0;
    for (size_t i = 0; i < descriptorWrites.size(); ++i) {
        const auto& descInfo = descriptorWrites[i];
        // The per-type cases store through `idx` directly; setResource would re-resolve.
        const size_t idx = setLayout.getDescriptorIndex(descInfo.binding, descInfo.arrayElement, descriptors.size());
        if (idx == InvalidIndex) {
            SNAP_RHI_REPORT(validationLayer,
                            snap::rhi::ReportLevel::Error,
                            snap::rhi::ValidationTag::DescriptorSetOp,
                            "[DescriptorSet::updateDescriptorSet] invalid binding %u / out-of-range arrayElement "
                            "%u; write skipped.",
                            descInfo.binding,
                            descInfo.arrayElement);
            continue;
        }

        VkWriteDescriptorSet& write = scratchWrites[writeCount];
        write = VkWriteDescriptorSet{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                     .pNext = nullptr,
                                     .dstSet = getVkDescriptorSet(),
                                     .dstBinding = descInfo.binding,
                                     .dstArrayElement = descInfo.arrayElement,
                                     .descriptorCount = 1u,
                                     .descriptorType =
                                         snap::rhi::backend::vulkan::getDescriptorType(descInfo.descriptorType),
                                     .pImageInfo = nullptr,
                                     .pBufferInfo = nullptr,
                                     .pTexelBufferView = nullptr};

        switch (descInfo.descriptorType) {
            case snap::rhi::DescriptorType::Sampler: {
                auto* pSampler = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Sampler>(
                    descInfo.samplerInfo.sampler);
                descriptors[idx].resourcePtr = pSampler;

                scratchImageInfos[writeCount] = VkDescriptorImageInfo{.sampler = pSampler->getSampler(),
                                                                      .imageView = VK_NULL_HANDLE,
                                                                      .imageLayout = VK_IMAGE_LAYOUT_UNDEFINED};
                write.pImageInfo = &scratchImageInfos[writeCount];
            } break;

            case snap::rhi::DescriptorType::SampledTexture: {
                auto* pTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(
                    descInfo.sampledTextureInfo.texture);
                descriptors[idx].resourcePtr = pTexture;

                const VkImageLayout sampledLayout = toVkImageLayout(descInfo.sampledTextureInfo.layout);

                scratchImageInfos[writeCount] = VkDescriptorImageInfo{
                    .sampler = VK_NULL_HANDLE, .imageView = pTexture->getTexture(), .imageLayout = sampledLayout};
                write.pImageInfo = &scratchImageInfos[writeCount];
            } break;

            case snap::rhi::DescriptorType::StorageTexture: {
                auto* pTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(
                    descInfo.storageTextureInfo.texture);
                descriptors[idx].resourcePtr = pTexture;

                const VkImageLayout storageLayout = toVkImageLayout(descInfo.storageTextureInfo.layout);
                const auto& viewCreateInfo = pTexture->getViewCreateInfo();
                snap::rhi::TextureSubresourceRange range = viewCreateInfo.viewInfo.range;
                range.baseMipLevel += descInfo.storageTextureInfo.mipLevel;
                range.levelCount = 1;
                const auto imageView = resolveImageView(pTexture, range);

                scratchImageInfos[writeCount] = VkDescriptorImageInfo{
                    .sampler = VK_NULL_HANDLE, .imageView = imageView, .imageLayout = storageLayout};
                write.pImageInfo = &scratchImageInfos[writeCount];
            } break;

            case snap::rhi::DescriptorType::UniformBuffer:
            case snap::rhi::DescriptorType::StorageBuffer:
            case snap::rhi::DescriptorType::UniformBufferDynamic:
            case snap::rhi::DescriptorType::StorageBufferDynamic: {
                auto* pBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(
                    descInfo.bufferInfo.buffer);
                descriptors[idx].resourcePtr = pBuffer;

                scratchBufferInfos[writeCount] = VkDescriptorBufferInfo{
                    .buffer = pBuffer->getVkBuffer(),
                    .offset = descInfo.bufferInfo.offset,
                    .range = descInfo.bufferInfo.range == WholeSize ? VK_WHOLE_SIZE : descInfo.bufferInfo.range};
                write.pBufferInfo = &scratchBufferInfos[writeCount];
            } break;

            default: {
                snap::rhi::common::throwException("[DescriptorSet::updateDescriptorSet] unexpected descriptorType");
            }
        }

        ++writeCount;
    }

    vkUpdateDescriptorSets(vkDevice, static_cast<uint32_t>(writeCount), scratchWrites.data(), 0, nullptr);
}

void DescriptorSet::reset() {
    snap::rhi::backend::common::DescriptorSet<>::reset();
}

void DescriptorSet::prepareForBind(snap::rhi::backend::vulkan::CommandBuffer* commandBuffer) {
    collectReferences(commandBuffer);
    commandBuffer->preserveInteropTextures(getInteropTextures());
}

void DescriptorSet::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    VkDescriptorSet ds = getVkDescriptorSet();
    if (ds != VK_NULL_HANDLE) {
        setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_DESCRIPTOR_SET, reinterpret_cast<uint64_t>(ds), label);
    }
#endif
}
} // namespace snap::rhi::backend::vulkan
