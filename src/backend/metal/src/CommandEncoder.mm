#include "snap/rhi/backend/metal/CommandEncoder.hpp"
#include "snap/rhi/Common.h"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/metal/Buffer.h"
#include "snap/rhi/backend/metal/CommandBuffer.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/QueryPool.h"
#include "snap/rhi/backend/metal/Texture.h"
#include "snap/rhi/common/OS.h"
#include <Metal/Metal.h>

namespace snap::rhi::backend::metal {
NSUInteger toCounterSampleIndex(uint32_t query) {
    return query == snap::rhi::TimestampWriteUnused ? MTLCounterDontSample : static_cast<NSUInteger>(query);
}

id<MTLCounterSampleBuffer> resolveTimestampSampleBuffer(const snap::rhi::PassTimestampWrites& timestampWrites) {
    if (timestampWrites.queryPool == nullptr) {
        return nil;
    }
    auto* metalQueryPool = snap::rhi::backend::common::smart_cast<QueryPool>(timestampWrites.queryPool);
    return metalQueryPool->getSampleBuffer();
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
CommandEncoder<CommandEncoderBase, ExpectedType>::CommandEncoder(
    snap::rhi::backend::metal::Device* device, snap::rhi::backend::metal::CommandBuffer* commandBuffer)
    : CommandEncoderBase(device, commandBuffer),
      commandBuffer(commandBuffer),
      validationLayer(device->getValidationLayer()),
      resourceResidencySet(commandBuffer->getResourceResidencySet()) {}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::writeTimestamp(snap::rhi::QueryPool* queryPool, uint32_t query) {
    if (queryPool == nullptr || encoder == nil) {
        return;
    }
    auto* device = snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Device>(this->getDevice());
    if (!device->isInlineTimestampSupported()) {
        // Mid-encoder counter sampling is unsupported on this device (e.g. Apple Silicon, which only
        // samples at stage boundaries). Use PassTimestampWrites for boundary timing instead.
        return;
    }
    if (@available(macOS 11.0, iOS 14.0, *)) {
        auto* metalQueryPool = snap::rhi::backend::common::smart_cast<QueryPool>(queryPool);
        id<MTLCounterSampleBuffer> sampleBuffer = metalQueryPool->getSampleBuffer();
        if (sampleBuffer == nil) {
            return;
        }
        if constexpr (ExpectedType == snap::rhi::EncodingType::Render) {
            [static_cast<id<MTLRenderCommandEncoder>>(encoder) sampleCountersInBuffer:sampleBuffer
                                                                        atSampleIndex:query
                                                                          withBarrier:YES];
        } else if constexpr (ExpectedType == snap::rhi::EncodingType::Compute) {
            [static_cast<id<MTLComputeCommandEncoder>>(encoder) sampleCountersInBuffer:sampleBuffer
                                                                         atSampleIndex:query
                                                                           withBarrier:YES];
        } else if constexpr (ExpectedType == snap::rhi::EncodingType::Blit) {
            [static_cast<id<MTLBlitCommandEncoder>>(encoder) sampleCountersInBuffer:sampleBuffer
                                                                      atSampleIndex:query
                                                                        withBarrier:YES];
        }
    }
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::beginDebugGroup([[maybe_unused]] std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    NSString* nsName = [NSString stringWithUTF8String:std::string(label).c_str()];
    [encoder pushDebugGroup:nsName];
#endif
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::endDebugGroup() {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    [encoder popDebugGroup];
#endif
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onBeginEncoding(
    const id<MTLCommandEncoder>& newEncoder) noexcept {
    snap::rhi::backend::common::onEncoderBegin(commandBuffer, validationLayer, ExpectedType);
    encoder = newEncoder;
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onEndEncoding() noexcept {
    snap::rhi::backend::common::onEncoderEnd(commandBuffer, validationLayer, ExpectedType);
    encoder = nil;
}

template class CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
template class CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
template class CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
} // namespace snap::rhi::backend::metal
