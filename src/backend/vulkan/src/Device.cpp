#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/common/PlatformSyncHandle.h"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/CommandQueue.h"
#include "snap/rhi/backend/vulkan/ComputePipeline.h"
#include "snap/rhi/backend/vulkan/DebugMessenger.h"
#include "snap/rhi/backend/vulkan/DescriptorPool.h"
#include "snap/rhi/backend/vulkan/DescriptorSet.h"
#include "snap/rhi/backend/vulkan/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/Fence.h"
#include "snap/rhi/backend/vulkan/internal/Extensions.h"
#include "snap/rhi/backend/vulkan/internal/Loader.h"
#include "snap/rhi/common/Scope.h"

#if SNAP_RHI_OS_ANDROID()
#include "snap/rhi/backend/common/platform/android/SyncHandle.h"
#include "snap/rhi/backend/vulkan/platform/android/Semaphore.h"
#endif
#include "snap/rhi/backend/vulkan/Framebuffer.h"
#include "snap/rhi/backend/vulkan/PipelineCache.h"
#include "snap/rhi/backend/vulkan/PipelineLayout.h"
#include "snap/rhi/backend/vulkan/QueryPool.h"
#include "snap/rhi/backend/vulkan/RenderPass.h"
#include "snap/rhi/backend/vulkan/RenderPipeline.h"
#include "snap/rhi/backend/vulkan/Sampler.h"
#include "snap/rhi/backend/vulkan/Semaphore.h"
#include "snap/rhi/backend/vulkan/ShaderLibrary.h"
#include "snap/rhi/backend/vulkan/ShaderModule.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <snap/rhi/common/Throw.h>
#include <string>
#include <string_view>

namespace {
using namespace std::literals;

// =============================================================================
// MARK: - Validation Layer Configuration
// =============================================================================

/*
 * https://github.com/KhronosGroup/Vulkan-ValidationLayers/blob/main/docs/khronos_validation_layer.md
 *
 * VK_LAYER_KHRONOS_validation - Vulkan API validation and error checking.
 * https://vulkan.lunarg.com/doc/view/1.3.236.0/mac/khronos_validation_layer.html
 *
 * Whether the layer is actually requested at instance creation is controlled at
 * runtime via DeviceCreateInfo::enableValidationLayers.  The compile-time flag
 * SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS gates whether the VVL binary is
 * linked / available at all; when it is 0 the runtime flag is ignored.
 */
#if SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS
constexpr std::array InstanceValidationLayerNames = {"VK_LAYER_KHRONOS_validation"sv};
#endif
constexpr std::array<std::string_view, 0> deviceLayersName = {};

snap::rhi::ReportLevel toReportLevel(const VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity) {
    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        return snap::rhi::ReportLevel::Error;
    }

    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        return snap::rhi::ReportLevel::Warning;
    }

    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT) {
        return snap::rhi::ReportLevel::Info;
    }

    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT) {
        return snap::rhi::ReportLevel::Debug;
    }

    return snap::rhi::ReportLevel::Debug;
}

snap::rhi::ValidationTag toValidationTag(const VkDebugUtilsMessageTypeFlagsEXT /*messageTypes*/) {
    // Vulkan validation messages can cover many areas; treat them as general command/driver validation.
    return snap::rhi::ValidationTag::CommandBufferOp;
}

VKAPI_ATTR VkBool32 VKAPI_CALL mainDebugMessageCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                                        VkDebugUtilsMessageTypeFlagsEXT messageTypes,
                                                        const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                        void* pUserData) {
    auto validationLayer = static_cast<snap::rhi::backend::common::ValidationLayer*>(pUserData);

    snap::rhi::ReportLevel level = toReportLevel(messageSeverity);

    // Synchronization Validation reports hazards (SYNC-HAZARD-*) at ERROR severity, which snap-rhi
    // escalates to a thrown exception — that would abort at the FIRST hazard in a frame. Sync hazards
    // are advisory (often spec-pedantic and benign on a given driver).
    // Downgrade them to Warning.
    if (level == snap::rhi::ReportLevel::Error) {
        const std::string_view messageIdName = pCallbackData->pMessageIdName ? pCallbackData->pMessageIdName : "";
        const std::string_view message = pCallbackData->pMessage ? pCallbackData->pMessage : "";
        if (messageIdName.find("SYNC-HAZARD") != std::string_view::npos ||
            message.find("SYNC-HAZARD") != std::string_view::npos) {
            level = snap::rhi::ReportLevel::Warning;
        }
    }

    validationLayer->report(level, toValidationTag(messageTypes), "[Vulkan][DebugUtils] %s", pCallbackData->pMessage);
    /*
     * https://registry.khronos.org/vulkan/specs/latest/man/html/PFN_vkDebugUtilsMessengerCallbackEXT.html
     *
     * The application should always return VK_FALSE.
     * */
    return VK_FALSE;
}

std::vector<VkLayerProperties> getInstanceLayerProperties(
    snap::rhi::backend::common::ValidationLayer& validationLayer) {
    uint32_t layersCount = 0;

    VkResult result = vkEnumerateInstanceLayerProperties(&layersCount, nullptr);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to get all Vulkan Instance Layer Properties (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));

    std::vector<VkLayerProperties> layersProperties(layersCount);

    result = vkEnumerateInstanceLayerProperties(&layersCount, layersProperties.data());
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to get all Vulkan Instance Layer Properties (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));

    return layersProperties;
}

uint32_t getRequiredCoreApiVersion(snap::rhi::backend::vulkan::APIVersion apiVersion, uint32_t loaderMaxApiVersion) {
    switch (apiVersion) {
        case snap::rhi::backend::vulkan::APIVersion::Vulkan_1_0:
            return VK_API_VERSION_1_0;

        case snap::rhi::backend::vulkan::APIVersion::Vulkan_1_1:
            return VK_API_VERSION_1_1;

        case snap::rhi::backend::vulkan::APIVersion::Vulkan_1_2:
            return VK_API_VERSION_1_2;

        case snap::rhi::backend::vulkan::APIVersion::Vulkan_1_3:
            return VK_API_VERSION_1_3;

        case snap::rhi::backend::vulkan::APIVersion::Vulkan_1_4:
            return VK_API_VERSION_1_4;

        case snap::rhi::backend::vulkan::APIVersion::Latest:
            return loaderMaxApiVersion;

        default:
            return VK_API_VERSION_1_0;
    }
}

std::vector<VkLayerProperties> getDeviceLayerProperties(VkPhysicalDevice physicalDevice,
                                                        snap::rhi::backend::common::ValidationLayer& validationLayer) {
    uint32_t layersCount = 0;

    VkResult result = vkEnumerateDeviceLayerProperties(physicalDevice, &layersCount, nullptr);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to get all Vulkan Device Layer Properties (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));

    std::vector<VkLayerProperties> layersProperties(layersCount);
    result = vkEnumerateDeviceLayerProperties(physicalDevice, &layersCount, layersProperties.data());
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to get all Vulkan Device Layer Properties (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));

    return layersProperties;
}

std::vector<VkExtensionProperties> getSupportedInstanceExtensions(const char* layerName) {
    uint32_t count = 0;
    std::vector<VkExtensionProperties> extensions;

    VkResult vkResult = vkEnumerateInstanceExtensionProperties(layerName, &count, nullptr);
    if (vkResult != VK_SUCCESS && vkResult != VK_INCOMPLETE) {
        return {};
    }

    extensions.resize(count);
    vkResult = vkEnumerateInstanceExtensionProperties(layerName, &count, extensions.data());
    if (vkResult != VK_SUCCESS) {
        return {};
    }

    return extensions;
}

std::vector<VkExtensionProperties> getSupportedDeviceExtensions(VkPhysicalDevice physicalDevice,
                                                                const char* layerName) {
    uint32_t count = 0;

    VkResult vkResult = vkEnumerateDeviceExtensionProperties(physicalDevice, layerName, &count, nullptr);
    if (vkResult != VK_SUCCESS && vkResult != VK_INCOMPLETE) {
        return {};
    }

    std::vector<VkExtensionProperties> extensions(count);
    vkResult = vkEnumerateDeviceExtensionProperties(physicalDevice, layerName, &count, extensions.data());
    if (vkResult != VK_SUCCESS) {
        return {};
    }

    return extensions;
}

std::vector<VkExtensionProperties> getSupportedInstanceExtensions(const std::vector<VkLayerProperties>& properties) {
    std::vector<VkExtensionProperties> result = getSupportedInstanceExtensions(nullptr);

    for (const auto& info : properties) {
        std::vector<VkExtensionProperties> exts = getSupportedInstanceExtensions(info.layerName);

        result.insert(result.end(), exts.begin(), exts.end());
    }

    return result;
}

std::vector<VkExtensionProperties> getSupportedDeviceExtensions(VkPhysicalDevice physicalDevice,
                                                                const std::vector<VkLayerProperties>& properties) {
    std::vector<VkExtensionProperties> result = getSupportedDeviceExtensions(physicalDevice, nullptr);

    for (const auto& info : properties) {
        std::vector<VkExtensionProperties> exts = getSupportedDeviceExtensions(physicalDevice, info.layerName);

        result.insert(result.end(), exts.begin(), exts.end());
    }

    return result;
}

template<size_t Size>
std::vector<const char*> prepareLayerPropertiesList(const std::vector<VkLayerProperties>& properties,
                                                    const std::array<std::string_view, Size>& layersName) {
    std::vector<const char*> result;
    for (const auto& info : properties) {
        for (const auto& name : layersName) {
            if (!strcmp(info.layerName, name.data())) {
                result.push_back(name.data());
            }
        }
    }

    return result;
}

std::vector<VkPhysicalDevice> getPhysicalDevices(VkInstance instance,
                                                 snap::rhi::backend::common::ValidationLayer& validationLayer) {
    uint32_t count = 0;

    VkResult result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to enumerate physical devices (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));

    std::vector<VkPhysicalDevice> devices;
    devices.resize(count);
    result = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] Failed to enumerate physical devices (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));
    return devices;
}

std::vector<VkQueueFamilyProperties> getQueueFamilyProperties(const VkPhysicalDevice device) {
    uint32_t count = 0;
    std::vector<VkQueueFamilyProperties> queueFamilies;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);

    queueFamilies.resize(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, queueFamilies.data());

    return queueFamilies;
}

VkPhysicalDevice choosePhysicalDeviceByType(std::vector<VkPhysicalDevice> devices,
                                            const VkPhysicalDeviceType deviceType,
                                            const uint32_t queueFlags) {
    VkPhysicalDeviceProperties physicalDeviceProperties{};

    for (const auto& device : devices) {
        vkGetPhysicalDeviceProperties(device, &physicalDeviceProperties);
        std::vector<VkQueueFamilyProperties> queueFamilyProperties = getQueueFamilyProperties(device);

        for (const auto& info : queueFamilyProperties) {
            if ((info.queueFlags & queueFlags) && (physicalDeviceProperties.deviceType == deviceType)) {
                return device;
            }
        }
    }

    return VK_NULL_HANDLE;
}

inline VkBool32 setFeatureEnabled(VkBool32 featureSupported, VkBool32 forceToEnable) {
    const VkBool32 result = featureSupported & forceToEnable;
    return result;
}

VkPhysicalDeviceVulkan13Features preparePhysicalDeviceFeatures_1_3(
    const VkPhysicalDeviceVulkan13Features& srcPhysicalDeviceFeatures) {
    VkPhysicalDeviceVulkan13Features dstPhysicalDeviceFeatures{};
    dstPhysicalDeviceFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    dstPhysicalDeviceFeatures.pNext = nullptr;

    dstPhysicalDeviceFeatures.dynamicRendering = setFeatureEnabled(srcPhysicalDeviceFeatures.dynamicRendering, VK_TRUE);

    return dstPhysicalDeviceFeatures;
}

VkPhysicalDeviceFeatures preparePhysicalDeviceFeatures(const VkPhysicalDeviceFeatures& srcPhysicalDeviceFeatures) {
    static constexpr std::array kEnabledFeatures = {
        &VkPhysicalDeviceFeatures::shaderInt16,
        &VkPhysicalDeviceFeatures::depthBounds,
        &VkPhysicalDeviceFeatures::shaderClipDistance,
        &VkPhysicalDeviceFeatures::shaderCullDistance,
        &VkPhysicalDeviceFeatures::alphaToOne,
        &VkPhysicalDeviceFeatures::fullDrawIndexUint32,
        &VkPhysicalDeviceFeatures::depthBiasClamp,
        &VkPhysicalDeviceFeatures::imageCubeArray,
        &VkPhysicalDeviceFeatures::independentBlend,
        &VkPhysicalDeviceFeatures::samplerAnisotropy,
        &VkPhysicalDeviceFeatures::depthClamp,
        &VkPhysicalDeviceFeatures::textureCompressionETC2,
        &VkPhysicalDeviceFeatures::vertexPipelineStoresAndAtomics,
        &VkPhysicalDeviceFeatures::drawIndirectFirstInstance,
        &VkPhysicalDeviceFeatures::multiDrawIndirect,
    };

    VkPhysicalDeviceFeatures dstPhysicalDeviceFeatures{};
    for (const auto feature : kEnabledFeatures) {
        dstPhysicalDeviceFeatures.*feature = srcPhysicalDeviceFeatures.*feature;
    }
    return dstPhysicalDeviceFeatures;
}

std::vector<VkDeviceQueueCreateInfo> prepareDeviceQueueCreateInfo(
    const std::vector<VkQueueFamilyProperties>& queueFamilyProperties, const uint32_t queueFlags) {
    constexpr uint32_t maxQueueCount = 8;
    static std::array<float, maxQueueCount> queuePriorities;

    std::vector<VkDeviceQueueCreateInfo> result{};

    for (size_t i = 0; i < queueFamilyProperties.size(); ++i) {
        if (queueFamilyProperties[i].queueFlags & queueFlags) {
            VkDeviceQueueCreateInfo createInfo{};

            createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            createInfo.pNext = nullptr;
            createInfo.flags = 0;
            createInfo.queueFamilyIndex = static_cast<uint32_t>(i);
            createInfo.queueCount = std::min(maxQueueCount, queueFamilyProperties[i].queueCount);
            createInfo.pQueuePriorities = queuePriorities.data();

            queuePriorities.fill(1.0f / float(createInfo.queueCount));
            result.push_back(createInfo);
            break; // Currently we have to support only 1 command queue family
        }
    }

    return result;
}

} // unnamed namespace

namespace snap::rhi::backend::vulkan {
Device::Device(const snap::rhi::backend::vulkan::DeviceCreateInfo& info)
    : snap::rhi::backend::common::DeviceContextless(info), vkDeviceCreateinfo(info) {
    SNAP_RHI_LOGI("[Vulkan][Device] Validation layers: compiled-in=%d, requested=%d",
                  SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS,
                  static_cast<int>(info.enableValidationLayers));
    loader::ensureVulkanManifests();
#if SNAP_RHI_VULKAN_DYNAMIC_LOADING()
    SNAP_RHI_LOGI("[Vulkan][Device] Loading Vulkan entry points via GLAD...");
    int gladVersion = gladLoaderInitSafe();
    if (gladVersion == 0) {
        snap::rhi::common::throwException(
            "[Vulkan::Device] Failed to load Vulkan entry points (gladLoaderInitSafe returned 0). "
            "Ensure a Vulkan driver (e.g. MoltenVK on Apple platforms) is available.");
    }
    SNAP_RHI_LOGI(
        "[Vulkan][Device] GLAD loaded Vulkan %d.%d", GLAD_VERSION_MAJOR(gladVersion), GLAD_VERSION_MINOR(gladVersion));
#endif // SNAP_RHI_VULKAN_DYNAMIC_LOADING()

    initInstance(info.enabledInstanceExtensions);
    choosePhysicalDevice();
    initLogicalDevice(info.enabledDeviceExtensions);

#if SNAP_RHI_VULKAN_DYNAMIC_LOADING()
    SNAP_RHI_LOGI("[Vulkan][Device] Calling gladLoaderLoadVulkan...");
    gladLoaderLoadVulkan(instance, physicalDevice, device);
    SNAP_RHI_LOGI("[Vulkan][Device] gladLoaderLoadVulkan completed");
    initDebugUtilsMessenger();
    SNAP_RHI_LOGI("[Vulkan][Device] initDebugUtilsMessenger completed");
#endif // SNAP_RHI_VULKAN_DYNAMIC_LOADING()

    SNAP_RHI_LOGI("[Vulkan][Device] Calling initMemoryProperties...");
    initMemoryProperties();
    SNAP_RHI_LOGI("[Vulkan][Device] Calling initCapabilities...");
    initCapabilities();
    SNAP_RHI_LOGI("[Vulkan][Device] Calling initCommandQueues...");
    initCommandQueues();

    SNAP_RHI_LOGI("[Vulkan][Device] Calling reportCapabilities...");
    snap::rhi::backend::common::reportCapabilities(caps, validationLayer);
    SNAP_RHI_LOGI("[Vulkan][Device] Creating fencePool...");
    fencePool = std::make_unique<common::FencePool>(
        [this](const snap::rhi::FenceCreateInfo& info) {
            return this->createResourceNoDeviceRetain<snap::rhi::Fence, snap::rhi::backend::vulkan::Fence>(this, info);
        },
        validationLayer);
    SNAP_RHI_LOGI("[Vulkan][Device] Creating submissionTracker...");
    submissionTracker =
        std::make_unique<common::SubmissionTracker>(this, [this](const snap::rhi::DeviceContextCreateInfo& info) {
            return this->createResourceNoDeviceRetain<snap::rhi::DeviceContext,
                                                      snap::rhi::backend::common::DeviceContextless::DeviceContextNoOp>(
                this, info);
        });
    SNAP_RHI_LOGI("[Vulkan][Device] Device initialization complete!");
}

Device::~Device() noexcept {
    commandQueues.clear();
    submissionTracker.reset();
    fencePool.reset();
    mainMessenger.reset();

    vkDestroyDevice(device, nullptr);
    physicalDevice = VK_NULL_HANDLE;
    vkDestroyInstance(instance, nullptr);
}

void Device::initInstance(std::span<const char* const> additionalInstanceExtensions) {
    // ==========================================================================
    // MARK: - Application Info Setup
    // ==========================================================================

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Snapchat";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "SnapRHI";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);

    // Loader maximum instance API version (vkEnumerateInstanceVersion).
    uint32_t maxLoaderApiVersion = VK_MAKE_VERSION(1, 0, 0);
    VkResult result = VK_SUCCESS;
    if (vkEnumerateInstanceVersion != nullptr) {
        result = vkEnumerateInstanceVersion(&maxLoaderApiVersion);
        if (result != VK_SUCCESS || maxLoaderApiVersion == 0) {
            maxLoaderApiVersion = VK_MAKE_VERSION(1, 0, 0);
        }
    }

    // ==========================================================================
    // MARK: - API Version Selection
    // Effective core API is min(loader max, VkApplicationInfo::apiVersion cap, physical device apiVersion).
    // VkApplicationInfo::apiVersion must be min(app target, loader); device caps further after enumeration.
    // ==========================================================================
    const uint32_t targetApiVersion = getRequiredCoreApiVersion(vkDeviceCreateinfo.apiVersion, maxLoaderApiVersion);

    SNAP_RHI_LOGI("[Vulkan][Device][VkInstance] Loader max API version: %u.%u.%u",
                  VK_API_VERSION_MAJOR(maxLoaderApiVersion),
                  VK_API_VERSION_MINOR(maxLoaderApiVersion),
                  VK_API_VERSION_PATCH(maxLoaderApiVersion));
    SNAP_RHI_LOGI("[Vulkan][Device][VkInstance] App target API version: %u.%u.%u",
                  VK_API_VERSION_MAJOR(targetApiVersion),
                  VK_API_VERSION_MINOR(targetApiVersion),
                  VK_API_VERSION_PATCH(targetApiVersion));

    if (targetApiVersion > maxLoaderApiVersion) {
        snap::rhi::common::throwException(
            "[Vulkan::Device] Vulkan loader does not support the requested API version: requested " +
            std::to_string(targetApiVersion) + " > loader max " + std::to_string(maxLoaderApiVersion));
    }

    instanceApplicationApiVersion = maxLoaderApiVersion;
    minimumRequiredCoreApiVersion = std::min(targetApiVersion, maxLoaderApiVersion);
    appInfo.apiVersion = instanceApplicationApiVersion;

    // ==========================================================================
    // MARK: - Instance Create Info Setup
    // ==========================================================================

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    // ==========================================================================
    // MARK: - Layer Configuration
    // ==========================================================================

    std::vector<VkLayerProperties> layerProperties = getInstanceLayerProperties(validationLayer);

    SNAP_RHI_LOGI("[Vulkan][Device] Available instance layers (%zu):", layerProperties.size());
    for (const auto& layer : layerProperties) {
        SNAP_RHI_LOGI("[Vulkan][Device]   %s (v%u.%u.%u, impl %u)",
                      layer.layerName,
                      VK_API_VERSION_MAJOR(layer.specVersion),
                      VK_API_VERSION_MINOR(layer.specVersion),
                      VK_API_VERSION_PATCH(layer.specVersion),
                      layer.implementationVersion);
    }

    {
        auto globalExts = getSupportedInstanceExtensions(nullptr);
        SNAP_RHI_LOGI("[Vulkan][Device] Instance extensions (no layer) (%zu):", globalExts.size());
        for (const auto& ext : globalExts) {
            SNAP_RHI_LOGI("[Vulkan][Device]   %s (spec %u)", ext.extensionName, ext.specVersion);
        }
        for (const auto& layer : layerProperties) {
            auto layerExts = getSupportedInstanceExtensions(layer.layerName);
            SNAP_RHI_LOGI(
                "[Vulkan][Device] Instance extensions for layer %s (%zu):", layer.layerName, layerExts.size());
            for (const auto& ext : layerExts) {
                SNAP_RHI_LOGI("[Vulkan][Device]   %s (spec %u)", ext.extensionName, ext.specVersion);
            }
        }
    }

    std::vector<const char*> enabledLayers;
#if SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS
    const bool requestValidationLayers =
        SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS && vkDeviceCreateinfo.enableValidationLayers;
    if (requestValidationLayers) {
        enabledLayers = prepareLayerPropertiesList(layerProperties, InstanceValidationLayerNames);
        if (enabledLayers.empty()) {
            SNAP_RHI_LOGW("[Vulkan][Device] No matching validation layers found — "
                          "VVL may not be installed or discoverable on this platform");
        }
    } else {
        SNAP_RHI_LOGI("[Vulkan][Device] Validation layers disabled at runtime (enableValidationLayers=false)");
    }
#endif

    for (const auto* layerName : enabledLayers) {
        SNAP_RHI_LOGI("[Vulkan][Device] Enabling layer: %s", layerName);
    }

    createInfo.enabledLayerCount = static_cast<uint32_t>(enabledLayers.size());
    createInfo.ppEnabledLayerNames = enabledLayers.data();

    // Only query extensions from layers we actually enable — layer-provided
    // extensions (e.g. VK_EXT_debug_utils from VVL) are unavailable at
    // vkCreateInstance time when the providing layer is not enabled.
    std::vector<VkLayerProperties> enabledLayerProperties;
    for (const auto* enabledName : enabledLayers) {
        for (const auto& prop : layerProperties) {
            if (std::string_view(prop.layerName) == enabledName) {
                enabledLayerProperties.push_back(prop);
                break;
            }
        }
    }
    std::vector<VkExtensionProperties> extensionProperties = getSupportedInstanceExtensions(enabledLayerProperties);

    this->enabledInstanceExtensions =
        extensions::buildInstanceExtensions(extensionProperties, appInfo.apiVersion, validationLayer);

#if SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS
    if (vkDeviceCreateinfo.enableValidationLayers) {
        if (extensions::isExtensionSupported(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, extensionProperties)) {
            this->enabledInstanceExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling instance extension %s", VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        } else {
            SNAP_RHI_LOGW("[Vulkan][Extensions] %s not available — debug messenger disabled",
                          VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        // VK_EXT_validation_features lets us turn on Synchronization Validation (chained into the
        // instance pNext below). Sync validation is OFF in the base VK_LAYER_KHRONOS_validation and
        // is what catches missing image/buffer barriers and cross-command-buffer read-before-write /
        // write-after-write hazards (e.g. sampling a render target before its write has completed).
        if (extensions::isExtensionSupported(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME, extensionProperties)) {
            this->enabledInstanceExtensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
            SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling instance extension %s",
                          VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        } else {
            SNAP_RHI_LOGW("[Vulkan][Extensions] %s not available — synchronization validation disabled",
                          VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        }
    }
#endif

    // Add any additional extensions passed by the caller
    for (const auto* ext : additionalInstanceExtensions) {
        if (extensions::isExtensionSupported(ext, extensionProperties)) {
            this->enabledInstanceExtensions.push_back(ext);
            SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling additional instance extension %s", ext);
        } else {
            SNAP_RHI_LOGW("[Vulkan][Extensions] Additional instance extension %s is not supported", ext);
        }
    }

#if SNAP_RHI_OS_APPLE() && SNAP_RHI_VULKAN_DYNAMIC_LOADING()
    // When using the Vulkan Loader on Apple, portability enumeration is required
    // so the loader includes MoltenVK (a portability driver) in device enumeration.
    // Not needed when MoltenVK is linked statically (no loader in the path).
    createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

    createInfo.enabledExtensionCount = static_cast<uint32_t>(this->enabledInstanceExtensions.size());
    createInfo.ppEnabledExtensionNames = this->enabledInstanceExtensions.data();

#if SNAP_RHI_VULKAN_NATIVE_VALIDATION_LAYERS
    // Turn on Synchronization Validation when validation is active and VK_EXT_validation_features is
    // present. This must outlive vkCreateInstance (read during the call), so it lives in this scope.
    static constexpr VkValidationFeatureEnableEXT kSyncValidationFeatures[] = {
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT,
    };
    VkValidationFeaturesEXT validationFeatures{};
    validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
    validationFeatures.enabledValidationFeatureCount =
        static_cast<uint32_t>(sizeof(kSyncValidationFeatures) / sizeof(kSyncValidationFeatures[0]));
    validationFeatures.pEnabledValidationFeatures = kSyncValidationFeatures;
    bool syncValExtEnabled = false;
    for (const auto* ext : this->enabledInstanceExtensions) {
        if (std::string_view(ext) == VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME) {
            syncValExtEnabled = true;
            break;
        }
    }
    if (requestValidationLayers && syncValExtEnabled) {
        // Chain ahead of any existing pNext so we don't clobber it.
        validationFeatures.pNext = createInfo.pNext;
        createInfo.pNext = &validationFeatures;
        SNAP_RHI_LOGI("[Vulkan][Device] Synchronization Validation ENABLED");
    }
#endif

    // ==========================================================================
    // MARK: - Instance Creation
    // ==========================================================================

    SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance] Parameters:");
    SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]   apiVersion: 0x%08X (%u.%u.%u, variant %u)",
                  appInfo.apiVersion,
                  VK_API_VERSION_MAJOR(appInfo.apiVersion),
                  VK_API_VERSION_MINOR(appInfo.apiVersion),
                  VK_API_VERSION_PATCH(appInfo.apiVersion),
                  VK_API_VERSION_VARIANT(appInfo.apiVersion));
    SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]   flags: 0x%08X", createInfo.flags);
    SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]   layers (%u):", createInfo.enabledLayerCount);
    for (uint32_t i = 0; i < createInfo.enabledLayerCount; ++i) {
        SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]     [%u] %s", i, createInfo.ppEnabledLayerNames[i]);
    }
    SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]   extensions (%u):", createInfo.enabledExtensionCount);
    for (uint32_t i = 0; i < createInfo.enabledExtensionCount; ++i) {
        SNAP_RHI_LOGI("[Vulkan][Device][vkCreateInstance]     [%u] %s", i, createInfo.ppEnabledExtensionNames[i]);
    }

    result = vkCreateInstance(&createInfo, nullptr, &instance);

    if (result != VK_SUCCESS) {
        SNAP_RHI_LOGE("[Vulkan][Device] vkCreateInstance FAILED: %s (VkResult=%d)",
                      vkResultToString(result),
                      static_cast<int>(result));
        loader::logIcdManifestDiagnostics();
        snap::rhi::common::throwException("[Vulkan::Device] vkCreateInstance failed (VkResult=" +
                                          std::to_string(static_cast<int>(result)) + ", " + vkResultToString(result) +
                                          "). On Apple platforms, ensure the MoltenVK ICD is discoverable "
                                          "by the Vulkan Loader (set VK_ICD_FILENAMES or VK_DRIVER_FILES).");
    }

    SNAP_RHI_LOGI("[Vulkan][Device] Instance created with %zu extensions enabled",
                  this->enabledInstanceExtensions.size());
}

void Device::initDebugUtilsMessenger() {
    VkResult result = VK_ERROR_UNKNOWN;
    SNAP_RHI_ON_SCOPE_EXIT {
        SNAP_RHI_LOGI("[Vulkan][Device] Debug utils messenger: %s", result == VK_SUCCESS ? "ENABLED" : "DISABLED");
    };

    bool debugUtilsEnabled = false;
    for (const auto extName : enabledInstanceExtensions) {
        if (std::string_view(VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == std::string_view(extName)) {
            debugUtilsEnabled = true;
            break;
        }
    }

    if (!debugUtilsEnabled) {
        return;
    }

    // Guard against null function pointers — the Vulkan Loader on some
    // platforms (e.g. Android) may not resolve the debug-utils entry points
    // even when the extension name is reported as available.
    if (!vkCreateDebugUtilsMessengerEXT) {
        SNAP_RHI_LOGI("[Vulkan][Device] vkCreateDebugUtilsMessengerEXT not loaded — skipping");
        return;
    }

    mainMessenger = std::shared_ptr<VkDebugUtilsMessengerEXT>(
        new VkDebugUtilsMessengerEXT(), [instance = instance](VkDebugUtilsMessengerEXT* ptr) {
            if (!ptr) {
                return;
            }

            if (vkDestroyDebugUtilsMessengerEXT) {
                vkDestroyDebugUtilsMessengerEXT(instance, *ptr, nullptr);
            }

            delete ptr;
        });

    VkDebugUtilsMessengerCreateInfoEXT debugUtilsMessengerCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .pNext = nullptr,
        .flags = 0,
        .messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = mainDebugMessageCallback,
        .pUserData = &validationLayer};

    result = vkCreateDebugUtilsMessengerEXT(instance, &debugUtilsMessengerCreateInfo, nullptr, mainMessenger.get());
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] cannot create debug utils messenger (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

void Device::choosePhysicalDevice() {
    std::vector<VkPhysicalDevice> devices = getPhysicalDevices(instance, validationLayer);
    SNAP_RHI_VALIDATE(validationLayer,
                      !devices.empty(),
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] no physical devices available");

    std::array<VkPhysicalDeviceType, 4> deviceTypeCreateOrder{VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU,
                                                              VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU,
                                                              VK_PHYSICAL_DEVICE_TYPE_CPU,
                                                              VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU};

    for (VkPhysicalDeviceType deviceType : deviceTypeCreateOrder) {
        physicalDevice = choosePhysicalDeviceByType(
            devices, deviceType, VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT);
        if (physicalDevice) {
            SNAP_RHI_LOGI("[Vulkan][Device][choosePhysicalDevice] deviceType: %d", static_cast<uint32_t>(deviceType));
            break;
        }
    }

    SNAP_RHI_VALIDATE(validationLayer,
                      physicalDevice != nullptr,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] cannot find physical device");

    vkGetPhysicalDeviceProperties(physicalDevice, &physicalDeviceProperties);
    vkGetPhysicalDeviceFeatures(physicalDevice, &physicalDeviceFeatures);

    const auto logDeviceExtensions = [this](const char* layerName) {
        const std::vector<VkExtensionProperties> extensions = getSupportedDeviceExtensions(physicalDevice, layerName);
        SNAP_RHI_LOGI("[Vulkan][Device][choosePhysicalDevice] '%s' layer '%s' supports %zu device extension(s):",
                      physicalDeviceProperties.deviceName,
                      layerName ? layerName : "(implementation)",
                      extensions.size());
        for (const VkExtensionProperties& extension : extensions) {
            SNAP_RHI_LOGI("[Vulkan][Device][choosePhysicalDevice]   %s (specVersion %u)",
                          extension.extensionName,
                          extension.specVersion);
        }
    };

    logDeviceExtensions(nullptr);
    for (const VkLayerProperties& layer : getDeviceLayerProperties(physicalDevice, validationLayer)) {
        logDeviceExtensions(layer.layerName);
    }

    const uint32_t driverApiVersion = physicalDeviceProperties.apiVersion;

    if (vkDeviceCreateinfo.apiVersion == snap::rhi::backend::vulkan::APIVersion::Latest) {
        minimumRequiredCoreApiVersion = std::min(minimumRequiredCoreApiVersion, driverApiVersion);
    }

    if (driverApiVersion < minimumRequiredCoreApiVersion) {
        snap::rhi::common::throwException(
            "[Vulkan::Device] Physical device does not support the requested core API version: driver " +
            std::to_string(driverApiVersion) + " < required " + std::to_string(minimumRequiredCoreApiVersion));
    }

    SNAP_RHI_LOGI("[Vulkan][Device] Physical device API version (driver): %u.%u.%u",
                  VK_API_VERSION_MAJOR(driverApiVersion),
                  VK_API_VERSION_MINOR(driverApiVersion),
                  VK_API_VERSION_PATCH(driverApiVersion));
    SNAP_RHI_LOGI("[Vulkan][Device] Minimum required core API version: %u.%u.%u",
                  VK_API_VERSION_MAJOR(minimumRequiredCoreApiVersion),
                  VK_API_VERSION_MINOR(minimumRequiredCoreApiVersion),
                  VK_API_VERSION_PATCH(minimumRequiredCoreApiVersion));

    physicalDeviceProperties.apiVersion = minimumRequiredCoreApiVersion;

#if SNAP_RHI_OS_ANDROID()
    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) { // Check sync fd import/export support
        VkPhysicalDeviceExternalSemaphoreInfo externalSemaphoreInfo{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO,
            .handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT};

        vkGetPhysicalDeviceExternalSemaphoreProperties(
            physicalDevice, &externalSemaphoreInfo, &externalSemaphoreProperties);
    }
#endif

    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) {
        multiviewFeatures = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES, .pNext = nullptr};

        if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2) {
            physicalDevice_1_3_Features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
                                           .pNext = nullptr};

            physicalDeviceFeatures2 = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                .pNext =
                    physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_3 ? &physicalDevice_1_3_Features : nullptr,
            };

#if SNAP_RHI_OS_APPLE()
            /**
             * For VK_KHR_portability_subset should be used VkPhysicalDevicePortabilitySubsetFeaturesKHR
             * in order to configureate features propery.
             */
            {
                auto* features_1_2_pNext = physicalDeviceFeatures2.pNext;
                portabilitySubsetFeatures = {
                    .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR,
                    .pNext = nullptr,
                };
                physicalDeviceFeatures2.pNext = &portabilitySubsetFeatures;
                portabilitySubsetFeatures.pNext = features_1_2_pNext;
            }
#endif
        } else {
            physicalDeviceFeatures2 = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                .pNext = nullptr,
            };
        }

        // Chain multiview features at the end of the pNext chain
        auto* pChain = reinterpret_cast<VkBaseOutStructure*>(&physicalDeviceFeatures2);
        while (pChain->pNext != nullptr) {
            pChain = pChain->pNext;
        }
        pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&multiviewFeatures);

        // shaderFloat16/shaderInt8: pre-1.2 these are queried via VK_KHR_shader_float16_int8's individual struct;
        // on 1.2+ they are part of the core VkPhysicalDeviceVulkan12Features aggregate, which must NOT be chained
        // alongside the individual struct (VUID-VkPhysicalDeviceFeatures2-pNext). Since 1.2+ also needs the aggregate
        // to query drawIndirectCount, chain the individual struct only pre-1.2 and the aggregate only on 1.2+, then
        // mirror float16/int8 from the aggregate back into shaderFloat16Int8Features so downstream reads one place.
        shaderFloat16Int8Features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES,
                                     .pNext = nullptr};
        imagelessFramebufferFeatures = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGELESS_FRAMEBUFFER_FEATURES,
                                        .pNext = nullptr};
        indexTypeUint8Features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES_EXT,
                                  .pNext = nullptr};
        physicalDeviceVulkan12Features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                                          .pNext = nullptr};

        // Descriptor indexing (bindless): pre-1.2 via VK_EXT_descriptor_indexing's individual struct; on 1.2+ the
        // fields live in the VkPhysicalDeviceVulkan12Features aggregate, which must NOT be chained alongside the
        // individual struct (VUID-VkPhysicalDeviceFeatures2-pNext).
        descriptorIndexingFeatures = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES,
                                      .pNext = nullptr};

        const bool queryVulkan12Aggregate = physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2;
        pChain = reinterpret_cast<VkBaseOutStructure*>(&multiviewFeatures);
        if (!queryVulkan12Aggregate) {
            // Pre-1.2: a driver without VK_KHR_shader_float16_int8 ignores the unknown sType (bits stay VK_FALSE).
            pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&shaderFloat16Int8Features);
            pChain = reinterpret_cast<VkBaseOutStructure*>(&shaderFloat16Int8Features);
            // Pre-1.2: descriptor indexing via its individual struct. A driver without VK_EXT_descriptor_indexing
            // ignores the unknown sType and leaves the fields at VK_FALSE.
            pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&descriptorIndexingFeatures);
            pChain = reinterpret_cast<VkBaseOutStructure*>(&descriptorIndexingFeatures);
            // Pre-1.2: imageless framebuffer via its individual struct (subsumed by the 1.2 aggregate
            // otherwise — same VUID class as float16/int8 above).
            pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&imagelessFramebufferFeatures);
            pChain = reinterpret_cast<VkBaseOutStructure*>(&imagelessFramebufferFeatures);
        }
        // Safe to chain unconditionally: a driver without VK_EXT_index_type_uint8 ignores the unknown sType
        // and leaves indexTypeUint8 at VK_FALSE. (Promoted to core 1.3, so it does not alias the 1.2 aggregate.)
        pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&indexTypeUint8Features);
        pChain = reinterpret_cast<VkBaseOutStructure*>(&indexTypeUint8Features);
        if (queryVulkan12Aggregate) {
            // The 1.2 aggregate carries float16/int8, drawIndirectCount AND the descriptor-indexing fields; it
            // replaces both individual structs.
            pChain->pNext = reinterpret_cast<VkBaseOutStructure*>(&physicalDeviceVulkan12Features);
        }

        vkGetPhysicalDeviceFeatures2(physicalDevice, &physicalDeviceFeatures2);

        if (queryVulkan12Aggregate) {
            shaderFloat16Int8Features.shaderFloat16 = physicalDeviceVulkan12Features.shaderFloat16;
            shaderFloat16Int8Features.shaderInt8 = physicalDeviceVulkan12Features.shaderInt8;
            // Mirror the descriptor-indexing bits from the aggregate so the bindless-capability detection below can
            // read them from `descriptorIndexingFeatures` regardless of how they were queried.
            descriptorIndexingFeatures.shaderUniformBufferArrayNonUniformIndexing =
                physicalDeviceVulkan12Features.shaderUniformBufferArrayNonUniformIndexing;
            descriptorIndexingFeatures.shaderSampledImageArrayNonUniformIndexing =
                physicalDeviceVulkan12Features.shaderSampledImageArrayNonUniformIndexing;
            descriptorIndexingFeatures.shaderStorageBufferArrayNonUniformIndexing =
                physicalDeviceVulkan12Features.shaderStorageBufferArrayNonUniformIndexing;
            descriptorIndexingFeatures.shaderStorageImageArrayNonUniformIndexing =
                physicalDeviceVulkan12Features.shaderStorageImageArrayNonUniformIndexing;
            descriptorIndexingFeatures.descriptorBindingUniformBufferUpdateAfterBind =
                physicalDeviceVulkan12Features.descriptorBindingUniformBufferUpdateAfterBind;
            descriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind =
                physicalDeviceVulkan12Features.descriptorBindingSampledImageUpdateAfterBind;
            descriptorIndexingFeatures.descriptorBindingStorageImageUpdateAfterBind =
                physicalDeviceVulkan12Features.descriptorBindingStorageImageUpdateAfterBind;
            descriptorIndexingFeatures.descriptorBindingStorageBufferUpdateAfterBind =
                physicalDeviceVulkan12Features.descriptorBindingStorageBufferUpdateAfterBind;
            descriptorIndexingFeatures.descriptorBindingPartiallyBound =
                physicalDeviceVulkan12Features.descriptorBindingPartiallyBound;
            descriptorIndexingFeatures.descriptorBindingVariableDescriptorCount =
                physicalDeviceVulkan12Features.descriptorBindingVariableDescriptorCount;
            descriptorIndexingFeatures.runtimeDescriptorArray = physicalDeviceVulkan12Features.runtimeDescriptorArray;
            imagelessFramebufferFeatures.imagelessFramebuffer = physicalDeviceVulkan12Features.imagelessFramebuffer;
        }

        SNAP_RHI_LOGI("[Vulkan][Device] Multiview feature: multiview=%u, multiviewGeometryShader=%u, "
                      "multiviewTessellationShader=%u",
                      multiviewFeatures.multiview,
                      multiviewFeatures.multiviewGeometryShader,
                      multiviewFeatures.multiviewTessellationShader);
        SNAP_RHI_LOGI("[Vulkan][Device] ShaderFloat16Int8 features: shaderFloat16=%u, shaderInt8=%u",
                      shaderFloat16Int8Features.shaderFloat16,
                      shaderFloat16Int8Features.shaderInt8);
    }

    logPhysicalDeviceFeatures();

    queueFamilyProperties = getQueueFamilyProperties(physicalDevice);
    platformDeviceString = physicalDeviceProperties.deviceName;
}

void Device::initLogicalDevice(std::span<const char* const> additionalDeviceExtensions) {
    // ==========================================================================
    // MARK: - Physical Device Features Setup
    // ==========================================================================

    auto features = preparePhysicalDeviceFeatures(physicalDeviceFeatures);
    auto features_1_3 = preparePhysicalDeviceFeatures_1_3(physicalDevice_1_3_Features);

    // ==========================================================================
    // MARK: - Queue Configuration
    // ==========================================================================

    queueCreateInfos = prepareDeviceQueueCreateInfo(
        queueFamilyProperties, VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT);

    // ==========================================================================
    // MARK: - Layer Configuration
    // ==========================================================================

    std::vector<VkLayerProperties> layerProperties = getDeviceLayerProperties(physicalDevice, validationLayer);
    std::vector<const char*> enabledLayers = prepareLayerPropertiesList(layerProperties, deviceLayersName);

    std::vector<VkExtensionProperties> extensionProperties =
        getSupportedDeviceExtensions(physicalDevice, layerProperties);

    std::vector<const char*> enabledExtensions =
        extensions::buildDeviceExtensions(extensionProperties, physicalDeviceProperties.apiVersion, validationLayer);

    // Store enabled extensions for later queries
    this->enabledDeviceExtensions = enabledExtensions;

    // Track VK_KHR_maintenance1 availability (required for VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT)
    this->maintenance1Available = extensions::isExtensionEnabled(
        VK_KHR_MAINTENANCE1_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion);

    this->createRenderPass2Available = extensions::isExtensionEnabled(
        VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion);
    this->depthStencilResolveSupported = extensions::isExtensionEnabled(
        VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion);

    // Add any additional extensions passed by the caller
    for (const auto* ext : additionalDeviceExtensions) {
        if (extensions::isExtensionSupported(ext, extensionProperties)) {
            enabledExtensions.push_back(ext);
            this->enabledDeviceExtensions.push_back(ext);
            SNAP_RHI_LOGI("[Vulkan][Extensions] Enabling additional device extension %s", ext);
        } else {
            SNAP_RHI_LOGW("[Vulkan][Extensions] Additional device extension %s is not supported", ext);
        }
    }

#ifdef VK_EXT_MEMORY_BUDGET_EXTENSION_NAME
    const bool memoryProperties2Available =
        physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1 ||
        extensions::isExtensionEnabled(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
                                       enabledInstanceExtensions,
                                       instanceApplicationApiVersion);
    this->memoryBudgetAvailable =
        memoryProperties2Available && extensions::isExtensionEnabled(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME,
                                                                     enabledExtensions,
                                                                     physicalDeviceProperties.apiVersion);
#else
    this->memoryBudgetAvailable = false;
#endif

    // ==========================================================================
    // MARK: - Feature Chain Setup (pNext chain)
    // ==========================================================================

    void* pNext = nullptr;

    // Dynamic rendering support
    VkPhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
        .pNext = nullptr,
        .dynamicRendering = VK_TRUE,
    };

    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_3) {
        // Dynamic rendering is core in Vulkan 1.3
        pNext = &features_1_3;
        caps.isDynamicRenderingSupported = true;
        SNAP_RHI_LOGI("[Vulkan][Device] Dynamic rendering available (core in Vulkan 1.3)");
    } else if (extensions::isExtensionEnabled(
                   VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion)) {
        // Enable via extension for Vulkan 1.2
        pNext = &dynamicRenderingFeatures;
        caps.isDynamicRenderingSupported = true;
        SNAP_RHI_LOGI("[Vulkan][Device] Dynamic rendering available (via extension)");
    } else {
        caps.isDynamicRenderingSupported = false;
        SNAP_RHI_LOGW("[Vulkan][Device] Dynamic rendering not available");
    }

#if SNAP_RHI_OS_APPLE()
    // ==========================================================================
    // MARK: - Portability Subset Features (Apple/MoltenVK)
    // ==========================================================================

    VkPhysicalDevicePortabilitySubsetFeaturesKHR enabledPortabilitySubsetFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR,
        .pNext = nullptr,
    };

    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2) {
        enabledPortabilitySubsetFeatures.constantAlphaColorBlendFactors =
            portabilitySubsetFeatures.constantAlphaColorBlendFactors;
        enabledPortabilitySubsetFeatures.imageViewFormatSwizzle = portabilitySubsetFeatures.imageViewFormatSwizzle;
        enabledPortabilitySubsetFeatures.imageView2DOn3DImage = portabilitySubsetFeatures.imageView2DOn3DImage;

        // Insert into pNext chain
        enabledPortabilitySubsetFeatures.pNext = pNext;
        pNext = &enabledPortabilitySubsetFeatures;

        SNAP_RHI_LOGI("[Vulkan][Device] Portability subset features enabled for MoltenVK");
    }
#endif

    // ==========================================================================
    // MARK: - Multiview Features (Vulkan 1.1 core)
    // ==========================================================================

    VkPhysicalDeviceMultiviewFeatures enabledMultiviewFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES,
        .pNext = pNext,
        .multiview = multiviewFeatures.multiview,
        .multiviewGeometryShader = VK_FALSE,
        .multiviewTessellationShader = VK_FALSE,
    };

    if (multiviewFeatures.multiview == VK_TRUE && physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) {
        pNext = &enabledMultiviewFeatures;
        SNAP_RHI_LOGI("[Vulkan][Device] Multiview enabled for device creation");
    }

    // ==========================================================================
    // MARK: - Shader Float16 / Int8 Features
    // ==========================================================================
    // Must be requested at logical-device creation for the driver to actually accept
    // SPIR-V modules that declare `OpCapability Float16` / `OpCapability Int8`. The
    // physical-device query in `choosePhysicalDevice` only tells us whether the device
    // *can* expose these; until we chain `VkPhysicalDeviceShaderFloat16Int8Features`
    // with the bit set into `VkDeviceCreateInfo`, the feature is not enabled and
    // validation will reject Float16/Int8-using modules.
    //
    // On Vulkan 1.2+ the struct is core; on 1.1 it requires `VK_KHR_shader_float16_int8`.
    // The driver fills `shaderFloat16Int8Features.shaderFloat16` in the physical-device
    // query above iff the device supports it, so we just propagate that value.

    // drawIndirectCount (gates vkCmdDraw[Indexed]IndirectCount) lives only in the core VkPhysicalDeviceVulkan12Features
    // aggregate, which must NOT be chained alongside VkPhysicalDeviceShaderFloat16Int8Features (a struct it subsumes —
    // VUID-VkDeviceCreateInfo-pNext-02830). On 1.2+ we always enable via the aggregate (it carries float16/int8 AND
    // drawIndirectCount — an unavailable drawIndirectCount is simply requested as VK_FALSE, a legal no-op) and skip
    // the individual float16 struct; pre-1.2 we enable float16/int8 via the individual struct. Mirrors the query side,
    // which also gates purely on the API version.
    const bool drawIndirectCountAvailable =
        (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2) ?
            (physicalDeviceVulkan12Features.drawIndirectCount == VK_TRUE) :
            extensions::isExtensionEnabled(
                VK_KHR_DRAW_INDIRECT_COUNT_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion);
    const bool useVulkan12Aggregate = physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2;

    VkPhysicalDeviceShaderFloat16Int8Features enabledShaderFloat16Int8Features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES,
        .pNext = pNext,
        .shaderFloat16 = shaderFloat16Int8Features.shaderFloat16,
        .shaderInt8 = shaderFloat16Int8Features.shaderInt8,
    };

    const bool shaderFloat16ChainAvailable =
        physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2 ||
        (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1 &&
         extensions::isExtensionEnabled(
             VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion));

    if (!useVulkan12Aggregate && shaderFloat16ChainAvailable &&
        (shaderFloat16Int8Features.shaderFloat16 == VK_TRUE || shaderFloat16Int8Features.shaderInt8 == VK_TRUE)) {
        pNext = &enabledShaderFloat16Int8Features;
        SNAP_RHI_LOGI("[Vulkan][Device] Shader Float16/Int8 enabled for device creation (float16=%u, int8=%u)",
                      shaderFloat16Int8Features.shaderFloat16,
                      shaderFloat16Int8Features.shaderInt8);
    }

    // Mirror the float16 device feature into caps so consumers can read it without
    // touching backend internals. Set here (vs. `initCapabilities`) because the
    // cap's meaning is "feature enabled at device creation" — the physical-device
    // *can* expose it independently, but consumers care about the enabled state.
    caps.isShaderFloat16Supported = shaderFloat16ChainAvailable && shaderFloat16Int8Features.shaderFloat16 == VK_TRUE;

    // `shaderInt16` is a core `VkPhysicalDeviceFeatures` bit (no pNext chain), so the cap
    // just reflects what `preparePhysicalDeviceFeatures` ended up requesting on the device.
    caps.isShaderInt16Supported = features.shaderInt16 == VK_TRUE;
    // Native base-instance in indirect draws needs the drawIndirectFirstInstance feature (opted in
    // when supported); like shaderInt16, set here where the requested feature state is known.
    caps.isIndirectDrawBaseInstanceSupported = features.drawIndirectFirstInstance == VK_TRUE;

    // ==========================================================================
    // MARK: - Index Type Uint8 Feature (VK_EXT_index_type_uint8)
    // ==========================================================================
    // vkCmdBindIndexBuffer accepts VK_INDEX_TYPE_UINT8 only when both the extension and this feature were
    // enabled at device creation — not merely advertised by the physical device.

    VkPhysicalDeviceIndexTypeUint8FeaturesEXT enabledIndexTypeUint8Features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES_EXT,
        .pNext = pNext,
        .indexTypeUint8 = indexTypeUint8Features.indexTypeUint8,
    };

    const bool indexTypeUint8Available = extensions::isExtensionEnabled(VK_EXT_INDEX_TYPE_UINT8_EXTENSION_NAME,
                                                                        enabledExtensions,
                                                                        physicalDeviceProperties.apiVersion) &&
                                         indexTypeUint8Features.indexTypeUint8 == VK_TRUE;
    if (indexTypeUint8Available) {
        pNext = &enabledIndexTypeUint8Features;
        SNAP_RHI_LOGI("[Vulkan][Device] Index type uint8 enabled for device creation");
    }
    caps.isUInt8IndexSupported = indexTypeUint8Available;

    // Imageless framebuffer: core feature in 1.2 (enabled via the aggregate below); pre-1.2 it
    // needs VK_KHR_imageless_framebuffer enabled plus its individual feature struct chained at
    // device creation (VUID-VkFramebufferCreateInfo-flags-03189).
    const bool imagelessFramebufferAvailable =
        imagelessFramebufferFeatures.imagelessFramebuffer == VK_TRUE &&
        (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2 ||
         extensions::isExtensionEnabled(
             VK_KHR_IMAGELESS_FRAMEBUFFER_EXTENSION_NAME, enabledExtensions, physicalDeviceProperties.apiVersion));

    VkPhysicalDeviceImagelessFramebufferFeatures enabledImagelessFramebufferFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGELESS_FRAMEBUFFER_FEATURES,
        .pNext = pNext,
        .imagelessFramebuffer = VK_TRUE,
    };
    if (!useVulkan12Aggregate && imagelessFramebufferAvailable) {
        pNext = &enabledImagelessFramebufferFeatures;
        SNAP_RHI_LOGI("[Vulkan][Device] Imageless framebuffer enabled via VK_KHR_imageless_framebuffer");
    }
    caps.isImagelessFramebufferSupported = imagelessFramebufferAvailable;

    // VK_KHR_draw_indirect_count enables vkCmdDraw[Indexed]IndirectCount. Pre-1.2 the extension provides the commands
    // with no feature; on 1.2 the VkPhysicalDeviceVulkan12Features::drawIndirectCount feature must be enabled at
    // device creation (VUID-vkCmdDrawIndirectCount-None-04445). When used, this aggregate also carries
    // shaderFloat16/shaderInt8 so the individual float16 struct is not chained alongside it (see above).
    VkPhysicalDeviceVulkan12Features enabledVulkan12Features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = pNext,
        .drawIndirectCount = drawIndirectCountAvailable,
        .shaderFloat16 = shaderFloat16Int8Features.shaderFloat16,
        .shaderInt8 = shaderFloat16Int8Features.shaderInt8,
        .imagelessFramebuffer = imagelessFramebufferAvailable,
    };

    // vkCmdDrawIndirectCount with maxDrawCount > 1 also requires the multiDrawIndirect feature
    // (VUID-vkCmdDrawIndirectCount-maxDrawCount-02688), and this path has no CPU fallback — so gate the capability on
    // multiDrawIndirect being enabled too (consistent with the documented "implies isMultiDrawIndirectSupported").
    caps.isDrawIndirectCountSupported = drawIndirectCountAvailable && features.multiDrawIndirect == VK_TRUE;

    // ==========================================================================
    // MARK: - Descriptor Indexing Feature (VK_EXT_descriptor_indexing / core 1.2) — bindless
    // ==========================================================================
    // Each field is requested with its queried value, so unsupported sub-features stay VK_FALSE. Chained only on
    // pre-1.2 devices; on 1.2+ the fields are folded into the Vulkan 1.2 aggregate below
    // (VUID-VkDeviceCreateInfo-pNext-02830). Field order matches the struct's declaration order (required by
    // designated initializers).
    VkPhysicalDeviceDescriptorIndexingFeatures enabledDescriptorIndexingFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES,
        .pNext = pNext,
        .shaderUniformBufferArrayNonUniformIndexing =
            descriptorIndexingFeatures.shaderUniformBufferArrayNonUniformIndexing,
        .shaderSampledImageArrayNonUniformIndexing =
            descriptorIndexingFeatures.shaderSampledImageArrayNonUniformIndexing,
        .shaderStorageBufferArrayNonUniformIndexing =
            descriptorIndexingFeatures.shaderStorageBufferArrayNonUniformIndexing,
        .shaderStorageImageArrayNonUniformIndexing =
            descriptorIndexingFeatures.shaderStorageImageArrayNonUniformIndexing,
        .descriptorBindingUniformBufferUpdateAfterBind =
            descriptorIndexingFeatures.descriptorBindingUniformBufferUpdateAfterBind,
        .descriptorBindingSampledImageUpdateAfterBind =
            descriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind,
        .descriptorBindingStorageImageUpdateAfterBind =
            descriptorIndexingFeatures.descriptorBindingStorageImageUpdateAfterBind,
        .descriptorBindingStorageBufferUpdateAfterBind =
            descriptorIndexingFeatures.descriptorBindingStorageBufferUpdateAfterBind,
        .descriptorBindingPartiallyBound = descriptorIndexingFeatures.descriptorBindingPartiallyBound,
        .descriptorBindingVariableDescriptorCount = descriptorIndexingFeatures.descriptorBindingVariableDescriptorCount,
        .runtimeDescriptorArray = descriptorIndexingFeatures.runtimeDescriptorArray,
    };

    // Base gate: the extension + runtime (shader-indexed) descriptor arrays. PartiallyBound / VariableDescriptorCount
    // are optional per-binding flags reported via Capabilities::bindlessBindingFlags.
    const bool descriptorIndexingBase = extensions::isExtensionEnabled(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,
                                                                       enabledExtensions,
                                                                       physicalDeviceProperties.apiVersion) &&
                                        descriptorIndexingFeatures.runtimeDescriptorArray == VK_TRUE;

    snap::rhi::BindlessSupportBits bindlessSupport = snap::rhi::BindlessSupportBits::None;
    if (descriptorIndexingBase) {
        // Samplers and sampled images share Vulkan's "sampled image" descriptor-indexing features: both
        // descriptorBindingSampledImageUpdateAfterBind and shaderSampledImageArrayNonUniformIndexing cover
        // SAMPLER, COMBINED_IMAGE_SAMPLER and SAMPLED_IMAGE descriptors.
        if (descriptorIndexingFeatures.shaderSampledImageArrayNonUniformIndexing == VK_TRUE &&
            descriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind == VK_TRUE) {
            bindlessSupport |= snap::rhi::BindlessSupportBits::Sampler | snap::rhi::BindlessSupportBits::SampledTexture;
        }
        if (descriptorIndexingFeatures.shaderStorageImageArrayNonUniformIndexing == VK_TRUE &&
            descriptorIndexingFeatures.descriptorBindingStorageImageUpdateAfterBind == VK_TRUE) {
            bindlessSupport |= snap::rhi::BindlessSupportBits::StorageTexture;
        }
        if (descriptorIndexingFeatures.shaderUniformBufferArrayNonUniformIndexing == VK_TRUE &&
            descriptorIndexingFeatures.descriptorBindingUniformBufferUpdateAfterBind == VK_TRUE) {
            bindlessSupport |= snap::rhi::BindlessSupportBits::UniformBuffer;
        }
        if (descriptorIndexingFeatures.shaderStorageBufferArrayNonUniformIndexing == VK_TRUE &&
            descriptorIndexingFeatures.descriptorBindingStorageBufferUpdateAfterBind == VK_TRUE) {
            bindlessSupport |= snap::rhi::BindlessSupportBits::StorageBuffer;
        }
    }
    if (bindlessSupport != snap::rhi::BindlessSupportBits::None) {
        if (useVulkan12Aggregate) {
            // 1.2+: enable the descriptor-indexing features through the 1.2 aggregate (which is chained below); the
            // individual struct must NOT be chained alongside it (VUID-VkDeviceCreateInfo-pNext-02830).
            enabledVulkan12Features.shaderUniformBufferArrayNonUniformIndexing =
                descriptorIndexingFeatures.shaderUniformBufferArrayNonUniformIndexing;
            enabledVulkan12Features.shaderSampledImageArrayNonUniformIndexing =
                descriptorIndexingFeatures.shaderSampledImageArrayNonUniformIndexing;
            enabledVulkan12Features.shaderStorageBufferArrayNonUniformIndexing =
                descriptorIndexingFeatures.shaderStorageBufferArrayNonUniformIndexing;
            enabledVulkan12Features.shaderStorageImageArrayNonUniformIndexing =
                descriptorIndexingFeatures.shaderStorageImageArrayNonUniformIndexing;
            enabledVulkan12Features.descriptorBindingUniformBufferUpdateAfterBind =
                descriptorIndexingFeatures.descriptorBindingUniformBufferUpdateAfterBind;
            enabledVulkan12Features.descriptorBindingSampledImageUpdateAfterBind =
                descriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind;
            enabledVulkan12Features.descriptorBindingStorageImageUpdateAfterBind =
                descriptorIndexingFeatures.descriptorBindingStorageImageUpdateAfterBind;
            enabledVulkan12Features.descriptorBindingStorageBufferUpdateAfterBind =
                descriptorIndexingFeatures.descriptorBindingStorageBufferUpdateAfterBind;
            enabledVulkan12Features.descriptorBindingPartiallyBound =
                descriptorIndexingFeatures.descriptorBindingPartiallyBound;
            enabledVulkan12Features.descriptorBindingVariableDescriptorCount =
                descriptorIndexingFeatures.descriptorBindingVariableDescriptorCount;
            enabledVulkan12Features.runtimeDescriptorArray = descriptorIndexingFeatures.runtimeDescriptorArray;
        } else {
            // Pre-1.2: enable via the individual VK_EXT_descriptor_indexing struct.
            enabledDescriptorIndexingFeatures.pNext = pNext;
            pNext = &enabledDescriptorIndexingFeatures;
        }
        SNAP_RHI_LOGI("[Vulkan][Device] Descriptor indexing (bindless) enabled for device creation, support: 0x%x",
                      static_cast<uint32_t>(bindlessSupport));
    }
    caps.bindlessSupport = bindlessSupport;

    if (bindlessSupport != snap::rhi::BindlessSupportBits::None) {
        caps.bindlessBindingFlags = snap::rhi::DescriptorBindingFlags::PostBindUpdate;
        if (descriptorIndexingFeatures.descriptorBindingPartiallyBound == VK_TRUE) {
            caps.bindlessBindingFlags |= snap::rhi::DescriptorBindingFlags::PartiallyBound;
        }
        if (descriptorIndexingFeatures.descriptorBindingVariableDescriptorCount == VK_TRUE) {
            caps.bindlessBindingFlags |= snap::rhi::DescriptorBindingFlags::VariableDescriptorCount;
        }
        SNAP_RHI_LOGI("[Vulkan][Device] Bindless binding flags: 0x%x",
                      static_cast<uint32_t>(caps.bindlessBindingFlags));
    }

    // Chain the Vulkan 1.2 aggregate last (on 1.2+): it carries drawIndirectCount, float16/int8, imageless
    // framebuffer and — when bindless is supported — the descriptor-indexing features folded in above, replacing the
    // individual structs.
    if (useVulkan12Aggregate) {
        enabledVulkan12Features.pNext = pNext;
        pNext = &enabledVulkan12Features;
        SNAP_RHI_LOGI("[Vulkan][Device] Vulkan 1.2 features enabled for device creation");
    }

    // ==========================================================================
    // MARK: - Device Creation
    // ==========================================================================

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.pNext = pNext;
    createInfo.flags = 0;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.enabledLayerCount = static_cast<uint32_t>(enabledLayers.size());
    createInfo.ppEnabledLayerNames = enabledLayers.data();
    createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    createInfo.ppEnabledExtensionNames = enabledExtensions.data();
    createInfo.pEnabledFeatures = &features;

    VkResult result = vkCreateDevice(physicalDevice, &createInfo, nullptr, &device);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] cannot create logical device (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
}

void Device::initCommandQueues() {
    SNAP_RHI_LOGI("[Vulkan][Device] initCommandQueues: queueCreateInfos.size() = %zu", queueCreateInfos.size());
    commandQueues.resize(queueCreateInfos.size());
    for (size_t i = 0; i < queueCreateInfos.size(); ++i) {
        const auto& info = queueCreateInfos[i];
        SNAP_RHI_LOGI("[Vulkan][Device] Queue family %u has %u queues", info.queueFamilyIndex, info.queueCount);

        for (uint32_t j = 0; j < info.queueCount; ++j) {
            SNAP_RHI_LOGI("[Vulkan][Device] Creating CommandQueue for family %u, queue %u", info.queueFamilyIndex, j);
            commandQueues[i].emplace_back(
                std::make_unique<snap::rhi::backend::vulkan::CommandQueue>(this, info.queueFamilyIndex, j));
        }
    }
    SNAP_RHI_LOGI("[Vulkan][Device] initCommandQueues completed");
}

void Device::initMemoryProperties() {
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);
}

VkInstance Device::getVkInstance() const {
    return instance;
}

VkPhysicalDevice Device::getVkPhysicalDevice() const {
    return physicalDevice;
}

VkDevice Device::getVkLogicalDevice() const {
    return device;
}

uint32_t Device::chooseMemoryTypeIndex(const uint32_t memoryTypeBits,
                                       const VkMemoryPropertyFlags memoryProperty) const {
    for (uint32_t i = 0; i < memoryProperties.memoryTypeCount; ++i) {
        const auto& memoryTypeProperties = memoryProperties.memoryTypes[i];
        if ((memoryTypeBits & (1 << i)) && (memoryTypeProperties.propertyFlags & memoryProperty) == memoryProperty) {
            return i;
        }
    }

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::CriticalError,
                    snap::rhi::ValidationTag::CreateOp,
                    "[Vulkan::Device] cannot choose memory type");
    return std::numeric_limits<uint32_t>::max();
}

TextureFormatProperties Device::getTextureFormatProperties(const TextureFormatInfo& info) {
    const auto format = toVkFormat(info.format);
    const auto type = toVkImageType(info.type);
    constexpr VkImageTiling tiling = VK_IMAGE_TILING_OPTIMAL;
    const auto usage = toVkImageUsageFlags(info.usage);
    const auto flag = toVkImageCreateFlags(info.type);

    VkImageFormatProperties imageFormatProperties{};

    auto result = vkGetPhysicalDeviceImageFormatProperties(
        physicalDevice, format, type, tiling, usage, flag, &imageFormatProperties);
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Device] cannot get image format properties (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
    return {
        .maxExtent =
            {
                imageFormatProperties.maxExtent.width,
                imageFormatProperties.maxExtent.height,
                imageFormatProperties.maxExtent.depth,
            },
        .maxMipLevels = imageFormatProperties.maxMipLevels,
        .maxArrayLayers = imageFormatProperties.maxArrayLayers,
        .sampleCounts = static_cast<snap::rhi::SampleCount>(imageFormatProperties.sampleCounts),
        /*
         * maxResourceSize must be at least 2^31
         *
         * https://registry.khronos.org/vulkan/specs/latest/man/html/VkImageFormatProperties.html
         **/
        .maxResourceSize = std::max(static_cast<uint64_t>(1ull << 31), imageFormatProperties.maxResourceSize),
    };
}

uint64_t Device::getCPUMemoryUsage() const {
    return snap::rhi::backend::common::Device::getCPUMemoryUsage();
}

uint64_t Device::getGPUMemoryUsage() const {
#ifdef VK_EXT_MEMORY_BUDGET_EXTENSION_NAME
    if (memoryBudgetAvailable) {
        auto queryMemoryProperties2 = (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) ?
                                          vkGetPhysicalDeviceMemoryProperties2 :
                                          vkGetPhysicalDeviceMemoryProperties2KHR;
        if (queryMemoryProperties2) {
            VkPhysicalDeviceMemoryBudgetPropertiesEXT memoryBudget{
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT,
                .pNext = nullptr,
            };
            VkPhysicalDeviceMemoryProperties2 memoryProperties2{
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2,
                .pNext = &memoryBudget,
            };

            queryMemoryProperties2(physicalDevice, &memoryProperties2);

            uint64_t deviceLocalUsage = 0;
            for (uint32_t i = 0; i < memoryProperties2.memoryProperties.memoryHeapCount; ++i) {
                if ((memoryProperties2.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0) {
                    deviceLocalUsage += memoryBudget.heapUsage[i];
                }
            }

            return deviceLocalUsage;
        }
    }
#endif

    return snap::rhi::backend::common::Device::getGPUMemoryUsage();
}

bool Device::isExternalSemaphoreSupported() const {
    return (externalSemaphoreProperties.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT) &&
           (externalSemaphoreProperties.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT);
}

} // namespace snap::rhi::backend::vulkan
