#include "snap/rhi/backend/noop/RenderCommandEncoder.hpp"

#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/backend/noop/CommandBuffer.hpp"

#include <cassert>

namespace snap::rhi::backend::noop {
RenderCommandEncoder::RenderCommandEncoder(snap::rhi::backend::common::Device* device, CommandBuffer* commandBuffer)
    : RenderCommandEncoderBase(device, commandBuffer) {}

void RenderCommandEncoder::beginEncoding(const RenderPassBeginInfo& renderPassBeginInfo) {
    assert(renderPassBeginInfo.framebuffer);
    assert(renderPassBeginInfo.renderPass);
    onBeginEncoding();
}

void RenderCommandEncoder::beginEncoding(const RenderingInfo& /*renderingInfo*/) {
    onBeginEncoding();
}

void RenderCommandEncoder::setViewport(const snap::rhi::Viewport& /*viewport*/) {}

void RenderCommandEncoder::bindRenderPipeline(snap::rhi::RenderPipeline* pipeline) {
    assert(pipeline);
}

void RenderCommandEncoder::bindDescriptorSet(uint32_t /*binding*/,
                                             snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                             snap::rhi::DescriptorSet* descriptorSet,
                                             std::span<const uint32_t> /*dynamicOffsets*/) {
    assert(descriptorSet);
}

void RenderCommandEncoder::bindDescriptorSets(uint32_t /*firstBinding*/,
                                              snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                              std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                              std::span<const uint32_t> /*dynamicOffsets*/) {
    for ([[maybe_unused]] auto* ds : descriptorSets) {
        assert(ds);
    }
}

void RenderCommandEncoder::bindVertexBuffers(const uint32_t /*firstBinding*/,
                                             snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                             std::span<Buffer* const> buffers,
                                             std::span<const uint32_t> offsets) {
    assert(buffers.size() <= offsets.size());
    for (auto* b : buffers) {
        assert(b);
        const auto& bufferInfo = b->getCreateInfo();
        SNAP_RHI_VALIDATE(validationLayer,
                          (bufferInfo.bufferUsage & snap::rhi::BufferUsage::VertexBuffer) ==
                              snap::rhi::BufferUsage::VertexBuffer,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[RenderCommandEncoder::bindVertexBuffers] buffer must have buffer usage VertexBuffer");
    }
}

void RenderCommandEncoder::bindVertexBuffer(const uint32_t /*binding*/,
                                            snap::rhi::PipelineLayout* /*pipelineLayout*/,
                                            snap::rhi::Buffer* buffer,
                                            const uint32_t /*offset*/) {
    assert(buffer);

    const auto& bufferInfo = buffer->getCreateInfo();
    SNAP_RHI_VALIDATE(validationLayer,
                      (bufferInfo.bufferUsage & snap::rhi::BufferUsage::VertexBuffer) ==
                          snap::rhi::BufferUsage::VertexBuffer,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[RenderCommandEncoder::bindVertexBuffer] buffer must have buffer usage VertexBuffer");
}

void RenderCommandEncoder::bindIndexBuffer(snap::rhi::Buffer* indexBuffer,
                                           const uint32_t /*offset*/,
                                           const snap::rhi::IndexType /*indexType*/) {
    assert(indexBuffer);

    const auto& bufferInfo = indexBuffer->getCreateInfo();
    SNAP_RHI_VALIDATE(validationLayer,
                      (bufferInfo.bufferUsage & snap::rhi::BufferUsage::IndexBuffer) ==
                          snap::rhi::BufferUsage::IndexBuffer,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[RenderCommandEncoder::bindIndexBuffer] buffer must have buffer usage IndexBuffer");
}

void RenderCommandEncoder::draw(const uint32_t /*vertexCount*/,
                                const uint32_t /*firstVertex*/,
                                const uint32_t /*instanceCount*/,
                                const uint32_t /*baseInstance*/) {}

void RenderCommandEncoder::drawIndexed(const uint32_t /*indexCount*/,
                                       const uint32_t /*firstIndex*/,
                                       const uint32_t /*instanceCount*/,
                                       const uint32_t /*baseInstance*/) {}

void RenderCommandEncoder::drawIndirect(snap::rhi::Buffer* argsBuffer, uint64_t /*offset*/) {
    assert(argsBuffer);
}

void RenderCommandEncoder::drawIndexedIndirect(snap::rhi::Buffer* argsBuffer, uint64_t /*offset*/) {
    assert(argsBuffer);
}

void RenderCommandEncoder::multiDrawIndirect(snap::rhi::Buffer* argsBuffer,
                                             uint64_t /*offset*/,
                                             uint32_t /*drawCount*/,
                                             uint32_t /*stride*/) {
    assert(argsBuffer);
}

void RenderCommandEncoder::multiDrawIndexedIndirect(snap::rhi::Buffer* argsBuffer,
                                                    uint64_t /*offset*/,
                                                    uint32_t /*drawCount*/,
                                                    uint32_t /*stride*/) {
    assert(argsBuffer);
}

void RenderCommandEncoder::multiDrawIndirectCount(snap::rhi::Buffer* argsBuffer,
                                                  uint64_t /*offset*/,
                                                  snap::rhi::Buffer* countBuffer,
                                                  uint64_t /*countOffset*/,
                                                  uint32_t /*maxDrawCount*/,
                                                  uint32_t /*stride*/) {
    assert(argsBuffer);
    assert(countBuffer);
}

void RenderCommandEncoder::multiDrawIndexedIndirectCount(snap::rhi::Buffer* argsBuffer,
                                                         uint64_t /*offset*/,
                                                         snap::rhi::Buffer* countBuffer,
                                                         uint64_t /*countOffset*/,
                                                         uint32_t /*maxDrawCount*/,
                                                         uint32_t /*stride*/) {
    assert(argsBuffer);
    assert(countBuffer);
}

void RenderCommandEncoder::setDepthBias(float /*depthBiasConstantFactor*/,
                                        float /*depthBiasSlopeFactor*/,
                                        float /*depthBiasClamp*/) {}

void RenderCommandEncoder::setStencilReference(const snap::rhi::StencilFace /*face*/, const uint32_t /*reference*/) {}

void RenderCommandEncoder::setBlendConstants(const float /*r*/,
                                             const float /*g*/,
                                             const float /*b*/,
                                             const float /*a*/) {}

void RenderCommandEncoder::invokeCustomCallback(std::function<void()>* /*callback*/) {}

void RenderCommandEncoder::endEncoding() {
    onEndEncoding();
}
} // namespace snap::rhi::backend::noop
