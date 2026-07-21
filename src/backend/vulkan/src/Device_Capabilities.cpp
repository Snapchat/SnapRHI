#include "snap/rhi/backend/vulkan/Device.h"

#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/vulkan/Utils.hpp"

#include <algorithm>

namespace {

snap::rhi::APIVersionType rhiCapsApiVersionFromVulkanPacked(uint32_t vkPacked) {
    const uint32_t major = VK_API_VERSION_MAJOR(vkPacked);
    const uint32_t minor = VK_API_VERSION_MINOR(vkPacked);
    if (major == 1U) {
        return static_cast<snap::rhi::APIVersionType>(
            static_cast<uint32_t>(snap::rhi::backend::vulkan::APIVersion::Vulkan_1_0) + minor);
    }
    if (major > 1U) {
        return snap::rhi::APIVersionLatest;
    }
    return snap::rhi::APIVersionNone;
}

snap::rhi::CommandQueueFeatures convertTo(const VkQueueFlags flags) {
    snap::rhi::CommandQueueFeatures result = snap::rhi::CommandQueueFeatures::None;

    if (flags & VK_QUEUE_GRAPHICS_BIT) {
        result = static_cast<snap::rhi::CommandQueueFeatures>(result | snap::rhi::CommandQueueFeatures::Graphics);
    }

    if (flags & VK_QUEUE_COMPUTE_BIT) {
        result = static_cast<snap::rhi::CommandQueueFeatures>(result | snap::rhi::CommandQueueFeatures::Compute);
    }

    if (flags & VK_QUEUE_TRANSFER_BIT) {
        result = static_cast<snap::rhi::CommandQueueFeatures>(result | snap::rhi::CommandQueueFeatures::Transfer);
    }

    return result;
}

bool getTimestampQuerySupported(const VkPhysicalDeviceProperties& deviceProperties,
                                const VkQueueFamilyProperties& queueFamilyProperties) {
    if (deviceProperties.limits.timestampPeriod == 0) {
        return false;
    }
    if (deviceProperties.limits.timestampComputeAndGraphics) {
        return true;
    }
    return queueFamilyProperties.timestampValidBits != 0;
}

void buildPixelFormatProperties(VkPhysicalDevice physicalDevice,
                                VkPhysicalDeviceProperties physicalDeviceProperties,
                                snap::rhi::Capabilities& caps) {
    VkFormatProperties properties{};

    for (uint32_t i = 0; i < static_cast<uint32_t>(snap::rhi::PixelFormat::Count); ++i) {
        auto& info = caps.formatProperties[i];

        snap::rhi::PixelFormat rhiFormat = static_cast<snap::rhi::PixelFormat>(i);
        VkFormat format = snap::rhi::backend::vulkan::toVkFormat(rhiFormat);
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &properties);

        VkSampleCountFlags counts = 0;
        if (!snap::rhi::hasStencilAspect(rhiFormat) && !snap::rhi::hasDepthAspect(rhiFormat)) {
            counts = physicalDeviceProperties.limits.framebufferColorSampleCounts;
        } else {
            counts = physicalDeviceProperties.limits.framebufferDepthSampleCounts;
        }

        if (snap::rhi::isIntFormat(rhiFormat)) {
            counts &= physicalDeviceProperties.limits.sampledImageIntegerSampleCounts;
        }

        if (snap::rhi::hasDepthAspect(rhiFormat)) {
            counts &= physicalDeviceProperties.limits.sampledImageDepthSampleCounts;
        }

        if (snap::rhi::hasStencilAspect(rhiFormat)) {
            counts &= physicalDeviceProperties.limits.sampledImageStencilSampleCounts;
        }

        if (!snap::rhi::hasStencilAspect(rhiFormat) && !snap::rhi::hasDepthAspect(rhiFormat)) {
            counts &= physicalDeviceProperties.limits.sampledImageColorSampleCounts;
        }

        snap::rhi::SampleCount sampleCount = snap::rhi::SampleCount::Count1;
        while (static_cast<uint32_t>(sampleCount) <= counts) {
            sampleCount = static_cast<snap::rhi::SampleCount>(static_cast<uint32_t>(sampleCount) << 1);
        }
        sampleCount = static_cast<snap::rhi::SampleCount>(static_cast<uint32_t>(sampleCount) >> 1);

        info.framebufferSampleCounts = sampleCount;
        info.sampledTexture2DColorSampleCounts = sampleCount;
        info.sampledTexture2DArrayColorSampleCounts = sampleCount;

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) {
            info.textureFeatures =
                static_cast<snap::rhi::FormatFeatures>(info.textureFeatures | snap::rhi::FormatFeatures::Storage);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) {
            info.textureFeatures =
                static_cast<snap::rhi::FormatFeatures>(info.textureFeatures | snap::rhi::FormatFeatures::Sampled);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
                info.textureFeatures | snap::rhi::FormatFeatures::SampledFilterLinear);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(info.textureFeatures |
                                                                          snap::rhi::FormatFeatures::ColorRenderable);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
                info.textureFeatures | snap::rhi::FormatFeatures::ColorRenderableBlend);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
                info.textureFeatures | snap::rhi::FormatFeatures::DepthStencilRenderable);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
                info.textureFeatures | snap::rhi::FormatFeatures::BlitSrc | snap::rhi::FormatFeatures::TransferSrc);
        }

        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) {
            info.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
                info.textureFeatures | snap::rhi::FormatFeatures::BlitDst | snap::rhi::FormatFeatures::TransferDst);
        }

        if (info.textureFeatures != snap::rhi::FormatFeatures::None && sampleCount != snap::rhi::SampleCount::Count1) {
            info.textureFeatures =
                static_cast<snap::rhi::FormatFeatures>(info.textureFeatures | snap::rhi::FormatFeatures::Resolve);
        }
    }

    {
        auto& grayscale = caps.formatProperties[static_cast<uint8_t>(snap::rhi::PixelFormat::Grayscale)];
        grayscale.textureFeatures = static_cast<snap::rhi::FormatFeatures>(
            snap::rhi::FormatFeatures::BlitDst | snap::rhi::FormatFeatures::SampledFilterLinear);
        grayscale.framebufferSampleCounts = snap::rhi::SampleCount::Count1;
        grayscale.sampledTexture2DColorSampleCounts = snap::rhi::SampleCount::Count1;
        grayscale.sampledTexture2DArrayColorSampleCounts = snap::rhi::SampleCount::Count1;
    }
}

} // namespace

namespace snap::rhi::backend::vulkan {

void Device::initCapabilities() {
    caps.isNPOTGenerateMipmapCmdSupported = true;
    caps.isAlphaToCoverageSupported = true;
    caps.isClampToZeroSupported = false;
    caps.isClampToBorderSupported = true;
    caps.isUInt32IndexSupported = true;
    caps.isMinMaxBlendModeSupported = true;
    caps.isNPOTWrapModeSupported = true;
    caps.isRasterizerDisableSupported = true;
    caps.isRenderToMipmapSupported = true;
    caps.isTexture3DSupported = true;
    caps.isTextureArraySupported = true;
    caps.isPolygonOffsetClampSupported = true;
    caps.isSamplerMinMaxLodSupported = true;
    caps.isSamplerCompareFuncSupported = true;
    caps.isDepthCubeMapSupported = true;
    caps.isShaderStorageBufferSupported = true;
    caps.isNonFillPolygonModeSupported = true;
    caps.isTextureFormatSwizzleSupported = true;
    caps.isSamplerUnnormalizedCoordsSupported = true;
    caps.isVertexInputRatePerInstanceSupported = true;
    caps.isBaseInstanceSupported = true;
    caps.isIndirectDrawSupported = true;
    // Always supported: native vkCmdDraw*Indirect draw count when multiDrawIndirect is enabled, else a per-record loop.
    caps.isMultiDrawIndirectSupported = true;
    caps.supportsPersistentMapping = true;
    caps.isPrimitiveRestartIndexEnabled = true;
    caps.isFramebufferFetchSupported = false;
    caps.constantInputRateSupportingBits = FormatDataTypeBits::All;

    caps.maxTextureArrayLayers = physicalDeviceProperties.limits.maxImageArrayLayers;
    caps.maxTextureDimension2D = physicalDeviceProperties.limits.maxImageDimension2D;
    caps.maxTextureDimension3D = physicalDeviceProperties.limits.maxImageDimension3D;
    caps.maxTextureDimensionCube = physicalDeviceProperties.limits.maxImageDimensionCube;

    caps.maxFramebufferLayers = physicalDeviceProperties.limits.maxFramebufferLayers;
    caps.maxFramebufferColorAttachmentCount = physicalDeviceProperties.limits.maxColorAttachments;

    if (multiviewFeatures.multiview == VK_TRUE && physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) {
        VkPhysicalDeviceMultiviewProperties multiviewProps{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_PROPERTIES, .pNext = nullptr};
        VkPhysicalDeviceProperties2 props2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                           .pNext = &multiviewProps};
        vkGetPhysicalDeviceProperties2(physicalDevice, &props2);

        caps.maxMultiviewViewCount = multiviewProps.maxMultiviewViewCount;
        SNAP_RHI_LOGI("[Vulkan][Device] Multiview: maxViewCount=%u, maxInstanceIndex=%u",
                      multiviewProps.maxMultiviewViewCount,
                      multiviewProps.maxMultiviewInstanceIndex);
    } else {
        caps.maxMultiviewViewCount = 0;
    }
    caps.isMultiviewMSAAImplicitResolveEnabled = false;

    if (depthStencilResolveSupported) {
        auto queryProperties2 = (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) ?
                                    vkGetPhysicalDeviceProperties2 :
                                    vkGetPhysicalDeviceProperties2KHR;
        if (queryProperties2) {
            depthStencilResolveProperties = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES, .pNext = nullptr};
            VkPhysicalDeviceProperties2 props2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                               .pNext = &depthStencilResolveProperties};
            queryProperties2(physicalDevice, &props2);

            SNAP_RHI_LOGI("[Vulkan][Device] DepthStencilResolve: depthModes=0x%x, stencilModes=0x%x, independent=%u",
                          depthStencilResolveProperties.supportedDepthResolveModes,
                          depthStencilResolveProperties.supportedStencilResolveModes,
                          depthStencilResolveProperties.independentResolve);
        }
    }

    caps.maxClipDistances = physicalDeviceProperties.limits.maxClipDistances;
    caps.maxCullDistances = physicalDeviceProperties.limits.maxCullDistances;
    caps.maxCombinedClipAndCullDistances = physicalDeviceProperties.limits.maxCombinedClipAndCullDistances;

    caps.maxPerStageUniformBuffers = physicalDeviceProperties.limits.maxPerStageDescriptorUniformBuffers;
    caps.maxUniformBuffers = physicalDeviceProperties.limits.maxDescriptorSetUniformBuffers;

    const uint64_t maxUniformBufferRange = static_cast<uint64_t>(physicalDeviceProperties.limits.maxUniformBufferRange);
    caps.maxPerStageUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Vertex)] = maxUniformBufferRange;
    caps.maxPerStageUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Fragment)] = maxUniformBufferRange;
    caps.maxPerStageUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Compute)] = maxUniformBufferRange;

    const uint64_t totalUniformSize = maxUniformBufferRange * static_cast<uint64_t>(caps.maxPerStageUniformBuffers);

    caps.maxPerStageTotalUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Vertex)] = totalUniformSize;
    caps.maxPerStageTotalUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Fragment)] = totalUniformSize;
    caps.maxPerStageTotalUniformBufferSize[static_cast<uint32_t>(snap::rhi::ShaderStage::Compute)] = totalUniformSize;

    caps.minUniformBufferOffsetAlignment =
        static_cast<uint64_t>(physicalDeviceProperties.limits.minUniformBufferOffsetAlignment);

    caps.maxDescriptorSetUniformBuffersDynamic = physicalDeviceProperties.limits.maxDescriptorSetUniformBuffersDynamic;
    caps.maxDescriptorSetStorageBuffersDynamic = physicalDeviceProperties.limits.maxDescriptorSetStorageBuffersDynamic;

    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) {
        VkPhysicalDeviceMaintenance3Properties maintenance3Properties{
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES, .pNext = nullptr};
        VkPhysicalDeviceProperties2 props2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                           .pNext = &maintenance3Properties};
        vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
        if (maintenance3Properties.maxPerSetDescriptors > 0) {
            caps.maxPerSetDescriptors = maintenance3Properties.maxPerSetDescriptors;
        }
    }

    caps.maxTextures = physicalDeviceProperties.limits.maxDescriptorSetSampledImages;
    caps.maxPerStageTextures[static_cast<uint32_t>(snap::rhi::ShaderStage::Vertex)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSampledImages;
    caps.maxPerStageTextures[static_cast<uint32_t>(snap::rhi::ShaderStage::Fragment)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSampledImages;
    caps.maxPerStageTextures[static_cast<uint32_t>(snap::rhi::ShaderStage::Compute)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSampledImages;

    caps.maxSamplers = physicalDeviceProperties.limits.maxDescriptorSetSamplers;
    caps.maxPerStageSamplers[static_cast<uint32_t>(snap::rhi::ShaderStage::Vertex)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSamplers;
    caps.maxPerStageSamplers[static_cast<uint32_t>(snap::rhi::ShaderStage::Fragment)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSamplers;
    caps.maxPerStageSamplers[static_cast<uint32_t>(snap::rhi::ShaderStage::Compute)] =
        physicalDeviceProperties.limits.maxPerStageDescriptorSamplers;

    caps.maxVertexInputAttributes = physicalDeviceProperties.limits.maxVertexInputAttributes;
    caps.maxVertexInputBindings = physicalDeviceProperties.limits.maxVertexInputBindings;
    caps.maxVertexInputAttributeOffset = physicalDeviceProperties.limits.maxVertexInputAttributeOffset;
    caps.maxVertexInputBindingStride = physicalDeviceProperties.limits.maxVertexInputBindingStride;
    caps.maxVertexAttribDivisor = Unlimited;

    caps.maxComputeWorkGroupInvocations = physicalDeviceProperties.limits.maxComputeWorkGroupInvocations;

    caps.threadExecutionWidth = 32u;
    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_1) {
        VkPhysicalDeviceSubgroupProperties subgroupProperties{};
        subgroupProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;

        VkPhysicalDeviceProperties2 deviceProperties2{};
        deviceProperties2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        deviceProperties2.pNext = &subgroupProperties;

        vkGetPhysicalDeviceProperties2(physicalDevice, &deviceProperties2);
        caps.threadExecutionWidth = subgroupProperties.subgroupSize;
    }

    caps.maxComputeWorkGroupCount[0] = physicalDeviceProperties.limits.maxComputeWorkGroupCount[0];
    caps.maxComputeWorkGroupCount[1] = physicalDeviceProperties.limits.maxComputeWorkGroupCount[1];
    caps.maxComputeWorkGroupCount[2] = physicalDeviceProperties.limits.maxComputeWorkGroupCount[2];

    caps.maxComputeWorkGroupSize[0] = physicalDeviceProperties.limits.maxComputeWorkGroupSize[0];
    caps.maxComputeWorkGroupSize[1] = physicalDeviceProperties.limits.maxComputeWorkGroupSize[1];
    caps.maxComputeWorkGroupSize[2] = physicalDeviceProperties.limits.maxComputeWorkGroupSize[2];

    caps.maxSpecializationConstants = snap::rhi::SupportedLimit::MaxSpecializationConstants;

    const float maxAnisotropy = physicalDeviceProperties.limits.maxSamplerAnisotropy;
    if (maxAnisotropy >= 16.0f) {
        caps.maxAnisotropic = snap::rhi::AnisotropicFiltering::Count16;
    } else if (maxAnisotropy >= 8.0f) {
        caps.maxAnisotropic = snap::rhi::AnisotropicFiltering::Count8;
    } else if (maxAnisotropy >= 4.0f) {
        caps.maxAnisotropic = snap::rhi::AnisotropicFiltering::Count4;
    } else if (maxAnisotropy >= 2.0f) {
        caps.maxAnisotropic = snap::rhi::AnisotropicFiltering::Count2;
    } else {
        caps.maxAnisotropic = snap::rhi::AnisotropicFiltering::None;
    }

    caps.nonCoherentAtomSize = static_cast<uint64_t>(physicalDeviceProperties.limits.nonCoherentAtomSize);

    caps.ndcLayout = {snap::rhi::NDCLayout::YAxis::Down, snap::rhi::NDCLayout::DepthRange::ZeroToOne};
    caps.textureConvention = snap::rhi::TextureOriginConvention::TopLeft;
    {
        const snap::rhi::APIVersionType capsApiVersion =
            rhiCapsApiVersionFromVulkanPacked(minimumRequiredCoreApiVersion);
        caps.apiDescription = {snap::rhi::API::Vulkan, capsApiVersion};
        SNAP_RHI_LOGI(
            "[Vulkan][Device] caps.apiDescription.version from minimumRequiredCoreApiVersion: RHI %u (Vulkan %u.%u.%u)",
            static_cast<unsigned>(capsApiVersion),
            VK_API_VERSION_MAJOR(minimumRequiredCoreApiVersion),
            VK_API_VERSION_MINOR(minimumRequiredCoreApiVersion),
            VK_API_VERSION_PATCH(minimumRequiredCoreApiVersion));
    }

    caps.queueFamiliesCount =
        std::min(snap::rhi::SupportedLimit::MaxQueueFamilies, static_cast<uint32_t>(queueCreateInfos.size()));
    caps.queueFamilyProperties.fill({});

    for (size_t i = 0; i < caps.queueFamiliesCount; ++i) {
        const uint32_t queueFamilyIndex = queueCreateInfos[i].queueFamilyIndex;
        assert(queueFamilyProperties.size() > queueFamilyIndex);

        caps.queueFamilyProperties[i].queueCount = queueCreateInfos[i].queueCount;
        caps.queueFamilyProperties[i].queueFlags = convertTo(queueFamilyProperties[queueFamilyIndex].queueFlags);
        caps.queueFamilyProperties[i].isTimestampQuerySupported =
            getTimestampQuerySupported(getPhysicalDeviceProperties(), queueFamilyProperties[queueFamilyIndex]);
        caps.queueFamilyProperties[i].isInlineTimestampWriteSupported =
            caps.queueFamilyProperties[i].isTimestampQuerySupported;
    }

    std::ranges::fill(caps.vertexAttributeFormatProperties, true);

    caps.formatProperties.fill({});
    buildPixelFormatProperties(physicalDevice, physicalDeviceProperties, caps);

    caps.physicalDeviceMemoryProperties = {};
    for (uint32_t i = 0; i < std::min<uint32_t>(snap::rhi::MaxMemoryTypes, memoryProperties.memoryTypeCount); ++i) {
        const VkMemoryPropertyFlags flags = memoryProperties.memoryTypes[i].propertyFlags;
        snap::rhi::MemoryProperties bits = snap::rhi::MemoryProperties::None;

        if ((flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) != 0) {
            bits |= snap::rhi::MemoryProperties::DeviceLocal;
        }
        if ((flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0) {
            bits |= snap::rhi::MemoryProperties::HostVisible;
        }
        if ((flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0) {
            bits |= snap::rhi::MemoryProperties::HostCoherent;
        }
        if ((flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) != 0) {
            bits |= snap::rhi::MemoryProperties::HostCached;
        }
        caps.physicalDeviceMemoryProperties.memoryTypes[caps.physicalDeviceMemoryProperties.memoryTypeCount++]
            .memoryProperties = bits;
    }
}

void Device::logPhysicalDeviceFeatures() const {
    SNAP_RHI_LOGI("[Vulkan][Device][Features] robustBufferAccess=%u", physicalDeviceFeatures.robustBufferAccess);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] fullDrawIndexUint32=%u", physicalDeviceFeatures.fullDrawIndexUint32);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] imageCubeArray=%u", physicalDeviceFeatures.imageCubeArray);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] independentBlend=%u", physicalDeviceFeatures.independentBlend);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] geometryShader=%u", physicalDeviceFeatures.geometryShader);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] tessellationShader=%u", physicalDeviceFeatures.tessellationShader);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sampleRateShading=%u", physicalDeviceFeatures.sampleRateShading);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] dualSrcBlend=%u", physicalDeviceFeatures.dualSrcBlend);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] logicOp=%u", physicalDeviceFeatures.logicOp);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] multiDrawIndirect=%u", physicalDeviceFeatures.multiDrawIndirect);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] drawIndirectFirstInstance=%u",
                  physicalDeviceFeatures.drawIndirectFirstInstance);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] depthClamp=%u", physicalDeviceFeatures.depthClamp);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] depthBiasClamp=%u", physicalDeviceFeatures.depthBiasClamp);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] fillModeNonSolid=%u", physicalDeviceFeatures.fillModeNonSolid);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] depthBounds=%u", physicalDeviceFeatures.depthBounds);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] wideLines=%u", physicalDeviceFeatures.wideLines);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] largePoints=%u", physicalDeviceFeatures.largePoints);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] alphaToOne=%u", physicalDeviceFeatures.alphaToOne);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] multiViewport=%u", physicalDeviceFeatures.multiViewport);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] samplerAnisotropy=%u", physicalDeviceFeatures.samplerAnisotropy);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] textureCompressionETC2=%u",
                  physicalDeviceFeatures.textureCompressionETC2);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] textureCompressionASTC_LDR=%u",
                  physicalDeviceFeatures.textureCompressionASTC_LDR);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] textureCompressionBC=%u", physicalDeviceFeatures.textureCompressionBC);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] occlusionQueryPrecise=%u", physicalDeviceFeatures.occlusionQueryPrecise);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] pipelineStatisticsQuery=%u",
                  physicalDeviceFeatures.pipelineStatisticsQuery);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] vertexPipelineStoresAndAtomics=%u",
                  physicalDeviceFeatures.vertexPipelineStoresAndAtomics);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] fragmentStoresAndAtomics=%u",
                  physicalDeviceFeatures.fragmentStoresAndAtomics);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderTessellationAndGeometryPointSize=%u",
                  physicalDeviceFeatures.shaderTessellationAndGeometryPointSize);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderImageGatherExtended=%u",
                  physicalDeviceFeatures.shaderImageGatherExtended);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageImageExtendedFormats=%u",
                  physicalDeviceFeatures.shaderStorageImageExtendedFormats);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageImageMultisample=%u",
                  physicalDeviceFeatures.shaderStorageImageMultisample);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageImageReadWithoutFormat=%u",
                  physicalDeviceFeatures.shaderStorageImageReadWithoutFormat);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageImageWriteWithoutFormat=%u",
                  physicalDeviceFeatures.shaderStorageImageWriteWithoutFormat);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderUniformBufferArrayDynamicIndexing=%u",
                  physicalDeviceFeatures.shaderUniformBufferArrayDynamicIndexing);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderSampledImageArrayDynamicIndexing=%u",
                  physicalDeviceFeatures.shaderSampledImageArrayDynamicIndexing);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageBufferArrayDynamicIndexing=%u",
                  physicalDeviceFeatures.shaderStorageBufferArrayDynamicIndexing);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderStorageImageArrayDynamicIndexing=%u",
                  physicalDeviceFeatures.shaderStorageImageArrayDynamicIndexing);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderClipDistance=%u", physicalDeviceFeatures.shaderClipDistance);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderCullDistance=%u", physicalDeviceFeatures.shaderCullDistance);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderFloat64=%u", physicalDeviceFeatures.shaderFloat64);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderInt64=%u", physicalDeviceFeatures.shaderInt64);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderInt16=%u", physicalDeviceFeatures.shaderInt16);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderResourceResidency=%u",
                  physicalDeviceFeatures.shaderResourceResidency);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] shaderResourceMinLod=%u", physicalDeviceFeatures.shaderResourceMinLod);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseBinding=%u", physicalDeviceFeatures.sparseBinding);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidencyBuffer=%u", physicalDeviceFeatures.sparseResidencyBuffer);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidencyImage2D=%u",
                  physicalDeviceFeatures.sparseResidencyImage2D);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidencyImage3D=%u",
                  physicalDeviceFeatures.sparseResidencyImage3D);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidency2Samples=%u",
                  physicalDeviceFeatures.sparseResidency2Samples);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidency4Samples=%u",
                  physicalDeviceFeatures.sparseResidency4Samples);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidency8Samples=%u",
                  physicalDeviceFeatures.sparseResidency8Samples);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidency16Samples=%u",
                  physicalDeviceFeatures.sparseResidency16Samples);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] sparseResidencyAliased=%u",
                  physicalDeviceFeatures.sparseResidencyAliased);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] variableMultisampleRate=%u",
                  physicalDeviceFeatures.variableMultisampleRate);
    SNAP_RHI_LOGI("[Vulkan][Device][Features] inheritedQueries=%u", physicalDeviceFeatures.inheritedQueries);

    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_3) {
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] dynamicRendering=%u",
                      physicalDevice_1_3_Features.dynamicRendering);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] shaderIntegerDotProduct=%u",
                      physicalDevice_1_3_Features.shaderIntegerDotProduct);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] maintenance4=%u", physicalDevice_1_3_Features.maintenance4);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] pipelineCreationCacheControl=%u",
                      physicalDevice_1_3_Features.pipelineCreationCacheControl);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] privateData=%u", physicalDevice_1_3_Features.privateData);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] shaderDemoteToHelperInvocation=%u",
                      physicalDevice_1_3_Features.shaderDemoteToHelperInvocation);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] shaderTerminateInvocation=%u",
                      physicalDevice_1_3_Features.shaderTerminateInvocation);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] inlineUniformBlock=%u",
                      physicalDevice_1_3_Features.inlineUniformBlock);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] descriptorBindingInlineUniformBlockUpdateAfterBind=%u",
                      physicalDevice_1_3_Features.descriptorBindingInlineUniformBlockUpdateAfterBind);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] synchronization2=%u",
                      physicalDevice_1_3_Features.synchronization2);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] textureCompressionASTC_HDR=%u",
                      physicalDevice_1_3_Features.textureCompressionASTC_HDR);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] shaderZeroInitializeWorkgroupMemory=%u",
                      physicalDevice_1_3_Features.shaderZeroInitializeWorkgroupMemory);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] robustImageAccess=%u",
                      physicalDevice_1_3_Features.robustImageAccess);
        SNAP_RHI_LOGI("[Vulkan][Device][Features1_3] inlineUniformBlock=%u",
                      physicalDevice_1_3_Features.inlineUniformBlock);
    }

#if SNAP_RHI_OS_APPLE()
    if (physicalDeviceProperties.apiVersion >= VK_API_VERSION_1_2) {
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] constantAlphaColorBlendFactors=%u",
                      portabilitySubsetFeatures.constantAlphaColorBlendFactors);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] events=%u", portabilitySubsetFeatures.events);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] imageViewFormatReinterpretation=%u",
                      portabilitySubsetFeatures.imageViewFormatReinterpretation);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] imageViewFormatSwizzle=%u",
                      portabilitySubsetFeatures.imageViewFormatSwizzle);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] imageView2DOn3DImage=%u",
                      portabilitySubsetFeatures.imageView2DOn3DImage);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] multisampleArrayImage=%u",
                      portabilitySubsetFeatures.multisampleArrayImage);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] mutableComparisonSamplers=%u",
                      portabilitySubsetFeatures.mutableComparisonSamplers);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] pointPolygons=%u", portabilitySubsetFeatures.pointPolygons);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] samplerMipLodBias=%u",
                      portabilitySubsetFeatures.samplerMipLodBias);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] separateStencilMaskRef=%u",
                      portabilitySubsetFeatures.separateStencilMaskRef);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] shaderSampleRateInterpolationFunctions=%u",
                      portabilitySubsetFeatures.shaderSampleRateInterpolationFunctions);
        SNAP_RHI_LOGI("[Vulkan][Device][PortabilitySubset] vertexAttributeAccessBeyondStride=%u",
                      portabilitySubsetFeatures.vertexAttributeAccessBeyondStride);
    }
#endif
}
} // namespace snap::rhi::backend::vulkan
