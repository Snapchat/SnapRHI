#pragma once

#include "snap/rhi/metal/PipelineLayoutInfo.h"

#include <optional>
#include <span>

namespace snap::rhi {
class DescriptorSetLayout;

/**
 * @brief Pipeline layout creation parameters.
 *
 * A pipeline layout defines the resource binding interface that pipelines and command encoders use when binding
 * descriptor sets.
 *
 * The layout is expressed as an array of descriptor set layouts indexed by "set" number.
 */
struct PipelineLayoutCreateInfo {
    /**
     * @brief Descriptor set layouts indexed by set number.
     *
     * The index in this span maps directly to the shader-visible set index:
     * - `setLayouts[0]` corresponds to set 0
     * - `setLayouts[1]` corresponds to set 1
     * - etc.
     *
     * If a specific set index is not used (a "gap"), create an empty descriptor set layout (with zero bindings)
     * and place it at that index.
     *
     * The span may contain at most `SupportedLimit::MaxBoundDescriptorSets` entries. The pipeline layout copies the
     * pointer array, but not the referenced objects.
     *
     * @warning All entries must be non-null. Use an empty `DescriptorSetLayout` (with no bindings) for unused set
     * indices rather than `nullptr`. Every layout must belong to the device creating the pipeline layout.
     *
     * @note The referenced descriptor set layout objects must remain alive for as long as the pipeline layout is
     * used.
     */
    std::span<snap::rhi::DescriptorSetLayout* const> setLayouts;

    /**
     * @brief Metal-specific layout configuration.
     */
    std::optional<snap::rhi::metal::PipelineLayoutInfo> mtlPipelineLayoutInfo = std::nullopt;
};
} // namespace snap::rhi
