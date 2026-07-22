//
//  Context.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 07.10.2020.
//  Copyright © 2021 Snapchat. All rights reserved.
//

#pragma once

#include <Metal/Metal.h>
#include <snap/rhi/CommandBufferCreateInfo.h>
#include <snap/rhi/backend/metal/ResourceBatcher.h>

namespace snap::rhi::backend::metal {
class Device;

class Context final {
public:
    /// Constructs parked: no native command buffer is bound until @ref reset().
    explicit Context(Device* mtlDevice);
    ~Context();

    /**
     * Rebinds the context to a fresh native command buffer for `info.commandPool`'s queue.
     * Must not be called while an encoder is open.
     */
    void reset(const snap::rhi::CommandBufferCreateInfo& info);

    /**
     * Releases the native command buffer reference; the context holds no per-recording state afterwards.
     * Must not be called while an encoder is open.
     */
    void release() noexcept;

    SNAP_RHI_ALWAYS_INLINE void useResource(id<MTLResource> __unsafe_unretained resource,
                                            const MTLResourceUsage usage,
                                            const MTLRenderStages stages) {
        resourceBatcher.add(resource, usage, stages);
    }

    const id<MTLRenderCommandEncoder>& beginRender(MTLRenderPassDescriptor* descriptor);
    const id<MTLRenderCommandEncoder>& getRenderEncoder() const;
    void endRender();

    const id<MTLBlitCommandEncoder>& beginBlit(MTLBlitPassDescriptor* descriptor = nil);
    const id<MTLBlitCommandEncoder>& getBlitEncoder() const;
    void endBlit();

    const id<MTLComputeCommandEncoder>& beginCompute(MTLComputePassDescriptor* descriptor = nil);
    const id<MTLComputeCommandEncoder>& getComputeEncoder() const;
    void endCompute();

    const id<MTLCommandBuffer>& getCommandBuffer() const;

private:
    Device* device = nullptr;
    ResourceBatcher resourceBatcher;

    id<MTLCommandBuffer> commandBuffer = nil;
    id<MTLBlitCommandEncoder> blitEncoder = nil;
    id<MTLRenderCommandEncoder> renderEncoder = nil;
    id<MTLComputeCommandEncoder> computeEncoder = nil;
};
} // namespace snap::rhi::backend::metal
