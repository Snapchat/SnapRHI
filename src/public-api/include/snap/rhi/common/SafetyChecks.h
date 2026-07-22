#pragma once

#ifndef SNAP_RHI_ENABLE_SLOW_SAFETY_CHECKS
#define SNAP_RHI_ENABLE_SLOW_SAFETY_CHECKS 0
#endif

namespace snap::rhi::common {
[[nodiscard]] constexpr bool enableSlowSafetyChecks() noexcept {
    return SNAP_RHI_ENABLE_SLOW_SAFETY_CHECKS != 0;
}
} // namespace snap::rhi::common
