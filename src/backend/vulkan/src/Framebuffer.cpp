#include "snap/rhi/backend/vulkan/Framebuffer.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/RenderPass.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include <algorithm>
#include <bit>
#include <ranges>

namespace snap::rhi::backend::vulkan {
Framebuffer::Framebuffer(Device* device, const snap::rhi::FramebufferCreateInfo& info)
    : snap::rhi::Framebuffer(device, info), vkDevice(device->getVkLogicalDevice()) {
    if (info.imageless) {
        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          device->getCapabilities().isImagelessFramebufferSupported,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] imageless framebuffer requested without device support");
        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          info.attachments.empty(),
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] imageless framebuffer must not bind attachment textures");

        const auto* vkRenderPass =
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPass>(info.renderPass);
        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          info.attachmentImageInfos.size() == vkRenderPass->getCreateInfo().attachments.size(),
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] attachmentImageInfos count must match render pass attachmentCount");

        snap::rhi::common::inplace_vector<VkFormat, snap::rhi::MaxAttachments> viewFormats;
        snap::rhi::common::inplace_vector<VkFramebufferAttachmentImageInfo, snap::rhi::MaxAttachments> imageInfos;
        for (const auto& slot : info.attachmentImageInfos) {
            viewFormats.push_back(toVkFormat(slot.format));
        }
        for (size_t idx = 0; idx < info.attachmentImageInfos.size(); ++idx) {
            const auto& slot = info.attachmentImageInfos[idx];
            imageInfos.push_back(VkFramebufferAttachmentImageInfo{
                .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENT_IMAGE_INFO,
                .pNext = nullptr,
                // Must equal the VkImageCreateInfo::flags of the image bound at begin time
                // (VUID-VkRenderPassAttachmentBeginInfo-pAttachments-03201), e.g. cubemaps carry
                // VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT.
                .flags = toVkImageCreateFlags(slot.textureType),
                .usage = toVkImageUsageFlags(slot.usage),
                .width = slot.width,
                .height = slot.height,
                .layerCount = slot.layerCount,
                .viewFormatCount = 1,
                .pViewFormats = &viewFormats[idx],
            });
        }

        const VkFramebufferAttachmentsCreateInfo attachmentsCreateInfo{
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_ATTACHMENTS_CREATE_INFO,
            .pNext = nullptr,
            .attachmentImageInfoCount = static_cast<uint32_t>(imageInfos.size()),
            .pAttachmentImageInfos = imageInfos.data(),
        };

        VkFramebufferCreateInfo framebufferCreateInfo{};
        framebufferCreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferCreateInfo.pNext = &attachmentsCreateInfo;
        framebufferCreateInfo.flags = VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT;
        framebufferCreateInfo.renderPass = vkRenderPass->getRenderPass();
        framebufferCreateInfo.attachmentCount = static_cast<uint32_t>(imageInfos.size());
        framebufferCreateInfo.pAttachments = nullptr;
        framebufferCreateInfo.width = info.width;
        framebufferCreateInfo.height = info.height;
        framebufferCreateInfo.layers = info.layers;

        VkResult result = vkCreateFramebuffer(vkDevice, &framebufferCreateInfo, nullptr, &framebuffer);
        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] Cannot create imageless VkFramebuffer (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
        return;
    }

    std::vector<VkImageView> attachments;
    attachments.reserve(info.attachments.size());

    const auto* vkRenderPass =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPass>(info.renderPass);
    const auto& renderPassInfo = vkRenderPass->getCreateInfo();

    uint32_t multiviewLayerCount = 1;
    for (const auto& subpass : renderPassInfo.subpasses) {
        multiviewLayerCount = std::max(multiviewLayerCount, static_cast<uint32_t>(std::bit_width(subpass.viewMask)));
    }
    const bool multiview = multiviewLayerCount > 1;

    const uint32_t fbLayerCount = multiview ? multiviewLayerCount : (info.layers > 1 ? info.layers : 1);
    for (size_t idx = 0; idx < info.attachments.size(); ++idx) {
        auto* texture = info.attachments[idx];
        auto* vkTexture = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(texture);
        const auto& textureInfo = vkTexture->getCreateInfo();
        const auto& textureViewInfo = vkTexture->getViewCreateInfo();

        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          idx < renderPassInfo.attachments.size(),
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] attachments count must match render pass attachmentCount");

        const auto& attachmentDesc = renderPassInfo.attachments[idx];

        const snap::rhi::TextureSubresourceRange range{
            .baseMipLevel = textureViewInfo.viewInfo.range.baseMipLevel + attachmentDesc.mipLevel,
            .levelCount = 1,
            .baseArrayLayer = textureViewInfo.viewInfo.range.baseArrayLayer + attachmentDesc.layer,
            .layerCount = fbLayerCount,
        };

        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          range.baseMipLevel < textureInfo.mipLevels,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] attachment mipLevel out of range for texture");

        const uint32_t arraySize =
            textureInfo.textureType == snap::rhi::TextureType::Texture3D ?
                textureInfo.size.depth :
                snap::rhi::backend::vulkan::getArraySize(textureInfo.textureType, textureInfo.size);
        SNAP_RHI_VALIDATE(device->getValidationLayer(),
                          range.baseArrayLayer < arraySize,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Framebuffer] attachment layer out of range for texture");

        attachments.push_back(resolveImageView(vkTexture, range));
        attachmentTrackables.push_back(texture);
    }

    VkFramebufferCreateInfo framebufferCreateInfo{};
    framebufferCreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferCreateInfo.renderPass =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPass>(info.renderPass)
            ->getRenderPass();
    framebufferCreateInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    framebufferCreateInfo.pAttachments = attachments.data();
    framebufferCreateInfo.width = info.width;
    framebufferCreateInfo.height = info.height;
    framebufferCreateInfo.layers = multiview ? 1 : (info.layers > 1 ? info.layers : 1);

    VkResult result = vkCreateFramebuffer(vkDevice, &framebufferCreateInfo, nullptr, &framebuffer);
    SNAP_RHI_VALIDATE(device->getValidationLayer(),
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Framebuffer] Cannot create VkFramebuffer (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

Framebuffer::~Framebuffer() {
    assert(framebuffer != VK_NULL_HANDLE);

    vkDestroyFramebuffer(vkDevice, framebuffer, nullptr);
    framebuffer = VK_NULL_HANDLE;
}

void Framebuffer::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_FRAMEBUFFER, reinterpret_cast<uint64_t>(framebuffer), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
