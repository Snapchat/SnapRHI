//
//  ShaderLibraryCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 21.09.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <span>

#include "snap/rhi/Enums.h"
#include "snap/rhi/ShaderModuleCreateInfo.h"
#include "snap/rhi/reflection/ShaderLibraryInfo.h"

namespace snap::rhi {

/**
 * @brief Parameters controlling `snap::rhi::ShaderLibrary` creation.
 *
 * A shader library contains one or more shader entry points compiled as a single library.
 *
 * The set of supported `ShaderLibraryCreateFlag` values — and the shading language / binary format expected in
 * @ref code — depends on the active backend.
 */
struct ShaderLibraryCreateInfo {
    /**
     * @brief Compilation mode for the shader library.
     */
    ShaderLibraryCreateFlag libCompileFlag = ShaderLibraryCreateFlag::CompileFromSource;

    /**
     * @brief Shader code payload.
     *
     * The interpretation of this byte span depends on @ref libCompileFlag and the active device:
     * - Compile-from-source: source text in a shading language supported by the target device.
     * - Compile-from-binary: a precompiled binary or intermediate representation supported by the target device.
     *
     * The implementation copies or consumes the bytes without imposing an application-side pointer-alignment
     * requirement. Format-specific size constraints still apply.
     */
    std::span<const uint8_t> code{};
};
} // namespace snap::rhi
