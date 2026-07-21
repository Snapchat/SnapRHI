#pragma once

#include "snap/rhi/ShaderModule.hpp"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

#include <optional>

namespace snap::rhi::backend::vulkan {
class Device;

class ShaderModule final : public snap::rhi::ShaderModule {
public:
    explicit ShaderModule(Device* vkDevice, const snap::rhi::ShaderModuleCreateInfo& info);
    ~ShaderModule() final = default;

    const VkPipelineShaderStageCreateInfo& getShaderStage() const {
        return shaderStage;
    }

    const EntryPointReflection* getEntryPointReflection() const {
        return entryPointReflection ? &*entryPointReflection : nullptr;
    }

private:
    VkPipelineShaderStageCreateInfo shaderStage{};
    std::vector<VkSpecializationMapEntry> entries;
    std::vector<uint8_t> data;
    VkSpecializationInfo specializationInfo{};
    std::string entryName;
    std::optional<EntryPointReflection> entryPointReflection;
};
} // namespace snap::rhi::backend::vulkan
