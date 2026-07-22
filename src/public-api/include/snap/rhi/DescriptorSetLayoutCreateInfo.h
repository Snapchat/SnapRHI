#pragma once

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/common/HashCombine.h"
#include "snap/rhi/common/small_vector.h"
#include <compare>

namespace snap::rhi {
/**
 * @brief A single binding entry within a descriptor set layout.
 *
 * This structure describes what resource type is expected at a given binding index and which shader stages may access
 * it.
 */
struct DescriptorSetLayoutBinding {
    /**
     * @brief Binding number within the descriptor set.
     *
     * This value corresponds to the binding index declared in shader code (for example `layout(binding = N)`).
     */
    uint32_t binding = 0;

    /**
     * @brief Descriptor/resource type expected at this binding.
     */
    DescriptorType descriptorType = DescriptorType::Undefined;

    /**
     * @brief Shader stages that can access this binding.
     */
    ShaderStageBits stageBits = ShaderStageBits::None;

    /**
     * @brief Number of descriptors in this binding: `0`/`1` scalar, `> 1` fixed-size array (bindless),
     * `snap::rhi::DescriptorCountUnbounded` unbounded (sized per set — see that constant's doc). Arrays require this
     * binding's descriptor type in `Capabilities::bindlessSupport`.
     */
    uint32_t descriptorCount = 1;

    /**
     * @brief Behavior flags for this binding (post-bind-update, partially-bound, variable count).
     * `None` keeps classic semantics. Non-`None` flags require this binding's descriptor type in
     * `Capabilities::bindlessSupport` and each flag in `Capabilities::bindlessBindingFlags`.
     */
    DescriptorBindingFlags flags = DescriptorBindingFlags::None;

    /// @brief Whether this binding requires bindless support for its descriptor type — see
    /// `snap::rhi::isBindlessSupported` (an array or any binding flag).
    [[nodiscard]] constexpr bool usesBindless() const noexcept {
        return descriptorCount > 1u || flags != DescriptorBindingFlags::None;
    }

    /// @brief Unbounded/runtime-sized array — sized per descriptor set, not by the layout.
    [[nodiscard]] constexpr bool isUnboundedArray() const noexcept {
        return descriptorCount == snap::rhi::DescriptorCountUnbounded;
    }

    /// @brief Carries `DescriptorBindingFlags::VariableDescriptorCount`.
    [[nodiscard]] constexpr bool withVariableDescriptorCount() const noexcept {
        return static_cast<bool>(flags & DescriptorBindingFlags::VariableDescriptorCount);
    }

    /// @brief Carries `DescriptorBindingFlags::PostBindUpdate`.
    [[nodiscard]] constexpr bool withPostBindUpdate() const noexcept {
        return static_cast<bool>(flags & DescriptorBindingFlags::PostBindUpdate);
    }

    /// @brief Declared descriptor slots (the `0 -> 1` clamp); not a storage size for an unbounded binding.
    [[nodiscard]] constexpr uint32_t effectiveDescriptorCount() const noexcept {
        return descriptorCount == 0u ? 1u : descriptorCount;
    }

    constexpr friend auto operator<=>(const DescriptorSetLayoutBinding&,
                                      const DescriptorSetLayoutBinding&) noexcept = default;
};

/**
 * @brief Descriptor set layout creation parameters.
 *
 * A descriptor set layout defines the list of bindings (by index) that a descriptor set can contain.
 */
struct DescriptorSetLayoutCreateInfo {
    snap::rhi::common::small_vector<DescriptorSetLayoutBinding, DescriptorSetLayoutBindingsInlineCapacity> bindings;
};
} // namespace snap::rhi

namespace std {
/**
 * @brief Hash specialization for `snap::rhi::DescriptorSetLayoutCreateInfo`.
 *
 * This hash combines all binding entries in order. If the stored bindings order changes, the hash changes.
 */
template<>
struct hash<snap::rhi::DescriptorSetLayoutCreateInfo> {
    size_t operator()(const snap::rhi::DescriptorSetLayoutCreateInfo& info) const noexcept {
        size_t result = 0;
        for (const auto& descInfo : info.bindings) {
            result = snap::rhi::common::hash_combine(result,
                                                     descInfo.binding,
                                                     static_cast<uint32_t>(descInfo.descriptorType),
                                                     static_cast<uint32_t>(descInfo.stageBits),
                                                     descInfo.descriptorCount,
                                                     static_cast<uint32_t>(descInfo.flags));
        }
        return result;
    }
};
} // namespace std
