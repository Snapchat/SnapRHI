#include "snap/rhi/backend/vulkan/Device.h"

#include "snap/rhi/backend/common/PlatformSyncHandle.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/CommandBuffer.h"
#include "snap/rhi/backend/vulkan/CommandPool.h"
#include "snap/rhi/backend/vulkan/CommandQueue.h"
#include "snap/rhi/backend/vulkan/ComputePipeline.h"
#include "snap/rhi/backend/vulkan/DebugMessenger.h"
#include "snap/rhi/backend/vulkan/DescriptorPool.h"
#include "snap/rhi/backend/vulkan/DescriptorSet.h"
#include "snap/rhi/backend/vulkan/DescriptorSetLayout.h"
#include "snap/rhi/backend/vulkan/Fence.h"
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

#if SNAP_RHI_OS_ANDROID()
#include "snap/rhi/backend/common/platform/android/SyncHandle.h"
#include "snap/rhi/backend/vulkan/platform/android/Semaphore.h"
#endif

namespace snap::rhi::backend::vulkan {

std::shared_ptr<snap::rhi::QueryPool> Device::createQueryPool(const snap::rhi::QueryPoolCreateInfo& info) {
    return createResource<snap::rhi::QueryPool, snap::rhi::backend::vulkan::QueryPool>(this, info);
}

std::shared_ptr<snap::rhi::CommandBuffer> Device::createCommandBuffer(const snap::rhi::CommandBufferCreateInfo& info) {
    return createCommandBufferImpl<snap::rhi::backend::vulkan::CommandPool>(info);
}

std::shared_ptr<snap::rhi::CommandPool> Device::createCommandPool(const snap::rhi::CommandPoolCreateInfo& info) {
    if (!validateCommandPoolCreation(info)) {
        return nullptr;
    }
    return createResource<snap::rhi::CommandPool, snap::rhi::backend::vulkan::CommandPool>(this, info);
}

std::shared_ptr<snap::rhi::Sampler> Device::createSampler(const snap::rhi::SamplerCreateInfo& info) {
    return createResource<snap::rhi::Sampler, snap::rhi::backend::vulkan::Sampler>(this, info);
}

std::shared_ptr<snap::rhi::Semaphore> Device::createSemaphore(
    const snap::rhi::SemaphoreCreateInfo& info,
    const std::shared_ptr<snap::rhi::PlatformSyncHandle>& platformSyncHandle) {
    if (platformSyncHandle) {
#if SNAP_RHI_OS_ANDROID()
        auto* androidHandle =
            dynamic_cast<snap::rhi::backend::common::platform::android::SyncHandle*>(platformSyncHandle.get());
        if (androidHandle && isExternalSemaphoreSupported()) {
            int32_t fenceFd = androidHandle->releaseFenceFd();
            if (fenceFd >= 0) {
                return createResource<snap::rhi::Semaphore, snap::rhi::backend::vulkan::platform::android::Semaphore>(
                    this, info, fenceFd);
            }
        }
#endif
        auto* commonHandle = snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::PlatformSyncHandle>(
            platformSyncHandle.get());
        if (const auto& fence = commonHandle->getFence(); fence) {
            fence->waitForComplete();
        }
    }
    return createResource<snap::rhi::Semaphore, snap::rhi::backend::vulkan::Semaphore>(this, info);
}

std::shared_ptr<snap::rhi::Fence> Device::createFence(const snap::rhi::FenceCreateInfo& info) {
    return createResource<snap::rhi::Fence, snap::rhi::backend::vulkan::Fence>(this, info);
}

std::shared_ptr<snap::rhi::Buffer> Device::createBuffer(const snap::rhi::BufferCreateInfo& info) {
    return createResource<snap::rhi::Buffer, snap::rhi::backend::vulkan::Buffer>(this, info);
}

std::shared_ptr<snap::rhi::Texture> Device::createTexture(const snap::rhi::TextureCreateInfo& info) {
    return createResource<snap::rhi::Texture, snap::rhi::backend::vulkan::Texture>(this, info);
}

std::shared_ptr<snap::rhi::Texture> Device::createTexture(const snap::rhi::TextureCreateInfo& info,
                                                          void* imageCreateInfoNext) {
    return createResource<snap::rhi::Texture, snap::rhi::backend::vulkan::Texture>(this, info, imageCreateInfoNext);
}

std::shared_ptr<snap::rhi::Texture> Device::createTexture(const std::shared_ptr<TextureInterop>& textureInterop) {
    return createResource<snap::rhi::Texture, snap::rhi::backend::vulkan::Texture>(this, textureInterop);
}

std::shared_ptr<snap::rhi::Texture> Device::createTexture(const snap::rhi::TextureCreateInfo& info,
                                                          VkImage image,
                                                          bool isOwner) {
    return createResource<snap::rhi::Texture, snap::rhi::backend::vulkan::Texture>(this, info, image, isOwner);
}

std::shared_ptr<snap::rhi::Texture> Device::createTextureView(const snap::rhi::TextureViewCreateInfo& info) {
    return createResource<snap::rhi::Texture, snap::rhi::backend::vulkan::Texture>(this, info);
}

std::shared_ptr<snap::rhi::RenderPass> Device::createRenderPass(const RenderPassCreateInfo& info) {
    return createResource<snap::rhi::RenderPass, snap::rhi::backend::vulkan::RenderPass>(this, info);
}

std::shared_ptr<snap::rhi::Framebuffer> Device::createFramebuffer(const snap::rhi::FramebufferCreateInfo& info) {
    return createResource<snap::rhi::Framebuffer, snap::rhi::backend::vulkan::Framebuffer>(this, info);
}

std::shared_ptr<snap::rhi::ShaderLibrary> Device::createShaderLibrary(const snap::rhi::ShaderLibraryCreateInfo& info) {
    return createResource<snap::rhi::ShaderLibrary, snap::rhi::backend::vulkan::ShaderLibrary>(this, info);
}

std::shared_ptr<snap::rhi::ShaderModule> Device::createShaderModule(const snap::rhi::ShaderModuleCreateInfo& info) {
    return createResource<snap::rhi::ShaderModule, snap::rhi::backend::vulkan::ShaderModule>(this, info);
}

std::shared_ptr<snap::rhi::DescriptorSetLayout> Device::createDescriptorSetLayout(
    const snap::rhi::DescriptorSetLayoutCreateInfo& info) {
    return createResource<snap::rhi::DescriptorSetLayout, snap::rhi::backend::vulkan::DescriptorSetLayout>(this, info);
}

std::shared_ptr<snap::rhi::DescriptorPool> Device::createDescriptorPool(
    const snap::rhi::DescriptorPoolCreateInfo& info) {
    return createResource<snap::rhi::DescriptorPool, snap::rhi::backend::vulkan::DescriptorPool>(this, info);
}

std::shared_ptr<snap::rhi::DescriptorSet> Device::createDescriptorSet(const snap::rhi::DescriptorSetCreateInfo& info) {
    auto descriptorSet =
        createResource<snap::rhi::DescriptorSet, snap::rhi::backend::vulkan::DescriptorSet>(this, info);
    auto* descriptorSetImpl =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::DescriptorSet>(descriptorSet.get());
    if (descriptorSetImpl->getVkDescriptorSet() == VK_NULL_HANDLE) {
        return nullptr;
    }
    return descriptorSet;
}

std::shared_ptr<snap::rhi::PipelineLayout> Device::createPipelineLayout(
    const snap::rhi::PipelineLayoutCreateInfo& info) {
    return createResource<snap::rhi::PipelineLayout, snap::rhi::backend::vulkan::PipelineLayout>(this, info);
}

std::shared_ptr<snap::rhi::PipelineCache> Device::createPipelineCache(const snap::rhi::PipelineCacheCreateInfo& info) {
    return createResource<snap::rhi::PipelineCache, snap::rhi::backend::vulkan::PipelineCache>(this, info);
}

std::shared_ptr<snap::rhi::RenderPipeline> Device::createRenderPipeline(
    const snap::rhi::RenderPipelineCreateInfo& info) {
    auto resource = createResource<snap::rhi::RenderPipeline, snap::rhi::backend::vulkan::RenderPipeline>(this, info);
    auto* vkPipeline =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPipeline>(resource.get());
    if (vkPipeline->getVkPipeline() == VK_NULL_HANDLE) {
        return nullptr;
    }
    return resource;
}

std::shared_ptr<snap::rhi::ComputePipeline> Device::createComputePipeline(
    const snap::rhi::ComputePipelineCreateInfo& info) {
    auto resource = createResource<snap::rhi::ComputePipeline, snap::rhi::backend::vulkan::ComputePipeline>(this, info);
    auto* vkPipeline =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::ComputePipeline>(resource.get());
    if (vkPipeline->getVkPipeline() == VK_NULL_HANDLE) {
        return nullptr;
    }
    return resource;
}

std::shared_ptr<snap::rhi::DebugMessenger> Device::createDebugMessenger(snap::rhi::DebugMessengerCreateInfo&& info) {
    return createResource<snap::rhi::DebugMessenger, snap::rhi::backend::vulkan::DebugMessenger>(this, std::move(info));
}

} // namespace snap::rhi::backend::vulkan
