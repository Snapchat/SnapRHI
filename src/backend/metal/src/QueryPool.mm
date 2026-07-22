#include "snap/rhi/backend/metal/QueryPool.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/metal/Device.h"

#include <cmath>

namespace {
constexpr auto INVALID = std::chrono::nanoseconds::max();

template<typename SpanType>
void validateSpan(const snap::rhi::backend::common::ValidationLayer& validationLayer,
                  SpanType span,
                  uint32_t queryCount,
                  snap::rhi::common::zstring_view errorMsg) {
    // Either span may be left empty by the caller (e.g. getResults forwards an empty availabilities
    // span); only non-empty spans must match the requested query count.
    SNAP_RHI_VALIDATE(validationLayer,
                      span.empty() || span.size() == queryCount,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      errorMsg);
}
} // anonymous namespace

namespace snap::rhi::backend::metal {
QueryPool::QueryPool(snap::rhi::backend::metal::Device* device,
                     const snap::rhi::QueryPoolCreateInfo& info,
                     const id<MTLCounterSet>& counterSet)
    : snap::rhi::QueryPool(device, info), nsPerGpuTick(device->getNsPerGpuTick()) {
    MTLCounterSampleBufferDescriptor* descriptor = [[MTLCounterSampleBufferDescriptor alloc] init];
    descriptor.counterSet = counterSet;
    descriptor.storageMode = MTLStorageModeShared;
    descriptor.sampleCount = info.queryCount;

    NSError* error = nil;
    sampleBuffer = [device->getMtlDevice() newCounterSampleBufferWithDescriptor:descriptor error:&error];

    SNAP_RHI_VALIDATE(device->getValidationLayer(),
                      sampleBuffer != nil,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Metal::QueryPool] failed to create counter sample buffer with size %d",
                      static_cast<int>(info.queryCount));
}

QueryPool::Result QueryPool::getResultsAndAvailabilities(uint32_t firstQuery,
                                                         uint32_t queryCount,
                                                         std::span<std::chrono::nanoseconds> queries,
                                                         std::span<bool> availabilities) {
    const auto& validationLayer =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::Device>(getDevice())->getValidationLayer();
    validateSpan(validationLayer, queries, queryCount, "[Metal::QueryPool] queries is the wrong size");
    validateSpan(validationLayer, availabilities, queryCount, "[Metal::QueryPool] availabilities is the wrong size");

    if (sampleBuffer == nil) {
        return Result::Error;
    }

    if (queryCount > getCreateInfo().queryCount || firstQuery > getCreateInfo().queryCount - queryCount) {
        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::QueryPoolOp,
                          "[Metal::QueryPool] out-of-bounds query range");
        return Result::Error;
    }

    NSData* data = [sampleBuffer resolveCounterRange:NSMakeRange(firstQuery, queryCount)];
    if (data == nil) {
        return Result::NotReady;
    }

    const auto* samples = static_cast<const MTLCounterResultTimestamp*>(data.bytes);
    const size_t resolvedCount = data.length / sizeof(MTLCounterResultTimestamp);

    bool allAvailable = true;
    for (uint32_t i = 0; i < queryCount; ++i) {
        const bool available = (i < resolvedCount) && samples[i].timestamp != MTLCounterErrorValue;
        allAvailable &= available;

        if (!queries.empty()) {
            queries[i] = available ? std::chrono::nanoseconds(
                                         static_cast<long long>(std::llround(samples[i].timestamp * nsPerGpuTick))) :
                                     INVALID;
        }
        if (!availabilities.empty()) {
            availabilities[i] = available;
        }
    }

    return allAvailable ? Result::Available : Result::NotReady;
}
} // namespace snap::rhi::backend::metal
