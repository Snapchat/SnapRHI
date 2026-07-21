#include "snap/rhi/backend/metal/ComputeCommandEncoder.h"
#include "snap/rhi/Common.h"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/metal/Buffer.h"
#include "snap/rhi/backend/metal/CommandBuffer.h"
#include "snap/rhi/backend/metal/ComputePipeline.h"
#include "snap/rhi/backend/metal/DescriptorSet.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/Texture.h"
#include "snap/rhi/backend/metal/Utils.h"
#include "snap/rhi/common/OS.h"
#include "snap/rhi/common/small_vector.h"
#include "snap/rhi/metal/PipelineLayoutInfo.h"

namespace snap::rhi::backend::metal {
ComputeCommandEncoder::ComputeCommandEncoder(Device* mtlDevice, CommandBuffer* commandBuffer)
    : ComputeCommandEncoderBase(mtlDevice, commandBuffer), context(commandBuffer->getContext()) {}

void ComputeCommandEncoder::beginEncoding() {
    const id<MTLComputeCommandEncoder>& encoder = context.beginCompute();
    dynamicOffsetsBinder.clear();
    ComputeCommandEncoderBase::onBeginEncoding(encoder);
}

void ComputeCommandEncoder::beginEncoding(const snap::rhi::PassTimestampWrites& timestampWrites) {
    MTLComputePassDescriptor* descriptor = nil;
    if (@available(macOS 11.0, iOS 14.0, *)) {
        id<MTLCounterSampleBuffer> sampleBuffer = resolveTimestampSampleBuffer(timestampWrites);
        if (sampleBuffer != nil) {
            descriptor = [MTLComputePassDescriptor computePassDescriptor];
            MTLComputePassSampleBufferAttachmentDescriptor* attachment = descriptor.sampleBufferAttachments[0];
            attachment.sampleBuffer = sampleBuffer;
            attachment.startOfEncoderSampleIndex = toCounterSampleIndex(timestampWrites.beginningOfPassWriteIndex);
            attachment.endOfEncoderSampleIndex = toCounterSampleIndex(timestampWrites.endOfPassWriteIndex);
        }
    }
    const id<MTLComputeCommandEncoder>& encoder = context.beginCompute(descriptor);
    dynamicOffsetsBinder.clear();
    ComputeCommandEncoderBase::onBeginEncoding(encoder);
}

void ComputeCommandEncoder::bindDescriptorSet(uint32_t binding,
                                              snap::rhi::PipelineLayout* pipelineLayout,
                                              snap::rhi::DescriptorSet* descriptorSet,
                                              std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, binding, pipelineLayout, std::span(&descriptorSet, 1), dynamicOffsets)) {
        return;
    }
    assert(pipelineLayout != nullptr);
    assert(descriptorSet != nullptr);
    auto* mtlDescriptorSet = snap::rhi::backend::common::smart_cast<DescriptorSet>(descriptorSet);
    const auto& computeEncoder = context.getComputeEncoder();

    if (const auto& argumentBufferSubRange = mtlDescriptorSet->getArgumentBufferSubRange()) {
        [computeEncoder setBuffer:argumentBufferSubRange->buffer offset:argumentBufferSubRange->offset atIndex:binding];

        mtlDescriptorSet->useResources(context);
        mtlDescriptorSet->collectReferences(commandBuffer);
        commandBuffer->preserveInteropTextures(mtlDescriptorSet->getInteropTextures());
    }

    dynamicOffsetsBinder.assign(binding, pipelineLayout, dynamicOffsets);
}

void ComputeCommandEncoder::bindDescriptorSets(uint32_t firstBinding,
                                               snap::rhi::PipelineLayout* pipelineLayout,
                                               std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                               std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, firstBinding, pipelineLayout, descriptorSets, dynamicOffsets)) {
        return;
    }
    assert(pipelineLayout != nullptr);
    const auto& setLayouts = pipelineLayout->getCreateInfo().setLayouts;
    size_t offsetsCursor = 0;
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        const size_t setIndex = firstBinding + i;
        assert(setIndex < setLayouts.size());
        const size_t dynCount =
            snap::rhi::backend::common::countDynamicDescriptors(setLayouts[setIndex], descriptorSets[i]);
        assert(offsetsCursor + dynCount <= dynamicOffsets.size());
        auto slice = dynamicOffsets.subspan(offsetsCursor, dynCount);
        offsetsCursor += dynCount;
        bindDescriptorSet(static_cast<uint32_t>(setIndex), pipelineLayout, descriptorSets[i], slice);
    }
    assert(offsetsCursor == dynamicOffsets.size());
}

void ComputeCommandEncoder::bindComputePipeline(snap::rhi::ComputePipeline* pipeline) {
    auto* mtlComputePipeline = snap::rhi::backend::common::smart_cast<ComputePipeline>(pipeline);

    [context.getComputeEncoder() setComputePipelineState:mtlComputePipeline->getComputePipeline()];

    const auto& localThreadGroupSize = mtlComputePipeline->getCreateInfo().localThreadGroupSize;
    threadsPerThreadgroup =
        MTLSizeMake(localThreadGroupSize.width, localThreadGroupSize.height, localThreadGroupSize.depth);

    resourceResidencySet.track(pipeline);
}

void ComputeCommandEncoder::dispatch(const uint32_t groupSizeX, const uint32_t groupSizeY, const uint32_t groupSizeZ) {
    const auto& computeEncoder = context.getComputeEncoder();
    dynamicOffsetsBinder.bind(computeEncoder);
    MTLSize threadgroupsPerGrid = MTLSizeMake(groupSizeX, groupSizeY, groupSizeZ);
    [computeEncoder dispatchThreadgroups:threadgroupsPerGrid threadsPerThreadgroup:threadsPerThreadgroup];
}

void ComputeCommandEncoder::pipelineBarrier(
    snap::rhi::PipelineStageBits srcStageMask,
    snap::rhi::PipelineStageBits dstStageMask,
    snap::rhi::DependencyFlags dependencyFlags,
    std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
    std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
    std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    // Interop textures must still be tracked for cross-API preservation regardless of whether we
    // emit a native sync.
    for (uint32_t i = 0; i < textureMemoryBarriers.size(); ++i) {
        commandBuffer->tryPreserveInteropTexture(textureMemoryBarriers[i].texture);
    }

    // Pure Vulkan-style layout transitions are a no-op on Metal — skip the native memoryBarrier
    // call when no real write→* dependency is being established.
    if (!barrierRequiresNativeSync(memoryBarriers, bufferMemoryBarriers, textureMemoryBarriers)) {
        return;
    }

    if (@available(macOS 10.14, macCatalyst 13.0, ios 12.0, *)) {
        snap::rhi::common::small_vector<id, 8> objects;
        const auto flushObjects = [&] {
            if (!objects.empty()) {
                [context.getComputeEncoder() memoryBarrierWithResources:objects.data() count:objects.size()];
                objects.clear();
            }
        };

        for (const auto& barrier : bufferMemoryBarriers) {
            Buffer* mtlBuffer = snap::rhi::backend::common::smart_cast<Buffer>(barrier.buffer);
            objects.push_back(mtlBuffer->getBuffer());
            resourceResidencySet.track(barrier.buffer);
            if (objects.size() == objects.capacity()) {
                flushObjects();
            }
        }

        for (const auto& barrier : textureMemoryBarriers) {
            Texture* mtlTexture = snap::rhi::backend::common::smart_cast<Texture>(barrier.texture);
            objects.push_back(mtlTexture->getTexture());
            resourceResidencySet.track(barrier.texture);
            if (objects.size() == objects.capacity()) {
                flushObjects();
            }
        }
        flushObjects();

        MTLBarrierScope scope = MTLBarrierScopeBuffers | MTLBarrierScopeTextures;
        if (!memoryBarriers.empty()) {
            [context.getComputeEncoder() memoryBarrierWithScope:scope];
        }
    }
}

void ComputeCommandEncoder::endEncoding() {
    context.endCompute();
    ComputeCommandEncoderBase::onEndEncoding();
    dynamicOffsetsBinder.clear();
}
} // namespace snap::rhi::backend::metal
