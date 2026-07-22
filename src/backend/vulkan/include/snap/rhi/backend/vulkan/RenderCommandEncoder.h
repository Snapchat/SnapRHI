#pragma once

#include "snap/rhi/Limits.h"
#include "snap/rhi/RenderCommandEncoder.hpp"
#include "snap/rhi/backend/vulkan/CommandEncoder.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;
class Buffer;
class Framebuffer;

class RenderCommandEncoder final : public RenderCommandEncoderBase {
public:
    RenderCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                         snap::rhi::backend::vulkan::CommandBuffer* commandBuffer);
    ~RenderCommandEncoder() override;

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
    void bindIndexBuffer(snap::rhi::Buffer* indexBuffer, const uint32_t offset, const IndexType indexType) override;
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
    void setStencilReference(const StencilFace face, const uint32_t reference) override;
    void setBlendConstants(const float r, const float g, const float b, const float a) override;
    void invokeCustomCallback(std::function<void()>* callback) override;
    void endEncoding() override;

private:
    template<bool Indexed>
    void emitMultiDrawIndirect(VkBuffer argsBuffer, uint64_t offset, uint32_t drawCount, uint32_t stride);

    template<bool Indexed>
    void multiDrawIndirectCountImpl(snap::rhi::Buffer* argsBuffer,
                                    uint64_t offset,
                                    snap::rhi::Buffer* countBuffer,
                                    uint64_t countOffset,
                                    uint32_t maxDrawCount,
                                    uint32_t stride);

    template<bool Indexed>
    void emitMultiDrawIndirectCount(VkBuffer argsBuffer,
                                    uint64_t offset,
                                    VkBuffer countBuffer,
                                    uint64_t countOffset,
                                    uint32_t maxDrawCount,
                                    uint32_t stride);

    const uint32_t apiVersion = 0;

    const bool multiDrawIndirectNativeSupported = false;
    const bool drawIndirectCountSupported = false;
    const PFN_vkCmdDrawIndirectCount cmdDrawIndirectCountFn = nullptr;
    const PFN_vkCmdDrawIndexedIndirectCount cmdDrawIndexedIndirectCountFn = nullptr;

    bool isDynamicRenderingUsed = false;
    snap::rhi::PassTimestampWrites timestampWrites{};
};
} // namespace snap::rhi::backend::vulkan
