#include "snap/rhi/backend/vulkan/CommandEncoder.hpp"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/QueryPool.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/common/small_vector.h"

namespace snap::rhi::backend::vulkan {
namespace {
constexpr size_t kBarriersInlineCap = 8;

template<typename T>
std::span<const T> barrierChunk(std::span<const T> barriers, size_t first) {
    if (first >= barriers.size()) {
        return {};
    }
    return barriers.subspan(first, std::min(kBarriersInlineCap, barriers.size() - first));
}
} // namespace

void writePassBoundaryTimestamp(snap::rhi::backend::vulkan::CommandBuffer* commandBuffer,
                                const snap::rhi::PassTimestampWrites& timestampWrites,
                                bool isStart) {
    if (!commandBuffer || timestampWrites.queryPool == nullptr) {
        return;
    }
    const uint32_t query = isStart ? timestampWrites.beginningOfPassWriteIndex : timestampWrites.endOfPassWriteIndex;
    if (query == snap::rhi::TimestampWriteUnused) {
        return;
    }
    auto* vulkanQueryPool =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::QueryPool>(timestampWrites.queryPool);
    if (!vulkanQueryPool) {
        return;
    }
    const VkPipelineStageFlagBits stage =
        isStart ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    vkCmdWriteTimestamp(commandBuffer->getCommandBuffer(), stage, vulkanQueryPool->getVkQueryPool(), query);
}

void writeTimestampImpl(snap::rhi::backend::vulkan::CommandBuffer* commandBuffer,
                        snap::rhi::QueryPool* queryPool,
                        uint32_t query) {
    if (!commandBuffer || queryPool == nullptr) {
        return;
    }
    auto* vulkanQueryPool = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::QueryPool>(queryPool);
    if (!vulkanQueryPool) {
        return;
    }
    // Record once all previously submitted commands have completed (bottom of pipe), so the
    // timestamp reflects work recorded before this call.
    vkCmdWriteTimestamp(commandBuffer->getCommandBuffer(),
                        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                        vulkanQueryPool->getVkQueryPool(),
                        query);
}

void pipelineBarrierChunk(snap::rhi::backend::vulkan::CommandBuffer* vulkanCmdBuffer,
                          snap::rhi::backend::common::ResourceResidencySet& residency,
                          snap::rhi::PipelineStageBits srcStageMask,
                          snap::rhi::PipelineStageBits dstStageMask,
                          snap::rhi::DependencyFlags dependencyFlags,
                          std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                          std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                          std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    if (!vulkanCmdBuffer) {
        return;
    }
    assert(memoryBarriers.size() <= kBarriersInlineCap);
    assert(bufferMemoryBarriers.size() <= kBarriersInlineCap);
    assert(textureMemoryBarriers.size() <= kBarriersInlineCap);

    for (const auto& textureMemoryBarrier : textureMemoryBarriers) {
        vulkanCmdBuffer->tryPreserveInteropTexture(textureMemoryBarrier.texture);
    }

    const VkPipelineStageFlags vkSrcStageMask = toVkPipelineStageFlags(srcStageMask);
    const VkPipelineStageFlags vkDstStageMask = toVkPipelineStageFlags(dstStageMask);
    const VkDependencyFlags vkDependencyFlags = toVkDependencyFlags(dependencyFlags);

    snap::rhi::common::small_vector<VkMemoryBarrier, kBarriersInlineCap> vkMemoryBarriers;
    for (const auto& barrier : memoryBarriers) {
        vkMemoryBarriers.push_back({
            .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .pNext = nullptr,
            .srcAccessMask = toVkAccessFlags(barrier.srcAccessMask),
            .dstAccessMask = toVkAccessFlags(barrier.dstAccessMask),
        });
    }

    snap::rhi::common::small_vector<VkBufferMemoryBarrier, kBarriersInlineCap> vkBufferBarriers;
    for (const auto& barrier : bufferMemoryBarriers) {
        auto* vkBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(barrier.buffer);
        if (!vkBuffer) {
            continue;
        }
        residency.track(barrier.buffer);
        vkBufferBarriers.push_back({
            .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
            .pNext = nullptr,
            .srcAccessMask = toVkAccessFlags(barrier.srcAccessMask),
            .dstAccessMask = toVkAccessFlags(barrier.dstAccessMask),
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .buffer = vkBuffer->getVkBuffer(),
            .offset = barrier.offset,
            .size = barrier.size == 0 ? VK_WHOLE_SIZE : barrier.size,
        });
    }

    snap::rhi::common::small_vector<VkImageMemoryBarrier, kBarriersInlineCap> vkImageBarriers;
    for (const auto& barrier : textureMemoryBarriers) {
        auto* vkTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(barrier.texture);
        if (!vkTexture) {
            continue;
        }
        residency.track(barrier.texture);
        const auto& createInfo = vkTexture->getCreateInfo();
        const VkImageAspectFlags aspectMask = getImageAspectFlags(createInfo.format);

        vkImageBarriers.push_back({
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .pNext = nullptr,
            .srcAccessMask = toVkAccessFlags(barrier.srcAccessMask),
            .dstAccessMask = toVkAccessFlags(barrier.dstAccessMask),
            .oldLayout = toVkImageLayout(barrier.oldLayout),
            .newLayout = toVkImageLayout(barrier.newLayout),
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = vkTexture->getImage(),
            .subresourceRange =
                {
                    .aspectMask = aspectMask,
                    .baseMipLevel = barrier.subresourceRange.baseMipLevel,
                    .levelCount = barrier.subresourceRange.levelCount,
                    .baseArrayLayer = barrier.subresourceRange.baseArrayLayer,
                    .layerCount = barrier.subresourceRange.layerCount,
                },
        });
    }

    const VkCommandBuffer vkCommandBuffer = vulkanCmdBuffer->getCommandBuffer();
    vkCmdPipelineBarrier(vkCommandBuffer,
                         vkSrcStageMask,
                         vkDstStageMask,
                         vkDependencyFlags,
                         static_cast<uint32_t>(vkMemoryBarriers.size()),
                         vkMemoryBarriers.empty() ? nullptr : vkMemoryBarriers.data(),
                         static_cast<uint32_t>(vkBufferBarriers.size()),
                         vkBufferBarriers.empty() ? nullptr : vkBufferBarriers.data(),
                         static_cast<uint32_t>(vkImageBarriers.size()),
                         vkImageBarriers.empty() ? nullptr : vkImageBarriers.data());
}

void pipelineBarrierImpl(snap::rhi::backend::vulkan::CommandBuffer* vulkanCmdBuffer,
                         snap::rhi::backend::common::ResourceResidencySet& residency,
                         snap::rhi::PipelineStageBits srcStageMask,
                         snap::rhi::PipelineStageBits dstStageMask,
                         snap::rhi::DependencyFlags dependencyFlags,
                         std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                         std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                         std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    const size_t barrierCount =
        std::max({memoryBarriers.size(), bufferMemoryBarriers.size(), textureMemoryBarriers.size(), size_t{1}});
    for (size_t firstBarrier = 0; firstBarrier < barrierCount; firstBarrier += kBarriersInlineCap) {
        pipelineBarrierChunk(vulkanCmdBuffer,
                             residency,
                             srcStageMask,
                             dstStageMask,
                             dependencyFlags,
                             barrierChunk(memoryBarriers, firstBarrier),
                             barrierChunk(bufferMemoryBarriers, firstBarrier),
                             barrierChunk(textureMemoryBarriers, firstBarrier));
    }
}

void beginDebugGroupImpl([[maybe_unused]] snap::rhi::backend::vulkan::CommandBuffer* commandBuffer,
                         [[maybe_unused]] std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    if (commandBuffer) {
        beginVkDebugLabel(commandBuffer->getCommandBuffer(), label);
    }
#endif
}

void endDebugGroupImpl([[maybe_unused]] snap::rhi::backend::vulkan::CommandBuffer* commandBuffer) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    if (commandBuffer) {
        endVkDebugLabel(commandBuffer->getCommandBuffer());
    }
#endif
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
CommandEncoder<CommandEncoderBase, ExpectedType>::CommandEncoder(
    snap::rhi::backend::vulkan::Device* vkDevice, snap::rhi::backend::vulkan::CommandBuffer* commandBuffer)
    : CommandEncoderBase(vkDevice, commandBuffer),
      commandBuffer(commandBuffer),
      validationLayer(vkDevice->getValidationLayer()),
      resourceResidencySet(commandBuffer->getResourceResidencySet()) {}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::writeTimestamp(snap::rhi::QueryPool* queryPool, uint32_t query) {
    writeTimestampImpl(commandBuffer, queryPool, query);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::pipelineBarrier(
    snap::rhi::PipelineStageBits srcStageMask,
    snap::rhi::PipelineStageBits dstStageMask,
    snap::rhi::DependencyFlags dependencyFlags,
    std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
    std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
    std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    pipelineBarrierImpl(commandBuffer,
                        resourceResidencySet,
                        srcStageMask,
                        dstStageMask,
                        dependencyFlags,
                        memoryBarriers,
                        bufferMemoryBarriers,
                        textureMemoryBarriers);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::beginDebugGroup(std::string_view label) {
    beginDebugGroupImpl(commandBuffer, label);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::endDebugGroup() {
    endDebugGroupImpl(commandBuffer);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onBeginEncoding() noexcept {
    snap::rhi::backend::common::onEncoderBegin(commandBuffer, validationLayer, ExpectedType);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onEndEncoding() noexcept {
    snap::rhi::backend::common::onEncoderEnd(commandBuffer, validationLayer, ExpectedType);
}

template class CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
template class CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
template class CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
} // namespace snap::rhi::backend::vulkan
