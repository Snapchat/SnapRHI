#pragma once

#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/backend/common/CommandBuffer.h"
#include "snap/rhi/backend/common/Utils.hpp"
#include "snap/rhi/backend/common/ValidationLayer.hpp"

#include <span>

namespace snap::rhi::backend::common {

inline void onEncoderBegin(CommandBuffer* commandBuffer,
                           const ValidationLayer& validationLayer,
                           EncodingType expectedType) noexcept {
    SNAP_RHI_VALIDATE(validationLayer,
                      commandBuffer->isEncodingTypeOneOf({EncodingType::None}),
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[onBeginEncoding] prior encoders should be closed before beginning a new encoding.");
    commandBuffer->onEncoderBegin(expectedType);
}

inline void onEncoderEnd(CommandBuffer* commandBuffer,
                         const ValidationLayer& validationLayer,
                         EncodingType expectedType) noexcept {
    SNAP_RHI_VALIDATE(validationLayer,
                      commandBuffer->isEncodingTypeOneOf({expectedType}),
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[onEndEncoding] active encoder kind does not match the encoder being closed.");
    commandBuffer->onEncoderEnd();
}

SNAP_RHI_ALWAYS_INLINE bool validateDescriptorSetBindings(const ValidationLayer& validationLayer,
                                                          uint32_t firstBinding,
                                                          snap::rhi::PipelineLayout* pipelineLayout,
                                                          std::span<snap::rhi::DescriptorSet* const> descriptorSets,
                                                          std::span<const uint32_t> dynamicOffsets) {
    if constexpr (!ValidationLayer::isValidationCompiled(snap::rhi::ReportLevel::Error,
                                                         snap::rhi::ValidationTag::CommandBufferOp)) {
        return true;
    }

    const bool hasPipelineLayout = pipelineLayout != nullptr;
    SNAP_RHI_VALIDATE(validationLayer,
                      hasPipelineLayout,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[bindDescriptorSets] pipelineLayout must not be null");
    if (!hasPipelineLayout) {
        return false;
    }

    const auto& setLayouts = pipelineLayout->getCreateInfo().setLayouts;
    const bool rangeFitsAPI = firstBinding <= snap::rhi::SupportedLimit::MaxBoundDescriptorSets &&
                              descriptorSets.size() <= snap::rhi::SupportedLimit::MaxBoundDescriptorSets - firstBinding;
    const bool rangeFitsLayout =
        firstBinding <= setLayouts.size() && descriptorSets.size() <= setLayouts.size() - firstBinding;
    SNAP_RHI_VALIDATE(validationLayer,
                      rangeFitsAPI && rangeFitsLayout,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[bindDescriptorSets] descriptor set range [%u, %zu) exceeds the pipeline layout or API limit",
                      firstBinding,
                      static_cast<size_t>(firstBinding) + descriptorSets.size());
    if (!rangeFitsAPI || !rangeFitsLayout) {
        return false;
    }

    size_t expectedDynamicOffsetCount = 0;
    bool valid = true;
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        auto* descriptorSet = descriptorSets[i];
        const bool hasDescriptorSet = descriptorSet != nullptr;
        SNAP_RHI_VALIDATE(validationLayer,
                          hasDescriptorSet,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[bindDescriptorSets] descriptorSets[%zu] must not be null",
                          i);
        if (!hasDescriptorSet) {
            valid = false;
            continue;
        }

        auto* expectedLayout = setLayouts[firstBinding + i];
        auto* actualLayout = descriptorSet->getCreateInfo().descriptorSetLayout;
        const bool compatible = descriptorSet->getDevice() == pipelineLayout->getDevice() &&
                                expectedLayout != nullptr && actualLayout != nullptr &&
                                expectedLayout->getCreateInfo().bindings == actualLayout->getCreateInfo().bindings;
        SNAP_RHI_VALIDATE(validationLayer,
                          compatible,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[bindDescriptorSets] descriptorSets[%zu] is incompatible with pipeline layout slot %zu",
                          i,
                          static_cast<size_t>(firstBinding) + i);
        valid = valid && compatible;

        const size_t setDynamicOffsetCount = countDynamicDescriptors(actualLayout, descriptorSet);
        SNAP_RHI_VALIDATE(validationLayer,
                          setDynamicOffsetCount <= snap::rhi::MaxDynamicOffsetsPerDescriptorSet,
                          snap::rhi::ReportLevel::Error,
                          snap::rhi::ValidationTag::CommandBufferOp,
                          "[bindDescriptorSets] descriptorSets[%zu] requires %zu dynamic offsets; the limit is %u",
                          i,
                          setDynamicOffsetCount,
                          snap::rhi::MaxDynamicOffsetsPerDescriptorSet);
        valid = valid && setDynamicOffsetCount <= snap::rhi::MaxDynamicOffsetsPerDescriptorSet;
        expectedDynamicOffsetCount += setDynamicOffsetCount;
    }

    const bool dynamicOffsetCountMatches = dynamicOffsets.size() == expectedDynamicOffsetCount;
    SNAP_RHI_VALIDATE(validationLayer,
                      dynamicOffsetCountMatches,
                      snap::rhi::ReportLevel::Error,
                      snap::rhi::ValidationTag::CommandBufferOp,
                      "[bindDescriptorSets] received %zu dynamic offsets, expected %zu",
                      dynamicOffsets.size(),
                      expectedDynamicOffsetCount);
    return valid && dynamicOffsetCountMatches;
}

} // namespace snap::rhi::backend::common
