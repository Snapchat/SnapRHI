#pragma once

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PipelineLayoutCreateInfo.h"
#include "snap/rhi/common/small_vector.h"

namespace snap::rhi {
class Device;

/**
 * @brief Pipeline resource binding layout.
 *
 * `PipelineLayout` defines the descriptor set layout(s) that will be used by pipelines and command encoders when
 * binding resources.
 */
class PipelineLayout : public snap::rhi::DeviceChild {
public:
    PipelineLayout(Device* device, const PipelineLayoutCreateInfo& info);
    ~PipelineLayout() override = default;

    /**
     * @brief Returns the immutable create info used to build this pipeline layout.
     */
    const PipelineLayoutCreateInfo& getCreateInfo() const {
        return info;
    }

    /**
     * @brief Returns an estimate of CPU memory usage for this object.
     */
    uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    /**
     * @brief Returns an estimate of GPU/driver memory usage for this object.
     */
    uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    snap::rhi::common::small_vector<snap::rhi::DescriptorSetLayout*, PipelineLayoutSetLayoutsInlineCapacity>
        setLayoutPointers;
    PipelineLayoutCreateInfo info{};
};
} // namespace snap::rhi
