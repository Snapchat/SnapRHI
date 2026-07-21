#include "snap/rhi/backend/opengl/QueryPool.h"
#include "snap/rhi/backend/opengl/Device.hpp"

#include <cassert>

namespace {
template<typename SpanType>
void validateSpan(const snap::rhi::backend::common::ValidationLayer& validationLayer,
                  SpanType span,
                  uint32_t queryCount,
                  snap::rhi::common::zstring_view errorMsg) {
    SNAP_RHI_VALIDATE(validationLayer,
                      span.size() == queryCount && queryCount >= 1,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      errorMsg);
}
} // namespace

namespace snap::rhi::backend::opengl {
QueryPool::QueryPool(snap::rhi::backend::opengl::Device* device, const snap::rhi::QueryPoolCreateInfo& info)
    : snap::rhi::QueryPool(device, info),
      validationLayer(device->getValidationLayer()),
      gl(device->getOpenGL()),
      queryPool(std::vector<uint32_t>(info.queryCount)),
      queryDisjoint(std::vector<bool>(info.queryCount, false)),
      queryWritten(std::vector<bool>(info.queryCount, false)) {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    gl.genQueries(info.queryCount, queryPool.data());
}

QueryPool::~QueryPool() {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    gl.deleteQueries(queryPool.size(), queryPool.data());
}

void QueryPool::writeTimestamp(uint32_t query) {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    if (query >= queryPool.size()) {
        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::QueryPoolOp,
                          "[QueryPool::writeTimestamp] query index out of bounds");
        return;
    }
    const GLuint queryNative = queryPool[query];
    gl.queryCounter(queryNative, GL_TIMESTAMP);
    queryWritten[query] = true;
}

void QueryPool::checkDisjoint() {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    if (!gl.getFeatures().isDisjointQuerySupported) {
        return;
    }
    GLint disjointError = 0;
    gl.getIntegerv(GL_GPU_DISJOINT, &disjointError);
    if (disjointError) {
        for (size_t i = 0; i < queryPool.size(); ++i) {
            queryDisjoint[i] = true;
        }
    }
}

void QueryPool::reset(uint32_t firstQuery, uint32_t queryCount) {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    if (firstQuery + queryCount > queryPool.size()) {
        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::QueryPoolOp,
                          "[QueryPool::reset] query range out of bounds");
        return;
    }
    for (size_t i = 0; i < queryCount; ++i) {
        queryDisjoint[firstQuery + i] = false;
        queryWritten[firstQuery + i] = false;
    }
    // we don't touch the actual queries themselves.
    // glBeginQuery and glQueryCounter will do it implicitly.
    // "When glBeginQuery is executed, the query object's primitives-written counter is reset to 0." -- GL ES 3 spec
    // page. glQueryCounter is not an accumulation operation and does not need a reset because it statelessly writes the
    // current timestamp.
}

QueryPool::Result QueryPool::getResults(uint32_t firstQuery,
                                        uint32_t queryCount,
                                        std::span<std::chrono::nanoseconds> queries) {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    validateSpan(
        validationLayer, queries, queryCount, "[QueryPool::getResultsAndAvailabilities] queries is the wrong size");
    if (queryCount > queries.size() || firstQuery + queryCount > queryPool.size()) {
        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::QueryPoolOp,
                          "[QueryPool::getResults] out-of-bounds query range or undersized results span");
        return Result::Error;
    }
    checkDisjoint();
    const bool anyDisjoint = getAnyDisjoint(firstQuery, queryCount);
    if (anyDisjoint) {
        return Result::Disjoint;
    }
    const bool anyUnwritten = getAnyUnwrittenError(firstQuery, queryCount);
    if (anyUnwritten) {
        return Result::Error;
    }
    for (size_t i = 0; i < queryCount; ++i) {
        const GLuint query = queryPool[firstQuery + i];
        GLuint64 timestamp = 0;
        // this is a BLOCKING call if the query is not available
        gl.getQueryObjectui64v(query, GL_QUERY_RESULT, &timestamp);
        queries[i] = std::chrono::nanoseconds(timestamp);
    }
    // No reset here: queries are reset only via CommandBuffer::resetQueryPool. Resetting on read would
    // clear queryWritten and break polling (a later poll would see unwritten queries and report Error).
    return Result::Available;
}

QueryPool::Result QueryPool::getResultsAndAvailabilities(uint32_t firstQuery,
                                                         uint32_t queryCount,
                                                         std::span<std::chrono::nanoseconds> queries,
                                                         std::span<bool> availabilities) {
    SNAP_RHI_VALIDATE(validationLayer,
                      gl.getFeatures().isTimerQuerySupported,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::QueryPoolOp,
                      "GL Driver must support TimerQuery");
    validateSpan(
        validationLayer, queries, queryCount, "[QueryPool::getResultsAndAvailabilities] queries is the wrong size");
    validateSpan(validationLayer,
                 availabilities,
                 queryCount,
                 "[QueryPool::getResultsAndAvailabilities] availabilities is the wrong size");
    if (queryCount > queries.size() || queryCount > availabilities.size() ||
        firstQuery + queryCount > queryPool.size()) {
        SNAP_RHI_VALIDATE(validationLayer,
                          false,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::QueryPoolOp,
                          "[QueryPool::getResultsAndAvailabilities] out-of-bounds query range or undersized span");
        return Result::Error;
    }
    checkDisjoint();
    const bool anyDisjoint = getAnyDisjoint(firstQuery, queryCount);
    if (anyDisjoint) {
        return Result::Disjoint;
    }
    const bool anyUnwritten = getAnyUnwrittenError(firstQuery, queryCount);
    if (anyUnwritten) {
        return Result::Error;
    }
    bool allAvail = true;
    for (size_t i = 0; i < queryCount; ++i) {
        const GLuint query = queryPool[firstQuery + i];
        GLint available = 0;
        gl.getQueryObjectiv(query, GL_QUERY_RESULT_AVAILABLE, &available);
        availabilities[i] = available;
        allAvail &= available;
        if (available) {
            GLuint64 timestamp = 0;
            gl.getQueryObjectui64v(query, GL_QUERY_RESULT, &timestamp);
            queries[i] = std::chrono::nanoseconds(timestamp);
        }
    }
    // No reset here: queries are reset only via CommandBuffer::resetQueryPool (see getResults).
    if (allAvail) {
        return Result::Available;
    } else {
        return Result::NotReady;
    }
}

bool QueryPool::getAnyDisjoint(uint32_t firstQuery, uint32_t queryCount) {
    return std::any_of(
        queryDisjoint.begin() + firstQuery, queryDisjoint.begin() + firstQuery + queryCount, [](bool b) { return b; });
}

bool QueryPool::getAnyUnwrittenError(uint32_t firstQuery, uint32_t queryCount) {
    return std::any_of(queryWritten.begin() + firstQuery,
                       queryWritten.begin() + firstQuery + queryCount,
                       [](bool written) { return !written; });
}

} // namespace snap::rhi::backend::opengl
