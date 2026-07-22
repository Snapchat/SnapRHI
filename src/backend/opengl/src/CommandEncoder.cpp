#include "snap/rhi/backend/opengl/CommandEncoder.hpp"
#include "snap/rhi/backend/common/EncoderHelpers.h"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/opengl/CommandAllocator.hpp"
#include "snap/rhi/backend/opengl/CommandBuffer.hpp"
#include "snap/rhi/backend/opengl/Device.hpp"
#include "snap/rhi/backend/opengl/QueryPool.h"

#include <algorithm>

namespace snap::rhi::backend::opengl {
namespace {
template<typename T>
std::span<const T> barrierChunk(std::span<const T> barriers, size_t firstBarrier) {
    if (firstBarrier >= barriers.size()) {
        return {};
    }
    return barriers.subspan(firstBarrier, std::min<size_t>(barriers.size() - firstBarrier, MaxBarrierInfos));
}

void recordPipelineBarrierChunk(snap::rhi::backend::opengl::CommandBuffer* commandBuffer,
                                snap::rhi::backend::opengl::CommandAllocator& commandAllocator,
                                snap::rhi::backend::common::ResourceResidencySet& residency,
                                snap::rhi::PipelineStageBits srcStageMask,
                                snap::rhi::PipelineStageBits dstStageMask,
                                snap::rhi::DependencyFlags dependencyFlags,
                                std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
                                std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
                                std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    assert(memoryBarriers.size() <= MaxBarrierInfos);
    assert(bufferMemoryBarriers.size() <= MaxBarrierInfos);
    assert(textureMemoryBarriers.size() <= MaxBarrierInfos);

    auto* cmd = commandAllocator.allocateCommand<PipelineBarrierCmd>();
    cmd->srcStageMask = srcStageMask;
    cmd->dstStageMask = dstStageMask;
    cmd->dependencyFlags = dependencyFlags;

    std::ranges::copy(memoryBarriers, cmd->memoryBarriers.begin());
    cmd->memoryBarriersCount = static_cast<uint32_t>(memoryBarriers.size());

    std::ranges::copy(bufferMemoryBarriers, cmd->bufferMemoryBarriers.begin());
    cmd->bufferMemoryBarriersCount = static_cast<uint32_t>(bufferMemoryBarriers.size());
    for (const auto& barrier : bufferMemoryBarriers) {
        assert(barrier.buffer);
        residency.track(barrier.buffer);
    }

    std::ranges::copy(textureMemoryBarriers, cmd->textureMemoryBarriers.begin());
    cmd->textureMemoryBarriersCount = static_cast<uint32_t>(textureMemoryBarriers.size());
    for (const auto& barrier : textureMemoryBarriers) {
        assert(barrier.texture);
        commandBuffer->tryPreserveInteropTexture(barrier.texture);
        residency.track(barrier.texture);
    }
}

void beginDebugGroupKernel([[maybe_unused]] snap::rhi::backend::opengl::CommandAllocator& commandAllocator,
                           [[maybe_unused]] std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    BeginDebugGroupCmd* cmd = commandAllocator.allocateCommand<BeginDebugGroupCmd>();
    const auto copySize = std::min(label.size(), cmd->labelBuffer.size());
    std::ranges::copy(label.substr(0, copySize), cmd->labelBuffer.begin());
    cmd->labelSize = static_cast<uint32_t>(copySize);
#endif
}

void endDebugGroupKernel([[maybe_unused]] snap::rhi::backend::opengl::CommandAllocator& commandAllocator) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    commandAllocator.allocateCommand<EndDebugGroupCmd>();
#endif
}
} // namespace

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
CommandEncoder<CommandEncoderBase, ExpectedType>::CommandEncoder(
    snap::rhi::backend::opengl::Device* device, snap::rhi::backend::opengl::CommandBuffer* commandBuffer)
    : CommandEncoderBase(device, commandBuffer),
      commandBuffer(commandBuffer),
      commandAllocator(commandBuffer->getCommandAllocator()),
      validationLayer(device->getValidationLayer()),
      resourceResidencySet(commandBuffer->getResourceResidencySet()) {}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::pipelineBarrier(
    snap::rhi::PipelineStageBits srcStageMask,
    snap::rhi::PipelineStageBits dstStageMask,
    snap::rhi::DependencyFlags dependencyFlags,
    std::span<const snap::rhi::MemoryBarrierInfo> memoryBarriers,
    std::span<const snap::rhi::BufferMemoryBarrierInfo> bufferMemoryBarriers,
    std::span<const snap::rhi::TextureMemoryBarrierInfo> textureMemoryBarriers) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(commandBuffer->getDevice(), "[CommandEncoder][pipelineBarrier]");

    const size_t maxBarrierCount =
        std::max({memoryBarriers.size(), bufferMemoryBarriers.size(), textureMemoryBarriers.size(), size_t{1}});
    for (size_t firstBarrier = 0; firstBarrier < maxBarrierCount; firstBarrier += MaxBarrierInfos) {
        recordPipelineBarrierChunk(commandBuffer,
                                   commandAllocator,
                                   resourceResidencySet,
                                   srcStageMask,
                                   dstStageMask,
                                   dependencyFlags,
                                   barrierChunk(memoryBarriers, firstBarrier),
                                   barrierChunk(bufferMemoryBarriers, firstBarrier),
                                   barrierChunk(textureMemoryBarriers, firstBarrier));
    }

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::CommandEncoder::pipelineBarrier] memory=%zu buffers=%zu textures=%zu",
                    memoryBarriers.size(),
                    bufferMemoryBarriers.size(),
                    textureMemoryBarriers.size());
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::beginDebugGroup(std::string_view label) {
    beginDebugGroupKernel(commandAllocator, label);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::endDebugGroup() {
    endDebugGroupKernel(commandAllocator);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::writeTimestamp(snap::rhi::QueryPool* queryPool, uint32_t query) {
    if (queryPool == nullptr) {
        return;
    }
    auto* glQueryPool = snap::rhi::backend::common::smart_cast<snap::rhi::backend::opengl::QueryPool>(queryPool);
    WriteTimestampCmd* cmd = commandAllocator.allocateCommand<WriteTimestampCmd>();
    cmd->queryPool = glQueryPool;
    cmd->query = query;
    resourceResidencySet.track(glQueryPool);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::recordTimestamp(const snap::rhi::PassTimestampWrites& writes,
                                                                       bool isStart) {
    if (writes.queryPool == nullptr) {
        return;
    }
    const uint32_t query = isStart ? writes.beginningOfPassWriteIndex : writes.endOfPassWriteIndex;
    if (query == snap::rhi::TimestampWriteUnused) {
        return;
    }
    writeTimestamp(writes.queryPool, query);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onBeginEncoding() noexcept {
    snap::rhi::backend::common::onEncoderBegin(commandBuffer, validationLayer, ExpectedType);
}

template<typename CommandEncoderBase, snap::rhi::EncodingType ExpectedType>
void CommandEncoder<CommandEncoderBase, ExpectedType>::onEndEncoding() noexcept {
    snap::rhi::backend::common::onEncoderEnd(commandBuffer, validationLayer, ExpectedType);
}

template class CommandEncoder<snap::rhi::BlitCommandEncoder, snap::rhi::EncodingType::Blit>;
template class CommandEncoder<snap::rhi::ComputeCommandEncoder, snap::rhi::EncodingType::Compute>;
template class CommandEncoder<snap::rhi::RenderCommandEncoder, snap::rhi::EncodingType::Render>;
} // namespace snap::rhi::backend::opengl
