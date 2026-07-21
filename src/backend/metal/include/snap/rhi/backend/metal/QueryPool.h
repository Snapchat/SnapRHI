#pragma once

#include "snap/rhi/QueryPool.h"
#include <Metal/Metal.h>

namespace snap::rhi::backend::metal {
class Device;

class API_AVAILABLE(macos(11.0), ios(14.0)) QueryPool final : public snap::rhi::QueryPool {
public:
    QueryPool(snap::rhi::backend::metal::Device* device,
              const snap::rhi::QueryPoolCreateInfo& info,
              const id<MTLCounterSet>& counterSet);
    ~QueryPool() override = default;

    Result getResultsAndAvailabilities(uint32_t firstQuery,
                                       uint32_t queryCount,
                                       std::span<std::chrono::nanoseconds> queries,
                                       std::span<bool> availabilities) override;

    /**
     * @brief Counter sample buffer backing this pool.
     *
     * Encoders attach this to a pass descriptor's sample-buffer attachments to record timestamps at
     * the start/end of an encoding scope.
     */
    const id<MTLCounterSampleBuffer>& getSampleBuffer() const {
        return sampleBuffer;
    }

private:
    id<MTLCounterSampleBuffer> sampleBuffer = nil;
    double nsPerGpuTick = 1.0;
};
} // namespace snap::rhi::backend::metal
