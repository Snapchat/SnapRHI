#pragma once
#include "DeviceTestFixture.h"
#include "snap/rhi/BlitCommandEncoder.hpp"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/CommandBuffer.hpp"
#include "snap/rhi/CommandPool.hpp"
#include "snap/rhi/CopyInfo.h"
#include "snap/rhi/Texture.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace test_harness {

struct Pixel {
    uint8_t r = 0, g = 0, b = 0, a = 0;
    bool operator==(const Pixel& o) const = default;
};

/**
 * @brief Read back a 2D texture's mip 0 into a vector of pixels.
 *
 * Transitions @p texture from @p currentLayout into @c TransferSrcOptimal, performs the readback, then restores it to
 * @p finalLayout so subsequent test code can continue using it. Pass the current layout of the texture (typically
 * @c ColorAttachmentOptimal after a render pass with default `finalLayout`, or @c ShaderReadOnlyOptimal for an
 * uploaded texture).
 */
inline std::vector<Pixel> readbackTexture(
    snap::rhi::Device* device,
    snap::rhi::CommandPool* pool,
    snap::rhi::Texture* texture,
    uint32_t width,
    uint32_t height,
    snap::rhi::TextureLayout currentLayout = snap::rhi::TextureLayout::ColorAttachmentOptimal,
    snap::rhi::TextureLayout finalLayout = snap::rhi::TextureLayout::ColorAttachmentOptimal) {
    const uint32_t dataSize = width * height * 4;
    snap::rhi::BufferCreateInfo bufInfo{};
    bufInfo.bufferUsage = snap::rhi::BufferUsage::CopyDst | snap::rhi::BufferUsage::TransferDst;
    bufInfo.memoryProperties = snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
    bufInfo.size = dataSize;
    auto readbackBuf = device->createBuffer(bufInfo);
    auto* queue = pool->getCreateInfo().commandQueue;
    auto cmdBuf = device->createCommandBuffer({.commandPool = pool});
    auto* blit = cmdBuf->getBlitCommandEncoder();
    blit->beginEncoding();

    const snap::rhi::TextureSubresourceRange subres{
        .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};

    snap::rhi::TextureMemoryBarrierInfo toTransferSrc{
        .srcAccessMask = snap::rhi::AccessFlags::ColorAttachmentWrite | snap::rhi::AccessFlags::ShaderWrite |
                         snap::rhi::AccessFlags::TransferWrite,
        .dstAccessMask = snap::rhi::AccessFlags::TransferRead,
        .oldLayout = currentLayout,
        .newLayout = snap::rhi::TextureLayout::TransferSrcOptimal,
        .texture = texture,
        .subresourceRange = subres,
    };
    blit->pipelineBarrier(snap::rhi::PipelineStageBits::AllCommandsBit,
                          snap::rhi::PipelineStageBits::TransferBit,
                          {},
                          {},
                          {},
                          {&toTransferSrc, 1});

    snap::rhi::BufferTextureCopy region{};
    region.textureExtent = {width, height, 1};
    blit->copyTextureToBuffer(texture,
                              readbackBuf.get(),
                              std::span<snap::rhi::BufferTextureCopy>{&region, 1},
                              snap::rhi::TextureLayout::TransferSrcOptimal);

    if (finalLayout != snap::rhi::TextureLayout::TransferSrcOptimal) {
        snap::rhi::TextureMemoryBarrierInfo toFinal{
            .srcAccessMask = snap::rhi::AccessFlags::TransferRead,
            .dstAccessMask = snap::rhi::AccessFlags::ShaderRead | snap::rhi::AccessFlags::ColorAttachmentRead |
                             snap::rhi::AccessFlags::ColorAttachmentWrite,
            .oldLayout = snap::rhi::TextureLayout::TransferSrcOptimal,
            .newLayout = finalLayout,
            .texture = texture,
            .subresourceRange = subres,
        };
        blit->pipelineBarrier(snap::rhi::PipelineStageBits::TransferBit,
                              snap::rhi::PipelineStageBits::AllCommandsBit,
                              {},
                              {},
                              {},
                              {&toFinal, 1});
    }

    blit->endEncoding();
    queue->submitCommandBuffer(cmdBuf.get(), snap::rhi::CommandBufferWaitType::WaitUntilCompleted);
    std::vector<Pixel> pixels(width * height);
    auto* mapped = readbackBuf->map(snap::rhi::MemoryAccess::Read, 0, dataSize);
    std::memcpy(pixels.data(), mapped, dataSize);
    readbackBuf->unmap();
    return pixels;
}

inline bool pixelApproxEqual(const Pixel& a, const Pixel& b, uint8_t tolerance = 2) {
    auto diff = [](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::abs(int(x) - int(y))); };
    return diff(a.r, b.r) <= tolerance && diff(a.g, b.g) <= tolerance && diff(a.b, b.b) <= tolerance &&
           diff(a.a, b.a) <= tolerance;
}

inline Pixel getPixel(const std::vector<Pixel>& pixels, uint32_t w, uint32_t x, uint32_t y) {
    return pixels[y * w + x];
}

inline Pixel averageColor(const std::vector<Pixel>& pixels) {
    if (pixels.empty())
        return {};
    uint64_t sR = 0, sG = 0, sB = 0, sA = 0;
    for (const auto& p : pixels) {
        sR += p.r;
        sG += p.g;
        sB += p.b;
        sA += p.a;
    }
    auto n = static_cast<uint64_t>(pixels.size());
    return {uint8_t(sR / n), uint8_t(sG / n), uint8_t(sB / n), uint8_t(sA / n)};
}

inline float colorCoverage(const std::vector<Pixel>& pixels, const Pixel& expected, uint8_t tol = 2) {
    if (pixels.empty())
        return 0.0f;
    uint32_t m = 0;
    for (const auto& p : pixels)
        if (pixelApproxEqual(p, expected, tol))
            ++m;
    return float(m) / float(pixels.size());
}

inline bool hasNonBlackPixel(const std::vector<Pixel>& pixels) {
    Pixel opaqueBlack{0, 0, 0, 255};
    for (const auto& p : pixels) {
        if (!pixelApproxEqual(p, opaqueBlack, 2))
            return true;
    }
    return false;
}

} // namespace test_harness
