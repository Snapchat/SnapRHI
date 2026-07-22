#pragma once

#include <memory>

#include "snap/rhi/TextureInterop.h"
#include "snap/rhi/common/OS.h"

#if SNAP_RHI_OS_APPLE()

#include <CoreVideo/CoreVideo.h>

namespace snap::rhi::interop::apple {

/**
 * @brief Creates a TextureInterop from an existing CVPixelBufferRef.
 *
 * This function wraps an externally-owned CVPixelBufferRef in a TextureInterop,
 * enabling it to be used with SnapGraphics for Metal, OpenGL, and Vulkan rendering.
 *
 * The CVPixelBufferRef is retained by the TextureInterop and will be released
 * when the TextureInterop is destroyed.
 *
 * @param pixelBuffer The CVPixelBufferRef to wrap. Must not be null.
 * @param planeId The plane index for multi-planar formats (e.g., YUV). Use 0 for single-plane formats.
 * @return A unique_ptr to the created TextureInterop.
 *
 * @code
 * CVPixelBufferRef pixelBuffer = ...; // From camera, video decoder, etc.
 * auto textureInterop = snap::rhi::interop::apple::createTextureInterop(pixelBuffer, 0);
 * auto texture = device->createTexture(textureInterop);
 * @endcode
 */
std::unique_ptr<snap::rhi::TextureInterop> createTextureInterop(CVPixelBufferRef pixelBuffer, size_t planeId = 0);

} // namespace snap::rhi::interop::apple

#endif // SNAP_RHI_OS_APPLE()
