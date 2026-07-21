#pragma once

#include <optional>

#include "snap/rhi/Structs.h"
#include "snap/rhi/opengl/PipelineInfo.h"
#include "snap/rhi/reflection/ComputePipelineInfo.h"

namespace snap::rhi {
class ShaderModule;
class PipelineCache;
class ComputePipeline;
class PipelineLayout;

/**
 * @brief Compute pipeline creation parameters.
 *
 * Passed to `snap::rhi::Device::createComputePipeline()`, which may return `nullptr` on failure.
 */
struct ComputePipelineCreateInfo {
    /**
     * @brief Pipeline creation flags.
     *
     * Flags request optional creation behavior; a flag has no effect on devices that do not support the
     * corresponding feature. Commonly used flags include:
     * - `PipelineCreateFlags::AllowAsyncCreation`: allow pipeline compilation to happen asynchronously.
     * - `PipelineCreateFlags::NullOnPipelineCacheMiss`: if the pipeline is not found in the supplied
     * @ref pipelineCache, pipeline creation returns `nullptr` instead of falling back to normal compilation.
     * - `PipelineCreateFlags::AcquireNativeReflection`: attempt to populate `ComputePipeline` reflection data from
     * shader metadata.
     *
     * @note Reflection-only pipelines:
     * If `AcquireNativeReflection` is used, `pipelineLayout` may be `nullptr` and `glPipelineInfo` may be empty;
     * in this mode the created pipeline may be invalid for execution and intended only for querying reflection.
     */
    PipelineCreateFlags pipelineCreateFlags = PipelineCreateFlags::None;

    /**
     * @brief Pipeline layout describing descriptor set layouts used by the compute shader.
     *
     * Must match the resources declared in @ref stage. Must be non-null for executable pipelines; it may be
     * `nullptr` only for reflection-only pipelines (see `PipelineCreateFlags::AcquireNativeReflection`).
     */
    PipelineLayout* pipelineLayout = nullptr;

    /**
     * @brief Compute shader module.
     *
     * Must be non-null and alive when the pipeline is created. The module's default (compiled) entry point is used
     * for compute. The `ShaderLibrary` the module was created from must also be alive at that point; neither is
     * retained by this call.
     */
    ShaderModule* stage = nullptr;

    /**
     * @brief Local threadgroup/workgroup size used by the compute shader.
     *
     * This is the per-workgroup threadgroup size (often called `local_size_x/y/z` in shader languages). It must
     * match the workgroup size declared in the shader when the shader declares one; it is also used for validation
     * and dispatch calculations.
     */
    Extent3D localThreadGroupSize{1, 1, 1};

    /**
     * @brief Optional base pipeline used for derivative pipeline creation.
     *
     * If provided, the implementation may reuse compilation artifacts from the base pipeline to speed up creation.
     */
    ComputePipeline* basePipeline = nullptr;

    /**
     * @brief Optional pipeline cache.
     *
     * When provided, the cache may be used to speed up pipeline creation. When combined with
     * `PipelineCreateFlags::NullOnPipelineCacheMiss`, pipeline creation may return `nullptr` if the cache does not
     * contain the pipeline.
     */
    PipelineCache* pipelineCache = nullptr;

    /**
     * @brief OpenGL-specific pipeline configuration and reflection mapping.
     *
     * OpenGL requires a mapping from resource names to `{descriptorSetIndex, binding}` in order to configure the
     * program state correctly.
     */
    std::optional<snap::rhi::opengl::PipelineInfo> glPipelineInfo = std::nullopt;
};
} // namespace snap::rhi
