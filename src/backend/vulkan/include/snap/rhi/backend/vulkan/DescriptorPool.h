#pragma once

#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"
#include <array>
#include <utility>

namespace snap::rhi::backend::vulkan {
class Device;
class DescriptorSet;
class DescriptorSetLayout;
class DescriptorPool;

using DescriptorTypeCount = std::array<uint32_t, static_cast<size_t>(snap::rhi::DescriptorType::Count)>;

// Move-only descriptor-set allocation handle; reset/destruction returns the set and quotas to the pool.
class DescriptorSetHandle final {
public:
    DescriptorSetHandle() noexcept = default;

    DescriptorSetHandle(const DescriptorPool* pool,
                        VkDescriptorSet descriptorSet,
                        const DescriptorTypeCount& typeCounts) noexcept
        : pool_(pool), descriptorSet_(descriptorSet), typeCounts_(typeCounts) {}

    ~DescriptorSetHandle() noexcept {
        reset();
    }

    DescriptorSetHandle(const DescriptorSetHandle&) = delete;
    DescriptorSetHandle& operator=(const DescriptorSetHandle&) = delete;

    DescriptorSetHandle(DescriptorSetHandle&& other) noexcept
        : pool_(other.pool_),
          descriptorSet_(std::exchange(other.descriptorSet_, VkDescriptorSet{VK_NULL_HANDLE})),
          typeCounts_(other.typeCounts_) {}

    DescriptorSetHandle& operator=(DescriptorSetHandle&& other) noexcept {
        if (this != &other) {
            reset();
            pool_ = other.pool_;
            descriptorSet_ = std::exchange(other.descriptorSet_, VkDescriptorSet{VK_NULL_HANDLE});
            typeCounts_ = other.typeCounts_;
        }
        return *this;
    }

    VkDescriptorSet get() const noexcept {
        return descriptorSet_;
    }

    explicit operator bool() const noexcept {
        return descriptorSet_ != VkDescriptorSet{VK_NULL_HANDLE};
    }

    void reset() noexcept;

private:
    const DescriptorPool* pool_ = nullptr;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;
    DescriptorTypeCount typeCounts_{};
};

class DescriptorPool final : public snap::rhi::DescriptorPool {
public:
    DescriptorPool(snap::rhi::backend::vulkan::Device* device, const snap::rhi::DescriptorPoolCreateInfo& info);
    ~DescriptorPool() override;

    /// @p variableDescriptorCount sizes the layout's unbounded tail binding, if any (0 otherwise).
    DescriptorSetHandle allocateDescriptorSet(snap::rhi::backend::vulkan::DescriptorSetLayout* layout,
                                              uint32_t variableDescriptorCount) const;

    void freeDescriptorSet(VkDescriptorSet descriptorSet, const DescriptorTypeCount& typeCounts) const noexcept;

private:
    VkDevice vkDevice = VK_NULL_HANDLE;
    const snap::rhi::backend::common::ValidationLayer& validationLayer;

    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    mutable uint32_t availableSetCount = 0;
    mutable DescriptorTypeCount availableDescriptorTypeCount{};
};

inline void DescriptorSetHandle::reset() noexcept {
    if (descriptorSet_ != VkDescriptorSet{VK_NULL_HANDLE}) {
        pool_->freeDescriptorSet(descriptorSet_, typeCounts_);
        descriptorSet_ = VK_NULL_HANDLE;
    }
}
} // namespace snap::rhi::backend::vulkan
