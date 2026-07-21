//
//  CommandBuffer.hpp
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 13.10.2021.
//

#pragma once

#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/ResourceResidencySet.h"
#include "snap/rhi/backend/opengl/CommandAllocator.hpp"

#include "snap/rhi/backend/opengl/BlitCommandEncoder.hpp"
#include "snap/rhi/backend/opengl/ComputeCommandEncoder.hpp"
#include "snap/rhi/backend/opengl/RenderCommandEncoder.hpp"

#include "snap/rhi/CommandBuffer.hpp"

namespace snap::rhi::backend::opengl {
class Device;

class CommandBuffer final : public snap::rhi::backend::common::CommandBuffer {
public:
    CommandBuffer(snap::rhi::backend::opengl::Device* device, const snap::rhi::CommandBufferCreateInfo& info);
    ~CommandBuffer() override = default;

    void resetQueryPool(snap::rhi::QueryPool* queryPool, uint32_t firstQuery, uint32_t queryCount) override;

    snap::rhi::RenderCommandEncoder* getRenderCommandEncoder() override;
    snap::rhi::BlitCommandEncoder* getBlitCommandEncoder() override;
    snap::rhi::ComputeCommandEncoder* getComputeCommandEncoder() override;

    void finishRecording();

    void reset(const snap::rhi::CommandBufferCreateInfo& info);

    void reset() override {
        if (!validateIndividualReset()) {
            return;
        }
        reset(getCreateInfo());
    }

    /**
     * Releases the CommandBuffer back to its pool: resets the states. The command storage is kept for reuse, except
     * for Transient pools, where storage grown beyond the pool's reservation is released to the allocator.
     */
    void release() noexcept {
        const auto& poolCreateInfo = getCreateInfo().commandPool->getCreateInfo();
        const bool transient =
            snap::rhi::hasFlags(poolCreateInfo.commandPoolCreateFlags, snap::rhi::CommandPoolCreateFlags::Transient);
        const uint32_t commandMemorySize = poolCreateInfo.commandMemorySize;
        reset({});
        if (transient) {
            commandAllocator.shrink(commandMemorySize);
        }
    }

    snap::rhi::backend::opengl::CommandAllocator& getCommandAllocator();

    [[nodiscard]] uint64_t getPooledCPUMemoryUsage() const noexcept {
        return commandAllocator.getCapacityBytes();
    }

private:
    // Encoders keep references to commandAllocator, so the allocator must be constructed first and destroyed last.
    snap::rhi::backend::opengl::CommandAllocator commandAllocator;
    snap::rhi::backend::opengl::BlitCommandEncoder blitCommandEncoder;
    snap::rhi::backend::opengl::RenderCommandEncoder renderCommandEncoder;
    snap::rhi::backend::opengl::ComputeCommandEncoder computeCommandEncoder;
};
} // namespace snap::rhi::backend::opengl
