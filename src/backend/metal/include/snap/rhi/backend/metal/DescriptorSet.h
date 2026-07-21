#pragma once

#include "snap/rhi/backend/common/DescriptorSet.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/metal/Context.h"
#include "snap/rhi/backend/metal/DescriptorPool.h"

#include <Metal/Metal.h>
#include <cstdint>
#include <unordered_map>

namespace snap::rhi::backend::metal {
class Device;
class Buffer;
class Texture;
class Sampler;
class DescriptorSetLayout;
class DescriptorPool;
class RenderPipeline;
class CommandBuffer;

class DescriptorSet final : public snap::rhi::backend::common::DescriptorSet<> {
public:
    DescriptorSet(Device* device, const snap::rhi::DescriptorSetCreateInfo& info);
    ~DescriptorSet() override = default;

    void reset() override;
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
    void setDebugLabel(std::string_view label) override;

    void useResources(Context& context);

    [[nodiscard]] const DescriptorPool::BufferSubRange& getArgumentBufferSubRange() const {
        return argumentBufferSubRange;
    }

private:
    struct MetalResourceBinding {
        snap::rhi::DeviceChild* resource = nullptr;
        uint64_t gpuAddress = 0;
        id<MTLResource> __unsafe_unretained mtlResource = nil;
    };

    MetalResourceBinding makeBufferBinding(snap::rhi::Buffer* buffer, const uint64_t offset) const;
    MetalResourceBinding makeSampledTextureBinding(snap::rhi::Texture* texture) const;
    MetalResourceBinding makeStorageTextureBinding(snap::rhi::Texture* texture, const uint32_t mipLevel) const;
    MetalResourceBinding makeSamplerBinding(snap::rhi::Sampler* sampler) const;

    /// Tier-1 encoder helpers: the encoder can only address the scalar slot at `binding`, so setResource's bounds
    /// check runs first and an array-element (or unknown-binding) write is dropped instead of overwriting element 0.
    SNAP_RHI_NO_INLINE void bindTextureSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                            uint32_t binding,
                                            snap::rhi::Texture* texture,
                                            uint32_t arrayElement);
    SNAP_RHI_NO_INLINE void bindSamplerSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                            uint32_t binding,
                                            snap::rhi::Sampler* sampler,
                                            uint32_t arrayElement);
    SNAP_RHI_NO_INLINE void bindBufferSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                           uint32_t binding,
                                           snap::rhi::Buffer* buffer,
                                           const uint64_t offset,
                                           uint32_t arrayElement);

    SNAP_RHI_ALWAYS_INLINE size_t setResource(const uint32_t binding,
                                              const MetalResourceBinding& resourceBinding,
                                              uint32_t arrayElement = 0) {
        // Out of range would write past `descriptors` / the argument buffer, or silently overwrite element 0 on a
        // scalar binding.
        const size_t idx = setLayout.resolve(binding, arrayElement, descriptors.size());

        if (idx == InvalidIndex) {
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
            SNAP_RHI_VALIDATE(validationLayer,
                              false,
                              snap::rhi::ReportLevel::Error,
                              snap::rhi::ValidationTag::DescriptorSetOp,
                              "[DescriptorSet::setResource] invalid binding %u or out-of-range arrayElement %u.",
                              binding,
                              arrayElement);
#endif
            return InvalidIndex;
        }

        descriptors[idx].resourcePtr = resourceBinding.resource;
        cachedInfos[idx].mtlResource = resourceBinding.mtlResource;
        if (argumentBufferData) {
            argumentBufferData[idx] = resourceBinding.gpuAddress;
        }
        return idx;
    }

    struct CachedMetalInfo {
        MTLResourceUsage usage;
        MTLRenderStages stages;
        id<MTLResource> __unsafe_unretained mtlResource = nil;
    };
    std::vector<CachedMetalInfo> cachedInfos;

    id<MTLArgumentEncoder> argumentEncoder = nil;
    uint64_t* argumentBufferData = nullptr;
    DescriptorPool::BufferSubRange argumentBufferSubRange = nullptr;
};
} // namespace snap::rhi::backend::metal
