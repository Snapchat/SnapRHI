#pragma once

#include <cstdint>

namespace snap::rhi {
class DescriptorSetLayout;
class DescriptorPool;

/**
 * @brief Configuration for creating a @ref snap::rhi::DescriptorSet.
 *
 * Descriptor sets are allocated from a @ref snap::rhi::DescriptorPool and must be compatible with the provided
 * @ref snap::rhi::DescriptorSetLayout.
 *
 * @note Allocation can fail if the pool is exhausted; in that case, `Device::createDescriptorSet()` returns
 * `nullptr`. Always check the returned pointer before use.
 */
struct DescriptorSetCreateInfo {
    /**
     * @brief Descriptor set layout describing the binding numbers and descriptor types.
     *
     * This layout defines which bindings are valid and what resource type is expected at each binding.
     * It must match the shader/pipeline layout used when binding the descriptor set.
     */
    DescriptorSetLayout* descriptorSetLayout = nullptr;

    /**
     * @brief Descriptor pool from which the descriptor set is allocated.
     *
     * @warning Lifetime
     * The pool is expected to outlive any descriptor sets allocated from it.
     */
    DescriptorPool* descriptorPool = nullptr;

    /**
     * @brief Capacity of the layout's unbounded array binding for this set (see
     * `snap::rhi::DescriptorCountUnbounded`); must be `0` when the layout has none.
     */
    uint32_t variableDescriptorCount = 0;
};
} // namespace snap::rhi
