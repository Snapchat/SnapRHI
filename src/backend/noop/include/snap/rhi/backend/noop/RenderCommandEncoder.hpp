#pragma once

#include "snap/rhi/RenderCommandEncoder.hpp"
#include "snap/rhi/backend/noop/CommandEncoder.hpp"
#include <span>

namespace snap::rhi::backend::noop {
class CommandBuffer;

class RenderCommandEncoder final : public RenderCommandEncoderBase {
public:
    RenderCommandEncoder(snap::rhi::backend::common::Device* device,
                         snap::rhi::backend::noop::CommandBuffer* commandBuffer);
    ~RenderCommandEncoder() override = default;

    void beginEncoding(const RenderPassBeginInfo& renderPassBeginInfo) override;
    void beginEncoding(const RenderingInfo& renderingInfo) override;
    void setViewport(const snap::rhi::Viewport& viewport) override;
    void bindRenderPipeline(snap::rhi::RenderPipeline* pipeline) override;
    void bindDescriptorSet(uint32_t binding,
                           snap::rhi::PipelineLayout* pipelineLayout,
                           snap::rhi::DescriptorSet* descriptorSet,
                           std::span<const uint32_t> dynamicOffsets) override;
    void bindDescriptorSets(uint32_t firstBinding,
                            snap::rhi::PipelineLayout* pipelineLayout,
                            std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                            std::span<const uint32_t> dynamicOffsets) override;
    void bindVertexBuffers(const uint32_t firstBinding,
                           snap::rhi::PipelineLayout* pipelineLayout,
                           std::span<snap::rhi::Buffer* const> buffers,
                           std::span<const uint32_t> offsets) override;
    void bindVertexBuffer(const uint32_t binding,
                          snap::rhi::PipelineLayout* pipelineLayout,
                          snap::rhi::Buffer* buffer,
                          const uint32_t offset) override;
    void bindIndexBuffer(snap::rhi::Buffer* indexBuffer,
                         const uint32_t offset,
                         const snap::rhi::IndexType indexType) override;
    void draw(const uint32_t vertexCount,
              const uint32_t firstVertex,
              const uint32_t instanceCount,
              const uint32_t baseInstance) override;
    void drawIndexed(const uint32_t indexCount,
                     const uint32_t firstIndex,
                     const uint32_t instanceCount,
                     const uint32_t baseInstance) override;
    void drawIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) override;
    void drawIndexedIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) override;
    void multiDrawIndirect(snap::rhi::Buffer* argsBuffer,
                           uint64_t offset,
                           uint32_t drawCount,
                           uint32_t stride) override;
    void multiDrawIndexedIndirect(snap::rhi::Buffer* argsBuffer,
                                  uint64_t offset,
                                  uint32_t drawCount,
                                  uint32_t stride) override;
    void multiDrawIndirectCount(snap::rhi::Buffer* argsBuffer,
                                uint64_t offset,
                                snap::rhi::Buffer* countBuffer,
                                uint64_t countOffset,
                                uint32_t maxDrawCount,
                                uint32_t stride) override;
    void multiDrawIndexedIndirectCount(snap::rhi::Buffer* argsBuffer,
                                       uint64_t offset,
                                       snap::rhi::Buffer* countBuffer,
                                       uint64_t countOffset,
                                       uint32_t maxDrawCount,
                                       uint32_t stride) override;

    void setDepthBias(float depthBiasConstantFactor, float depthBiasSlopeFactor, float depthBiasClamp) override;
    void setStencilReference(const snap::rhi::StencilFace face, const uint32_t reference) override;
    void setBlendConstants(const float r, const float g, const float b, const float a) override;

    void invokeCustomCallback(std::function<void()>* callback) override;
    void endEncoding() override;
};

} // namespace snap::rhi::backend::noop
