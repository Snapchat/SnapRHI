#include "snap/rhi/backend/metal/DescriptorSet.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/metal/Buffer.h"
#include "snap/rhi/backend/metal/CommandBuffer.h"
#include "snap/rhi/backend/metal/DescriptorPool.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/MetalFeatureSupport.h"
#include "snap/rhi/backend/metal/RenderPipeline.h"
#include "snap/rhi/backend/metal/Sampler.h"
#include "snap/rhi/backend/metal/Texture.h"
#include "snap/rhi/backend/metal/Utils.h"
#include "snap/rhi/common/SafetyChecks.h"
#include "snap/rhi/common/Throw.h"

#include <limits>
#include <unordered_set>

namespace {
[[maybe_unused]] bool isArgumentBufferValid(const snap::rhi::DescriptorSetLayout* layout) {
    std::unordered_set<uint32_t> bindings{};

    const auto& argBufferInfo = layout->getCreateInfo();
    for (const auto& uniformInfo : argBufferInfo.bindings) {
        if (bindings.count(uniformInfo.binding)) {
            return false;
        }

        bindings.insert(uniformInfo.binding);
    }

    return true;
}

/**
 * https://developer.apple.com/documentation/metal/improving-cpu-performance-by-using-argument-buffers?language=objc
 * To directly encode the argument buffer resources on these Tier 2 devices,
 * write the MTLBuffer.gpuAddress property — and for other resource types
 * (samplers, textures, and acceleration structures),
 * the gpuResourceID property — into the corresponding structure member.
 * To encode offsets, treat these property values as uint64 types and add the offset to them.
 */
constexpr uint32_t GPUAddressSize = sizeof(uint64_t);

snap::rhi::backend::metal::TextureWithResourceID acquireSingleMipStorageView(
    snap::rhi::backend::metal::Texture* mtlTexture, uint32_t mipLevel) {
    snap::rhi::TextureViewInfo viewInfo = mtlTexture->getViewCreateInfo().viewInfo;
    viewInfo.range.baseMipLevel += mipLevel;
    viewInfo.range.levelCount = 1;
    return mtlTexture->getTextureViewCache()->acquire(viewInfo);
}
} // unnamed namespace

namespace snap::rhi::backend::metal {
DescriptorSet::DescriptorSet(Device* device, const snap::rhi::DescriptorSetCreateInfo& info)
    : snap::rhi::backend::common::DescriptorSet<>(device, info) {
    const auto& validationLayer = device->getValidationLayer();
    SNAP_RHI_VALIDATE(validationLayer,
                      isArgumentBufferValid(&setLayout),
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::DescriptorSetOp,
                      "[DescriptorSet::DescriptorSet] invalid DescriptorSetLayout for Argument Buffer.");
    if (info.descriptorPool == nullptr) {
        snap::rhi::common::throwException(
            "[Metal::DescriptorSet] DescriptorSetCreateInfo::descriptorPool must not be null");
    }
    const auto& mtlDevice = device->getMtlDevice();
    auto* descriptorPool = snap::rhi::backend::common::smart_cast<DescriptorPool>(info.descriptorPool);

    const bool canFillArgumentBufferDirectly = supportsDirectArgumentBufferEncoding(mtlDevice);

    // One cached entry per descriptor, replicated across each array binding's slot block so `useResources`
    // (residency) covers every array element — not just the last-written one.
    const auto& layoutInfo = setLayout.getCreateInfo();
    cachedInfos.resize(descriptors.size());
    for (size_t b = 0; b < layoutInfo.bindings.size(); ++b) {
        const CachedMetalInfo cached{
            .usage = convertToResourceUsage(layoutInfo.bindings[b].stageBits, layoutInfo.bindings[b].descriptorType),
            .stages = convertToRenderStages(layoutInfo.bindings[b].stageBits),
        };
        // Block width from the layout's offsets; the last block ends at descriptors.size() (per-set unbounded tail).
        const size_t base = setLayout.perBindingDescriptorOffset[b];
        const size_t blockEnd = (b + 1 < layoutInfo.bindings.size()) ?
                                    static_cast<size_t>(setLayout.perBindingDescriptorOffset[b + 1]) :
                                    descriptors.size();
        for (size_t e = base; e < blockEnd; ++e) {
            cachedInfos[e] = cached;
        }
    }

    uint32_t encodedLength = 0;
    uint32_t alignment = 0;

    if (canFillArgumentBufferDirectly) {
        const size_t requiredBytes = descriptors.size() * GPUAddressSize;
        if (requiredBytes > std::numeric_limits<uint32_t>::max()) {
            SNAP_RHI_REPORT(validationLayer,
                            snap::rhi::ReportLevel::Error,
                            snap::rhi::ValidationTag::DescriptorSetOp,
                            "[DescriptorSet::DescriptorSet] argument buffer size exceeds the addressable maximum.");
            return;
        }
        encodedLength = static_cast<uint32_t>(requiredBytes);
        alignment = static_cast<uint32_t>(GPUAddressSize);
    } else {
        // Tier-1 argument encoders don't support our bindless array path (direct gpuResourceID writes). Reject
        // array layouts up front; scalar layouts keep working through the encoder.
        SNAP_RHI_VALIDATE(validationLayer,
                          !setLayout.hasArrays,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::DescriptorSetOp,
                          "[DescriptorSet] bindless descriptor arrays require Metal argument buffers Tier 2.");
        argumentEncoder = createArgumentEncoder(device, setLayout.getCreateInfo());
        encodedLength = static_cast<uint32_t>([argumentEncoder encodedLength]);
        alignment = static_cast<uint32_t>([argumentEncoder alignment]);
    }

    argumentBufferSubRange = descriptorPool->allocateBuffer(encodedLength, alignment);
    if (!argumentBufferSubRange) {
        SNAP_RHI_REPORT(validationLayer,
                        snap::rhi::ReportLevel::Warning,
                        snap::rhi::ValidationTag::DescriptorSetOp,
                        "[DescriptorSet::DescriptorSet] failed to allocate argument buffer from DescriptorPool.");
        return;
    }

    if (canFillArgumentBufferDirectly) {
        // Resolve raw pointer for direct writing
        auto* baseAddress = static_cast<std::byte*>([argumentBufferSubRange->buffer contents]);
        argumentBufferData = reinterpret_cast<uint64_t*>(baseAddress + argumentBufferSubRange->offset);
        memset(argumentBufferData, 0, descriptors.size() * GPUAddressSize);
    } else {
        // Bind buffer to encoder
        [argumentEncoder setArgumentBuffer:argumentBufferSubRange->buffer offset:argumentBufferSubRange->offset];
    }
}

void DescriptorSet::reset() {
    snap::rhi::backend::common::DescriptorSet<>::reset();

    for (auto& cached : cachedInfos) {
        cached.mtlResource = nil;
    }

    if constexpr (snap::rhi::common::enableSlowSafetyChecks()) {
        // Debug aid: stale/unbound slots read as null gpuResourceIDs instead of dangling ones.
        if (argumentBufferSubRange) {
            std::byte* argumentBufferPtr = static_cast<std::byte*>([argumentBufferSubRange->buffer contents]);
            memset(argumentBufferPtr + argumentBufferSubRange->offset, 0, argumentBufferSubRange->size);
        }
    }
}

SNAP_RHI_ALWAYS_INLINE
DescriptorSet::MetalResourceBinding DescriptorSet::makeBufferBinding(snap::rhi::Buffer* buffer,
                                                                     const uint64_t offset) const {
    auto* mtlBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Buffer>(buffer);

    return {
        .resource = buffer,
        .gpuAddress = mtlBuffer->getGPUAddress() + offset,
        .mtlResource = mtlBuffer->getBuffer(),
    };
}

SNAP_RHI_ALWAYS_INLINE
DescriptorSet::MetalResourceBinding DescriptorSet::makeSampledTextureBinding(snap::rhi::Texture* texture) const {
    auto* mtlTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Texture>(texture);

    return {
        .resource = texture,
        .gpuAddress = mtlTexture->getGPUResourceID(),
        .mtlResource = mtlTexture->getTexture(),
    };
}

SNAP_RHI_ALWAYS_INLINE
DescriptorSet::MetalResourceBinding DescriptorSet::makeStorageTextureBinding(snap::rhi::Texture* texture,
                                                                             const uint32_t mipLevel) const {
    auto* mtlTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Texture>(texture);

    // Bind the single-mip view's gpuResourceID / texture, not the base texture's (which would target mip 0).
    const auto mipView = acquireSingleMipStorageView(mtlTexture, mipLevel);

    return {
        .resource = texture,
        .gpuAddress = mipView.resourceID,
        .mtlResource = mipView.texture,
    };
}

SNAP_RHI_ALWAYS_INLINE
DescriptorSet::MetalResourceBinding DescriptorSet::makeSamplerBinding(snap::rhi::Sampler* sampler) const {
    auto* mtlSampler = snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Sampler>(sampler);

    return {
        .resource = sampler,
        .gpuAddress = mtlSampler->getGPUResourceID(),
    };
}

void DescriptorSet::bindUniformBuffer(const uint32_t binding,
                                      snap::rhi::Buffer* buffer,
                                      const uint64_t offset,
                                      const uint64_t range,
                                      uint32_t arrayElement) {
    SNAP_RHI_VALIDATE(validationLayer,
                      offset % device->getCapabilities().minUniformBufferOffsetAlignment == 0,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::DescriptorSetOp,
                      "[RenderCommandEncoder::bindUniformBuffer] wrong @offset alignment.");

    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        setResource(binding, makeBufferBinding(buffer, offset), arrayElement);
        return;
    }

    // SLOW PATH => Encoder
    // We only jump to the heavy function if absolutely necessary.
    bindBufferSlow(argumentEncoder, binding, buffer, offset, arrayElement);
}

void DescriptorSet::bindStorageBuffer(const uint32_t binding,
                                      snap::rhi::Buffer* buffer,
                                      const uint64_t offset,
                                      const uint64_t range,
                                      uint32_t arrayElement) {
    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        setResource(binding, makeBufferBinding(buffer, offset), arrayElement);
        return;
    }

    // SLOW PATH => Encoder
    // We only jump to the heavy function if absolutely necessary.
    bindBufferSlow(argumentEncoder, binding, buffer, offset, arrayElement);
}

void DescriptorSet::bindTexture(const uint32_t binding,
                                snap::rhi::Texture* texture,
                                snap::rhi::TextureLayout /*layout*/,
                                uint32_t arrayElement) {
    tryPreserveInteropTexture(texture);
    SNAP_RHI_VALIDATE(validationLayer,
                      (texture->getCreateInfo().textureUsage & snap::rhi::TextureUsage::Sampled) ==
                          snap::rhi::TextureUsage::Sampled,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::DescriptorSetOp,
                      "[DescriptorSet::bindTexture] textureUsage should contain TextureUsage::Sampled bit.");

    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        setResource(binding, makeSampledTextureBinding(texture), arrayElement);
        return;
    }

    // SLOW PATH => Encoder
    // We only jump to the heavy function if absolutely necessary.
    bindTextureSlow(argumentEncoder, binding, texture, arrayElement);
}

void DescriptorSet::bindStorageTexture(const uint32_t binding,
                                       snap::rhi::Texture* texture,
                                       uint32_t mipLevel,
                                       snap::rhi::TextureLayout /*layout*/,
                                       uint32_t arrayElement) {
    tryPreserveInteropTexture(texture);
    SNAP_RHI_VALIDATE(validationLayer,
                      (texture->getCreateInfo().textureUsage & snap::rhi::TextureUsage::Storage) ==
                          snap::rhi::TextureUsage::Storage,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::DescriptorSetOp,
                      "[DescriptorSet::bindStorageTexture] textureUsage should contain TextureUsage::Storage bit.");

    const auto resourceBinding = makeStorageTextureBinding(texture, mipLevel);

    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        setResource(binding, resourceBinding, arrayElement);
        return;
    }

    // SLOW PATH => Encoder
    if (argumentEncoder && setResource(binding, resourceBinding, arrayElement) != InvalidIndex) {
        [argumentEncoder setTexture:(id<MTLTexture>)resourceBinding.mtlResource atIndex:binding];
    }
}

void DescriptorSet::bindSampler(const uint32_t binding, snap::rhi::Sampler* sampler, uint32_t arrayElement) {
    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        setResource(binding, makeSamplerBinding(sampler), arrayElement);
        return;
    }

    // SLOW PATH => Encoder
    // We only jump to the heavy function if absolutely necessary.
    bindSamplerSlow(argumentEncoder, binding, sampler, arrayElement);
}

SNAP_RHI_NO_INLINE
void DescriptorSet::bindTextureSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                    uint32_t binding,
                                    snap::rhi::Texture* texture,
                                    uint32_t arrayElement) {
    // The compiler will put the heavy 'stp x29, x30...' prologue HERE,
    // keeping your main function clean.
    if (argumentEncoder) {
        auto* mtlTex = static_cast<snap::rhi::backend::metal::Texture*>(texture);
        if (setResource(binding,
                        MetalResourceBinding{.resource = texture, .mtlResource = mtlTex->getTexture()},
                        arrayElement) != InvalidIndex) {
            [argumentEncoder setTexture:mtlTex->getTexture() atIndex:binding];
        }
    }
}

SNAP_RHI_NO_INLINE
void DescriptorSet::bindSamplerSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                    uint32_t binding,
                                    snap::rhi::Sampler* sampler,
                                    uint32_t arrayElement) {
    // The compiler will put the heavy 'stp x29, x30...' prologue HERE,
    // keeping your main function clean.
    if (argumentEncoder) {
        auto* mtlSampler = static_cast<snap::rhi::backend::metal::Sampler*>(sampler);
        if (setResource(binding, MetalResourceBinding{.resource = sampler}, arrayElement) != InvalidIndex) {
            [argumentEncoder setSamplerState:mtlSampler->getSampler() atIndex:binding];
        }
    }
}

SNAP_RHI_NO_INLINE
void DescriptorSet::bindBufferSlow(const id<MTLArgumentEncoder>& argumentEncoder,
                                   uint32_t binding,
                                   snap::rhi::Buffer* buffer,
                                   const uint64_t offset,
                                   uint32_t arrayElement) {
    // The compiler will put the heavy 'stp x29, x30...' prologue HERE,
    // keeping your main function clean.
    if (argumentEncoder) {
        auto* mtlBuffer = static_cast<snap::rhi::backend::metal::Buffer*>(buffer);
        if (setResource(binding,
                        MetalResourceBinding{.resource = buffer, .mtlResource = mtlBuffer->getBuffer()},
                        arrayElement) != InvalidIndex) {
            [argumentEncoder setBuffer:mtlBuffer->getBuffer() offset:offset atIndex:binding];
        }
    }
}

void DescriptorSet::updateDescriptorSet(std::span<const snap::rhi::Descriptor> descriptorWrites) {
    // FAST PATH: Bindless (Direct Pointer Write)
    if (argumentBufferData) {
        for (const auto& desc : descriptorWrites) {
            switch (desc.descriptorType) {
                case snap::rhi::DescriptorType::UniformBuffer:
                case snap::rhi::DescriptorType::StorageBuffer:
                case snap::rhi::DescriptorType::UniformBufferDynamic:
                case snap::rhi::DescriptorType::StorageBufferDynamic: {
                    const auto& bufferInfo = desc.bufferInfo;
                    setResource(
                        desc.binding, makeBufferBinding(bufferInfo.buffer, bufferInfo.offset), desc.arrayElement);
                } break;

                case snap::rhi::DescriptorType::SampledTexture: {
                    const auto& sampledTextureInfo = desc.sampledTextureInfo;
                    tryPreserveInteropTexture(sampledTextureInfo.texture);
                    setResource(desc.binding, makeSampledTextureBinding(sampledTextureInfo.texture), desc.arrayElement);
                } break;

                case snap::rhi::DescriptorType::StorageTexture: {
                    const auto& storedTextureInfo = desc.storageTextureInfo;
                    tryPreserveInteropTexture(storedTextureInfo.texture);
                    setResource(desc.binding,
                                makeStorageTextureBinding(storedTextureInfo.texture, storedTextureInfo.mipLevel),
                                desc.arrayElement);
                } break;

                case snap::rhi::DescriptorType::Sampler: {
                    const auto& samplerInfo = desc.samplerInfo;
                    setResource(desc.binding, makeSamplerBinding(samplerInfo.sampler), desc.arrayElement);
                } break;

                default:
                    setResource(desc.binding, MetalResourceBinding{}, desc.arrayElement);
                    break;
            }
        }
        return;
    }

    // SLOW PATH => Encoder
    snap::rhi::backend::common::DescriptorSet<>::updateDescriptorSet(descriptorWrites);
}

void DescriptorSet::useResources(Context& context) {
    // `cachedInfos` is sized to Σ descriptorCount, so residency covers every array element. Slots that are unbound
    // (partially-bound arrays) or hold a non-residency resource (samplers) have a nil mtlResource and are skipped.
    for (const auto& cached : cachedInfos) {
        if (cached.mtlResource != nil) {
            context.useResource(cached.mtlResource, cached.usage, cached.stages);
        }
    }
}

void DescriptorSet::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    argumentEncoder.label = [NSString stringWithUTF8String:std::string(label).c_str()];
#endif
}
} // namespace snap::rhi::backend::metal
