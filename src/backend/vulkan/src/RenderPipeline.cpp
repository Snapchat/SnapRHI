#include "snap/rhi/backend/vulkan/RenderPipeline.h"

#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/PipelineCache.h"
#include "snap/rhi/backend/vulkan/PipelineLayout.h"
#include "snap/rhi/backend/vulkan/RenderPass.h"
#include "snap/rhi/backend/vulkan/ShaderModule.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include <algorithm>
#include <ranges>
#include <stdexcept>
#include <string>

namespace {
VkPipelineVertexInputStateCreateInfo buildVertexInputStateCreateInfo(
    const std::vector<VkVertexInputBindingDescription>& vertexBindingDescriptions,
    const std::vector<VkVertexInputAttributeDescription>& vertexAttributeDescriptions) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .vertexBindingDescriptionCount = static_cast<uint32_t>(vertexBindingDescriptions.size()),
            .pVertexBindingDescriptions = vertexBindingDescriptions.data(),
            .vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexAttributeDescriptions.size()),
            .pVertexAttributeDescriptions = vertexAttributeDescriptions.data()};
}

VkPipelineInputAssemblyStateCreateInfo buildInputAssemblyStateCreateInfo(
    const snap::rhi::InputAssemblyStateCreateInfo& info) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = snap::rhi::backend::vulkan::toVkPrimitiveTopology(info.primitiveTopology),
            .primitiveRestartEnable = static_cast<bool>(
                snap::rhi::backend::vulkan::isStripPrimitiveTopology(info.primitiveTopology) ? VK_TRUE : VK_FALSE)};
}

VkPipelineTessellationStateCreateInfo buildTessellationStateCreateInfo() {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .patchControlPoints = 0};
}

VkPipelineViewportStateCreateInfo buildViewportStateCreateInfo() {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .viewportCount = 1,
            .pViewports = nullptr,
            .scissorCount = 1,
            .pScissors = nullptr};
}

VkPipelineDynamicStateCreateInfo buildDynamicStateCreateInfo() {
    static constexpr std::array DynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,          // vkCmdSetViewport
        VK_DYNAMIC_STATE_SCISSOR,           // vkCmdSetScissor
        VK_DYNAMIC_STATE_BLEND_CONSTANTS,   // vkCmdSetBlendConstants
        VK_DYNAMIC_STATE_STENCIL_REFERENCE, // vkCmdSetStencilReference
        VK_DYNAMIC_STATE_DEPTH_BIAS,        // vkCmdSetDepthBias
    };

    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = static_cast<uint32_t>(DynamicStates.size()),
            .pDynamicStates = DynamicStates.data()};
}

VkPipelineRasterizationStateCreateInfo buildRasterizationStateCreateInfo(
    const snap::rhi::RasterizationStateCreateInfo& info) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthClampEnable = VK_FALSE,
            /*
             * non-constant-expression cannot be narrowed from type 'int' to 'VkBool32' (aka 'unsigned int')
             * in initializer list [-Wc++11-narrowing]
             **/
            .rasterizerDiscardEnable = static_cast<VkBool32>(info.rasterizationEnabled ? VK_FALSE : VK_TRUE),
            .polygonMode = snap::rhi::backend::vulkan::toVkPolygonMode(info.polygonMode),
            .cullMode = snap::rhi::backend::vulkan::toVkCullModeFlags(info.cullMode),
            .frontFace = snap::rhi::backend::vulkan::toVkFrontFace(info.windingMode),
            .depthBiasEnable = static_cast<VkBool32>(info.depthBiasEnable ? VK_TRUE : VK_FALSE),
            .depthBiasConstantFactor = 0.0f,
            .depthBiasClamp = 0.0f,
            .depthBiasSlopeFactor = 0.0f,
            .lineWidth = 1.0f};
}

VkPipelineMultisampleStateCreateInfo buildMultisampleStateCreateInfo(
    const snap::rhi::MultisampleStateCreateInfo& info) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = snap::rhi::backend::vulkan::toVkSampleCountFlagBits(info.samples),
            .sampleShadingEnable = VK_FALSE,
            .minSampleShading = 1.0f,
            .pSampleMask = nullptr,
            .alphaToCoverageEnable = static_cast<VkBool32>(info.alphaToCoverageEnable ? VK_TRUE : VK_FALSE),
            .alphaToOneEnable = static_cast<VkBool32>(info.alphaToOneEnable ? VK_TRUE : VK_FALSE)};
}

VkStencilOpState buildStencilOpState(const snap::rhi::StencilOpState& state) {
    return {.failOp = snap::rhi::backend::vulkan::toVkStencilOp(state.failOp),
            .passOp = snap::rhi::backend::vulkan::toVkStencilOp(state.passOp),
            .depthFailOp = snap::rhi::backend::vulkan::toVkStencilOp(state.depthFailOp),
            .compareOp = snap::rhi::backend::vulkan::toVkCompareOp(state.stencilFunc),
            .compareMask = static_cast<uint32_t>(state.readMask),
            .writeMask = static_cast<uint32_t>(state.writeMask),
            .reference = 0};
}

VkPipelineDepthStencilStateCreateInfo buildDepthStencilStateCreateInfo(
    const snap::rhi::DepthStencilStateCreateInfo& info, const VkPhysicalDeviceFeatures& features) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthTestEnable = static_cast<VkBool32>(info.depthTest ? VK_TRUE : VK_FALSE),
            .depthWriteEnable = static_cast<VkBool32>(info.depthWrite ? VK_TRUE : VK_FALSE),
            .depthCompareOp = snap::rhi::backend::vulkan::toVkCompareOp(info.depthFunc),
            .depthBoundsTestEnable = VK_FALSE,
            .stencilTestEnable = static_cast<VkBool32>(info.stencilEnable ? VK_TRUE : VK_FALSE),
            .front = buildStencilOpState(info.stencilFront),
            .back = buildStencilOpState(info.stencilBack),
            .minDepthBounds = 0.0f,
            .maxDepthBounds = 1.0f};
}

VkPipelineColorBlendStateCreateInfo buildColorBlendStateCreateInfo(
    const std::vector<VkPipelineColorBlendAttachmentState>& colorBlendAttachmentsState) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .logicOpEnable = VK_FALSE,
            .logicOp = VK_LOGIC_OP_COPY,
            .attachmentCount = static_cast<uint32_t>(colorBlendAttachmentsState.size()),
            .pAttachments = colorBlendAttachmentsState.data(),
            .blendConstants = {0.0f, 0.0f, 0.0f, 0.0f}};
}

VkPipelineRenderingCreateInfo buildRenderingCreateInfo(const snap::rhi::PipelineRenderingCreateInfo& info,
                                                       const std::vector<VkFormat>& colorAttachmentFormats) {
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
            .pNext = nullptr,
            .viewMask = info.viewMask,
            .colorAttachmentCount = static_cast<uint32_t>(colorAttachmentFormats.size()),
            .pColorAttachmentFormats = colorAttachmentFormats.data(),
            .depthAttachmentFormat = snap::rhi::backend::vulkan::toVkFormat(info.depthAttachmentFormat),
            .stencilAttachmentFormat = snap::rhi::backend::vulkan::toVkFormat(info.stencilAttachmentFormat)};
}

enum class DescriptorReflectionKind {
    UniformBuffer,
    StorageBuffer,
    SampledTexture,
    StorageTexture,
    Sampler,
};

void throwIfDescriptorBindingUsedByOtherKind(uint32_t setIndex,
                                             uint32_t binding,
                                             DescriptorReflectionKind kind,
                                             const snap::rhi::reflection::DescriptorSetInfo& acc) {
    const auto bindingPresent = [binding](const auto& vec) {
        return std::ranges::any_of(vec, [binding](const auto& r) { return r.binding == binding; });
    };
    auto conflict = [&](DescriptorReflectionKind other) {
        if (other == kind)
            return false;
        switch (other) {
            case DescriptorReflectionKind::UniformBuffer:
                return bindingPresent(acc.uniformBuffers);
            case DescriptorReflectionKind::StorageBuffer:
                return bindingPresent(acc.storageBuffers);
            case DescriptorReflectionKind::SampledTexture:
                return bindingPresent(acc.sampledTextures);
            case DescriptorReflectionKind::StorageTexture:
                return bindingPresent(acc.storageTextures);
            case DescriptorReflectionKind::Sampler:
                return bindingPresent(acc.samplers);
        }
        return false;
    };
    static constexpr DescriptorReflectionKind allKinds[] = {
        DescriptorReflectionKind::UniformBuffer,
        DescriptorReflectionKind::StorageBuffer,
        DescriptorReflectionKind::SampledTexture,
        DescriptorReflectionKind::StorageTexture,
        DescriptorReflectionKind::Sampler,
    };
    for (auto other : allKinds) {
        if (conflict(other)) {
            throw std::runtime_error("[Vulkan::RenderPipeline] Descriptor reflection: set " + std::to_string(setIndex) +
                                     " binding " + std::to_string(binding) +
                                     " is used with incompatible descriptor types across shader stages");
        }
    }
}

template<typename ResourceInfo>
void mergeReflectionResourceList(uint32_t setIndex,
                                 std::vector<ResourceInfo>& merged,
                                 const std::vector<ResourceInfo>& stageVec,
                                 DescriptorReflectionKind kind,
                                 const snap::rhi::reflection::DescriptorSetInfo& accSnapshot) {
    for (const ResourceInfo& inc : stageVec) {
        throwIfDescriptorBindingUsedByOtherKind(setIndex, inc.binding, kind, accSnapshot);

        if (!inc.name.empty()) {
            auto nameIt = std::ranges::find(merged, inc.name, &ResourceInfo::name);
            if (nameIt != merged.end()) {
                if (nameIt->binding != inc.binding) {
                    throw std::runtime_error("[Vulkan::RenderPipeline] Descriptor reflection: resource \"" + inc.name +
                                             "\" in set " + std::to_string(setIndex) + " uses binding " +
                                             std::to_string(nameIt->binding) + " in one stage and binding " +
                                             std::to_string(inc.binding) + " in another");
                }
                if (*nameIt != inc) {
                    throw std::runtime_error("[Vulkan::RenderPipeline] Descriptor reflection: resource \"" + inc.name +
                                             "\" in set " + std::to_string(setIndex) +
                                             " has inconsistent metadata across shader stages");
                }
                continue;
            }
        }
        auto bindingIt = std::ranges::find(merged, inc.binding, &ResourceInfo::binding);
        if (bindingIt != merged.end()) {
            if (*bindingIt != inc) {
                throw std::runtime_error("[Vulkan::RenderPipeline] Descriptor reflection: set " +
                                         std::to_string(setIndex) + " binding " + std::to_string(inc.binding) +
                                         " is occupied by a different resource in another shader stage");
            }
            continue;
        }
        merged.push_back(inc);
    }
}

void mergeDescriptorSetReflection(snap::rhi::reflection::DescriptorSetInfo& acc,
                                  const snap::rhi::reflection::DescriptorSetInfo& add) {
    if (acc.binding != add.binding) {
        throw std::logic_error("[Vulkan::RenderPipeline] mergeDescriptorSetReflection: set index mismatch");
    }
    const uint32_t setIndex = acc.binding;
    mergeReflectionResourceList(
        setIndex, acc.uniformBuffers, add.uniformBuffers, DescriptorReflectionKind::UniformBuffer, acc);
    mergeReflectionResourceList(
        setIndex, acc.storageBuffers, add.storageBuffers, DescriptorReflectionKind::StorageBuffer, acc);
    mergeReflectionResourceList(
        setIndex, acc.sampledTextures, add.sampledTextures, DescriptorReflectionKind::SampledTexture, acc);
    mergeReflectionResourceList(
        setIndex, acc.storageTextures, add.storageTextures, DescriptorReflectionKind::StorageTexture, acc);
    mergeReflectionResourceList(setIndex, acc.samplers, add.samplers, DescriptorReflectionKind::Sampler, acc);
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
RenderPipeline::RenderPipeline(snap::rhi::backend::vulkan::Device* device,
                               const snap::rhi::RenderPipelineCreateInfo& info)
    : snap::rhi::RenderPipeline(device, info),
      validationLayer(device->getValidationLayer()),
      vkDevice(device->getVkLogicalDevice()),
      resourceResidencySet(device, snap::rhi::backend::common::ResourceResidencySet::RetentionMode::RetainReferences) {
    if (info.stages.empty()) {
        SNAP_RHI_LOGE("[Vulkan::RenderPipeline] At least one ShaderModule must be specified for RenderPipeline");
        return;
    }
    if (info.pipelineLayout == nullptr) {
        SNAP_RHI_LOGE("[Vulkan::RenderPipeline] PipelineLayout must be specified for RenderPipeline");
        return;
    }
    for (const auto& stage : info.stages) {
        if (stage == nullptr) {
            SNAP_RHI_LOGE("[Vulkan::RenderPipeline] ShaderModule in stages must be not null");
            return;
        }
    }

    const auto& deviceFeatures = device->getPhysicalDeviceFeatures();
    const auto& deviceLimits = device->getPhysicalDeviceProperties().limits;

    if (info.vertexInputState.attributeDescription.size() > deviceLimits.maxVertexInputAttributes) {
        SNAP_RHI_LOGE("[Vulkan::RenderPipeline] vertexAttributes=%u exceeds device maxVertexInputAttributes=%u",
                      static_cast<uint32_t>(info.vertexInputState.attributeDescription.size()),
                      deviceLimits.maxVertexInputAttributes);
    }
    if (info.vertexInputState.bindingDescription.size() > deviceLimits.maxVertexInputBindings) {
        SNAP_RHI_LOGE("[Vulkan::RenderPipeline] vertexBindings=%u exceeds device maxVertexInputBindings=%u",
                      static_cast<uint32_t>(info.vertexInputState.bindingDescription.size()),
                      deviceLimits.maxVertexInputBindings);
    }

    auto* basePipeline =
        info.basePipeline ?
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPipeline>(info.basePipeline) :
            nullptr;
    auto* pPipelineCache =
        info.pipelineCache ?
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::PipelineCache>(info.pipelineCache) :
            nullptr;
    VkPipelineCache pipelineCache = pPipelineCache ? pPipelineCache->getPipelineCache() : VK_NULL_HANDLE;

    auto* pRenderPass =
        info.renderPass ?
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::RenderPass>(info.renderPass) :
            nullptr;
    VkRenderPass renderPass = pRenderPass ? pRenderPass->getRenderPass() : VK_NULL_HANDLE;

    auto* pPipelineLayout =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::PipelineLayout>(info.pipelineLayout);
    resourceResidencySet.track(pPipelineLayout);

    std::vector<VkPipelineShaderStageCreateInfo> shaderStages;
    shaderStages.reserve(info.stages.size());
    std::ranges::copy(info.stages | std::ranges::views::transform([](const auto& stage) {
                          auto* shaderModule =
                              snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::ShaderModule>(stage);
                          return shaderModule->getShaderStage();
                      }),
                      std::back_inserter(shaderStages));

    std::vector<VkVertexInputBindingDescription> vertexBindingDescriptions{};
    vertexBindingDescriptions.reserve(info.vertexInputState.bindingDescription.size());
    std::ranges::copy(
        std::span(info.vertexInputState.bindingDescription.data(), info.vertexInputState.bindingDescription.size()) |
            std::views::transform([](const auto& bindingDescription) {
                return VkVertexInputBindingDescription{
                    .binding = bindingDescription.binding,
                    .stride = bindingDescription.inputRate == snap::rhi::VertexInputRate::Constant ?
                                  0 :
                                  bindingDescription.stride,
                    .inputRate = snap::rhi::backend::vulkan::toVkVertexInputRate(bindingDescription.inputRate)};
            }),
        std::back_inserter(vertexBindingDescriptions));

    std::vector<VkVertexInputAttributeDescription> vertexAttributeDescriptions{};
    vertexAttributeDescriptions.reserve(info.vertexInputState.attributeDescription.size());
    std::ranges::copy(std::span(info.vertexInputState.attributeDescription.data(),
                                info.vertexInputState.attributeDescription.size()) |
                          std::views::transform([](const auto& attributeDescription) {
                              return VkVertexInputAttributeDescription{
                                  .location = attributeDescription.location,
                                  .binding = attributeDescription.binding,
                                  .format = snap::rhi::backend::vulkan::toVkFormat(attributeDescription.format),
                                  .offset = attributeDescription.offset};
                          }),
                      std::back_inserter(vertexAttributeDescriptions));

    std::vector<VkPipelineColorBlendAttachmentState> colorBlendAttachmentsState{};
    colorBlendAttachmentsState.reserve(info.colorBlendState.colorAttachmentsBlendState.size());
    std::ranges::copy(
        std::span(info.colorBlendState.colorAttachmentsBlendState.data(),
                  info.colorBlendState.colorAttachmentsBlendState.size()) |
            std::views::transform([](const auto& blendState) {
                return VkPipelineColorBlendAttachmentState{
                    .blendEnable = static_cast<VkBool32>(blendState.blendEnable ? VK_TRUE : VK_FALSE),
                    .srcColorBlendFactor = snap::rhi::backend::vulkan::toVkBlendFactor(blendState.srcColorBlendFactor),
                    .dstColorBlendFactor = snap::rhi::backend::vulkan::toVkBlendFactor(blendState.dstColorBlendFactor),
                    .colorBlendOp = snap::rhi::backend::vulkan::toVkBlendOp(blendState.colorBlendOp),
                    .srcAlphaBlendFactor = snap::rhi::backend::vulkan::toVkBlendFactor(blendState.srcAlphaBlendFactor),
                    .dstAlphaBlendFactor = snap::rhi::backend::vulkan::toVkBlendFactor(blendState.dstAlphaBlendFactor),
                    .alphaBlendOp = snap::rhi::backend::vulkan::toVkBlendOp(blendState.alphaBlendOp),
                    .colorWriteMask = static_cast<VkColorComponentFlags>(blendState.colorWriteMask)};
            }),
        std::back_inserter(colorBlendAttachmentsState));

    std::vector<VkFormat> colorAttachmentFormats;
    colorAttachmentFormats.reserve(info.pipelineRenderingCreateInfo.colorAttachmentFormats.size());
    std::ranges::copy(
        info.pipelineRenderingCreateInfo.colorAttachmentFormats |
            std::views::transform([](const auto& format) { return snap::rhi::backend::vulkan::toVkFormat(format); }),
        std::back_inserter(colorAttachmentFormats));

    auto vertexInputState = buildVertexInputStateCreateInfo(vertexBindingDescriptions, vertexAttributeDescriptions);
    auto inputAssemblyState = buildInputAssemblyStateCreateInfo(info.inputAssemblyState);
    auto tessellationState = buildTessellationStateCreateInfo();
    auto viewportState = buildViewportStateCreateInfo();
    auto rasterizationState = buildRasterizationStateCreateInfo(info.rasterizationState);
    auto multisampleState = buildMultisampleStateCreateInfo(info.multisampleState);
    auto depthStencilState = buildDepthStencilStateCreateInfo(info.depthStencilState, deviceFeatures);
    auto colorBlendState = buildColorBlendStateCreateInfo(colorBlendAttachmentsState);
    auto dynamicState = buildDynamicStateCreateInfo();
    auto renderingCreateInfo = buildRenderingCreateInfo(info.pipelineRenderingCreateInfo, colorAttachmentFormats);

    VkGraphicsPipelineCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    createInfo.pNext = nullptr;

    createInfo.stageCount = shaderStages.size();
    createInfo.pStages = shaderStages.data();

    createInfo.pVertexInputState = &vertexInputState;
    createInfo.pInputAssemblyState = &inputAssemblyState;
    createInfo.pTessellationState = &tessellationState;
    createInfo.pViewportState = &viewportState;
    createInfo.pRasterizationState = &rasterizationState;
    createInfo.pMultisampleState = &multisampleState;
    createInfo.pDepthStencilState = &depthStencilState;
    createInfo.pColorBlendState = &colorBlendState;
    createInfo.pDynamicState = &dynamicState;

    createInfo.layout = pPipelineLayout->getPipelineLayout();

    if (renderPass != VK_NULL_HANDLE) {
        createInfo.renderPass = renderPass;
        createInfo.subpass = info.subpass;
    } else {
        createInfo.renderPass = VK_NULL_HANDLE;
        createInfo.subpass = 0;
        createInfo.pNext = &renderingCreateInfo;
    }

    /**
     * https://registry.khronos.org/vulkan/specs/latest/man/html/VkPipelineCreateFlagBits.html
     */
    createInfo.flags = 0;
    if (basePipeline) {
        createInfo.flags |= VK_PIPELINE_CREATE_DERIVATIVE_BIT;
        createInfo.basePipelineHandle = basePipeline->getVkPipeline();
    } else {
        createInfo.flags |= VK_PIPELINE_CREATE_ALLOW_DERIVATIVES_BIT;
        createInfo.basePipelineHandle = VK_NULL_HANDLE;
    }
    createInfo.basePipelineIndex = -1;

    const bool isNativeReflectionAcquired = (info.pipelineCreateFlags & PipelineCreateFlags::AcquireNativeReflection) ==
                                            PipelineCreateFlags::AcquireNativeReflection;
    if (isNativeReflectionAcquired) {
        bool reflectionValid = true;
        for (const auto& stage : info.stages) {
            auto* shaderModule =
                snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::ShaderModule>(stage);
            const auto* stageReflection = shaderModule->getEntryPointReflection();
            if (stageReflection == nullptr) {
                SNAP_RHI_LOGE("[Vulkan::RenderPipeline] ShaderModule reflection must be not null");
                reflectionValid = false;
                continue;
            }
            if (reflection != std::nullopt) {
                if (stageReflection->entryPointInfo.stage == snap::rhi::ShaderStage::Vertex) {
                    reflection->vertexAttributes = stageReflection->vertexAttributes;
                }

                for (const auto& dsReflection : stageReflection->descriptorSetInfo) {
                    auto itr = std::ranges::find(reflection->descriptorSetInfos,
                                                 dsReflection.binding,
                                                 &snap::rhi::reflection::DescriptorSetInfo::binding);

                    if (itr == reflection->descriptorSetInfos.end()) {
                        reflection->descriptorSetInfos.push_back(dsReflection);
                    } else {
                        mergeDescriptorSetReflection(*itr, dsReflection);
                    }
                }
            } else {
                reflection = snap::rhi::reflection::RenderPipelineInfo{
                    .descriptorSetInfos = stageReflection->descriptorSetInfo,
                    .vertexAttributes = stageReflection->vertexAttributes,
                };
            }
        }
        if (!reflectionValid) {
            return;
        }
    }

    VkResult result = vkCreateGraphicsPipelines(vkDevice, pipelineCache, 1, &createInfo, nullptr, &pipeline);
    if (result != VK_SUCCESS) {
        SNAP_RHI_LOGE("[Vulkan::RenderPipeline] vkCreateGraphicsPipelines failed (VkResult=%d, %s)",
                      static_cast<int>(result),
                      vkResultToString(result));
        SNAP_RHI_LOGE("  flags=0x%x, stageCount=%u", createInfo.flags, createInfo.stageCount);
        for (uint32_t i = 0; i < createInfo.stageCount; ++i) {
            SNAP_RHI_LOGE("  stage[%u]: stageFlagBits=0x%x, module=%p, entryPoint=\"%s\"",
                          i,
                          static_cast<unsigned>(createInfo.pStages[i].stage),
                          reinterpret_cast<const void*>(createInfo.pStages[i].module),
                          createInfo.pStages[i].pName ? createInfo.pStages[i].pName : "(null)");
        }
        SNAP_RHI_LOGE("  vertexBindings=%u (max=%u), vertexAttributes=%u (max=%u)",
                      createInfo.pVertexInputState->vertexBindingDescriptionCount,
                      deviceLimits.maxVertexInputBindings,
                      createInfo.pVertexInputState->vertexAttributeDescriptionCount,
                      deviceLimits.maxVertexInputAttributes);
        SNAP_RHI_LOGE("  maxVertexOutputComponents=%u, maxFragmentInputComponents=%u",
                      deviceLimits.maxVertexOutputComponents,
                      deviceLimits.maxFragmentInputComponents);
        for (const auto& stage : info.stages) {
            auto* sm = snap::rhi::backend::common::smart_cast<snap::rhi::backend::vulkan::ShaderModule>(stage);
            if (const auto* ref = sm->getEntryPointReflection()) {
                SNAP_RHI_LOGE("  shader \"%s\": inputComponents=%u, outputComponents=%u",
                              ref->entryPointInfo.name.c_str(),
                              ref->inputComponentCount,
                              ref->outputComponentCount);
            }
        }
        SNAP_RHI_LOGE("  topology=%d, rasterizerDiscard=%d, polygonMode=%d, cullMode=0x%x",
                      static_cast<int>(createInfo.pInputAssemblyState->topology),
                      createInfo.pRasterizationState->rasterizerDiscardEnable,
                      static_cast<int>(createInfo.pRasterizationState->polygonMode),
                      createInfo.pRasterizationState->cullMode);
        SNAP_RHI_LOGE("  samples=%d, depthTest=%d, depthWrite=%d, stencilTest=%d",
                      static_cast<int>(createInfo.pMultisampleState->rasterizationSamples),
                      createInfo.pDepthStencilState->depthTestEnable,
                      createInfo.pDepthStencilState->depthWriteEnable,
                      createInfo.pDepthStencilState->stencilTestEnable);
        SNAP_RHI_LOGE("  colorBlendAttachments=%u", createInfo.pColorBlendState->attachmentCount);
        for (uint32_t i = 0; i < createInfo.pColorBlendState->attachmentCount; ++i) {
            SNAP_RHI_LOGE("    attachment[%u]: blendEnable=%d, writeMask=0x%x",
                          i,
                          createInfo.pColorBlendState->pAttachments[i].blendEnable,
                          createInfo.pColorBlendState->pAttachments[i].colorWriteMask);
        }
        if (renderPass != VK_NULL_HANDLE) {
            SNAP_RHI_LOGE("  renderPass=%p, subpass=%u", reinterpret_cast<const void*>(renderPass), createInfo.subpass);
        } else {
            SNAP_RHI_LOGE("  dynamicRendering: colorFormats=%u, depthFormat=%d, stencilFormat=%d",
                          renderingCreateInfo.colorAttachmentCount,
                          static_cast<int>(renderingCreateInfo.depthAttachmentFormat),
                          static_cast<int>(renderingCreateInfo.stencilAttachmentFormat));
            for (uint32_t i = 0; i < renderingCreateInfo.colorAttachmentCount; ++i) {
                SNAP_RHI_LOGE(
                    "    colorFormat[%u]=%d", i, static_cast<int>(renderingCreateInfo.pColorAttachmentFormats[i]));
            }
        }
        SNAP_RHI_LOGE("  layout=%p, basePipeline=%p, pipelineCache=%p",
                      reinterpret_cast<const void*>(createInfo.layout),
                      reinterpret_cast<const void*>(createInfo.basePipelineHandle),
                      reinterpret_cast<const void*>(pipelineCache));
        pipeline = VK_NULL_HANDLE;
    }
}

RenderPipeline::~RenderPipeline() {
    if (pipeline == VK_NULL_HANDLE) {
        return;
    }

    vkDestroyPipeline(vkDevice, pipeline, nullptr);
    pipeline = VK_NULL_HANDLE;
}

void RenderPipeline::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_PIPELINE, reinterpret_cast<uint64_t>(pipeline), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
