#include "snap/rhi/backend/vulkan/RenderPass.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/common/inplace_vector.h"
#include "snap/rhi/common/small_vector.h"
#include <algorithm>
#include <type_traits>

namespace {
// Hard upper bound: every public-API attachment can appear in at most four reference slots
// (color, resolve, depth/stencil, depth/stencil-resolve). `inplace_vector` here gives us
// pointer stability — element addresses end up inside subpass.pColorAttachments / pNext.
constexpr size_t kMaxAttachmentRefs = snap::rhi::MaxAttachments * 4;
// Hard upper bound for the depth/stencil-resolve scratch — one slot per subpass; pointer
// stability is required because subpass.pNext aliases into it.
constexpr size_t kMaxDepthStencilResolves = 8;

constexpr size_t kSubpassesInlineCap = 8;
constexpr size_t kDependenciesInlineCap = 8;

template<class T>
constexpr bool isV2 = std::is_same_v<T, VkAttachmentDescription2> || std::is_same_v<T, VkAttachmentReference2> ||
                      std::is_same_v<T, VkSubpassDescription2> || std::is_same_v<T, VkSubpassDependency2>;

template<class VkAttachDesc>
VkAttachDesc buildAttachmentDescription(const snap::rhi::AttachmentDescription& src) {
    VkAttachDesc out{};
    if constexpr (isV2<VkAttachDesc>) {
        out.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        out.pNext = nullptr;
    }
    out.flags = 0;
    out.format = snap::rhi::backend::vulkan::toVkFormat(src.format);
    out.samples = snap::rhi::backend::vulkan::toVkSampleCountFlagBits(src.samples);
    out.loadOp = snap::rhi::backend::vulkan::toVkAttachmentLoadOp(src.loadOp);
    out.storeOp = snap::rhi::backend::vulkan::toVkAttachmentStoreOp(src.storeOp);
    out.stencilLoadOp = snap::rhi::backend::vulkan::toVkAttachmentLoadOp(src.stencilLoadOp);
    out.stencilStoreOp = snap::rhi::backend::vulkan::toVkAttachmentStoreOp(src.stencilStoreOp);
    out.initialLayout = snap::rhi::backend::vulkan::toVkImageLayout(src.initialLayout);
    out.finalLayout = snap::rhi::backend::vulkan::toVkImageLayout(src.finalLayout);
    return out;
}

template<class VkAttachRef>
VkAttachRef buildAttachmentReference(const snap::rhi::AttachmentReference& src) {
    VkAttachRef out{};
    if constexpr (isV2<VkAttachRef>) {
        out.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
        out.pNext = nullptr;
        out.aspectMask = 0; // ignored for non-input-attachment references
    }
    out.attachment = src.attachment;
    out.layout = snap::rhi::backend::vulkan::toVkImageLayout(src.layout);
    return out;
}

template<class VkDep>
VkDep buildSubpassDependency(const snap::rhi::SubpassDependency& src) {
    VkDep out{};
    if constexpr (isV2<VkDep>) {
        out.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
        out.pNext = nullptr;
        out.viewOffset = 0;
    }
    out.srcSubpass = src.srcSubpass;
    out.dstSubpass = src.dstSubpass;
    out.srcStageMask = snap::rhi::backend::vulkan::toVkPipelineStageFlags(src.srcStageMask);
    out.dstStageMask = snap::rhi::backend::vulkan::toVkPipelineStageFlags(src.dstStageMask);
    out.srcAccessMask = snap::rhi::backend::vulkan::toVkAccessFlags(src.srcAccessMask);
    out.dstAccessMask = snap::rhi::backend::vulkan::toVkAccessFlags(src.dstAccessMask);
    out.dependencyFlags = snap::rhi::backend::vulkan::toVkDependencyFlags(src.dependencyFlags);
    return out;
}

VkResolveModeFlagBits chooseResolveMode(VkResolveModeFlags supportedModes) {
    if (supportedModes & VK_RESOLVE_MODE_AVERAGE_BIT) {
        return VK_RESOLVE_MODE_AVERAGE_BIT;
    }
    if (supportedModes & VK_RESOLVE_MODE_SAMPLE_ZERO_BIT) {
        return VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    }
    if (supportedModes & VK_RESOLVE_MODE_MIN_BIT) {
        return VK_RESOLVE_MODE_MIN_BIT;
    }
    if (supportedModes & VK_RESOLVE_MODE_MAX_BIT) {
        return VK_RESOLVE_MODE_MAX_BIT;
    }
    return VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
}

template<class VkSubpass, class VkAttachRef>
VkSubpass buildSubpassDescription(const snap::rhi::SubpassDescription& src,
                                  snap::rhi::common::inplace_vector<VkAttachRef, kMaxAttachmentRefs>& refs,
                                  VkSubpassDescriptionDepthStencilResolve* depthStencilResolveOut,
                                  VkResolveModeFlags supportedDepthResolveModes,
                                  VkResolveModeFlags supportedStencilResolveModes) {
    const auto colorStart = refs.size();
    for (const auto& colorAttachment : src.colorAttachments) {
        refs.push_back(buildAttachmentReference<VkAttachRef>(colorAttachment));
    }
    const auto resolveStart = refs.size();
    for (const auto& resolveAttachment : src.resolveAttachments) {
        refs.push_back(buildAttachmentReference<VkAttachRef>(resolveAttachment));
    }
    const auto depthStart = refs.size();
    const bool hasDepth = src.depthStencilAttachment.attachment != snap::rhi::AttachmentUnused;
    if (hasDepth) {
        refs.push_back(buildAttachmentReference<VkAttachRef>(src.depthStencilAttachment));
    }

    const void* pNext = nullptr;
    if constexpr (isV2<VkAttachRef>) {
        if (src.resolveDepthStencilAttachment.attachment != snap::rhi::AttachmentUnused && depthStencilResolveOut) {
            const auto resolveDepthStart = refs.size();
            refs.push_back(buildAttachmentReference<VkAttachRef>(src.resolveDepthStencilAttachment));
            *depthStencilResolveOut = VkSubpassDescriptionDepthStencilResolve{
                .sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE,
                .pNext = nullptr,
                .depthResolveMode = chooseResolveMode(supportedDepthResolveModes),
                .stencilResolveMode = chooseResolveMode(supportedStencilResolveModes),
                .pDepthStencilResolveAttachment = refs.data() + resolveDepthStart,
            };
            pNext = depthStencilResolveOut;
        }
    } else {
        (void)depthStencilResolveOut;
        (void)supportedDepthResolveModes;
        (void)supportedStencilResolveModes;
    }

    VkSubpass out{};
    if constexpr (isV2<VkSubpass>) {
        out.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2;
        out.pNext = pNext;
        out.viewMask = src.viewMask;
    } else {
        (void)pNext; // v1 has no pNext / depth-stencil-resolve mechanism.
    }
    out.flags = 0;
    out.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    out.inputAttachmentCount = 0;
    out.pInputAttachments = nullptr;
    out.colorAttachmentCount = static_cast<uint32_t>(src.colorAttachments.size());
    out.pColorAttachments = src.colorAttachments.empty() ? nullptr : refs.data() + colorStart;
    out.pResolveAttachments = src.resolveAttachments.empty() ? nullptr : refs.data() + resolveStart;
    out.pDepthStencilAttachment = hasDepth ? refs.data() + depthStart : nullptr;
    out.preserveAttachmentCount = 0;
    out.pPreserveAttachments = nullptr;
    return out;
}

template<class VkAttachDesc, class VkAttachRef, class VkSubpass, class VkDep, class VkCreateInfo>
VkRenderPass createRenderPassT(const snap::rhi::backend::common::ValidationLayer& validationLayer,
                               VkDevice vkDevice,
                               const snap::rhi::RenderPassCreateInfo& info,
                               uint32_t deviceApiVersion,
                               VkResolveModeFlags supportedDepthResolveModes,
                               VkResolveModeFlags supportedStencilResolveModes) {
    snap::rhi::common::inplace_vector<VkAttachDesc, snap::rhi::MaxAttachments> vkAttachments;
    for (const auto& attachment : info.attachments) {
        vkAttachments.push_back(buildAttachmentDescription<VkAttachDesc>(attachment));
    }

    snap::rhi::common::inplace_vector<VkAttachRef, kMaxAttachmentRefs> attachmentReferences;
    snap::rhi::common::inplace_vector<VkSubpassDescriptionDepthStencilResolve, kMaxDepthStencilResolves>
        depthStencilResolves;
    snap::rhi::common::small_vector<VkSubpass, kSubpassesInlineCap> vkSubpasses;

    // Pre-size the resolves array so its element addresses stay stable while we hand them to
    // subpass descriptions via pNext.
    if constexpr (isV2<VkAttachRef>) {
        for (size_t i = 0; i < info.subpasses.size(); ++i) {
            depthStencilResolves.push_back({});
        }
    }

    for (size_t i = 0; i < info.subpasses.size(); ++i) {
        VkSubpassDescriptionDepthStencilResolve* slot = nullptr;
        if constexpr (isV2<VkAttachRef>) {
            slot = depthStencilResolves.data() + i;
        }
        vkSubpasses.push_back(buildSubpassDescription<VkSubpass, VkAttachRef>(
            info.subpasses[i], attachmentReferences, slot, supportedDepthResolveModes, supportedStencilResolveModes));
    }

    snap::rhi::common::small_vector<VkDep, kDependenciesInlineCap> vkDependencies;
    for (const auto& dependency : info.dependencies) {
        vkDependencies.push_back(buildSubpassDependency<VkDep>(dependency));
    }

    VkCreateInfo createInfo{};
    if constexpr (std::is_same_v<VkCreateInfo, VkRenderPassCreateInfo2>) {
        createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2;
        createInfo.correlatedViewMaskCount = 0;
        createInfo.pCorrelatedViewMasks = nullptr;
    } else {
        createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    }
    createInfo.pNext = nullptr;
    createInfo.flags = 0;
    createInfo.attachmentCount = static_cast<uint32_t>(vkAttachments.size());
    createInfo.pAttachments = vkAttachments.empty() ? nullptr : vkAttachments.data();
    createInfo.subpassCount = static_cast<uint32_t>(vkSubpasses.size());
    createInfo.pSubpasses = vkSubpasses.empty() ? nullptr : vkSubpasses.data();
    createInfo.dependencyCount = static_cast<uint32_t>(vkDependencies.size());
    createInfo.pDependencies = vkDependencies.empty() ? nullptr : vkDependencies.data();

    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkResult result = VK_ERROR_INITIALIZATION_FAILED;
    if constexpr (std::is_same_v<VkCreateInfo, VkRenderPassCreateInfo2>) {
        result = deviceApiVersion >= VK_API_VERSION_1_2 ?
                     vkCreateRenderPass2(vkDevice, &createInfo, nullptr, &renderPass) :
                     vkCreateRenderPass2KHR(vkDevice, &createInfo, nullptr, &renderPass);
    } else {
        (void)deviceApiVersion;
        result = vkCreateRenderPass(vkDevice, &createInfo, nullptr, &renderPass);
    }
    SNAP_RHI_VALIDATE(validationLayer,
                      result == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::RenderPass] cannot create renderpass (VkResult=%d, %s)",
                      static_cast<int>(result),
                      snap::rhi::backend::vulkan::vkResultToString(result));
    return renderPass;
}

VkRenderPass createRenderPass_1_0(const snap::rhi::backend::common::ValidationLayer& validationLayer,
                                  VkDevice vkDevice,
                                  const snap::rhi::RenderPassCreateInfo& info) {
    return createRenderPassT<VkAttachmentDescription,
                             VkAttachmentReference,
                             VkSubpassDescription,
                             VkSubpassDependency,
                             VkRenderPassCreateInfo>(
        validationLayer, vkDevice, info, /*deviceApiVersion=*/0, /*depth=*/0, /*stencil=*/0);
}

VkRenderPass createRenderPass_1_2(const snap::rhi::backend::common::ValidationLayer& validationLayer,
                                  VkDevice vkDevice,
                                  const snap::rhi::RenderPassCreateInfo& info,
                                  uint32_t deviceApiVersion,
                                  VkResolveModeFlags supportedDepthResolveModes,
                                  VkResolveModeFlags supportedStencilResolveModes) {
    return createRenderPassT<VkAttachmentDescription2,
                             VkAttachmentReference2,
                             VkSubpassDescription2,
                             VkSubpassDependency2,
                             VkRenderPassCreateInfo2>(
        validationLayer, vkDevice, info, deviceApiVersion, supportedDepthResolveModes, supportedStencilResolveModes);
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
RenderPass::RenderPass(snap::rhi::backend::vulkan::Device* device, const snap::rhi::RenderPassCreateInfo& info)
    : snap::rhi::RenderPass(device, info), vkDevice(device->getVkLogicalDevice()) {
    const auto& validationLayer = device->getValidationLayer();

    const auto subpasses = std::span<const snap::rhi::SubpassDescription>(info.subpasses.data(), info.subpasses.size());

    const bool needsDepthStencilResolve = std::ranges::any_of(subpasses, [](const auto& subpass) {
        return subpass.resolveDepthStencilAttachment.attachment != snap::rhi::AttachmentUnused;
    });

    const bool needsMultiview =
        std::ranges::any_of(subpasses, [](const auto& subpass) { return subpass.viewMask != 0; });

    if (device->isCreateRenderPass2Available()) {
        SNAP_RHI_VALIDATE(validationLayer,
                          !needsDepthStencilResolve || device->isDepthStencilResolveSupported(),
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::RenderPass] ResolveDepthStencilAttachment requires "
                          "VK_KHR_depth_stencil_resolve");
        renderPass = createRenderPass_1_2(validationLayer,
                                          vkDevice,
                                          info,
                                          device->getPhysicalDeviceProperties().apiVersion,
                                          device->getSupportedDepthResolveModes(),
                                          device->getSupportedStencilResolveModes());
    } else {
        SNAP_RHI_VALIDATE(validationLayer,
                          !needsMultiview,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::RenderPass] Multiview requires VK_KHR_create_renderpass2 or Vulkan 1.1+");
        SNAP_RHI_VALIDATE(validationLayer,
                          !needsDepthStencilResolve,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::RenderPass] ResolveDepthStencilAttachment requires "
                          "VK_KHR_depth_stencil_resolve");
        renderPass = createRenderPass_1_0(validationLayer, vkDevice, info);
    }
}

RenderPass::~RenderPass() {
    assert(renderPass != VK_NULL_HANDLE);

    vkDestroyRenderPass(vkDevice, renderPass, nullptr);
    renderPass = VK_NULL_HANDLE;
}

void RenderPass::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_RENDER_PASS, reinterpret_cast<uint64_t>(renderPass), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
