#pragma once

#include "snap/rhi/DebugMessenger.h"
#include "snap/rhi/backend/vulkan/vulkan.h"

namespace snap::rhi::backend::vulkan {
class Device;

class DebugMessenger final : public snap::rhi::DebugMessenger {
public:
    DebugMessenger(Device* device, snap::rhi::DebugMessengerCreateInfo&& info);
    ~DebugMessenger() override;

private:
    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                                        VkDebugUtilsMessageTypeFlagsEXT messageTypes,
                                                        const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                        void* pUserData);

    VkInstance vkInstance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
};
} // namespace snap::rhi::backend::vulkan
