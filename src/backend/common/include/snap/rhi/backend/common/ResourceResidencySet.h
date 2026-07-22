//
//  ResourceResidencySet.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 13.10.2021.
//

#pragma once

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/Enums.h"
#include "snap/rhi/backend/common/Utils.hpp"

#include <memory>
#include <vector>

namespace snap::rhi {
class Fence;
}

namespace snap::rhi::backend::common {
class Device;
class ValidationLayer;

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
struct ResourceLifetimeDebugInfo {
    snap::rhi::DeviceChild* resource = nullptr;
    snap::rhi::ResourceType resourceType = snap::rhi::ResourceType::Undefined;
    std::weak_ptr<snap::rhi::DeviceChild> weakRef;
};

using ResourceLifetimeSnapshot = std::vector<ResourceLifetimeDebugInfo>;

void validateResourceLifetimeSnapshot(const ResourceLifetimeSnapshot& snapshot,
                                      snap::rhi::Fence& completionFence,
                                      uint64_t fenceGenerationID,
                                      const ValidationLayer& validationLayer);
#endif

class ResourceResidencySet final {
public:
    enum class RetentionMode : uint32_t { RetainReferences, ObserveReferences };

public:
    explicit ResourceResidencySet(Device* device, RetentionMode retentionMode = RetentionMode::RetainReferences);
    ~ResourceResidencySet() = default;

    SNAP_RHI_ALWAYS_INLINE void track(snap::rhi::DeviceChild* resource) {
        if (retentionMode == RetentionMode::RetainReferences) {
            pushRef(resource);
            return;
        }

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
        if (retentionMode == RetentionMode::ObserveReferences) {
            pushDebugInfo(resource);
            return;
        }
#endif
    }
    void reserve(size_t capacity);
    void reset(RetentionMode mode) noexcept;

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    void appendResourceLifetimeSnapshot(ResourceLifetimeSnapshot& snapshot) const;
#endif

private:
    Device* device = nullptr;

    void pushRef(snap::rhi::DeviceChild* resource);
    std::vector<std::shared_ptr<snap::rhi::DeviceChild>> container;

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    void pushDebugInfo(snap::rhi::DeviceChild* resource);

    ResourceLifetimeSnapshot debugInfoContainer;
#endif
    RetentionMode retentionMode = RetentionMode::RetainReferences;
};
} // namespace snap::rhi::backend::common
