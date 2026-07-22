//
//  DescriptorPool.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 8/23/22.
//

#pragma once

#include "snap/rhi/DescriptorPoolCreateInfo.h"
#include "snap/rhi/DeviceChild.hpp"

namespace snap::rhi {
class Device;

/**
 * @brief Descriptor pool object.
 *
 * A `DescriptorPool` is an allocation arena used by backends to create descriptor sets.
 *
 * Instances are created via `Device::createDescriptorPool()` and are typically referenced by `DescriptorSetCreateInfo`.
 *
 * @note Descriptor set allocation can fail — `Device::createDescriptorSet()` may return `nullptr` — when the pool's
 * `maxSets` or per-type `descriptorCount` limits are exhausted.
 *
 * @warning Lifetime
 * The pool must outlive any descriptor sets allocated from it.
 */
class DescriptorPool : public snap::rhi::DeviceChild {
public:
    DescriptorPool(Device* device, const DescriptorPoolCreateInfo& info);
    ~DescriptorPool() override = default;

    /**
     * @brief Returns the immutable creation info used to create this pool.
     */
    [[nodiscard]] const DescriptorPoolCreateInfo& getCreateInfo() const {
        return info;
    }

    /**
     * @brief Returns CPU memory usage attributed to this pool.
     */
    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns GPU memory usage attributed to this pool.
     */
    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    DescriptorPoolCreateInfo info{};
};
} // namespace snap::rhi
