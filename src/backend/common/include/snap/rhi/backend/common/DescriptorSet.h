#pragma once

#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/DescriptorSetLayout.h"
#include "snap/rhi/backend/common/Device.hpp"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/common/Throw.h"
#include "snap/rhi/common/small_vector.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>

namespace snap::rhi::backend::common {
struct DescriptorData {
    snap::rhi::DeviceChild* resourcePtr = nullptr;
};

template<typename T>
concept DescriptorDataBased = std::derived_from<T, DescriptorData>;

template<DescriptorDataBased T = DescriptorData>
class DescriptorSet : public snap::rhi::DescriptorSet {
public:
    DescriptorSet(common::Device* device, const snap::rhi::DescriptorSetCreateInfo& info)
        : snap::rhi::DescriptorSet(device, info),
          setLayout(*smart_cast<snap::rhi::backend::common::DescriptorSetLayout>(info.descriptorSetLayout)),
          setResourceResidencySet(device, ResourceResidencySet::RetentionMode::RetainReferences),
          validationLayer(device->getValidationLayer()) {
        setResourceResidencySet.track(info.descriptorSetLayout);

        const uint64_t storageCount = static_cast<uint64_t>(setLayout.totalDescriptorCount) +
                                      (setLayout.hasUnboundedTail ? info.variableDescriptorCount : 0u);
        if (storageCount > device->getCapabilities().maxPerSetDescriptors) {
            snap::rhi::common::throwException(
                "[SnapRHI] DescriptorSet total descriptor count (fixed + variableDescriptorCount) exceeds the "
                "maximum supported per set (Capabilities::maxPerSetDescriptors)");
        }
        descriptors.resize(static_cast<size_t>(storageCount));
    }

    ~DescriptorSet() override = default;

    void reset() override {
        interopTextures.clear();
        std::ranges::fill(descriptors, T{});
    }

    void updateDescriptorSet(const std::span<const snap::rhi::Descriptor> descriptorWrites) override {
        for (const auto& descriptorInfo : descriptorWrites) {
            switch (descriptorInfo.descriptorType) {
                case snap::rhi::DescriptorType::Sampler: {
                    bindSampler(
                        descriptorInfo.binding, descriptorInfo.samplerInfo.sampler, descriptorInfo.arrayElement);
                } break;

                case snap::rhi::DescriptorType::SampledTexture: {
                    bindTexture(descriptorInfo.binding,
                                descriptorInfo.sampledTextureInfo.texture,
                                descriptorInfo.sampledTextureInfo.layout,
                                descriptorInfo.arrayElement);
                } break;

                case snap::rhi::DescriptorType::StorageTexture: {
                    bindStorageTexture(descriptorInfo.binding,
                                       descriptorInfo.storageTextureInfo.texture,
                                       descriptorInfo.storageTextureInfo.mipLevel,
                                       descriptorInfo.storageTextureInfo.layout,
                                       descriptorInfo.arrayElement);
                } break;

                case snap::rhi::DescriptorType::UniformBuffer:
                case snap::rhi::DescriptorType::UniformBufferDynamic: {
                    bindUniformBuffer(descriptorInfo.binding,
                                      descriptorInfo.bufferInfo.buffer,
                                      descriptorInfo.bufferInfo.offset,
                                      descriptorInfo.bufferInfo.range,
                                      descriptorInfo.arrayElement);
                } break;

                case snap::rhi::DescriptorType::StorageBuffer:
                case snap::rhi::DescriptorType::StorageBufferDynamic: {
                    bindStorageBuffer(descriptorInfo.binding,
                                      descriptorInfo.bufferInfo.buffer,
                                      descriptorInfo.bufferInfo.offset,
                                      descriptorInfo.bufferInfo.range,
                                      descriptorInfo.arrayElement);
                } break;

                default: {
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
                    SNAP_RHI_REPORT(validationLayer,
                                    snap::rhi::ReportLevel::Error,
                                    snap::rhi::ValidationTag::DescriptorSetOp,
                                    "[DescriptorSet::updateDescriptorSet] unsupported descriptor.descriptorType{%d}",
                                    descriptorInfo.descriptorType);
#endif
                } break;
            }
        }
    }

    SNAP_RHI_ALWAYS_INLINE void tryPreserveInteropTexture(snap::rhi::Texture* texture) noexcept {
        if (!texture) {
            return;
        }

        const auto& textureInterop = texture->getTextureInterop();
        if (textureInterop) {
            interopTextures.push_back(textureInterop.get());
        }
    }

    SNAP_RHI_ALWAYS_INLINE const auto& getInteropTextures() const noexcept {
        return interopTextures;
    }

    /// Adds the descriptor set, its pool, and its bound resources to the command buffer's lifetime set.
    SNAP_RHI_ALWAYS_INLINE void collectReferences(snap::rhi::backend::common::CommandBuffer* commandBuffer) {
        if (!SNAP_RHI_ENABLE_SLOW_VALIDATIONS() && commandBuffer->usesUnretainedResources()) {
            return;
        }

        {
            auto& resourceResidencySet = commandBuffer->getResourceResidencySet();
            for (size_t i = 0; i < descriptors.size(); ++i) {
                const auto& descriptor = descriptors[i];
                if (descriptor.resourcePtr) {
                    resourceResidencySet.track(descriptor.resourcePtr);
                } else {
                    warnUnboundDescriptor(i);
                }
            }

            resourceResidencySet.track(this);
        }

        {
            // Keep the pool separate so descriptor-set references are released before their allocator.
            auto& descriptorPoolResourceResidencySet = commandBuffer->getDescriptorPoolResourceResidencySet();
            descriptorPoolResourceResidencySet.track(info.descriptorPool);
        }
    }

    // Iterates one entry per *binding* (yielding its first array element).
    void for_each(const std::function<void(const DescriptorSetLayoutBinding&, const T&)>& func) {
        const auto& layoutInfo = setLayout.getCreateInfo();
        const auto& descriptorInfos = layoutInfo.bindings;

        for (size_t i = 0; i < descriptorInfos.size(); ++i) {
            const uint32_t offset = setLayout.perBindingDescriptorOffset[i];
            if (offset >= descriptors.size()) {
                continue; // zero-sized unbounded tail owns no storage
            }
            func(descriptorInfos[i], descriptors[offset]);
        }
    }

private:
    /// Warns about the unbound descriptor @p descriptorIndex unless its binding is `PartiallyBound`.
    void warnUnboundDescriptor([[maybe_unused]] size_t descriptorIndex) const {
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
        // `perBindingDescriptorOffset` is strictly increasing (every binding owns >= 1 descriptor).
        const auto& offsets = setLayout.perBindingDescriptorOffset;
        const auto itr = std::upper_bound(offsets.begin(), offsets.end(), static_cast<uint32_t>(descriptorIndex));
        const size_t bindingIndex = static_cast<size_t>(itr - offsets.begin()) - 1;
        const auto& layoutBinding = setLayout.getCreateInfo().bindings[bindingIndex];

        if (static_cast<bool>(layoutBinding.flags & snap::rhi::DescriptorBindingFlags::PartiallyBound)) {
            return;
        }

        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Warning,
                          snap::rhi::ValidationTag::DescriptorSetOp,
                          "[DescriptorSet::collectReferences] Descriptor at {binding: %u, type: %d, "
                          "arrayElement: %u} is not bound to a resource.",
                          layoutBinding.binding,
                          static_cast<int32_t>(layoutBinding.descriptorType),
                          static_cast<uint32_t>(descriptorIndex - offsets[bindingIndex]));
#endif
    }

protected:
    static constexpr size_t InvalidIndex = DescriptorSetLayout::InvalidIndex;

    /// Outlives this set — retained via `setResourceResidencySet.track(info.descriptorSetLayout)`.
    const DescriptorSetLayout& setLayout;
    /// One entry per descriptor (fixed portion + this set's unbounded-tail capacity).
    snap::rhi::common::small_vector<T, DescriptorSetLayout::InlineBindingCapacity> descriptors;
    snap::rhi::common::small_vector<snap::rhi::TextureInterop*, 8> interopTextures;
    ResourceResidencySet setResourceResidencySet;

    const snap::rhi::backend::common::ValidationLayer& validationLayer;
};
} // namespace snap::rhi::backend::common
