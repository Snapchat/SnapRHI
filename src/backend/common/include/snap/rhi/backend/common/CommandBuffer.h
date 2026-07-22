#pragma once

#include "snap/rhi/CommandPool.hpp"
#include "snap/rhi/Texture.hpp"
#include <snap/rhi/CommandBuffer.hpp>
#include <snap/rhi/backend/common/Device.hpp>
#include <snap/rhi/backend/common/ResourceResidencySet.h>
#include <snap/rhi/backend/common/ValidationLayer.hpp>

#include <algorithm>
#include <cassert>
#include <span>
#include <vector>

namespace snap::rhi {
class TextureInterop;
} // namespace snap::rhi

namespace snap::rhi::backend::common {
class CommandBuffer : public snap::rhi::CommandBuffer {
public:
    CommandBuffer(Device* device, const snap::rhi::CommandBufferCreateInfo& info)
        : snap::rhi::CommandBuffer(device, info),
          descriptorPoolResourceResidencySet(device, retentionModeOf(info)),
          resourceResidencySet(device, retentionModeOf(info)),
          unretainedResources_(retentionModeOf(info) == ResourceResidencySet::RetentionMode::ObserveReferences) {
        descriptorPoolResourceResidencySet.reserve(InitialDescriptorPoolCapacity);
        resourceResidencySet.reserve(InitialResourceCapacity);
        interopTextures_.reserve(InitialInteropTextureCapacity);
    }
    ~CommandBuffer() override {
        assert(isEncodingTypeOneOf({EncodingType::None}));
    }

    [[nodiscard]] CommandBufferStatus getStatusImpl() const noexcept {
        return status_;
    }

    [[nodiscard]] EncodingType getEncodingTypeImpl() const noexcept {
        return encodingType_;
    }

    [[nodiscard]] bool isStatusOneOf(std::initializer_list<CommandBufferStatus> statuses) const noexcept {
        return std::find(statuses.begin(), statuses.end(), getStatusImpl()) != statuses.end();
    }

    [[nodiscard]] bool isEncodingTypeOneOf(std::initializer_list<EncodingType> types) const noexcept {
        return std::find(types.begin(), types.end(), getEncodingTypeImpl()) != types.end();
    }

    /// @brief Resets the command buffer to its initial state.
    void onReset(const snap::rhi::CommandBufferCreateInfo& info) noexcept {
        interopTextures_.clear();

        this->info = info;
        /*
         * Mirror the member destruction order (see the member declaration comment): descriptor sets retained by
         * resourceResidencySet may release storage back to their pools on destruction, so the descriptor pools must
         * be released last.
         */
        const auto retentionMode = retentionModeOf(info);
        resourceResidencySet.reset(retentionMode);
        descriptorPoolResourceResidencySet.reset(retentionMode);
        unretainedResources_ = retentionMode == ResourceResidencySet::RetentionMode::ObserveReferences;

        // Resetting is legal from any status — including Recording, when a recorded-but-unsubmitted buffer is
        // discarded — as long as no encoder is open.
        assert(isEncodingTypeOneOf({EncodingType::None}));
        status_ = CommandBufferStatus::Initial;
    }

    [[nodiscard]] bool validateResetForReuse() const {
        if constexpr (ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                            snap::rhi::ValidationTag::CommandBufferOp)) {
            const bool noOpenEncoder = isEncodingTypeOneOf({EncodingType::None});
            SNAP_RHI_VALIDATE(snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::Device>(device)
                                  ->getValidationLayer(),
                              noOpenEncoder,
                              snap::rhi::ReportLevel::Error,
                              snap::rhi::ValidationTag::CommandBufferOp,
                              "[CommandBuffer::reset] all encoders must be ended before resetting");
            return noOpenEncoder;
        }
        return true;
    }

    /**
     * @brief Validates an individual `CommandBuffer::reset()`: no open encoder, and the owning pool must permit it
     * via `CommandPoolCreateFlags::AllowCommandBufferReset`. Pool-wide reset is not subject to the flag.
     * @return Whether the reset may proceed.
     */
    [[nodiscard]] bool validateIndividualReset() const {
        if constexpr (ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                            snap::rhi::ValidationTag::CommandBufferOp)) {
            if (!validateResetForReuse()) {
                return false;
            }
        }
        const bool allowed = snap::rhi::hasFlags(info.commandPool->getCreateInfo().commandPoolCreateFlags,
                                                 snap::rhi::CommandPoolCreateFlags::AllowCommandBufferReset);
        SNAP_RHI_VALIDATE(
            snap::rhi::backend::common::smart_cast<snap::rhi::backend::common::Device>(device)->getValidationLayer(),
            allowed,
            snap::rhi::ReportLevel::Error,
            snap::rhi::ValidationTag::CommandBufferOp,
            "[CommandBuffer::reset] the owning pool was created without "
            "CommandPoolCreateFlags::AllowCommandBufferReset");
        return allowed;
    }

    void onSubmitted() noexcept {
        assert(isEncodingTypeOneOf({EncodingType::None}));
        status_ = CommandBufferStatus::Submitted;
    }

    void onSubmitted(const ValidationLayer& validationLayer) noexcept {
        SNAP_RHI_VALIDATE(validationLayer,
                          isEncodingTypeOneOf({EncodingType::None}),
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[onSubmitted] prior encoders should be closed before submitting the command buffer");
        return onSubmitted();
    }

    void onEncoderBegin(EncodingType type) noexcept {
        assert(isStatusOneOf({CommandBufferStatus::Initial, CommandBufferStatus::Recording}));
        status_ = CommandBufferStatus::Recording;
        assert(isEncodingTypeOneOf({EncodingType::None}));
        encodingType_ = type;
    }

    void onEncoderEnd() noexcept {
        assert(isEncodingTypeOneOf({EncodingType::Blit, EncodingType::Render, EncodingType::Compute}));
        encodingType_ = EncodingType::None;
    }

    SNAP_RHI_ALWAYS_INLINE void preserveInteropTextures(std::span<snap::rhi::TextureInterop* const> textures) noexcept {
        if (textures.empty()) {
            return;
        }

        for (auto* texture : textures) {
            if (std::find(interopTextures_.begin(), interopTextures_.end(), texture) == interopTextures_.end()) {
                interopTextures_.push_back(texture);
            }
        }
    }

    SNAP_RHI_ALWAYS_INLINE void tryPreserveInteropTexture(snap::rhi::Texture* texture) noexcept {
        if (!texture) {
            return;
        }

        const auto& textureInterop = texture->getTextureInterop();
        if (textureInterop && std::find(interopTextures_.begin(), interopTextures_.end(), textureInterop.get()) ==
                                  interopTextures_.end()) {
            interopTextures_.push_back(textureInterop.get());
        }
    }

    SNAP_RHI_ALWAYS_INLINE const std::vector<snap::rhi::TextureInterop*>& getInteropTextures() const noexcept {
        return interopTextures_;
    }

#if SNAP_RHI_ENABLE_SLOW_VALIDATIONS()
    [[nodiscard]] ResourceLifetimeSnapshot captureResourceLifetimeSnapshot() const {
        ResourceLifetimeSnapshot snapshot;
        descriptorPoolResourceResidencySet.appendResourceLifetimeSnapshot(snapshot);
        resourceResidencySet.appendResourceLifetimeSnapshot(snapshot);
        return snapshot;
    }
#endif

    [[nodiscard]] bool usesUnretainedResources() const noexcept {
        return unretainedResources_;
    }

    /// CPU storage owned and accounted by the command pool rather than by a live logical command buffer.
    [[nodiscard]] uint64_t getPooledCPUMemoryUsage() const noexcept {
        return 0;
    }

    snap::rhi::backend::common::ResourceResidencySet& getResourceResidencySet() {
        return resourceResidencySet;
    }

    snap::rhi::backend::common::ResourceResidencySet& getDescriptorPoolResourceResidencySet() {
        return descriptorPoolResourceResidencySet;
    }

protected:
    // resourceResidencySet may own descriptor sets that return storage to their pools during destruction, so the
    // descriptor-pool set is declared first and destroyed last.
    snap::rhi::backend::common::ResourceResidencySet descriptorPoolResourceResidencySet;
    snap::rhi::backend::common::ResourceResidencySet resourceResidencySet;

private:
    static constexpr size_t InitialDescriptorPoolCapacity = 8;
    static constexpr size_t InitialResourceCapacity = 64;
    static constexpr size_t InitialInteropTextureCapacity = 8;

    static ResourceResidencySet::RetentionMode retentionModeOf(
        const snap::rhi::CommandBufferCreateInfo& info) noexcept {
        return info.commandPool && snap::rhi::hasFlags(info.commandPool->getCreateInfo().commandPoolCreateFlags,
                                                       snap::rhi::CommandPoolCreateFlags::UnretainedResources) ?
                   ResourceResidencySet::RetentionMode::ObserveReferences :
                   ResourceResidencySet::RetentionMode::RetainReferences;
    }

    /// @brief Partially implements the snap::rhi::CommandBuffer interface.
    /// @see getStatusImpl() for querying the command buffer status, do not use this virtual function.
    [[nodiscard]] CommandBufferStatus getStatus() const final {
        return getStatusImpl();
    }

private:
    CommandBufferStatus status_ = CommandBufferStatus::Initial;
    EncodingType encodingType_ = EncodingType::None;
    bool unretainedResources_ = false;

    std::vector<snap::rhi::TextureInterop*> interopTextures_;
};

SNAP_RHI_ALWAYS_INLINE bool requiresSubmissionTracking(std::span<snap::rhi::CommandBuffer* const> buffers) noexcept {
    if constexpr (SNAP_RHI_ENABLE_SLOW_VALIDATIONS()) {
        return !buffers.empty();
    } else {
        for (auto* buffer : buffers) {
            if (!smart_cast<CommandBuffer>(buffer)->usesUnretainedResources()) {
                return true;
            }
        }
        return false;
    }
}
} // namespace snap::rhi::backend::common
