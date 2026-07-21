//
// Created by Vladyslav Deviatkov on 10/30/25.
//

#pragma once

#include "snap/rhi/DeviceChild.hpp"
#include "snap/rhi/QueryPoolCreateInfo.h"

#include <chrono>
#include <cstdint>
#include <span>

namespace snap::rhi {
class Device;

/**
 * @brief A pool of GPU timestamp queries.
 *
 * After creation, every query in the pool is in an *uninitialized* state.
 * The application **must** reset each query via @ref CommandBuffer::resetQueryPool
 * and submit that command buffer before the query can be written to or read from.
 * Calling @ref getResults or @ref getResultsAndAvailabilities on uninitialized
 * queries is undefined behavior and may trigger validation errors or crashes
 * depending on the backend.
 *
 * Timestamps are recorded at encoding-scope boundaries: pass a @ref PassTimestampWrites referencing
 * this pool when beginning a render/compute/blit encoder, naming the query slots to write at the
 * start and end of the scope. A scope's GPU duration is `results[end] - results[begin]`.
 *
 * Typical usage:
 * @code
 *   auto pool = device->createQueryPool({.queryCount = 2});
 *   cmdBuf->resetQueryPool(pool.get(), 0, 2);
 *   blitEncoder->beginEncoding(snap::rhi::PassTimestampWrites{
 *       .queryPool = pool.get(), .beginningOfPassWriteIndex = 0, .endOfPassWriteIndex = 1});
 *   // ... record commands ...
 *   blitEncoder->endEncoding();
 *   queue->submitCommandBuffer(cmdBuf.get(), WaitUntilCompleted);
 *   std::array<std::chrono::nanoseconds, 2> results;
 *   pool->getResults(0, 2, results);
 *   auto durationNs = results[1] - results[0];
 * @endcode
 */
class QueryPool : public snap::rhi::DeviceChild {
public:
    enum class Result : uint32_t {
        /**
         * @brief The query has finished successfully, and the timing data is valid.
         * @details You can safely read the timestamp and use it for profiling or statistics.
         */
        Available,

        /**
         * @brief The GPU is still processing the commands associated with queries.
         * @details The result is not yet available. The caller should retry polling this query later.
         */
        NotReady,

        /**
         * @brief The query finished, but the timing data is invalid due to a disjoint event.
         * @details This occurs if the GPU was throttled, the context was switched, or
         * an OS-level interruption occurred during execution. The associated time
         * value should be discarded to prevent skewing profiling averages.
         */
        Disjoint,

        /**
         * @brief The query failed due to an internal error.
         * @details This generally indicates an invalid query ID, or due to any internal failure.
         */
        Error
    };

public:
    QueryPool(Device* device, const QueryPoolCreateInfo& info);
    ~QueryPool() override = default;

    /**
     * @brief Gets the results for a range of queries. Results are in nanoseconds.
     *
     * @pre All queries in the range [firstQuery, firstQuery + queryCount) must have been
     *      reset via a submitted @ref CommandBuffer::resetQueryPool call before this method
     *      is invoked. Reading uninitialized queries is undefined behavior.
     *
     * @param firstQuery The index of the first query.
     * @param queryCount The number of queries.
     * @param queries A span to write the 64-bit timestamp results (in nanoseconds).
     */
    virtual Result getResults(uint32_t firstQuery, uint32_t queryCount, std::span<std::chrono::nanoseconds> queries) {
        return getResultsAndAvailabilities(firstQuery, queryCount, queries, {});
    }

    /**
     * @brief Gets both results and availability for a range of queries.
     * Results will be in nanoseconds.
     *
     * @pre All queries in the range [firstQuery, firstQuery + queryCount) must have been
     *      reset via a submitted @ref CommandBuffer::resetQueryPool call before this method
     *      is invoked. Reading uninitialized queries is undefined behavior.
     *
     * @param firstQuery The index of the first query.
     * @param queryCount The number of queries.
     * @param queries (Optional) A span to write the 64-bit timestamp results.
     * @param availabilities (Optional) A span to write availability results.
     */
    virtual Result getResultsAndAvailabilities(uint32_t firstQuery,
                                               uint32_t queryCount,
                                               std::span<std::chrono::nanoseconds> queries,
                                               std::span<bool> availabilities) = 0;

    const QueryPoolCreateInfo& getCreateInfo() const noexcept {
        return info;
    }

    uint64_t getCPUMemoryUsage() const override {
        return sizeof(QueryPoolCreateInfo);
    }

    uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    QueryPoolCreateInfo info{};

private:
};
} // namespace snap::rhi
