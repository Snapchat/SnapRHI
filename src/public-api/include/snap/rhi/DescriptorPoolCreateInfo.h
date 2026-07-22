//
//  DescriptorPoolCreateInfo.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 8/23/22.
//

#pragma once

#include "snap/rhi/Enums.h"

namespace snap::rhi {
/**
 * @brief Configuration for creating a @ref snap::rhi::DescriptorPool.
 *
 * @ref maxSets and @ref descriptorCount size the pool's backing storage. Descriptor set allocation may fail
 * (returning `nullptr` from `Device::createDescriptorSet()`) if either limit is exhausted; do not rely on
 * over-allocation succeeding, even where a backend does not enforce the limits.
 */
struct DescriptorPoolCreateInfo {
    /**
     * @brief Maximum number of descriptor sets that can be allocated from the pool.
     */
    uint32_t maxSets = 0;

    /**
     * @brief Maximum number of descriptors per descriptor type that can be allocated from the pool.
     *
     * This is indexed by `static_cast<uint32_t>(snap::rhi::DescriptorType)`.
     */
    std::array<uint32_t, static_cast<uint32_t>(snap::rhi::DescriptorType::Count)> descriptorCount{};

    /**
     * @brief Descriptor pool creation flags; see @ref snap::rhi::DescriptorPoolCreateFlags.
     */
    snap::rhi::DescriptorPoolCreateFlags flags = snap::rhi::DescriptorPoolCreateFlags::None;
};
} // namespace snap::rhi
