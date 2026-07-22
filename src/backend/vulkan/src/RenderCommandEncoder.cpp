#include "snap/rhi/backend/vulkan/RenderCommandEncoder.h"
#include "snap/rhi/Exception.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/ComputePipeline.h"
#include "snap/rhi/backend/vulkan/DescriptorSet.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Framebuffer.h"
#include "snap/rhi/backend/vulkan/PipelineLayout.h"
#include "snap/rhi/backend/vulkan/RenderPass.h"
#include "snap/rhi/backend/vulkan/RenderPipeline.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/common/Throw.h"
#include "snap/rhi/common/inplace_vector.h"
#include <array>

namespace snap::rhi::backend::vulkan {
RenderCommandEncoder::RenderCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                                           snap::rhi::backend::vulkan::CommandBuffer* commandBuffer)
    : RenderCommandEncoderBase(vkDevice, commandBuffer),
      apiVersion(vkDevice->getPhysicalDeviceProperties().apiVersion),
      multiDrawIndirectNativeSupported(vkDevice->getPhysicalDeviceFeatures().multiDrawIndirect == VK_TRUE),
      drawIndirectCountSupported(vkDevice->getCapabilities().isDrawIndirectCountSupported),
      cmdDrawIndirectCountFn(vkCmdDrawIndirectCount ? vkCmdDrawIndirectCount : vkCmdDrawIndirectCountKHR),
      cmdDrawIndexedIndirectCountFn(vkCmdDrawIndexedIndirectCount ? vkCmdDrawIndexedIndirectCount :
                                                                    vkCmdDrawIndexedIndirectCountKHR) {}

RenderCommandEncoder::~RenderCommandEncoder() {}

void RenderCommandEncoder::beginEncoding(const RenderPassBeginInfo& renderPassBeginInfo) {
    RenderCommandEncoderBase::onBeginEncoding();
    timestampWrites = renderPassBeginInfo.timestampWrites;
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    SNAP_RHI_VALIDATE(validationLayer,
                      renderPassBeginInfo.framebuffer != nullptr,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::RenderCommandEncoderOp,
                      "[Vulkan::RenderCommandEncoder] Framebuffer must be specified for RenderPassBeginInfo");
    SNAP_RHI_VALIDATE(validationLayer,
                      renderPassBeginInfo.renderPass != nullptr,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::RenderCommandEncoderOp,
                      "[Vulkan::RenderCommandEncoder] RenderPass must be specified for RenderPassBeginInfo");

    auto* vkFramebuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Framebuffer>(
        renderPassBeginInfo.framebuffer);
    auto* vkRenderPass =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPass>(renderPassBeginInfo.renderPass);
    const auto& framebufferCreateInfo = renderPassBeginInfo.framebuffer->getCreateInfo();

    for (auto* trackable : vkFramebuffer->getAttachmentTrackables()) {
        resourceResidencySet.track(trackable);
    }
    resourceResidencySet.track(renderPassBeginInfo.framebuffer);
    resourceResidencySet.track(renderPassBeginInfo.renderPass);
    resourceResidencySet.track(framebufferCreateInfo.renderPass);

    snap::rhi::common::inplace_vector<VkImageView, snap::rhi::MaxAttachments> imagelessViews;
    VkRenderPassAttachmentBeginInfo attachmentBeginInfo{
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_ATTACHMENT_BEGIN_INFO,
        .pNext = nullptr,
        .attachmentCount = 0,
        .pAttachments = nullptr,
    };
    const bool isImageless = framebufferCreateInfo.imageless;
    if (isImageless) {
        const auto& renderPassInfo = vkRenderPass->getCreateInfo();
        SNAP_RHI_VALIDATE(validationLayer,
                          renderPassBeginInfo.imagelessAttachments.size() == renderPassInfo.attachments.size(),
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::RenderCommandEncoderOp,
                          "[Vulkan::RenderCommandEncoder] imagelessAttachments count must match render pass "
                          "attachmentCount");
        const uint32_t fbLayerCount = framebufferCreateInfo.layers > 1 ? framebufferCreateInfo.layers : 1;
        for (size_t idx = 0; idx < renderPassBeginInfo.imagelessAttachments.size(); ++idx) {
            auto* texture = renderPassBeginInfo.imagelessAttachments[idx];
            auto* vkTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(texture);
            const auto& textureInfo = vkTexture->getCreateInfo();
            const auto& textureViewInfo = vkTexture->getViewCreateInfo();
            const auto& attachmentDesc = renderPassInfo.attachments[idx];
            const snap::rhi::TextureSubresourceRange range{
                .baseMipLevel = textureViewInfo.viewInfo.range.baseMipLevel + attachmentDesc.mipLevel,
                .levelCount = 1,
                .baseArrayLayer = textureViewInfo.viewInfo.range.baseArrayLayer + attachmentDesc.layer,
                .layerCount = fbLayerCount,
            };

            SNAP_RHI_VALIDATE(validationLayer,
                              range.baseMipLevel < textureInfo.mipLevels,
                              snap::rhi::ReportLevel::CriticalError,
                              snap::rhi::ValidationTag::RenderCommandEncoderOp,
                              "[Vulkan::RenderCommandEncoder] imageless attachment mipLevel out of range for texture");

            const uint32_t arraySize =
                textureInfo.textureType == snap::rhi::TextureType::Texture3D ?
                    textureInfo.size.depth :
                    snap::rhi::backend::vulkan::getArraySize(textureInfo.textureType, textureInfo.size);
            SNAP_RHI_VALIDATE(validationLayer,
                              range.baseArrayLayer < arraySize,
                              snap::rhi::ReportLevel::CriticalError,
                              snap::rhi::ValidationTag::RenderCommandEncoderOp,
                              "[Vulkan::RenderCommandEncoder] imageless attachment layer out of range for texture");

            imagelessViews.push_back(resolveImageView(vkTexture, range));
            resourceResidencySet.track(texture);
        }
        attachmentBeginInfo.attachmentCount = static_cast<uint32_t>(imagelessViews.size());
        attachmentBeginInfo.pAttachments = imagelessViews.data();
    }

    assert(renderPassBeginInfo.clearValues.size() <= snap::rhi::MaxAttachments);
    std::array<VkClearValue, snap::rhi::MaxAttachments> clearValues{};
    for (size_t i = 0; i < renderPassBeginInfo.clearValues.size(); ++i) {
        const auto& clearValue = renderPassBeginInfo.clearValues[i];
        clearValues[i].color.uint32[0] = clearValue.color.uint32[0];
        clearValues[i].color.uint32[1] = clearValue.color.uint32[1];
        clearValues[i].color.uint32[2] = clearValue.color.uint32[2];
        clearValues[i].color.uint32[3] = clearValue.color.uint32[3];
    }

    VkRenderPassBeginInfo vkRenderPassBeginInfo{
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .pNext = isImageless ? &attachmentBeginInfo : nullptr,
        .renderPass = vkRenderPass->getRenderPass(),
        .framebuffer = vkFramebuffer->getFramebuffer(),
        .renderArea =
            {
                .offset = {0, 0},
                .extent = {framebufferCreateInfo.width, framebufferCreateInfo.height},
            },
        .clearValueCount = static_cast<uint32_t>(renderPassBeginInfo.clearValues.size()),
        .pClearValues = clearValues.data(),
    };
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/true);
    vkCmdBeginRenderPass(vkCmdBuffer->getCommandBuffer(), &vkRenderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
    isDynamicRenderingUsed = false;
}

void RenderCommandEncoder::beginEncoding(const RenderingInfo& renderingInfo) {
    RenderCommandEncoderBase::onBeginEncoding();
    timestampWrites = renderingInfo.timestampWrites;

    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    uint32_t renderAreaWidth = 0;
    uint32_t renderAreaHeight = 0;

    auto attachmentProcessFunc = [&](const auto& attachment) {
        auto* vkTexture =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(attachment.attachment.texture);
        const auto& textureInfo = vkTexture->getCreateInfo();
        const auto& textureViewInfo = vkTexture->getViewCreateInfo();
        resourceResidencySet.track(vkTexture);

        VkImageView vkImageView = VK_NULL_HANDLE;
        if (renderingInfo.layers > 1 && renderingInfo.viewMask != 0) {
            const snap::rhi::TextureSubresourceRange range{
                .baseMipLevel = textureViewInfo.viewInfo.range.baseMipLevel + attachment.attachment.mipLevel,
                .levelCount = 1,
                .baseArrayLayer = textureViewInfo.viewInfo.range.baseArrayLayer,
                .layerCount = renderingInfo.layers,
            };
            vkImageView = resolveImageView(vkTexture, range);
        } else {
            const snap::rhi::TextureSubresourceRange range{
                .baseMipLevel = textureViewInfo.viewInfo.range.baseMipLevel + attachment.attachment.mipLevel,
                .levelCount = 1,
                .baseArrayLayer = textureViewInfo.viewInfo.range.baseArrayLayer + attachment.attachment.layer,
                .layerCount = 1,
            };
            vkImageView = resolveImageView(vkTexture, range);
        }
        const VkImageLayout vkImageLayout = toVkImageLayout(attachment.layout);

        auto* vkResolveTexture = attachment.resolveAttachment.texture ?
                                     snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(
                                         attachment.resolveAttachment.texture) :
                                     nullptr;
        VkImageView vkResolveImageView = VK_NULL_HANDLE;
        VkImageLayout vkResolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkResolveTexture) {
            const auto& resolveTextureViewInfo = vkResolveTexture->getViewCreateInfo();
            resourceResidencySet.track(vkResolveTexture);
            if (renderingInfo.layers > 1 && renderingInfo.viewMask != 0) {
                const snap::rhi::TextureSubresourceRange range{
                    .baseMipLevel =
                        resolveTextureViewInfo.viewInfo.range.baseMipLevel + attachment.resolveAttachment.mipLevel,
                    .levelCount = 1,
                    .baseArrayLayer = resolveTextureViewInfo.viewInfo.range.baseArrayLayer,
                    .layerCount = renderingInfo.layers,
                };
                vkResolveImageView = resolveImageView(vkResolveTexture, range);
            } else {
                const snap::rhi::TextureSubresourceRange range{
                    .baseMipLevel =
                        resolveTextureViewInfo.viewInfo.range.baseMipLevel + attachment.resolveAttachment.mipLevel,
                    .levelCount = 1,
                    .baseArrayLayer =
                        resolveTextureViewInfo.viewInfo.range.baseArrayLayer + attachment.resolveAttachment.layer,
                    .layerCount = 1,
                };
                vkResolveImageView = resolveImageView(vkResolveTexture, range);
            }
            vkResolveImageLayout = toVkImageLayout(attachment.resolveLayout);
        }

        renderAreaWidth = std::max(renderAreaWidth, textureInfo.size.width);
        renderAreaHeight = std::max(renderAreaHeight, textureInfo.size.height);

        return VkRenderingAttachmentInfo{
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .pNext = nullptr,
            .imageView = vkImageView,
            .imageLayout = vkImageLayout,
            .resolveMode = vkResolveTexture ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE,
            .resolveImageView = vkResolveImageView,
            .resolveImageLayout = vkResolveImageLayout,
            .loadOp = snap::rhi::backend::vulkan::toVkAttachmentLoadOp(attachment.loadOp),
            .storeOp = snap::rhi::backend::vulkan::toVkAttachmentStoreOp(attachment.storeOp),
            .clearValue =
                {
                    .color =
                        {
                            .uint32 =
                                {
                                    attachment.clearValue.color.uint32[0],
                                    attachment.clearValue.color.uint32[1],
                                    attachment.clearValue.color.uint32[2],
                                    attachment.clearValue.color.uint32[3],
                                },
                        },
                },
        };
    };

    // Color attachments live at indices [0, colorAttachmentsCount), then optional depth, then optional stencil.
    constexpr size_t kMaxRenderingAttachments = snap::rhi::MaxColorAttachments + 2;
    assert(renderingInfo.colorAttachments.size() <= snap::rhi::MaxColorAttachments);
    snap::rhi::common::inplace_vector<VkRenderingAttachmentInfo, kMaxRenderingAttachments> renderingAttachments;
    for (const auto& info : renderingInfo.colorAttachments) {
        renderingAttachments.push_back(attachmentProcessFunc(info));
    }

    VkRenderingAttachmentInfo* depthAttachment = nullptr;
    if (renderingInfo.depthAttachment.attachment.texture) {
        renderingAttachments.push_back(attachmentProcessFunc(renderingInfo.depthAttachment));
        depthAttachment = &renderingAttachments.back();
    }

    VkRenderingAttachmentInfo* stencilAttachment = nullptr;
    if (renderingInfo.stencilAttachment.attachment.texture) {
        renderingAttachments.push_back(attachmentProcessFunc(renderingInfo.stencilAttachment));
        stencilAttachment = &renderingAttachments.back();
    }

    // Vulkan spec: when viewMask != 0 (multiview), layerCount must be 1.
    // The viewMask bitmask determines which array layers are rendered to.
    const uint32_t vkLayerCount = (renderingInfo.viewMask != 0) ? 1 : renderingInfo.layers;

    VkRenderingInfo vkRenderingInfo{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .pNext = nullptr,
        /**
         * https://registry.khronos.org/vulkan/specs/latest/man/html/VkRenderingFlagBits.html
         */
        .flags = 0,
        .renderArea =
            {
                .offset = {0, 0},
                .extent = {renderAreaWidth, renderAreaHeight},
            },
        .layerCount = vkLayerCount,
        .viewMask = renderingInfo.viewMask,
        .colorAttachmentCount = static_cast<uint32_t>(renderingInfo.colorAttachments.size()),
        .pColorAttachments = renderingAttachments.data(),
        .pDepthAttachment = depthAttachment,
        .pStencilAttachment = stencilAttachment,
    };

    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/true);
    auto beginRenderingFunc = apiVersion < VK_API_VERSION_1_3 ? vkCmdBeginRenderingKHR : vkCmdBeginRendering;
    beginRenderingFunc(vkCmdBuffer->getCommandBuffer(), &vkRenderingInfo);
    isDynamicRenderingUsed = true;
}

void RenderCommandEncoder::setViewport(const snap::rhi::Viewport& viewport) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    auto vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    VkViewport nativeViewport{
        .x = static_cast<float>(viewport.x),
        .y = static_cast<float>(viewport.y),
        .width = static_cast<float>(viewport.width),
        .height = static_cast<float>(viewport.height),
        .minDepth = viewport.znear,
        .maxDepth = viewport.zfar,
    };

    VkRect2D scissorRect{
        .offset = {static_cast<int32_t>(viewport.x), static_cast<int32_t>(viewport.y)},
        .extent = {viewport.width, viewport.height},
    };

    vkCmdSetViewport(vkCommandBuffer, 0, 1, &nativeViewport);
    vkCmdSetScissor(vkCommandBuffer, 0, 1, &scissorRect);
}

void RenderCommandEncoder::bindRenderPipeline(snap::rhi::RenderPipeline* pipeline) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();
    auto* vkPipeline = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPipeline>(pipeline);

    vkCmdBindPipeline(vkCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vkPipeline->getVkPipeline());
    resourceResidencySet.track(vkPipeline);
}

void RenderCommandEncoder::bindDescriptorSet(uint32_t binding,
                                             snap::rhi::PipelineLayout* pipelineLayout,
                                             snap::rhi::DescriptorSet* descriptorSet,
                                             std::span<const uint32_t> dynamicOffsets) {
    bindDescriptorSets(binding, pipelineLayout, std::span(&descriptorSet, 1), dynamicOffsets);
}

void RenderCommandEncoder::bindDescriptorSets(uint32_t firstBinding,
                                              snap::rhi::PipelineLayout* pipelineLayout,
                                              std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                              std::span<const uint32_t> dynamicOffsets) {
    if (!snap::rhi::backend::common::validateDescriptorSetBindings(
            validationLayer, firstBinding, pipelineLayout, descriptorSets, dynamicOffsets)) {
        return;
    }
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    auto* vkLayout = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::PipelineLayout>(pipelineLayout);

    std::array<VkDescriptorSet, snap::rhi::SupportedLimit::MaxBoundDescriptorSets> vkSets{};
    assert(descriptorSets.size() <= vkSets.size());
    assert(firstBinding <= vkSets.size() - descriptorSets.size());
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        auto* vkDescriptorSet =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::DescriptorSet>(descriptorSets[i]);
        vkDescriptorSet->prepareForBind(vkCmdBuffer);
        vkSets[i] = vkDescriptorSet->getVkDescriptorSet();
    }

    vkCmdBindDescriptorSets(vkCmdBuffer->getCommandBuffer(),
                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                            vkLayout->getPipelineLayout(),
                            firstBinding,
                            static_cast<uint32_t>(descriptorSets.size()),
                            vkSets.data(),
                            static_cast<uint32_t>(dynamicOffsets.size()),
                            dynamicOffsets.empty() ? nullptr : dynamicOffsets.data());
}

void RenderCommandEncoder::bindVertexBuffers(const uint32_t firstBinding,
                                             [[maybe_unused]] snap::rhi::PipelineLayout* pipelineLayout,
                                             std::span<snap::rhi::Buffer* const> buffers,
                                             std::span<const uint32_t> offsets) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    assert(buffers.size() <= snap::rhi::MaxVertexBuffers);
    assert(firstBinding <= snap::rhi::MaxVertexBuffers - buffers.size());
    assert(buffers.size() <= offsets.size());
    std::array<VkBuffer, snap::rhi::MaxVertexBuffers> vkBuffers{};
    std::array<VkDeviceSize, snap::rhi::MaxVertexBuffers> vkOffsets{};
    for (size_t i = 0; i < buffers.size(); ++i) {
        resourceResidencySet.track(buffers[i]);
        auto* vkBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(buffers[i]);
        vkBuffers[i] = vkBuffer->getVkBuffer();
        vkOffsets[i] = static_cast<VkDeviceSize>(offsets[i]);
    }

    vkCmdBindVertexBuffers(vkCmdBuffer->getCommandBuffer(),
                           firstBinding,
                           static_cast<uint32_t>(buffers.size()),
                           vkBuffers.data(),
                           vkOffsets.data());
}

void RenderCommandEncoder::bindVertexBuffer(const uint32_t binding,
                                            snap::rhi::PipelineLayout* pipelineLayout,
                                            snap::rhi::Buffer* buffer,
                                            uint32_t offset) {
    bindVertexBuffers(binding, pipelineLayout, std::span(&buffer, 1), std::span(&offset, 1));
}

void RenderCommandEncoder::bindIndexBuffer(snap::rhi::Buffer* indexBuffer,
                                           const uint32_t offset,
                                           const IndexType indexType) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    resourceResidencySet.track(indexBuffer);
    vkCmdBindIndexBuffer(
        vkCmdBuffer->getCommandBuffer(),
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(indexBuffer)->getVkBuffer(),
        static_cast<VkDeviceSize>(offset),
        snap::rhi::backend::vulkan::toVkIndexType(indexType));
}

void RenderCommandEncoder::draw(const uint32_t vertexCount,
                                const uint32_t firstVertex,
                                const uint32_t instanceCount,
                                const uint32_t baseInstance) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    vkCmdDraw(vkCmdBuffer->getCommandBuffer(), vertexCount, instanceCount, firstVertex, baseInstance);
}

void RenderCommandEncoder::drawIndexed(const uint32_t indexCount,
                                       const uint32_t firstIndex,
                                       const uint32_t instanceCount,
                                       const uint32_t baseInstance) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    vkCmdDrawIndexed(vkCmdBuffer->getCommandBuffer(), indexCount, instanceCount, firstIndex, 0, baseInstance);
}

void RenderCommandEncoder::drawIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) {
    assert(argsBuffer);
    resourceResidencySet.track(argsBuffer);
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    auto* vkArgsBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(argsBuffer);

    vkCmdDrawIndirect(
        vkCmdBuffer->getCommandBuffer(), vkArgsBuffer->getVkBuffer(), offset, 1, sizeof(VkDrawIndirectCommand));
}

void RenderCommandEncoder::drawIndexedIndirect(snap::rhi::Buffer* argsBuffer, uint64_t offset) {
    assert(argsBuffer);
    resourceResidencySet.track(argsBuffer);
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    auto* vkArgsBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(argsBuffer);

    vkCmdDrawIndexedIndirect(
        vkCmdBuffer->getCommandBuffer(), vkArgsBuffer->getVkBuffer(), offset, 1, sizeof(VkDrawIndexedIndirectCommand));
}

template<bool Indexed>
static void emitIndirectDraw(
    VkCommandBuffer cmd, VkBuffer argsBuffer, uint64_t offset, uint32_t drawCount, uint32_t stride) {
    if constexpr (Indexed) {
        vkCmdDrawIndexedIndirect(cmd, argsBuffer, offset, drawCount, stride);
    } else {
        vkCmdDrawIndirect(cmd, argsBuffer, offset, drawCount, stride);
    }
}

template<bool Indexed>
void RenderCommandEncoder::emitMultiDrawIndirect(VkBuffer argsBuffer,
                                                 uint64_t offset,
                                                 uint32_t drawCount,
                                                 uint32_t stride) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    const VkCommandBuffer cmd = vkCmdBuffer->getCommandBuffer();
    if (multiDrawIndirectNativeSupported) {
        emitIndirectDraw<Indexed>(cmd, argsBuffer, offset, drawCount, stride);
    } else {
        for (uint32_t i = 0; i < drawCount; ++i) {
            emitIndirectDraw<Indexed>(cmd, argsBuffer, offset + static_cast<uint64_t>(i) * stride, 1, stride);
        }
    }
}

void RenderCommandEncoder::multiDrawIndirect(snap::rhi::Buffer* argsBuffer,
                                             uint64_t offset,
                                             uint32_t drawCount,
                                             uint32_t stride) {
    assert(argsBuffer);
    resourceResidencySet.track(argsBuffer);
    auto* vkArgsBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(argsBuffer);
    emitMultiDrawIndirect</*Indexed=*/false>(vkArgsBuffer->getVkBuffer(), offset, drawCount, stride);
}

void RenderCommandEncoder::multiDrawIndexedIndirect(snap::rhi::Buffer* argsBuffer,
                                                    uint64_t offset,
                                                    uint32_t drawCount,
                                                    uint32_t stride) {
    assert(argsBuffer);
    resourceResidencySet.track(argsBuffer);
    auto* vkArgsBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(argsBuffer);
    emitMultiDrawIndirect</*Indexed=*/true>(vkArgsBuffer->getVkBuffer(), offset, drawCount, stride);
}

template<bool Indexed>
void RenderCommandEncoder::emitMultiDrawIndirectCount(VkBuffer argsBuffer,
                                                      uint64_t offset,
                                                      VkBuffer countBuffer,
                                                      uint64_t countOffset,
                                                      uint32_t maxDrawCount,
                                                      uint32_t stride) {
    using snap::rhi::backend::common::smart_cast;
    auto* vkCmdBuffer = smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    const VkCommandBuffer cmd = vkCmdBuffer->getCommandBuffer();

    if constexpr (Indexed) {
        cmdDrawIndexedIndirectCountFn(cmd, argsBuffer, offset, countBuffer, countOffset, maxDrawCount, stride);
    } else {
        cmdDrawIndirectCountFn(cmd, argsBuffer, offset, countBuffer, countOffset, maxDrawCount, stride);
    }
}

template<bool Indexed>
void RenderCommandEncoder::multiDrawIndirectCountImpl(snap::rhi::Buffer* argsBuffer,
                                                      uint64_t offset,
                                                      snap::rhi::Buffer* countBuffer,
                                                      uint64_t countOffset,
                                                      uint32_t maxDrawCount,
                                                      uint32_t stride) {
    using snap::rhi::backend::common::smart_cast;
    assert(argsBuffer);
    assert(countBuffer);

    if (!drawIndirectCountSupported) {
        snap::rhi::common::throwException<snap::rhi::UnsupportedOperationException>(
            "[Vulkan::RenderCommandEncoder] multiDraw[Indexed]IndirectCount called on a device that does not support "
            "GPU-sourced draw counts. Query Capabilities::isDrawIndirectCountSupported before calling.");
    }

    constexpr uint64_t recordSize = Indexed ? sizeof(VkDrawIndexedIndirectCommand) : sizeof(VkDrawIndirectCommand);
    const bool argsValid = countOffset % 4 == 0 && offset % snap::rhi::IndirectArgsOffsetAlignment == 0 &&
                           stride % snap::rhi::IndirectArgsOffsetAlignment == 0 && stride >= recordSize;
    if (!argsValid) {
        snap::rhi::common::throwException<snap::rhi::InvalidArgumentException>(
            "[Vulkan::RenderCommandEncoder] multiDraw[Indexed]IndirectCount invalid arguments: countOffset must be a "
            "multiple of 4; offset and stride must be multiples of IndirectArgsOffsetAlignment; and stride must be "
            ">= the indirect record size.");
    }

    resourceResidencySet.track(argsBuffer);
    resourceResidencySet.track(countBuffer);
    auto vkArgs = smart_cast<snap::rhi::backend::vulkan::Buffer>(argsBuffer)->getVkBuffer();
    auto vkCount = smart_cast<snap::rhi::backend::vulkan::Buffer>(countBuffer)->getVkBuffer();
    emitMultiDrawIndirectCount<Indexed>(vkArgs, offset, vkCount, countOffset, maxDrawCount, stride);
}

void RenderCommandEncoder::multiDrawIndirectCount(snap::rhi::Buffer* argsBuffer,
                                                  uint64_t offset,
                                                  snap::rhi::Buffer* countBuffer,
                                                  uint64_t countOffset,
                                                  uint32_t maxDrawCount,
                                                  uint32_t stride) {
    multiDrawIndirectCountImpl</*Indexed=*/false>(argsBuffer, offset, countBuffer, countOffset, maxDrawCount, stride);
}

void RenderCommandEncoder::multiDrawIndexedIndirectCount(snap::rhi::Buffer* argsBuffer,
                                                         uint64_t offset,
                                                         snap::rhi::Buffer* countBuffer,
                                                         uint64_t countOffset,
                                                         uint32_t maxDrawCount,
                                                         uint32_t stride) {
    multiDrawIndirectCountImpl</*Indexed=*/true>(argsBuffer, offset, countBuffer, countOffset, maxDrawCount, stride);
}

void RenderCommandEncoder::setDepthBias(float depthBiasConstantFactor,
                                        float depthBiasSlopeFactor,
                                        float depthBiasClamp) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    vkCmdSetDepthBias(vkCmdBuffer->getCommandBuffer(), depthBiasConstantFactor, depthBiasClamp, depthBiasSlopeFactor);
}

void RenderCommandEncoder::setStencilReference(const StencilFace face, const uint32_t reference) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    vkCmdSetStencilReference(
        vkCmdBuffer->getCommandBuffer(), snap::rhi::backend::vulkan::toVkStencilFaceFlags(face), reference);
}

void RenderCommandEncoder::setBlendConstants(const float r, const float g, const float b, const float a) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    std::array blendConstants{r, g, b, a};
    vkCmdSetBlendConstants(vkCmdBuffer->getCommandBuffer(), blendConstants.data());
}

void RenderCommandEncoder::invokeCustomCallback(std::function<void()>* callback) {
    (*callback)();
}

void RenderCommandEncoder::endEncoding() {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    auto vkCommandBuffer = vkCmdBuffer->getCommandBuffer();
    if (isDynamicRenderingUsed) {
        auto endRenderingFunc = apiVersion < VK_API_VERSION_1_3 ? vkCmdEndRenderingKHR : vkCmdEndRendering;
        endRenderingFunc(vkCommandBuffer);
    } else {
        vkCmdEndRenderPass(vkCommandBuffer);
    }
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/false);
    RenderCommandEncoderBase::onEndEncoding();
}
} // namespace snap::rhi::backend::vulkan
