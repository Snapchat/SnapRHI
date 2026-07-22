#pragma once

#include "snap/rhi/TextureCreateInfo.h"
#include "snap/rhi/TextureInterop.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"
#include <cassert>
#include <memory>

namespace snap::rhi::backend::vulkan {
class Device;
class CommandBuffer;

class ImageWithMemory final {
public:
    ImageWithMemory(Device* vkDevice,
                    const snap::rhi::TextureCreateInfo& info,
                    void* imageCreateInfoNext = nullptr,
                    void* imageAllocateInfoNext = nullptr);
    ImageWithMemory(Device* vkDevice, const std::shared_ptr<snap::rhi::TextureInterop>& textureInterop);
    /**
     * @brief Wrap a Vulkan image that was created outside of SnapRHI (e.g. a swapchain image).
     */
    ImageWithMemory(Device* vkDevice, const snap::rhi::TextureCreateInfo& info, VkImage externalImage, bool ownsImage);
    ~ImageWithMemory();

    VkImage getImage() const;
    VkDeviceMemory getImageMemory() const;
    uint64_t getGPUMemoryUsage() const;

private:
    VkDevice device = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint64_t allocationSize = 0;
    std::shared_ptr<snap::rhi::TextureInterop> textureInterop = nullptr;
    bool ownsImage = true;
};
} // namespace snap::rhi::backend::vulkan
