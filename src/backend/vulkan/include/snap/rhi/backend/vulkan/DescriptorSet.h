#pragma once

#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/backend/common/DescriptorSet.h"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/DescriptorPool.h"
#include "snap/rhi/backend/vulkan/vulkan.h"
#include <vector>

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;
class Texture;

class DescriptorSet final : public snap::rhi::backend::common::DescriptorSet<> {
public:
    struct Descriptor {
        snap::rhi::DescriptorType descriptorType = snap::rhi::DescriptorType::Undefined;
        snap::rhi::DeviceChild* resource = nullptr;
    };

    DescriptorSet(snap::rhi::backend::vulkan::Device* device, const snap::rhi::DescriptorSetCreateInfo& info);
    ~DescriptorSet() override = default;

    void reset() final;
    void setDebugLabel(std::string_view label) override;

    void bindUniformBuffer(const uint32_t binding,
                           snap::rhi::Buffer* buffer,
                           const uint64_t offset,
                           const uint64_t range,
                           uint32_t arrayElement) override;
    void bindStorageBuffer(const uint32_t binding,
                           snap::rhi::Buffer* buffer,
                           const uint64_t offset,
                           const uint64_t range,
                           uint32_t arrayElement) override;

    void bindTexture(const uint32_t binding,
                     snap::rhi::Texture* texture,
                     snap::rhi::TextureLayout layout,
                     uint32_t arrayElement) override;
    void bindStorageTexture(const uint32_t binding,
                            snap::rhi::Texture* texture,
                            uint32_t mipLevel,
                            snap::rhi::TextureLayout layout,
                            uint32_t arrayElement) override;

    void bindSampler(const uint32_t binding, snap::rhi::Sampler* sampler, uint32_t arrayElement) override;
    void updateDescriptorSet(std::span<const snap::rhi::Descriptor> descriptorWrites) override;

    VkDescriptorSet getVkDescriptorSet() const {
        return descriptorSet.get();
    }

    /**
     * @brief Retains bound resources and preserves any interop textures referenced by this descriptor set on the
     * command buffer. Called by the command encoder immediately before issuing the underlying bind.
     */
    void prepareForBind(snap::rhi::backend::vulkan::CommandBuffer* commandBuffer);

private:
    /// Resolves @p binding (and @p arrayElement) to its packed descriptor index, validates it, and stores @p resource.
    /// Returns the packed index so callers that also need it can reuse it without resolving it twice.
    size_t setResource(const uint32_t binding, snap::rhi::DeviceChild* resource, uint32_t arrayElement);

    VkDevice vkDevice = VK_NULL_HANDLE;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;

    DescriptorSetHandle descriptorSet;

    // Scratch buffers used by `updateDescriptorSet`. Sized once at construction to the layout's
    // binding count; reused across calls.
    std::vector<VkWriteDescriptorSet> scratchWrites;
    std::vector<VkDescriptorImageInfo> scratchImageInfos;
    std::vector<VkDescriptorBufferInfo> scratchBufferInfos;
};
} // namespace snap::rhi::backend::vulkan
