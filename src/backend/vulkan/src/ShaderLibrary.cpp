#include "snap/rhi/backend/vulkan/ShaderLibrary.h"

#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/reflection/ShaderModuleInfo.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ranges>
#include <snap/rhi/common/Scope.h>
#include <spirv_reflect.h>
#include <vector>

namespace snap::rhi::backend::vulkan {
ShaderLibrary::ShaderLibrary(Device* vkDevice, const snap::rhi::ShaderLibraryCreateInfo& info)
    : snap::rhi::ShaderLibrary(vkDevice, info), device(vkDevice->getVkLogicalDevice()) {
    const auto& validationLayer = vkDevice->getValidationLayer();

    SNAP_RHI_VALIDATE(
        validationLayer,
        info.libCompileFlag == snap::rhi::ShaderLibraryCreateFlag::CompileFromBinary,
        snap::rhi::ReportLevel::CriticalError,
        snap::rhi::ValidationTag::CreateOp,
        "[Vulkan::ShaderLibrary] Vulkan can't compile ShaderLibrary from source, only SPIR-V binary supported!");

    SNAP_RHI_VALIDATE(validationLayer,
                      !info.code.empty() && info.code.size() % sizeof(uint32_t) == 0,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::ShaderLibrary] SPIR-V code must be non-empty and its size must be a multiple of 4");

    std::vector<uint32_t> alignedCode;
    std::span<const uint32_t> codeSpan;
    if (reinterpret_cast<std::uintptr_t>(info.code.data()) % alignof(uint32_t) == 0) {
        codeSpan = {reinterpret_cast<const uint32_t*>(info.code.data()), info.code.size() / sizeof(uint32_t)};
    } else {
        alignedCode.resize(info.code.size() / sizeof(uint32_t));
        std::memcpy(alignedCode.data(), info.code.data(), info.code.size());
        codeSpan = alignedCode;
    }

    {
        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.pNext = nullptr;
        createInfo.flags = 0;
        createInfo.codeSize = codeSpan.size_bytes();
        createInfo.pCode = codeSpan.data();

        VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::ShaderLibrary] Cannot create ShaderLibrary (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }

    { // build reflection info
        SpvReflectShaderModule spvModule{};
        SpvReflectResult spvResult = spvReflectCreateShaderModule(codeSpan.size_bytes(), codeSpan.data(), &spvModule);
        SNAP_RHI_VALIDATE(validationLayer,
                          spvResult == SPV_REFLECT_RESULT_SUCCESS,
                          snap::rhi::ReportLevel::Warning,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::ShaderLibrary] SPIRV-Reflect failed to parse SPIR-V code");
        if (spvResult != SPV_REFLECT_RESULT_SUCCESS) {
            return;
        }

        SNAP_RHI_ON_SCOPE_EXIT {
            spvReflectDestroyShaderModule(&spvModule);
        };

        entryPointReflections = buildEntryPointReflection(codeSpan, spvModule);
        shaderLibraryInfo = std::make_optional<snap::rhi::reflection::ShaderLibraryInfo>();
        std::ranges::copy(entryPointReflections |
                              std::views::transform([](const auto& info) { return info.entryPointInfo; }),
                          std::back_inserter(shaderLibraryInfo->entryPoints));
    }
}

ShaderLibrary::~ShaderLibrary() {
    if (shaderModule != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, shaderModule, nullptr);
    }

    shaderModule = VK_NULL_HANDLE;
}

void ShaderLibrary::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(device, VK_OBJECT_TYPE_SHADER_MODULE, reinterpret_cast<uint64_t>(shaderModule), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
