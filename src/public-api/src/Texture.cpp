#include "snap/rhi/Texture.hpp"
#include "snap/rhi/Common.h"
#include "snap/rhi/TextureInterop.h"
#include <algorithm>

namespace {
} // unnamed namespace

namespace snap::rhi {
Texture::Texture(Device* device, const TextureCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::Texture),
      info(info),
      viewInfo({.viewInfo = defaultTextureViewInfo(info), .texture = nullptr}) {}

Texture::Texture(Device* device, const TextureCreateInfo& info, const TextureViewCreateInfo& view)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::Texture), info(info), viewInfo(view) {}

Texture::Texture(Device* device, const std::shared_ptr<snap::rhi::TextureInterop>& textureInterop)
    : Texture(device, textureInterop->getTextureCreateInfo()) {
    this->textureInterop = textureInterop;
}

uint64_t Texture::getGPUMemoryUsage() const {
    const uint64_t sampleCount =
        info.sampleCount == snap::rhi::SampleCount::Undefined ? 1u : static_cast<uint32_t>(info.sampleCount);

    uint64_t textureSize = 0;
    for (uint32_t mipLevel = 0; mipLevel < std::max(1u, info.mipLevels); ++mipLevel) {
        const snap::rhi::Extent3D mipSize = snap::rhi::getTexSizeForMip(info.size, info.textureType, mipLevel);
        textureSize += snap::rhi::bytesPerSlice(mipSize.width, mipSize.height, info.format) * mipSize.depth;
    }

    return textureSize * sampleCount;
}
} // namespace snap::rhi
