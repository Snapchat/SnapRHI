#include "snap/rhi/backend/vulkan/DebugMessenger.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"

namespace snap::rhi::backend::vulkan {
DebugMessenger::DebugMessenger(Device* device, snap::rhi::DebugMessengerCreateInfo&& createInfo)
    : snap::rhi::DebugMessenger(device, std::move(createInfo)), vkInstance(device->getVkInstance()) {
    if (!vkCreateDebugUtilsMessengerEXT) {
        return;
    }

    VkDebugUtilsMessengerCreateInfoEXT messengerCreateInfo{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .pNext = nullptr,
        .flags = 0,
        .messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debugCallback,
        .pUserData = this,
    };

    VkResult result = vkCreateDebugUtilsMessengerEXT(vkInstance, &messengerCreateInfo, nullptr, &messenger);
    SNAP_RHI_VALIDATE(device->getValidationLayer(),
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::DebugMessenger] Cannot create VkDebugUtilsMessengerEXT (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

DebugMessenger::~DebugMessenger() {
    if (messenger != VK_NULL_HANDLE && vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(vkInstance, messenger, nullptr);
        messenger = VK_NULL_HANDLE;
    }
}

VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessenger::debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT,
                                                             VkDebugUtilsMessageTypeFlagsEXT,
                                                             const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                             void* pUserData) {
    auto* self = static_cast<DebugMessenger*>(pUserData);
    if (self->info.debugMessengerCallback && pCallbackData) {
        self->info.debugMessengerCallback(
            snap::rhi::DebugCallbackInfo{.message = pCallbackData->pMessage ? pCallbackData->pMessage : ""});
    }
    return VK_FALSE;
}
} // namespace snap::rhi::backend::vulkan
