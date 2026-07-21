#include "snap/rhi/backend/vulkan/BlitCommandEncoder.h"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"

namespace {
void recordMipBarrier(VkCommandBuffer cmd,
                      VkImage image,
                      VkImageAspectFlags aspectMask,
                      uint32_t baseMip,
                      uint32_t levelCount,
                      uint32_t layerCount,
                      VkImageLayout oldLayout,
                      VkImageLayout newLayout,
                      VkAccessFlags srcAccessMask,
                      VkAccessFlags dstAccessMask,
                      VkPipelineStageFlags srcStageMask,
                      VkPipelineStageFlags dstStageMask) {
    VkImageMemoryBarrier barrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .pNext = nullptr,
        .srcAccessMask = srcAccessMask,
        .dstAccessMask = dstAccessMask,
        .oldLayout = oldLayout,
        .newLayout = newLayout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange =
            {
                .aspectMask = aspectMask,
                .baseMipLevel = baseMip,
                .levelCount = levelCount,
                .baseArrayLayer = 0,
                .layerCount = layerCount,
            },
    };
    vkCmdPipelineBarrier(cmd, srcStageMask, dstStageMask, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

struct SourceScope {
    VkAccessFlags accessMask = 0;
    VkPipelineStageFlags stageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
};

struct DestinationScope {
    VkAccessFlags accessMask = 0;
    VkPipelineStageFlags stageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
};

SourceScope getMip0SourceScope(snap::rhi::TextureLayout baseLayout) {
    switch (baseLayout) {
        case snap::rhi::TextureLayout::Undefined:
            return {};
        case snap::rhi::TextureLayout::TransferDstOptimal:
            return {VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
        case snap::rhi::TextureLayout::ColorAttachmentOptimal:
            return {VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        case snap::rhi::TextureLayout::DepthStencilAttachmentOptimal:
            return {VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT};
        default:
            return {VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
    }
}

DestinationScope getFinalDestinationScope(snap::rhi::TextureLayout finalLayout) {
    switch (finalLayout) {
        case snap::rhi::TextureLayout::General:
            return {VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
        case snap::rhi::TextureLayout::ColorAttachmentOptimal:
            return {VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        case snap::rhi::TextureLayout::DepthStencilAttachmentOptimal:
            return {VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT};
        case snap::rhi::TextureLayout::DepthStencilReadOnlyOptimal:
            return {VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
        case snap::rhi::TextureLayout::ShaderReadOnlyOptimal:
            return {VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
        case snap::rhi::TextureLayout::TransferSrcOptimal:
            return {VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
        case snap::rhi::TextureLayout::TransferDstOptimal:
            return {VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
        case snap::rhi::TextureLayout::Undefined:
        default:
            return {};
    }
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
BlitCommandEncoder::BlitCommandEncoder(snap::rhi::backend::vulkan::Device* vkDevice,
                                       snap::rhi::backend::vulkan::CommandBuffer* commandBuffer)
    : BlitCommandEncoderBase(vkDevice, commandBuffer) {}

BlitCommandEncoder::~BlitCommandEncoder() {}

void BlitCommandEncoder::beginEncoding() {
    timestampWrites = {};
    BlitCommandEncoderBase::onBeginEncoding();
}

void BlitCommandEncoder::beginEncoding(const snap::rhi::PassTimestampWrites& passTimestampWrites) {
    timestampWrites = passTimestampWrites;
    BlitCommandEncoderBase::onBeginEncoding();
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/true);
}

void BlitCommandEncoder::copyBuffer(snap::rhi::Buffer* srcBuffer,
                                    snap::rhi::Buffer* dstBuffer,
                                    std::span<const BufferCopy> info) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    auto* vkSrcBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(srcBuffer);
    auto* vkDstBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(dstBuffer);

    for (const auto& copyInfo : info) {
        VkBufferCopy copyRegion{};
        copyRegion.srcOffset = copyInfo.srcOffset;
        copyRegion.dstOffset = copyInfo.dstOffset;
        copyRegion.size = copyInfo.size;

        vkCmdCopyBuffer(vkCommandBuffer, vkSrcBuffer->getVkBuffer(), vkDstBuffer->getVkBuffer(), 1, &copyRegion);
    }

    resourceResidencySet.track(srcBuffer);
    resourceResidencySet.track(dstBuffer);
}

void BlitCommandEncoder::copyBufferToTexture(snap::rhi::Buffer* srcBuffer,
                                             snap::rhi::Texture* dstTexture,
                                             std::span<const BufferTextureCopy> info,
                                             snap::rhi::TextureLayout dstLayout) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    commandBuffer->tryPreserveInteropTexture(dstTexture);

    auto* vkSrcBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(srcBuffer);
    auto* vkDstTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(dstTexture);

    const auto& dstTextureCreateInfo = vkDstTexture->getCreateInfo();
    const VkImageLayout vkDstLayout = toVkImageLayout(dstLayout);

    for (const auto& copyInfo : info) {
        SNAP_RHI_VALIDATE(
            validationLayer,
            !(copyInfo.bufferOffset & 0x3),
            snap::rhi::ReportLevel::Error,
            snap::rhi::ValidationTag::CommandBufferOp,
            "[BlitCommandEncoder::copyBufferToTexture] BlitCommandEncoder bufferOffset must be a multiple of 4.");

        const uint32_t rowSizeInBytes = snap::rhi::bytesPerRow(
            dstTextureCreateInfo.size.width, dstTextureCreateInfo.size.height, dstTextureCreateInfo.format);
        const double bytesPerPixel =
            static_cast<double>(rowSizeInBytes) / static_cast<double>(dstTextureCreateInfo.size.width);
        const uint32_t bufferRowLength =
            copyInfo.bytesPerRow ? static_cast<uint32_t>(copyInfo.bytesPerRow / bytesPerPixel) : 0;

        VkBufferImageCopy region{};
        region.bufferOffset = copyInfo.bufferOffset; // Must be a multiple of 4
        region.bufferRowLength = bufferRowLength;
        region.bufferImageHeight =
            copyInfo.bytesPerRow ? copyInfo.bytesPerSlice / copyInfo.bytesPerRow : /*Tightly packed*/ 0;

        region.imageSubresource.aspectMask = getImageAspectFlags(dstTextureCreateInfo.format);
        region.imageSubresource.mipLevel = copyInfo.textureSubresource.mipLevel;

        /**
         * baseArrayLayer + layerCount	=> Image array slices or cube map faces (2D or 2D array images)
         * imageOffset.z + imageExtent.depth =>	Depth within a 3D texture (true 3D volume)
         * */
        region.imageSubresource.baseArrayLayer =
            getBaseArrayLayer(dstTextureCreateInfo.textureType, copyInfo.textureOffset.z);
        region.imageSubresource.layerCount =
            getLayerCount(dstTextureCreateInfo.textureType, copyInfo.textureExtent.depth);

        region.imageOffset = {copyInfo.textureOffset.x,
                              copyInfo.textureOffset.y,
                              getImageOffsetZ(dstTextureCreateInfo.textureType, copyInfo.textureOffset.z)};
        region.imageExtent = {copyInfo.textureExtent.width,
                              copyInfo.textureExtent.height,
                              getImageExtentDepth(dstTextureCreateInfo.textureType, copyInfo.textureExtent.depth)};
        vkCmdCopyBufferToImage(
            vkCommandBuffer, vkSrcBuffer->getVkBuffer(), vkDstTexture->getImage(), vkDstLayout, 1, &region);
    }

    resourceResidencySet.track(srcBuffer);
    resourceResidencySet.track(dstTexture);
}

void BlitCommandEncoder::copyTextureToBuffer(snap::rhi::Texture* srcTexture,
                                             snap::rhi::Buffer* dstBuffer,
                                             std::span<const BufferTextureCopy> info,
                                             snap::rhi::TextureLayout srcLayout) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    commandBuffer->tryPreserveInteropTexture(srcTexture);

    auto* vkSrcTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(srcTexture);
    auto* vkDstBuffer = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Buffer>(dstBuffer);

    const auto& srcTextureCreateInfo = srcTexture->getCreateInfo();
    const VkImageLayout vkSrcLayout = toVkImageLayout(srcLayout);

    for (const auto& copyInfo : info) {
        SNAP_RHI_VALIDATE(
            validationLayer,
            !(copyInfo.bufferOffset & 0x3),
            snap::rhi::ReportLevel::Error,
            snap::rhi::ValidationTag::CommandBufferOp,
            "[BlitCommandEncoder::copyTextureToBuffer] BlitCommandEncoder bufferOffset must be a multiple of 4.");

        const uint32_t rowSizeInBytes = snap::rhi::bytesPerRow(
            srcTextureCreateInfo.size.width, srcTextureCreateInfo.size.height, srcTextureCreateInfo.format);
        const double bytesPerPixel =
            static_cast<double>(rowSizeInBytes) / static_cast<double>(srcTextureCreateInfo.size.width);
        const uint32_t bufferRowLength =
            copyInfo.bytesPerRow ? static_cast<uint32_t>(copyInfo.bytesPerRow / bytesPerPixel) : 0;

        VkBufferImageCopy region{};
        region.bufferOffset = copyInfo.bufferOffset; // Must be a multiple of 4
        region.bufferRowLength = bufferRowLength;
        region.bufferImageHeight =
            copyInfo.bytesPerRow ? copyInfo.bytesPerSlice / copyInfo.bytesPerRow : /*Tightly packed*/ 0;

        region.imageSubresource.aspectMask = getImageAspectFlags(srcTextureCreateInfo.format);
        region.imageSubresource.mipLevel = copyInfo.textureSubresource.mipLevel;

        region.imageSubresource.baseArrayLayer =
            getBaseArrayLayer(srcTextureCreateInfo.textureType, copyInfo.textureOffset.z);
        region.imageSubresource.layerCount =
            getLayerCount(srcTextureCreateInfo.textureType, copyInfo.textureExtent.depth);

        region.imageOffset = {copyInfo.textureOffset.x,
                              copyInfo.textureOffset.y,
                              getImageOffsetZ(srcTextureCreateInfo.textureType, copyInfo.textureOffset.z)};
        region.imageExtent = {copyInfo.textureExtent.width,
                              copyInfo.textureExtent.height,
                              getImageExtentDepth(srcTextureCreateInfo.textureType, copyInfo.textureExtent.depth)};

        vkCmdCopyImageToBuffer(
            vkCommandBuffer, vkSrcTexture->getImage(), vkSrcLayout, vkDstBuffer->getVkBuffer(), 1, &region);
    }

    resourceResidencySet.track(srcTexture);
    resourceResidencySet.track(dstBuffer);
}

void BlitCommandEncoder::copyTexture(snap::rhi::Texture* srcTexture,
                                     snap::rhi::Texture* dstTexture,
                                     std::span<const TextureCopy> info,
                                     snap::rhi::TextureLayout srcLayout,
                                     snap::rhi::TextureLayout dstLayout) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    commandBuffer->tryPreserveInteropTexture(srcTexture);
    commandBuffer->tryPreserveInteropTexture(dstTexture);

    auto* vkSrcTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(srcTexture);
    auto* vkDstTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(dstTexture);

    const auto& srcTextureCreateInfo = srcTexture->getCreateInfo();
    const auto& dstTextureCreateInfo = vkDstTexture->getCreateInfo();

    const VkImageLayout vkSrcLayout = toVkImageLayout(srcLayout);
    const VkImageLayout vkDstLayout = toVkImageLayout(dstLayout);

    for (const auto& copyInfo : info) {
        VkImageCopy copyRegion{};
        copyRegion.srcSubresource.aspectMask = getImageAspectFlags(srcTextureCreateInfo.format);
        copyRegion.srcSubresource.mipLevel = copyInfo.srcSubresource.mipLevel;
        copyRegion.srcSubresource.baseArrayLayer =
            getBaseArrayLayer(srcTextureCreateInfo.textureType, copyInfo.srcOffset.z);
        copyRegion.srcSubresource.layerCount = getLayerCount(srcTextureCreateInfo.textureType, copyInfo.extent.depth);
        copyRegion.srcOffset = {copyInfo.srcOffset.x,
                                copyInfo.srcOffset.y,
                                getImageOffsetZ(srcTextureCreateInfo.textureType, copyInfo.srcOffset.z)};

        copyRegion.dstSubresource.aspectMask = getImageAspectFlags(dstTextureCreateInfo.format);
        copyRegion.dstSubresource.mipLevel = copyInfo.dstSubresource.mipLevel;
        copyRegion.dstSubresource.baseArrayLayer =
            getBaseArrayLayer(dstTextureCreateInfo.textureType, copyInfo.dstOffset.z);
        copyRegion.dstSubresource.layerCount = getLayerCount(dstTextureCreateInfo.textureType, copyInfo.extent.depth);
        copyRegion.dstOffset = {copyInfo.dstOffset.x,
                                copyInfo.dstOffset.y,
                                getImageOffsetZ(dstTextureCreateInfo.textureType, copyInfo.dstOffset.z)};

        /**
         * srcOffset.z, dstOffset.z	=> Z offset in 3D texture => VK_IMAGE_TYPE_3D only
         * extent.depth	=> Z size in 3D texture	=> VK_IMAGE_TYPE_3D only
         * baseArrayLayer, layerCount => Layer index/count in 2D array or cube maps	=> VK_IMAGE_TYPE_2D with array/cube
         **/

        // srcImage.imageType == dstImage.imageType <= This is a hard Vulkan rule
        copyRegion.extent = {copyInfo.extent.width,
                             copyInfo.extent.height,
                             getImageExtentDepth(srcTextureCreateInfo.textureType, copyInfo.extent.depth)};

        vkCmdCopyImage(vkCommandBuffer,
                       vkSrcTexture->getImage(),
                       vkSrcLayout,
                       vkDstTexture->getImage(),
                       vkDstLayout,
                       1,
                       &copyRegion);
    }

    resourceResidencySet.track(srcTexture);
    resourceResidencySet.track(dstTexture);
}

void BlitCommandEncoder::generateMipmaps(snap::rhi::Texture* texture,
                                         snap::rhi::TextureLayout baseLayout,
                                         snap::rhi::TextureLayout finalLayout) {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);

    VkCommandBuffer vkCommandBuffer = vkCmdBuffer->getCommandBuffer();

    commandBuffer->tryPreserveInteropTexture(texture);

    const auto& capabilities = device->getCapabilities();
    const auto& createInfo = texture->getCreateInfo();

    auto* vkTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(texture);
    const VkImage image = vkTexture->getImage();
    const VkImageAspectFlags aspectMask = getImageAspectFlags(createInfo.format);
    const uint32_t layerCount = getArraySize(createInfo.textureType, createInfo.size);

    int32_t mipWidth = static_cast<int32_t>(createInfo.size.width);
    int32_t mipHeight = static_cast<int32_t>(createInfo.size.height);
    int32_t mipDepth = static_cast<int32_t>(createInfo.size.depth);

    // If filter is VK_FILTER_LINEAR, then the format features of srcImage must contain
    // VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT
    //
    // If srcImage was created with a depth/stencil format, filter must be VK_FILTER_NEAREST
    VkFilter filter = VK_FILTER_NEAREST;
    if (aspectMask == VK_IMAGE_ASPECT_COLOR_BIT) {
        const auto& formatProperties = capabilities.formatProperties[static_cast<uint32_t>(createInfo.format)];
        if ((formatProperties.textureFeatures & snap::rhi::FormatFeatures::SampledFilterLinear) ==
            snap::rhi::FormatFeatures::SampledFilterLinear) {
            filter = VK_FILTER_LINEAR;
        }
    }

    // Step 1: transition mip 0 from its declared current layout (baseLayout) to TRANSFER_SRC_OPTIMAL so we can read
    // from it. The source scope depends on how mip 0 was populated: uploads leave it in TRANSFER_DST_OPTIMAL, while
    // render-to-texture users leave it as a color/depth attachment before generating mips.
    const SourceScope mip0SourceScope = getMip0SourceScope(baseLayout);
    recordMipBarrier(vkCommandBuffer,
                     image,
                     aspectMask,
                     /*baseMip=*/0,
                     /*levelCount=*/1,
                     layerCount,
                     toVkImageLayout(baseLayout),
                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     mip0SourceScope.accessMask,
                     VK_ACCESS_TRANSFER_READ_BIT,
                     mip0SourceScope.stageMask,
                     VK_PIPELINE_STAGE_TRANSFER_BIT);

    for (uint32_t i = 1; i < createInfo.mipLevels; i++) {
        VkImageBlit blit{};
        blit.srcSubresource.aspectMask = aspectMask;
        blit.srcSubresource.mipLevel = i - 1;
        blit.srcSubresource.baseArrayLayer = 0;
        blit.srcSubresource.layerCount = layerCount;
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {mipWidth, mipHeight, mipDepth};

        int32_t dstWidth = std::max(mipWidth >> 1, 1);
        int32_t dstHeight = std::max(mipHeight >> 1, 1);
        int32_t dstDepth = std::max(mipDepth >> 1, 1);

        blit.dstSubresource.aspectMask = aspectMask;
        blit.dstSubresource.mipLevel = i;
        blit.dstSubresource.baseArrayLayer = 0;
        blit.dstSubresource.layerCount = layerCount;
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {dstWidth, dstHeight, dstDepth};

        // Mip i: UNDEFINED → TRANSFER_DST_OPTIMAL (we don't care about previous contents).
        recordMipBarrier(vkCommandBuffer,
                         image,
                         aspectMask,
                         i,
                         /*levelCount=*/1,
                         layerCount,
                         VK_IMAGE_LAYOUT_UNDEFINED,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         /*srcAccessMask=*/0,
                         VK_ACCESS_TRANSFER_WRITE_BIT,
                         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);

        vkCmdBlitImage(vkCommandBuffer,
                       image,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       1,
                       &blit,
                       filter);

        // Mip i: TRANSFER_DST_OPTIMAL → TRANSFER_SRC_OPTIMAL so it can serve as source for the next iteration.
        recordMipBarrier(vkCommandBuffer,
                         image,
                         aspectMask,
                         i,
                         /*levelCount=*/1,
                         layerCount,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_ACCESS_TRANSFER_WRITE_BIT,
                         VK_ACCESS_TRANSFER_READ_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);

        mipWidth = dstWidth;
        mipHeight = dstHeight;
        mipDepth = dstDepth;
    }

    // Step 3: transition the whole mip chain from TRANSFER_SRC_OPTIMAL to the caller-requested finalLayout.
    if (finalLayout != snap::rhi::TextureLayout::Undefined &&
        toVkImageLayout(finalLayout) != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        const DestinationScope finalDestinationScope = getFinalDestinationScope(finalLayout);
        recordMipBarrier(vkCommandBuffer,
                         image,
                         aspectMask,
                         /*baseMip=*/0,
                         createInfo.mipLevels,
                         layerCount,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         toVkImageLayout(finalLayout),
                         VK_ACCESS_TRANSFER_READ_BIT,
                         finalDestinationScope.accessMask,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         finalDestinationScope.stageMask);
    }

    resourceResidencySet.track(texture);
}

void BlitCommandEncoder::endEncoding() {
    auto* vkCmdBuffer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::CommandBuffer>(commandBuffer);
    writePassBoundaryTimestamp(vkCmdBuffer, timestampWrites, /*isStart=*/false);
    BlitCommandEncoderBase::onEndEncoding();
}
} // namespace snap::rhi::backend::vulkan
