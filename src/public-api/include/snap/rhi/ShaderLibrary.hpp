//
//  ShaderLibrary.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <optional>

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/ShaderLibraryCreateInfo.h"
#include "snap/rhi/reflection/ShaderLibraryInfo.h"

namespace snap::rhi {
class Device;

/**
 * @brief A collection of shader entry points compiled as a single library.
 *
 * A ShaderLibrary is a container that can provide multiple shader entry points (vertex/fragment/compute, etc.).
 *
 * Creation:
 * - Created via `snap::rhi::Device::createShaderLibrary()`.
 * - Which `ShaderLibraryCreateFlag` values (source vs. precompiled binary) are accepted — and the expected payload
 *   format — depends on the active backend; see `snap::rhi::ShaderLibraryCreateInfo::code`.
 *
 * Reflection:
 * - When available, entry point reflection (names, stages, specialization constants) is populated at creation time.
 * - If reflection is not available, `getReflectionInfo()` returns an empty optional.
 */
class ShaderLibrary : public snap::rhi::DeviceChild {
public:
    ShaderLibrary(Device* device, const ShaderLibraryCreateInfo& info);
    ~ShaderLibrary() override = default;

    /**
     * @brief Returns optional reflection metadata for this library.
     */
    const std::optional<reflection::ShaderLibraryInfo>& getReflectionInfo() const;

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
    std::optional<reflection::ShaderLibraryInfo> shaderLibraryInfo = std::nullopt;

private:
};
} // namespace snap::rhi
