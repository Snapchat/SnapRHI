#include "snap/rhi/RenderCommandEncoder.hpp"

#include "snap/rhi/Exception.h"
#include "snap/rhi/common/Throw.h"

namespace snap::rhi {
RenderCommandEncoder::RenderCommandEncoder(Device* device, CommandBuffer* commandBuffer)
    : snap::rhi::CommandEncoder(device, commandBuffer, snap::rhi::ResourceType::RenderCommandEncoder) {}

void RenderCommandEncoder::multiDrawIndirectCount(Buffer* /*argsBuffer*/,
                                                  uint64_t /*offset*/,
                                                  Buffer* /*countBuffer*/,
                                                  uint64_t /*countOffset*/,
                                                  uint32_t /*maxDrawCount*/,
                                                  uint32_t /*stride*/) {
    snap::rhi::common::throwException<snap::rhi::UnsupportedOperationException>(
        "[RenderCommandEncoder] multiDrawIndirectCount is not supported on this backend. Query "
        "Capabilities::isDrawIndirectCountSupported before calling.");
}

void RenderCommandEncoder::multiDrawIndexedIndirectCount(Buffer* /*argsBuffer*/,
                                                         uint64_t /*offset*/,
                                                         Buffer* /*countBuffer*/,
                                                         uint64_t /*countOffset*/,
                                                         uint32_t /*maxDrawCount*/,
                                                         uint32_t /*stride*/) {
    snap::rhi::common::throwException<snap::rhi::UnsupportedOperationException>(
        "[RenderCommandEncoder] multiDrawIndexedIndirectCount is not supported on this backend. Query "
        "Capabilities::isDrawIndirectCountSupported before calling.");
}
} // namespace snap::rhi
