#include "snap/rhi/backend/opengl/BlitCommandEncoder.hpp"

#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/Texture.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/opengl/CommandBuffer.hpp"
#include "snap/rhi/backend/opengl/Commands.h"
#include "snap/rhi/backend/opengl/Device.hpp"

#include <algorithm>

namespace snap::rhi::backend::opengl {
namespace {
template<typename CommandT, typename RegionT, typename InitializeT>
void recordCopyCommands(CommandAllocator& commandAllocator,
                        std::span<const RegionT> regions,
                        InitializeT&& initialize) {
    size_t firstRegion = 0;
    do {
        auto* cmd = commandAllocator.allocateCommand<CommandT>();
        initialize(*cmd);

        const size_t regionCount = std::min<size_t>(regions.size() - firstRegion, MaxCopyInfos);
        std::copy_n(regions.begin() + firstRegion, regionCount, cmd->infos.begin());
        cmd->infoCount = static_cast<uint32_t>(regionCount);
        firstRegion += regionCount;
    } while (firstRegion < regions.size());
}
} // namespace

BlitCommandEncoder::BlitCommandEncoder(Device* device, snap::rhi::backend::opengl::CommandBuffer* commandBuffer)
    : BlitCommandEncoderBase(device, commandBuffer) {}

void BlitCommandEncoder::beginEncoding() {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][beginEncoding]");
    timestampWrites = {};
    BlitCommandEncoderBase::onBeginEncoding();
    commandAllocator.allocateCommand<BeginBlitPassCmd>();
}

void BlitCommandEncoder::beginEncoding(const snap::rhi::PassTimestampWrites& passTimestampWrites) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][beginEncoding]");
    BlitCommandEncoderBase::onBeginEncoding();
    commandAllocator.allocateCommand<BeginBlitPassCmd>();
    timestampWrites = passTimestampWrites;
    recordTimestamp(timestampWrites, true);
}

void BlitCommandEncoder::copyBuffer(snap::rhi::Buffer* srcBuffer,
                                    snap::rhi::Buffer* dstBuffer,
                                    std::span<const BufferCopy> info) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][copyBuffer]");
    assert(srcBuffer && dstBuffer);

    recordCopyCommands<CopyBufferToBufferCmd>(commandAllocator, info, [srcBuffer, dstBuffer](auto& cmd) {
        cmd.srcBuffer = srcBuffer;
        cmd.dstBuffer = dstBuffer;
    });
    resourceResidencySet.track(srcBuffer);
    resourceResidencySet.track(dstBuffer);

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::BlitCommandEncoder::copyBuffer] src=%p dst=%p regionCount=%zu",
                    static_cast<void*>(srcBuffer),
                    static_cast<void*>(dstBuffer),
                    info.size());
}

void BlitCommandEncoder::copyBufferToTexture(snap::rhi::Buffer* srcBuffer,
                                             snap::rhi::Texture* dstTexture,
                                             std::span<const BufferTextureCopy> info,
                                             snap::rhi::TextureLayout /*dstLayout*/) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][copyBufferToTexture]");
    assert(srcBuffer && dstTexture);

    commandBuffer->tryPreserveInteropTexture(dstTexture);
    recordCopyCommands<CopyBufferToTextureCmd>(commandAllocator, info, [srcBuffer, dstTexture](auto& cmd) {
        cmd.srcBuffer = srcBuffer;
        cmd.dstTexture = dstTexture;
    });
    resourceResidencySet.track(srcBuffer);
    resourceResidencySet.track(dstTexture);

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::BlitCommandEncoder::copyBufferToTexture] src=%p dst=%p regionCount=%zu",
                    static_cast<void*>(srcBuffer),
                    static_cast<void*>(dstTexture),
                    info.size());
}

void BlitCommandEncoder::copyTextureToBuffer(snap::rhi::Texture* srcTexture,
                                             snap::rhi::Buffer* dstBuffer,
                                             std::span<const BufferTextureCopy> info,
                                             snap::rhi::TextureLayout /*srcLayout*/) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][copyTextureToBuffer]");
    assert(srcTexture && dstBuffer);

    commandBuffer->tryPreserveInteropTexture(srcTexture);
    recordCopyCommands<CopyTextureToBufferCmd>(commandAllocator, info, [srcTexture, dstBuffer](auto& cmd) {
        cmd.srcTexture = srcTexture;
        cmd.dstBuffer = dstBuffer;
    });
    resourceResidencySet.track(srcTexture);
    resourceResidencySet.track(dstBuffer);

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::BlitCommandEncoder::copyTextureToBuffer] src=%p dst=%p regionCount=%zu",
                    static_cast<void*>(srcTexture),
                    static_cast<void*>(dstBuffer),
                    info.size());
}

void BlitCommandEncoder::copyTexture(snap::rhi::Texture* srcTexture,
                                     snap::rhi::Texture* dstTexture,
                                     std::span<const TextureCopy> info,
                                     snap::rhi::TextureLayout /*srcLayout*/,
                                     snap::rhi::TextureLayout /*dstLayout*/) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][copyTexture]");
    assert(srcTexture && dstTexture);

    commandBuffer->tryPreserveInteropTexture(srcTexture);
    commandBuffer->tryPreserveInteropTexture(dstTexture);
    recordCopyCommands<CopyTextureToTextureCmd>(commandAllocator, info, [srcTexture, dstTexture](auto& cmd) {
        cmd.srcTexture = srcTexture;
        cmd.dstTexture = dstTexture;
    });
    resourceResidencySet.track(srcTexture);
    resourceResidencySet.track(dstTexture);

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::BlitCommandEncoder::copyTexture] src=%p dst=%p regionCount=%zu",
                    static_cast<void*>(srcTexture),
                    static_cast<void*>(dstTexture),
                    info.size());
}

void BlitCommandEncoder::generateMipmaps(snap::rhi::Texture* texture,
                                         snap::rhi::TextureLayout /*baseLayout*/,
                                         snap::rhi::TextureLayout /*finalLayout*/) {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][generateMipmaps]");
    assert(texture);

    commandBuffer->tryPreserveInteropTexture(texture);
    auto* cmd = commandAllocator.allocateCommand<GenerateMipmapCmd>();
    cmd->texture = texture;
    resourceResidencySet.track(texture);

    SNAP_RHI_REPORT(validationLayer,
                    snap::rhi::ReportLevel::Debug,
                    snap::rhi::ValidationTag::CommandBufferOp,
                    "[OpenGL::BlitCommandEncoder::generateMipmaps] texture=%p",
                    static_cast<void*>(texture));
}

void BlitCommandEncoder::endEncoding() {
    SNAP_RHI_DECLARE_CUSTOM_PROFILING_LABEL(device, "[BlitCommandEncoder][endEncoding]");
    recordTimestamp(timestampWrites, false);
    BlitCommandEncoderBase::onEndEncoding();
    commandAllocator.allocateCommand<EndBlitPassCmd>();
}
} // namespace snap::rhi::backend::opengl
