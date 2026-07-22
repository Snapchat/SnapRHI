#include "snap/rhi/backend/metal/RenderCommandEncoder.h"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/metal/Buffer.h"
#include "snap/rhi/backend/metal/CommandBuffer.h"
#include "snap/rhi/backend/metal/DescriptorSet.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/Framebuffer.h"
#include "snap/rhi/backend/metal/RenderPipeline.h"
#include "snap/rhi/backend/metal/Sampler.h"
#include "snap/rhi/backend/metal/Texture.h"
#include "snap/rhi/backend/metal/Utils.h"
#include "snap/rhi/common/OS.h"
#include "snap/rhi/common/small_vector.h"
#include "snap/rhi/metal/PipelineLayoutInfo.h"
#include <snap/rhi/common/Throw.h>

namespace {
MTLIndexType convertToMtlIndexType(const snap::rhi::IndexType indexType) {
    switch (indexType) {
        case snap::rhi::IndexType::UInt16:
            return MTLIndexTypeUInt16;

        case snap::rhi::IndexType::UInt32:
            return MTLIndexTypeUInt32;

        default:
            snap::rhi::common::throwException("invalid index type");
    }
}

uint32_t getIndexTypeByteSize(const MTLIndexType indexType) {
    switch (indexType) {
        case MTLIndexTypeUInt16:
            return 2;

        case MTLIndexTypeUInt32:
            return 4;

        default:
            snap::rhi::common::throwException("invalid index type");
    }
}

MTLCullMode convertToMtlCullMode(const snap::rhi::CullMode cullMode) {
    switch (cullMode) {
        case snap::rhi::CullMode::Back:
            return MTLCullModeBack;
        case snap::rhi::CullMode::Front:
            return MTLCullModeFront;
        case snap::rhi::CullMode::None:
            return MTLCullModeNone;
        default:
            snap::rhi::common::throwException("invalid cull mode");
    }
}

MTLTriangleFillMode convertToMtlFillMode(const snap::rhi::PolygonMode polygonMode) {
    switch (polygonMode) {
        case snap::rhi::PolygonMode::Fill:
            return MTLTriangleFillModeFill;
        case snap::rhi::PolygonMode::Line:
            return MTLTriangleFillModeLines;
        default:
            snap::rhi::common::throwException("invalid polygon mode");
    }
}

MTLWinding convertToMtlWinding(const snap::rhi::Winding windingMode) {
    switch (windingMode) {
        case snap::rhi::Winding::CCW:
            return MTLWindingCounterClockwise;
        case snap::rhi::Winding::CW:
            return MTLWindingClockwise;
        default:
            snap::rhi::common::throwException("invalid winding mode");
    }
}

/**
 * @brief Attaches a counter sample buffer to a render pass descriptor so the GPU records timestamps
 * at the start (vertex stage) and end (fragment stage) of the pass.
 */
void configureTimestampSampling(MTLRenderPassDescriptor* renderPassDescriptor,
                                const snap::rhi::PassTimestampWrites& timestampWrites)
    API_AVAILABLE(macos(11.0), ios(14.0)) {
    id<MTLCounterSampleBuffer> sampleBuffer = snap::rhi::backend::metal::resolveTimestampSampleBuffer(timestampWrites);
    if (sampleBuffer == nil) {
        return;
    }
    MTLRenderPassSampleBufferAttachmentDescriptor* attachment = renderPassDescriptor.sampleBufferAttachments[0];
    attachment.sampleBuffer = sampleBuffer;
    attachment.startOfVertexSampleIndex =
        snap::rhi::backend::metal::toCounterSampleIndex(timestampWrites.beginningOfPassWriteIndex);
    attachment.endOfVertexSampleIndex = MTLCounterDontSample;
    attachment.startOfFragmentSampleIndex = MTLCounterDontSample;
    attachment.endOfFragmentSampleIndex =
        snap::rhi::backend::metal::toCounterSampleIndex(timestampWrites.endOfPassWriteIndex);
}
} // unnamed namespace

namespace snap::rhi::backend::metal {
RenderCommandEncoder::RenderCommandEncoder(Device* mtlDevice, CommandBuffer* commandBuffer)
    : RenderCommandEncoderBase(mtlDevice, commandBuffer), context(commandBuffer->getContext()) {}

void RenderCommandEncoder::beginEncoding() {
    renderPipelineInfo.clear();
    indexBufferInfo.clear();
    dynamicOffsetsBinder.clear();
    RenderCommandEncoderBase::onBeginEncoding(context.getRenderEncoder());
}

void RenderCommandEncoder::beginEncoding(const RenderPassBeginInfo& renderPassBeginInfo) {
    { // RenderPass preparation
        const auto& renderPassInfo = renderPassBeginInfo.renderPass->getCreateInfo();
        const auto& framebufferInfo = renderPassBeginInfo.framebuffer->getCreateInfo();

        MTLRenderPassDescriptor* renderPassDescriptor =
            createFramebuffer(renderPassInfo, framebufferInfo.attachments, renderPassBeginInfo.clearValues);

        if (@available(macOS 11.0, iOS 14.0, *)) {
            configureTimestampSampling(renderPassDescriptor, renderPassBeginInfo.timestampWrites);
        }

        context.beginRender(renderPassDescriptor);

        {
            for (auto* texture : framebufferInfo.attachments) {
                if (texture) {
                    resourceResidencySet.track(texture);
                }
            }

            resourceResidencySet.track(renderPassBeginInfo.framebuffer);
            resourceResidencySet.track(renderPassBeginInfo.renderPass);
            resourceResidencySet.track(framebufferInfo.renderPass);
        }
    }

    beginEncoding();
}

void RenderCommandEncoder::beginEncoding(const RenderingInfo& renderingInfo) {
    { // RenderPass preparation
        MTLRenderPassDescriptor* renderPassDescriptor = createFramebuffer(renderingInfo);

        if (@available(macOS 11.0, iOS 14.0, *)) {
            configureTimestampSampling(renderPassDescriptor, renderingInfo.timestampWrites);
        }

        context.beginRender(renderPassDescriptor);

        {
            auto retainAttachemntFunc = [this](const snap::rhi::RenderingAttachmentInfo& info) {
                if (info.attachment.texture) {
                    resourceResidencySet.track(info.attachment.texture);
                }

                if (info.resolveAttachment.texture) {
                    resourceResidencySet.track(info.resolveAttachment.texture);
                }
            };

            for (const auto& attachment : renderingInfo.colorAttachments) {
                retainAttachemntFunc(attachment);
            }
            retainAttachemntFunc(renderingInfo.depthAttachment);
            retainAttachemntFunc(renderingInfo.stencilAttachment);
        }
    }

    beginEncoding();
}

void RenderCommandEncoder::setViewport(const snap::rhi::Viewport& viewport) {
    MTLViewport mtlViewport;
    mtlViewport.originX = viewport.x;
    mtlViewport.originY = viewport.y;
    mtlViewport.width = viewport.width;
    mtlViewport.height = viewport.height;
    mtlViewport.znear = viewport.znear;
    mtlViewport.zfar = viewport.zfar;
    [context.getRenderEncoder() setViewport:mtlViewport];
}

void RenderCommandEncoder::bindRenderPipeline(snap::rhi::RenderPipeline* pipeline) {
    auto* mtlRenderPipeline = snap::rhi::backend::common::smart_cast<RenderPipeline>(pipeline);
    const auto& info = pipeline->getCreateInfo();
    const auto& renderEncoder = context.getRenderEncoder();

    [renderEncoder setRenderPipelineState:mtlRenderPipeline->getRenderPipeline()];
    [renderEncoder setDepthStencilState:mtlRenderPipeline->getDepthStencilState()];
    [renderEncoder setTriangleFillMode:convertToMtlFillMode(info.rasterizationState.polygonMode)];
    [renderEncoder setCullMode:convertToMtlCullMode(info.rasterizationState.cullMode)];
    [renderEncoder setFrontFacingWinding:convertToMtlWinding(info.rasterizationState.windingMode)];

    renderPipelineInfo.primitiveType = convertToMtlPrimitiveType(info.inputAssemblyState.primitiveTopology);

    // If you don't explicitly call this method, the pipeline won't apply a scale or a bias to the calculated depth
    // value. https://developer.apple.com/documentation/metal/mtlrendercommandencoder/1516269-setdepthbias
    renderPipelineInfo.depthBiasEnabled = info.rasterizationState.depthBiasEnable;
    if (renderPipelineInfo.depthBiasEnabled) {
        [renderEncoder setDepthBias:renderPipelineInfo.depthBiasConstantFactor
                         slopeScale:renderPipelineInfo.depthBiasSlopeFactor
                              clamp:renderPipelineInfo.depthBiasClamp];
    } else {
        [renderEncoder setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
    }

    resourceResidencySet.track(pipeline);
}

void RenderCommandEncoder::bindDescriptorSet(uint32_t binding,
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
    const auto& renderEncoder = context.getRenderEncoder();

    if (const auto& argumentBufferSubRange = mtlDescriptorSet->getArgumentBufferSubRange()) {
        [renderEncoder setVertexBuffer:argumentBufferSubRange->buffer
                                offset:argumentBufferSubRange->offset
                               atIndex:binding];
        [renderEncoder setFragmentBuffer:argumentBufferSubRange->buffer
                                  offset:argumentBufferSubRange->offset
                                 atIndex:binding];

        mtlDescriptorSet->useResources(context);
        mtlDescriptorSet->collectReferences(commandBuffer);
        commandBuffer->preserveInteropTextures(mtlDescriptorSet->getInteropTextures());
    }

    dynamicOffsetsBinder.assign(binding, pipelineLayout, dynamicOffsets);
}

void RenderCommandEncoder::bindDescriptorSets(uint32_t firstBinding,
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

void RenderCommandEncoder::bindVertexBuffers(const uint32_t firstBinding,
                                             snap::rhi::PipelineLayout* pipelineLayout,
                                             std::span<snap::rhi::Buffer* const> buffers,
                                             std::span<const uint32_t> offsets) {
    assert(buffers.size() <= snap::rhi::MaxVertexBuffers);
    assert(firstBinding <= snap::rhi::MaxVertexBuffers - buffers.size());
    assert(buffers.size() <= offsets.size());
    for (uint32_t i = 0; i < buffers.size(); ++i) {
        bindVertexBuffer(firstBinding + i, pipelineLayout, buffers[i], offsets[i]);
    }
}

void RenderCommandEncoder::bindVertexBuffer(const uint32_t binding,
                                            snap::rhi::PipelineLayout* pipelineLayout,
                                            snap::rhi::Buffer* buffer,
                                            const uint32_t offset) {
    assert(pipelineLayout != nullptr);
    assert(buffer != nullptr);
    const auto& mtlLayoutInfo = pipelineLayout->getCreateInfo().mtlPipelineLayoutInfo;
    const uint32_t vertexBufferBindingBase = mtlLayoutInfo ?
                                                 mtlLayoutInfo->vertexBufferBindingBase :
                                                 snap::rhi::metal::PipelineLayoutInfo::DefaultVertexBufferBindingBase;
    auto* mtlBuffer = snap::rhi::backend::common::smart_cast<Buffer>(buffer);
    [context.getRenderEncoder() setVertexBuffer:mtlBuffer->getBuffer()
                                         offset:offset
                                        atIndex:vertexBufferBindingBase + binding];
    resourceResidencySet.track(mtlBuffer);
}

void RenderCommandEncoder::bindIndexBuffer(snap::rhi::Buffer* indexBuffer,
                                           const uint32_t offset,
                                           const IndexType indexType) {
    indexBufferInfo.indexBuffer = snap::rhi::backend::common::smart_cast<Buffer>(indexBuffer);
    indexBufferInfo.offset = offset;
    assert(indexBuffer && indexType != snap::rhi::IndexType::None);
    renderPipelineInfo.indexType = convertToMtlIndexType(indexType);
    resourceResidencySet.track(indexBuffer);
}

void RenderCommandEncoder::draw(const uint32_t vertexCount,
                                const uint32_t firstVertex,
                                const uint32_t instanceCount,
                                const uint32_t baseInstance) {
    // baseInstance != 0 requires MTLGPUFamilyApple3 (A9+). Callers can query
    // `Capabilities::isBaseInstanceSupported` to branch.
    SNAP_RHI_VALIDATE(validationLayer,
                      baseInstance == 0 || getDevice()->getCapabilities().isBaseInstanceSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::draw] baseInstance != 0 on a device that does not "
                      "support it (pre-A9 hardware). Query Capabilities::isBaseInstanceSupported.");

    const auto& renderEncoder = context.getRenderEncoder();
    dynamicOffsetsBinder.bind(renderEncoder);
    if (baseInstance == 0) {
        [renderEncoder drawPrimitives:renderPipelineInfo.primitiveType
                          vertexStart:firstVertex
                          vertexCount:vertexCount
                        instanceCount:instanceCount];
    } else {
        // baseInstance variant: requires iOS 9 / macOS 10.13. snap-rhi's minimum deployment targets
        // exceed this; only used when callers explicitly pass baseInstance != 0.
        [renderEncoder drawPrimitives:renderPipelineInfo.primitiveType
                          vertexStart:firstVertex
                          vertexCount:vertexCount
                        instanceCount:instanceCount
                         baseInstance:baseInstance];
    }
}

void RenderCommandEncoder::drawIndexed(const uint32_t indexCount,
                                       const uint32_t firstIndex,
                                       const uint32_t instanceCount,
                                       const uint32_t baseInstance) {
    SNAP_RHI_VALIDATE(validationLayer,
                      baseInstance == 0 || getDevice()->getCapabilities().isBaseInstanceSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::drawIndexed] baseInstance != 0 on a device that does not "
                      "support it (pre-A9 hardware). Query Capabilities::isBaseInstanceSupported.");

    assert(indexBufferInfo.indexBuffer);
    const uint32_t indexBufferOffset =
        firstIndex * getIndexTypeByteSize(renderPipelineInfo.indexType) + indexBufferInfo.offset;

    const auto& renderEncoder = context.getRenderEncoder();
    dynamicOffsetsBinder.bind(renderEncoder);
    if (baseInstance == 0) {
        // Pre-A9 hardware doesn't support non-zero baseVertex; keep the original selector for the common path.
        [renderEncoder drawIndexedPrimitives:renderPipelineInfo.primitiveType
                                  indexCount:indexCount
                                   indexType:renderPipelineInfo.indexType
                                 indexBuffer:indexBufferInfo.indexBuffer->getBuffer()
                           indexBufferOffset:indexBufferOffset
                               instanceCount:instanceCount];
    } else {
        // The only Metal variant that exposes baseInstance for indexed draws also takes baseVertex.
        // We pass baseVertex=0. This API requires A9+ (iOS 9 / macOS 10.13).
        [renderEncoder drawIndexedPrimitives:renderPipelineInfo.primitiveType
                                  indexCount:indexCount
                                   indexType:renderPipelineInfo.indexType
                                 indexBuffer:indexBufferInfo.indexBuffer->getBuffer()
                           indexBufferOffset:indexBufferOffset
                               instanceCount:instanceCount
                                  baseVertex:0
                                baseInstance:baseInstance];
    }
}

void RenderCommandEncoder::drawIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) {
    SNAP_RHI_VALIDATE(validationLayer,
                      getDevice()->getCapabilities().isIndirectDrawSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::drawIndirect] called on a device that does not "
                      "support indirect draws. Query Capabilities::isIndirectDrawSupported.");

    dynamicOffsetsBinder.bind(context.getRenderEncoder());

    Buffer* mtlArgsBuffer = snap::rhi::backend::common::smart_cast<Buffer>(argsBuffer);
    assert(mtlArgsBuffer);
    resourceResidencySet.track(argsBuffer);

    [context.getRenderEncoder() drawPrimitives:renderPipelineInfo.primitiveType
                                indirectBuffer:mtlArgsBuffer->getBuffer()
                          indirectBufferOffset:offset];
}

void RenderCommandEncoder::drawIndexedIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) {
    SNAP_RHI_VALIDATE(validationLayer,
                      getDevice()->getCapabilities().isIndirectDrawSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::drawIndexedIndirect] called on a device that does not "
                      "support indirect draws. Query Capabilities::isIndirectDrawSupported.");

    dynamicOffsetsBinder.bind(context.getRenderEncoder());

    assert(indexBufferInfo.indexBuffer);
    Buffer* mtlArgsBuffer = snap::rhi::backend::common::smart_cast<Buffer>(argsBuffer);
    assert(mtlArgsBuffer);
    resourceResidencySet.track(argsBuffer);

    [context.getRenderEncoder() drawIndexedPrimitives:renderPipelineInfo.primitiveType
                                            indexType:renderPipelineInfo.indexType
                                          indexBuffer:indexBufferInfo.indexBuffer->getBuffer()
                                    indexBufferOffset:indexBufferInfo.offset
                                       indirectBuffer:mtlArgsBuffer->getBuffer()
                                 indirectBufferOffset:offset];
}

void RenderCommandEncoder::multiDrawIndirect(snap::rhi::Buffer* argsBuffer,
                                             uint64_t offset,
                                             uint32_t drawCount,
                                             uint32_t stride) {
    SNAP_RHI_VALIDATE(validationLayer,
                      getDevice()->getCapabilities().isMultiDrawIndirectSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::multiDrawIndirect] called on a device that does not "
                      "support multi-draw indirect. Query Capabilities::isMultiDrawIndirectSupported.");

    dynamicOffsetsBinder.bind(context.getRenderEncoder());

    Buffer* mtlArgsBuffer = snap::rhi::backend::common::smart_cast<Buffer>(argsBuffer);
    assert(mtlArgsBuffer);
    resourceResidencySet.track(argsBuffer);

    // Metal has no buffer-driven multi-draw entry point (drawPrimitives:indirectBuffer: reads exactly one
    // command), so issue one single-draw indirect per record, advancing the indirect-buffer offset by stride.
    // The CPU-provided drawCount makes this equivalent; a GPU-produced count would need an
    // MTLIndirectCommandBuffer (a separate, deferred capability).
    for (uint32_t i = 0; i < drawCount; ++i) {
        [context.getRenderEncoder() drawPrimitives:renderPipelineInfo.primitiveType
                                    indirectBuffer:mtlArgsBuffer->getBuffer()
                              indirectBufferOffset:offset + static_cast<uint64_t>(i) * stride];
    }
}

void RenderCommandEncoder::multiDrawIndexedIndirect(snap::rhi::Buffer* argsBuffer,
                                                    uint64_t offset,
                                                    uint32_t drawCount,
                                                    uint32_t stride) {
    SNAP_RHI_VALIDATE(validationLayer,
                      getDevice()->getCapabilities().isMultiDrawIndirectSupported,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[Metal::RenderCommandEncoder::multiDrawIndexedIndirect] called on a device that does not "
                      "support multi-draw indirect. Query Capabilities::isMultiDrawIndirectSupported.");

    dynamicOffsetsBinder.bind(context.getRenderEncoder());

    assert(indexBufferInfo.indexBuffer);
    Buffer* mtlArgsBuffer = snap::rhi::backend::common::smart_cast<Buffer>(argsBuffer);
    assert(mtlArgsBuffer);
    resourceResidencySet.track(argsBuffer);

    // No buffer-driven multi-draw entry point on Metal, so issue one single-draw indexed indirect per record,
    // advancing the indirect-buffer offset by stride (the CPU-provided drawCount makes this equivalent).
    for (uint32_t i = 0; i < drawCount; ++i) {
        [context.getRenderEncoder() drawIndexedPrimitives:renderPipelineInfo.primitiveType
                                                indexType:renderPipelineInfo.indexType
                                              indexBuffer:indexBufferInfo.indexBuffer->getBuffer()
                                        indexBufferOffset:indexBufferInfo.offset
                                           indirectBuffer:mtlArgsBuffer->getBuffer()
                                     indirectBufferOffset:offset + static_cast<uint64_t>(i) * stride];
    }
}

void RenderCommandEncoder::setDepthBias(float depthBiasConstantFactor,
                                        float depthBiasSlopeFactor,
                                        float depthBiasClamp) {
    renderPipelineInfo.depthBiasConstantFactor = depthBiasConstantFactor;
    renderPipelineInfo.depthBiasSlopeFactor = depthBiasSlopeFactor;
    renderPipelineInfo.depthBiasClamp = depthBiasClamp;

    if (renderPipelineInfo.depthBiasEnabled) {
        [context.getRenderEncoder() setDepthBias:renderPipelineInfo.depthBiasConstantFactor
                                      slopeScale:renderPipelineInfo.depthBiasSlopeFactor
                                           clamp:renderPipelineInfo.depthBiasClamp];
    } else {
        [context.getRenderEncoder() setDepthBias:0.0f slopeScale:0.0f clamp:0.0f];
    }
}

void RenderCommandEncoder::setStencilReference(const snap::rhi::StencilFace face, const uint32_t reference) {
    switch (face) {
        case snap::rhi::StencilFace::Front: {
            renderPipelineInfo.stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Front)] = reference;
        } break;

        case snap::rhi::StencilFace::Back: {
            renderPipelineInfo.stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Back)] = reference;
        } break;

        case snap::rhi::StencilFace::FrontAndBack: {
            renderPipelineInfo.stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Front)] = reference;
            renderPipelineInfo.stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Back)] = reference;
        } break;

        default:
            snap::rhi::common::throwException("unsupported StencilFace");
    }

    [context.getRenderEncoder()
        setStencilFrontReferenceValue:renderPipelineInfo
                                          .stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Front)]
                   backReferenceValue:renderPipelineInfo
                                          .stencilReference[static_cast<uint32_t>(snap::rhi::StencilFace::Back)]];
}

void RenderCommandEncoder::setBlendConstants(const float r, const float g, const float b, const float a) {
    [context.getRenderEncoder() setBlendColorRed:r green:g blue:b alpha:a];
}

void RenderCommandEncoder::invokeCustomCallback(std::function<void()>* callback) {
    (*callback)();
}

void RenderCommandEncoder::pipelineBarrier(snap::rhi::PipelineStageBits srcStageMask,
                                           snap::rhi::PipelineStageBits dstStageMask,
                                           snap::rhi::DependencyFlags dependencyFlags,
                                           std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                                           std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                                           std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    // Interop textures must always be tracked for cross-API preservation, even when the barrier is
    // a pure (Vulkan-only) layout transition that we will otherwise skip.
    for (uint32_t i = 0; i < textureMemoryBarriers.size(); ++i) {
        commandBuffer->tryPreserveInteropTexture(textureMemoryBarriers[i].texture);
    }

    // Texture layouts don't exist on Metal — only real write→* dependencies require a native
    // memoryBarrier call. Skip when the payload is purely Vulkan-style layout bookkeeping.
    if (!barrierRequiresNativeSync(memoryBarriers, bufferMemoryBarriers, textureMemoryBarriers)) {
        return;
    }

#if SNAP_RHI_OS_MACOS()
    if (@available(macOS 10.14, macCatalyst 13.0, *)) {
        snap::rhi::common::small_vector<id, 8> objects;
        const auto flushObjects = [&] {
            if (!objects.empty()) {
                [context.getRenderEncoder() memoryBarrierWithResources:objects.data()
                                                                 count:objects.size()
                                                           afterStages:convertTo(srcStageMask)
                                                          beforeStages:convertTo(dstStageMask)];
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
            if (@available(macOS 10.14, macCatalyst 13.0, *)) {
                scope = scope | MTLBarrierScopeRenderTargets;
            }

            [context.getRenderEncoder() memoryBarrierWithScope:scope
                                                   afterStages:convertTo(srcStageMask)
                                                  beforeStages:convertTo(dstStageMask)];
        }
    }
#endif
}

void RenderCommandEncoder::endEncoding() {
    context.endRender();
    RenderCommandEncoderBase::onEndEncoding();
    dynamicOffsetsBinder.clear();
}
} // namespace snap::rhi::backend::metal
