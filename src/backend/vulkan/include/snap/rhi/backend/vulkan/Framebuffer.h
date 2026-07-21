#pragma once

#include "snap/rhi/Framebuffer.hpp"
#include "snap/rhi/FramebufferCreateInfo.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/backend/vulkan/vulkan.h"
#include "snap/rhi/common/inplace_vector.h"

namespace snap::rhi {
class DeviceChild;
} // namespace snap::rhi

namespace snap::rhi::backend::vulkan {
class Device;
class Texture;

class Framebuffer final : public snap::rhi::Framebuffer {
public:
    explicit Framebuffer(Device* device, const snap::rhi::FramebufferCreateInfo& info);
    ~Framebuffer() final;

    void setDebugLabel(std::string_view label) override;

    VkFramebuffer getFramebuffer() const {
        return framebuffer;
    }

    /// Raw pointers to the attachment textures, in the order supplied at construction. Used by
    /// `RenderCommandEncoder::beginEncoding` to retain each attachment for the duration of the command buffer.
    [[nodiscard]] const snap::rhi::common::inplace_vector<snap::rhi::DeviceChild*, snap::rhi::MaxAttachments>&
    getAttachmentTrackables() const {
        return attachmentTrackables;
    }

private:
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;

    snap::rhi::common::inplace_vector<snap::rhi::DeviceChild*, snap::rhi::MaxAttachments> attachmentTrackables;
};
} // namespace snap::rhi::backend::vulkan
