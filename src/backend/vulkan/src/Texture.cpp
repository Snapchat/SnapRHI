#include "snap/rhi/backend/vulkan/Texture.h"

#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/ImageViewCache.h"
#include "snap/rhi/backend/vulkan/ImageWithMemory.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/common/Throw.h"

namespace snap::rhi::backend::vulkan {
Texture::Texture(Device* vkDevice, const TextureViewCreateInfo& viewCreateInfo)
    : snap::rhi::Texture(
          vkDevice,
          common::buildTextureCreateInfoFromView(viewCreateInfo),
          common::buildTextureViewCreateInfo(viewCreateInfo.texture->getViewCreateInfo(), viewCreateInfo)),
      vkDevice(vkDevice->getVkLogicalDevice()),
      imageViewCache(snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::Texture>(viewCreateInfo.texture)
                         ->imageViewCache),
      ownsImageMemory(false) {
    const auto baseInfo = viewCreateInfo.texture->getCreateInfo();
    const auto key = buildTextureViewInfo(baseInfo,
                                          this->viewInfo.viewInfo.range,
                                          this->viewInfo.viewInfo.format,
                                          this->viewInfo.viewInfo.textureType,
                                          this->viewInfo.viewInfo.components);
    texture = imageViewCache->acquire(key);
    image = imageViewCache->getTexture()->getImage();
}

Texture::Texture(Device* vkDevice, const snap::rhi::TextureCreateInfo& info, void* imageCreateInfoNext)
    : snap::rhi::Texture(vkDevice, info),
      vkDevice(vkDevice->getVkLogicalDevice()),
      imageViewCache(
          std::make_shared<snap::rhi::backend::vulkan::ImageViewCache>(vkDevice, info, imageCreateInfoNext)) {
    snap::rhi::TextureSubresourceRange range{};
    range.baseMipLevel = 0;
    range.levelCount = info.mipLevels;
    range.baseArrayLayer = 0;
    range.layerCount = snap::rhi::backend::vulkan::getArraySize(info.textureType, info.size);

    const auto key = buildTextureViewInfo(info, range, info.format, info.textureType, info.components);
    texture = imageViewCache->acquire(key);
    image = imageViewCache->getTexture()->getImage();
}

Texture::Texture(Device* vkDevice, const std::shared_ptr<TextureInterop>& textureInterop)
    : snap::rhi::Texture(vkDevice, textureInterop),
      vkDevice(vkDevice->getVkLogicalDevice()),
      imageViewCache(std::make_shared<snap::rhi::backend::vulkan::ImageViewCache>(vkDevice, textureInterop)) {
    const auto texInfo = textureInterop->getTextureCreateInfo();

    snap::rhi::TextureSubresourceRange range{};
    range.baseMipLevel = 0;
    range.levelCount = texInfo.mipLevels;
    range.baseArrayLayer = 0;
    range.layerCount = snap::rhi::backend::vulkan::getArraySize(texInfo.textureType, texInfo.size);

    const auto key = buildTextureViewInfo(texInfo, range, texInfo.format, texInfo.textureType, texInfo.components);
    texture = imageViewCache->acquire(key);
    image = imageViewCache->getTexture()->getImage();
}

Texture::Texture(Device* vkDevice,
                 const snap::rhi::TextureCreateInfo& info,
                 const std::shared_ptr<ImageViewCache>& imageViewCache)
    : snap::rhi::Texture(vkDevice, info),
      vkDevice(vkDevice->getVkLogicalDevice()),
      imageViewCache(imageViewCache),
      ownsImageMemory(false) {
    snap::rhi::TextureSubresourceRange range{};
    range.baseMipLevel = 0;
    range.levelCount = info.mipLevels;
    range.baseArrayLayer = 0;
    range.layerCount = snap::rhi::backend::vulkan::getArraySize(info.textureType, info.size);

    const auto key = buildTextureViewInfo(info, range, info.format, info.textureType, info.components);
    texture = imageViewCache->acquire(key);
    image = imageViewCache->getTexture()->getImage();
}

Texture::Texture(Device* vkDevice, const snap::rhi::TextureCreateInfo& info, VkImage externalImage, bool ownsImage)
    : snap::rhi::Texture(vkDevice, info),
      vkDevice(vkDevice->getVkLogicalDevice()),
      imageViewCache(
          std::make_shared<snap::rhi::backend::vulkan::ImageViewCache>(vkDevice, info, externalImage, ownsImage)),
      ownsImageMemory(ownsImage) {
    snap::rhi::TextureSubresourceRange range{};
    range.baseMipLevel = 0;
    range.levelCount = info.mipLevels;
    range.baseArrayLayer = 0;
    range.layerCount = snap::rhi::backend::vulkan::getArraySize(info.textureType, info.size);

    const auto key = buildTextureViewInfo(info, range, info.format, info.textureType, info.components);
    texture = imageViewCache->acquire(key);
    image = imageViewCache->getTexture()->getImage();
}

Texture::~Texture() {
    imageViewCache.reset();
    texture = VK_NULL_HANDLE;
    image = VK_NULL_HANDLE;
}

const std::shared_ptr<ImageWithMemory>& Texture::getImageWithMemory() const {
    return imageViewCache->getTexture();
}

uint64_t Texture::getGPUMemoryUsage() const {
    if (!ownsImageMemory) {
        return 0;
    }

    if (imageViewCache) {
        const uint64_t allocationSize = imageViewCache->getTexture()->getGPUMemoryUsage();
        if (allocationSize != 0) {
            return allocationSize;
        }
    }

    return snap::rhi::Texture::getGPUMemoryUsage();
}

void Texture::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_IMAGE, reinterpret_cast<uint64_t>(image), label);
    if (texture != VK_NULL_HANDLE) {
        setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_IMAGE_VIEW, reinterpret_cast<uint64_t>(texture), label);
    }
#endif
}
} // namespace snap::rhi::backend::vulkan
