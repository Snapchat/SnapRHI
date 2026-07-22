#pragma once

#include "snap/rhi/common/OS.h"

#if SNAP_RHI_OS_APPLE()

#include "snap/rhi/backend/common/TextureInterop.h"

#include <CoreVideo/CoreVideo.h>

namespace snap::rhi::interop::apple {

/**
 * @brief Apple-specific TextureInterop interface for CVPixelBuffer-backed textures.
 *
 * On Apple platforms, texture interop is backed by CVPixelBuffer which enables
 * zero-copy sharing between Metal, OpenGL, and CPU via IOSurface.
 *
 * Cast your TextureInterop to this type to access Apple-specific functionality:
 * @code
 * auto* appleInterop = static_cast<snap::rhi::interop::apple::TextureInterop*>(textureInterop.get());
 * CVPixelBufferRef pixelBuffer = appleInterop->getPixelBuffer();
 * @endcode
 */
class TextureInterop : public virtual snap::rhi::backend::common::TextureInterop {
public:
    /**
     * @brief Returns the underlying CVPixelBufferRef.
     *
     * The returned CVPixelBufferRef is owned by this TextureInterop and remains
     * valid for the lifetime of this object. The caller should not release it.
     *
     * @return The CVPixelBufferRef backing this texture interop.
     */
    [[nodiscard]] virtual CVPixelBufferRef getPixelBuffer() const noexcept = 0;
};

} // namespace snap::rhi::interop::apple

#endif // SNAP_RHI_OS_APPLE()
