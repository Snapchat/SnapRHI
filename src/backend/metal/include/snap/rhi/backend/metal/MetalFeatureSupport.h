#pragma once

#import <Metal/Metal.h>

#include <cstdint>

namespace snap::rhi::backend::metal {

inline bool supportsDirectArgumentBufferEncoding(id<MTLDevice> device) {
    if (!device)
        return false;

    if (@available(macOS 13.0, iOS 16.0, *)) {
        return device.argumentBuffersSupport == MTLArgumentBuffersTier2;
    }
    return false;
}

inline uint64_t bufferGpuAddress(id<MTLBuffer> buffer) {
    if (!buffer)
        return 0;

    if (@available(macOS 13.0, iOS 16.0, *)) {
        return buffer.gpuAddress;
    }
    return 0;
}

inline uint64_t textureGpuResourceID(id<MTLTexture> texture) {
    if (!texture)
        return 0;

    if (@available(macOS 13.0, iOS 16.0, *)) {
        return texture.gpuResourceID._impl;
    }
    return 0;
}

inline uint64_t samplerGpuResourceID(id<MTLSamplerState> sampler) {
    if (!sampler)
        return 0;

    if (@available(macOS 13.0, iOS 16.0, *)) {
        return sampler.gpuResourceID._impl;
    }
    return 0;
}

} // namespace snap::rhi::backend::metal
