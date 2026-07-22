//
//  ShaderModule.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/ShaderModuleCreateInfo.h"
#include "snap/rhi/reflection/ShaderModuleInfo.h"

namespace snap::rhi {
class Device;

/**
 * @brief A single shader entry point extracted from a `snap::rhi::ShaderLibrary`.
 *
 * A ShaderModule represents one entry point (for example a vertex or fragment function) together with its
 * specialization constants and optional reflection metadata.
 *
 * Shader modules are typically created via `snap::rhi::Device::createShaderModule()` and then referenced by pipeline
 * create info structures.
 *
 * Reflection:
 * - When available, `getReflectionInfo()` returns metadata such as vertex attribute information.
 * - If reflection is unavailable, it returns an empty optional.
 * - `getReflectionInfo()` may block until any pending compilation of the entry point completes.
 */
class ShaderModule : public snap::rhi::DeviceChild {
public:
    ShaderModule(Device* device, const snap::rhi::ShaderModuleCreateInfo& info);
    ~ShaderModule() override = default;

    /**
     * @brief Returns the shader stage of this module.
     */
    [[nodiscard]] ShaderStage getShaderStage() const;

    /**
     * @brief Returns the immutable create info used to build this module.
     *
     * The entry-point name, specialization entries, and specialization data are owned copies and remain valid for
     * the lifetime of the module. The module does not retain `shaderLibrary` — it is valid only as long as the
     * caller upholds the lifetime requirement documented on `Device::createShaderModule()`.
     */
    [[nodiscard]] const snap::rhi::ShaderModuleCreateInfo& getCreateInfo() const;

    /**
     * @brief Returns optional reflection metadata for this module.
     */
    [[nodiscard]] virtual const std::optional<reflection::ShaderModuleInfo>& getReflectionInfo() const;

    /**
     * @brief Returns an estimate of CPU-side memory used by this object.
     */
    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns an estimate of GPU-side memory used by this object.
     */
    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    ShaderModule(Device* device, ShaderStage shaderStage);

    std::optional<snap::rhi::reflection::ShaderModuleInfo> shaderReflection = std::nullopt;
    std::string entryPointName;
    std::vector<snap::rhi::SpecializationMapEntry> specializationMapEntries;
    std::vector<uint8_t> specializationData;
    snap::rhi::ShaderModuleCreateInfo info{};
};
} // namespace snap::rhi
