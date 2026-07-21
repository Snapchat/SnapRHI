#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/Fence.hpp"
#include "snap/rhi/backend/common/Device.hpp"
#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/backend/common/Utils.hpp"

namespace snap::rhi::backend::common {
ResourceResidencySet::ResourceResidencySet(Device* device, RetentionMode retentionMode)
    : device(device), retentionMode(retentionMode) {}

void ResourceResidencySet::pushRef(snap::rhi::DeviceChild* resource) {
    if (!container.empty() && container.back().get() == resource) {
        return;
    }
    auto ref = device->resolveResource(resource);
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    const auto& validationLayer = device->getValidationLayer();
    SNAP_RHI_VALIDATE(
        validationLayer,
        ref != nullptr,
        snap::rhi::ReportLevel::Error,
        snap::rhi::ValidationTag::CommandBufferOp,
        "[snap::rhi::backend::common::ResourceResidencySet::pushRef] Failed to retain resource reference.");
#endif
    if (ref) {
        container.push_back(std::move(ref));
    }
}

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
void ResourceResidencySet::pushDebugInfo(snap::rhi::DeviceChild* resource) {
    if (!debugInfoContainer.empty() && debugInfoContainer.back().resource == resource) {
        return;
    }
    const auto ref = device->resolveResource(resource);
    const auto& validationLayer = device->getValidationLayer();
    SNAP_RHI_VALIDATE(
        validationLayer,
        ref != nullptr,
        snap::rhi::ReportLevel::Error,
        snap::rhi::ValidationTag::CommandBufferOp,
        "[snap::rhi::backend::common::ResourceResidencySet::pushDebugInfo] Failed to observe resource reference.");
    if (ref) {
        debugInfoContainer.push_back(ResourceLifetimeDebugInfo{
            .resource = resource,
            .resourceType = resource->getResourceType(),
            .weakRef = ref,
        });
    }
}
#endif

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
void validateResourceLifetimeSnapshot(const ResourceLifetimeSnapshot& snapshot,
                                      snap::rhi::Fence& completionFence,
                                      uint64_t fenceGenerationID,
                                      const ValidationLayer& validationLayer) {
    for (const auto& ref : snapshot) {
        if (!ref.weakRef.expired()) {
            continue;
        }
        // Poll after observing expiration: an incomplete result then proves the resource died before completion.
        if (completionFence.getStatus(fenceGenerationID) == snap::rhi::FenceStatus::Completed) {
            return;
        }
        SNAP_RHI_LOGE("[snap::rhi::backend::common::validateResourceLifetimeSnapshot] Resource has been destroyed "
                      "prematurely (typeName=%s, type=%u, ptr=%p).",
                      getResourceTypeStr(ref.resourceType).data(),
                      static_cast<uint32_t>(ref.resourceType),
                      static_cast<void*>(ref.resource));

#if SNAP_RHI_DEBUG() || SNAP_RHI_THROW_ON_LIFETIME_VIOLATION
        SNAP_RHI_REPORT(validationLayer,
                        snap::rhi::ReportLevel::Error,
                        snap::rhi::ValidationTag::CommandBufferOp | snap::rhi::ValidationTag::DestroyOp,
                        "[snap::rhi::backend::common::validateResourceLifetimeSnapshot] Resource has been "
                        "destroyed prematurely (typeName=%s, type=%u, ptr=%p).",
                        getResourceTypeStr(ref.resourceType).data(),
                        static_cast<uint32_t>(ref.resourceType),
                        static_cast<void*>(ref.resource));
#endif
    }
}

void ResourceResidencySet::appendResourceLifetimeSnapshot(ResourceLifetimeSnapshot& snapshot) const {
    snapshot.insert(snapshot.end(), debugInfoContainer.begin(), debugInfoContainer.end());
}
#endif

void ResourceResidencySet::reserve(size_t capacity) {
    container.reserve(capacity);
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    debugInfoContainer.reserve(capacity);
#endif
}

void ResourceResidencySet::reset(RetentionMode mode) noexcept {
    container.clear();
#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    debugInfoContainer.clear();
#endif
    retentionMode = mode;
}
} // namespace snap::rhi::backend::common
