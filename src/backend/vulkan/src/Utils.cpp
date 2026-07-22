#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/Common.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Texture.h"
#include "snap/rhi/common/Throw.h"
#include <algorithm>
#include <string>

namespace snap::rhi::backend::vulkan {
VkFormat toVkFormat(const snap::rhi::PixelFormat format) {
    switch (format) {
        case snap::rhi::PixelFormat::Undefined:
            return VK_FORMAT_UNDEFINED;

        case snap::rhi::PixelFormat::R8Unorm:
            return VK_FORMAT_R8_UNORM;
        case snap::rhi::PixelFormat::R8G8Unorm:
            return VK_FORMAT_R8G8_UNORM;
        case snap::rhi::PixelFormat::R8G8B8Unorm:
            return VK_FORMAT_R8G8B8_UNORM;
        case snap::rhi::PixelFormat::R8G8B8A8Unorm:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case snap::rhi::PixelFormat::R16Unorm:
            return VK_FORMAT_R16_UNORM;
        case snap::rhi::PixelFormat::R16G16Unorm:
            return VK_FORMAT_R16G16_UNORM;
        case snap::rhi::PixelFormat::R16G16B16A16Unorm:
            return VK_FORMAT_R16G16B16A16_UNORM;

        case snap::rhi::PixelFormat::R8Snorm:
            return VK_FORMAT_R8_SNORM;
        case snap::rhi::PixelFormat::R8G8Snorm:
            return VK_FORMAT_R8G8_SNORM;
        case snap::rhi::PixelFormat::R8G8B8A8Snorm:
            return VK_FORMAT_R8G8B8A8_SNORM;
        case snap::rhi::PixelFormat::R16Snorm:
            return VK_FORMAT_R16_SNORM;
        case snap::rhi::PixelFormat::R16G16Snorm:
            return VK_FORMAT_R16G16_SNORM;
        case snap::rhi::PixelFormat::R16G16B16A16Snorm:
            return VK_FORMAT_R16G16B16A16_SNORM;

        case snap::rhi::PixelFormat::R8Uint:
            return VK_FORMAT_R8_UINT;
        case snap::rhi::PixelFormat::R8G8Uint:
            return VK_FORMAT_R8G8_UINT;
        case snap::rhi::PixelFormat::R8G8B8A8Uint:
            return VK_FORMAT_R8G8B8A8_UINT;
        case snap::rhi::PixelFormat::R16Uint:
            return VK_FORMAT_R16_UINT;
        case snap::rhi::PixelFormat::R16G16Uint:
            return VK_FORMAT_R16G16_UINT;
        case snap::rhi::PixelFormat::R16G16B16A16Uint:
            return VK_FORMAT_R16G16B16A16_UINT;
        case snap::rhi::PixelFormat::R32Uint:
            return VK_FORMAT_R32_UINT;
        case snap::rhi::PixelFormat::R32G32Uint:
            return VK_FORMAT_R32G32_UINT;
        case snap::rhi::PixelFormat::R32G32B32A32Uint:
            return VK_FORMAT_R32G32B32A32_UINT;

        case snap::rhi::PixelFormat::R8Sint:
            return VK_FORMAT_R8_SINT;
        case snap::rhi::PixelFormat::R8G8Sint:
            return VK_FORMAT_R8G8_SINT;
        case snap::rhi::PixelFormat::R8G8B8A8Sint:
            return VK_FORMAT_R8G8B8A8_SINT;
        case snap::rhi::PixelFormat::R16Sint:
            return VK_FORMAT_R16_SINT;
        case snap::rhi::PixelFormat::R16G16Sint:
            return VK_FORMAT_R16G16_SINT;
        case snap::rhi::PixelFormat::R16G16B16A16Sint:
            return VK_FORMAT_R16G16B16A16_SINT;
        case snap::rhi::PixelFormat::R32Sint:
            return VK_FORMAT_R32_SINT;
        case snap::rhi::PixelFormat::R32G32Sint:
            return VK_FORMAT_R32G32_SINT;
        case snap::rhi::PixelFormat::R32G32B32A32Sint:
            return VK_FORMAT_R32G32B32A32_SINT;

        case snap::rhi::PixelFormat::R16Float:
            return VK_FORMAT_R16_SFLOAT;
        case snap::rhi::PixelFormat::R16G16Float:
            return VK_FORMAT_R16G16_SFLOAT;
        case snap::rhi::PixelFormat::R16G16B16A16Float:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case snap::rhi::PixelFormat::R32Float:
            return VK_FORMAT_R32_SFLOAT;
        case snap::rhi::PixelFormat::R32G32Float:
            return VK_FORMAT_R32G32_SFLOAT;
        case snap::rhi::PixelFormat::R32G32B32A32Float:
            return VK_FORMAT_R32G32B32A32_SFLOAT;

        case snap::rhi::PixelFormat::Grayscale:
            return VK_FORMAT_R8_UNORM;
        case snap::rhi::PixelFormat::B8G8R8A8Unorm:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case snap::rhi::PixelFormat::R8G8B8A8Srgb:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case snap::rhi::PixelFormat::R10G10B10A2Unorm:
            // `VK_FORMAT_A2B10G10R10_UNORM_PACK32` specifies a four-component, 32-bit packed
            // unsigned normalized format that has a 2-bit A component in bits 30..31, a 10-bit B
            // component in bits 20..29, a 10-bit G component in bits 10..19, and a 10-bit R
            // component in bits 0..9. This matches the bit layout of `R10G10B10A2Unorm` (R in
            // the low bits). `VK_FORMAT_A2R10G10B10_*` has R and B swapped relative to that
            // layout — Vulkan's naming reads high-to-low components, not low-to-high.
            return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        case snap::rhi::PixelFormat::R10G10B10A2Uint:
            // `VK_FORMAT_A2B10G10R10_UINT_PACK32` specifies a four-component, 32-bit packed
            // unsigned integer format that has a 2-bit A component in bits 30..31, a 10-bit B
            // component in bits 20..29, a 10-bit G component in bits 10..19, and a 10-bit R
            // component in bits 0..9. Same bit layout as the UNORM variant above.
            return VK_FORMAT_A2B10G10R10_UINT_PACK32;
        case snap::rhi::PixelFormat::R11G11B10Float:
            return VK_FORMAT_B10G11R11_UFLOAT_PACK32;

        case snap::rhi::PixelFormat::Depth16Unorm:
            return VK_FORMAT_D16_UNORM;
        case snap::rhi::PixelFormat::DepthFloat:
            return VK_FORMAT_D32_SFLOAT;
        case snap::rhi::PixelFormat::DepthStencil:
            return VK_FORMAT_D32_SFLOAT_S8_UINT;

        case snap::rhi::PixelFormat::ETC_R8G8B8_Unorm:
            return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8_Unorm:
            return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8A1_Unorm:
            return VK_FORMAT_ETC2_R8G8B8A1_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8A8_Unorm:
            return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8_sRGB:
            return VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8A1_sRGB:
            return VK_FORMAT_ETC2_R8G8B8A1_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ETC2_R8G8B8A8_sRGB:
            return VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_4x4_Unorm:
            return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_4x4_sRGB:
            return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_5x4_Unorm:
            return VK_FORMAT_ASTC_5x4_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_5x4_sRGB:
            return VK_FORMAT_ASTC_5x4_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_5x5_Unorm:
            return VK_FORMAT_ASTC_5x5_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_5x5_sRGB:
            return VK_FORMAT_ASTC_5x5_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_6x5_Unorm:
            return VK_FORMAT_ASTC_6x5_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_6x5_sRGB:
            return VK_FORMAT_ASTC_6x5_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_6x6_Unorm:
            return VK_FORMAT_ASTC_6x6_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_6x6_sRGB:
            return VK_FORMAT_ASTC_6x6_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x5_Unorm:
            return VK_FORMAT_ASTC_8x5_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x5_sRGB:
            return VK_FORMAT_ASTC_8x5_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x6_Unorm:
            return VK_FORMAT_ASTC_8x6_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x6_sRGB:
            return VK_FORMAT_ASTC_8x6_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x8_Unorm:
            return VK_FORMAT_ASTC_8x8_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_8x8_sRGB:
            return VK_FORMAT_ASTC_8x8_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x5_Unorm:
            return VK_FORMAT_ASTC_10x5_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x5_sRGB:
            return VK_FORMAT_ASTC_10x5_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x6_Unorm:
            return VK_FORMAT_ASTC_10x6_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x6_sRGB:
            return VK_FORMAT_ASTC_10x6_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x8_Unorm:
            return VK_FORMAT_ASTC_10x8_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x8_sRGB:
            return VK_FORMAT_ASTC_10x8_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x10_Unorm:
            return VK_FORMAT_ASTC_10x10_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_10x10_sRGB:
            return VK_FORMAT_ASTC_10x10_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_12x10_Unorm:
            return VK_FORMAT_ASTC_12x10_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_12x10_sRGB:
            return VK_FORMAT_ASTC_12x10_SRGB_BLOCK;
        case snap::rhi::PixelFormat::ASTC_12x12_Unorm:
            return VK_FORMAT_ASTC_12x12_UNORM_BLOCK;
        case snap::rhi::PixelFormat::ASTC_12x12_sRGB:
            return VK_FORMAT_ASTC_12x12_SRGB_BLOCK;

        case snap::rhi::PixelFormat::BC3_sRGBA:
            return VK_FORMAT_BC3_SRGB_BLOCK;
        case snap::rhi::PixelFormat::BC3_RGBA:
            return VK_FORMAT_BC3_UNORM_BLOCK;
        case snap::rhi::PixelFormat::BC7_sRGBA:
            return VK_FORMAT_BC7_SRGB_BLOCK;
        case snap::rhi::PixelFormat::BC7_RGBA:
            return VK_FORMAT_BC7_UNORM_BLOCK;

        default:
            snap::rhi::common::throwException("[getFormat] unsupported image format");
    }
}

uint32_t getArraySize(const snap::rhi::TextureType textureType, const snap::rhi::Extent3D& extent3D) {
    switch (textureType) {
        case snap::rhi::TextureType::Texture2D:
            return 1;

        case snap::rhi::TextureType::Texture2DArray:
            return extent3D.depth;

        case snap::rhi::TextureType::TextureCubemap:
            return extent3D.depth * 6;

        case snap::rhi::TextureType::Texture3D:
            return 1;

        default:
            snap::rhi::common::throwException("[getImageType] unsupported image type");
    }
}

uint32_t getBaseArrayLayer(const snap::rhi::TextureType textureType, const uint32_t z) {
    if (textureType == snap::rhi::TextureType::Texture3D) {
        return 0;
    }

    return z;
}

uint32_t getLayerCount(const snap::rhi::TextureType textureType, const uint32_t depth) {
    if (textureType == snap::rhi::TextureType::Texture3D) {
        return 1;
    }

    return depth;
}

int32_t getImageOffsetZ(const snap::rhi::TextureType textureType, const uint32_t z) {
    if (textureType == snap::rhi::TextureType::Texture3D) {
        return static_cast<int32_t>(z);
    }

    return 0;
}

uint32_t getImageExtentDepth(const snap::rhi::TextureType textureType, const uint32_t depth) {
    if (textureType == snap::rhi::TextureType::Texture3D) {
        return depth;
    }

    return 1;
}

VkImageAspectFlags getImageAspectFlags(const snap::rhi::PixelFormat format) {
    VkImageAspectFlags aspectMask = 0;

    if (hasDepthAspect(format)) {
        aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
    }

    if (hasStencilAspect(format)) {
        aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    if (!aspectMask) {
        aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    }

    return aspectMask;
}

namespace {
constexpr auto kShaderStageMap = std::to_array<std::pair<snap::rhi::ShaderStageBits, VkShaderStageFlagBits>>({
    {snap::rhi::ShaderStageBits::VertexShaderBit, VK_SHADER_STAGE_VERTEX_BIT},
    {snap::rhi::ShaderStageBits::FragmentShaderBit, VK_SHADER_STAGE_FRAGMENT_BIT},
    {snap::rhi::ShaderStageBits::ComputeShaderBit, VK_SHADER_STAGE_COMPUTE_BIT},
});
} // namespace

VkShaderStageFlags getShaderStageFlags(const snap::rhi::ShaderStageBits bits) {
    return toVkFlags<kShaderStageMap>(bits);
}

VkShaderStageFlagBits getShaderStageFlags(const snap::rhi::ShaderStage stage) {
    switch (stage) {
        case snap::rhi::ShaderStage::Vertex:
            return VK_SHADER_STAGE_VERTEX_BIT;

        case snap::rhi::ShaderStage::Fragment:
            return VK_SHADER_STAGE_FRAGMENT_BIT;

        case snap::rhi::ShaderStage::Compute:
            return VK_SHADER_STAGE_COMPUTE_BIT;

        default:
            assert(false);
            return static_cast<VkShaderStageFlagBits>(0);
    }
}

uint32_t getDataSize(const snap::rhi::SpecializationConstantFormat format) {
    switch (format) {
        /**
         * If the specialization constant is of type boolean, size must be the byte size of VkBool32
         * (https://docs.vulkan.org/spec/latest/chapters/pipelines.html#VUID-VkSpecializationMapEntry-constantID-00776)
         */
        case snap::rhi::SpecializationConstantFormat::Bool32:
            return sizeof(VkBool32);

        case snap::rhi::SpecializationConstantFormat::Float:
        case snap::rhi::SpecializationConstantFormat::Int32:
        case snap::rhi::SpecializationConstantFormat::UInt32:
            return 4;

        default:
            assert(false);
            return 0;
    }
}

VkDescriptorType getDescriptorType(const snap::rhi::DescriptorType type) {
    static constexpr std::array<VkDescriptorType, static_cast<size_t>(snap::rhi::DescriptorType::Count)> kTable = {
        VK_DESCRIPTOR_TYPE_MAX_ENUM,
        VK_DESCRIPTOR_TYPE_SAMPLER,
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,
    };
    const auto idx = static_cast<size_t>(type);
    if (idx < kTable.size() && kTable[idx] != VK_DESCRIPTOR_TYPE_MAX_ENUM) {
        return kTable[idx];
    }
    snap::rhi::common::throwException("[convertToVkDescriptorType] invalid DescriptorType: " +
                                      std::to_string(static_cast<uint32_t>(type)));
}

VkFilter toVkFilter(const snap::rhi::SamplerMinMagFilter filter) {
    static constexpr std::array<VkFilter, static_cast<size_t>(snap::rhi::SamplerMinMagFilter::Count)> kTable = {
        VK_FILTER_NEAREST,
        VK_FILTER_LINEAR,
    };
    const auto idx = static_cast<size_t>(filter);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkFilter] invalid SamplerMinMagFilter: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkSamplerMipmapMode toVkSamplerMipmapMode(const snap::rhi::SamplerMipFilter filter) {
    switch (filter) {
        case snap::rhi::SamplerMipFilter::Nearest:
            return VK_SAMPLER_MIPMAP_MODE_NEAREST;
        case snap::rhi::SamplerMipFilter::Linear:
            return VK_SAMPLER_MIPMAP_MODE_LINEAR;
        case snap::rhi::SamplerMipFilter::NotMipmapped:
        default:
            snap::rhi::common::throwException("[toVkSamplerMipmapMode] invalid SamplerMipFilter: " +
                                              std::to_string(static_cast<uint32_t>(filter)));
    }
}

VkSamplerAddressMode toVkSamplerAddressMode(const snap::rhi::WrapMode mode) {
    static constexpr std::array<VkSamplerAddressMode, static_cast<size_t>(snap::rhi::WrapMode::Count)> kTable = {
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        VK_SAMPLER_ADDRESS_MODE_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
    };
    const auto idx = static_cast<size_t>(mode);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkSamplerAddressMode] invalid WrapMode: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkCompareOp toVkCompareOp(const snap::rhi::CompareFunction compareFunction) {
    static constexpr std::array<VkCompareOp, static_cast<size_t>(snap::rhi::CompareFunction::Count)> kTable = {
        VK_COMPARE_OP_NEVER,
        VK_COMPARE_OP_LESS,
        VK_COMPARE_OP_EQUAL,
        VK_COMPARE_OP_LESS_OR_EQUAL,
        VK_COMPARE_OP_GREATER,
        VK_COMPARE_OP_NOT_EQUAL,
        VK_COMPARE_OP_GREATER_OR_EQUAL,
        VK_COMPARE_OP_ALWAYS,
    };
    const auto idx = static_cast<size_t>(compareFunction);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkCompareOp] invalid CompareFunction: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkBorderColor toVkBorderColor(const snap::rhi::SamplerBorderColor color) {
    // SamplerBorderColor: TransparentBlack, OpaqueBlack, OpaqueWhite, ClampToZero. `ClampToZero` has
    // no direct Vulkan equivalent and is expected to be normalized to one of the others by the caller
    switch (color) {
        case snap::rhi::SamplerBorderColor::TransparentBlack:
            return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
        case snap::rhi::SamplerBorderColor::OpaqueBlack:
            return VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
        case snap::rhi::SamplerBorderColor::OpaqueWhite:
            return VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        default:
            snap::rhi::common::throwException("[toVkBorderColor] invalid SamplerBorderColor: " +
                                              std::to_string(static_cast<uint32_t>(color)));
    }
}

namespace {
constexpr auto kPipelineStageMap = std::to_array<std::pair<snap::rhi::PipelineStageBits, VkPipelineStageFlagBits>>({
    {snap::rhi::PipelineStageBits::TopOfPipeBit, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT},
    {snap::rhi::PipelineStageBits::VertexInputBit, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT},
    {snap::rhi::PipelineStageBits::VertexShaderBit, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT},
    {snap::rhi::PipelineStageBits::FragmentShaderBit, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT},
    {snap::rhi::PipelineStageBits::EarlyFragmentTestsBit, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT},
    {snap::rhi::PipelineStageBits::LateFragmentTestsBit, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT},
    {snap::rhi::PipelineStageBits::ColorAttachmentOutputBit, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT},
    {snap::rhi::PipelineStageBits::ComputeShaderBit, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT},
    {snap::rhi::PipelineStageBits::TransferBit, VK_PIPELINE_STAGE_TRANSFER_BIT},
    {snap::rhi::PipelineStageBits::BottomOfPipeBit, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT},
    {snap::rhi::PipelineStageBits::HostBit, VK_PIPELINE_STAGE_HOST_BIT},
    {snap::rhi::PipelineStageBits::AllGraphicsBit, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT},
    {snap::rhi::PipelineStageBits::AllCommandsBit, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT},
    {snap::rhi::PipelineStageBits::DrawIndirectBit, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT},
});
} // namespace

VkPipelineStageFlags toVkPipelineStageFlags(const snap::rhi::PipelineStageBits bits) {
    return toVkFlags<kPipelineStageMap>(bits);
}

VkSampleCountFlagBits toVkSampleCountFlagBits(const snap::rhi::SampleCount sampleCount) {
    switch (sampleCount) {
        case snap::rhi::SampleCount::Count1:
            return VK_SAMPLE_COUNT_1_BIT;
        case snap::rhi::SampleCount::Count2:
            return VK_SAMPLE_COUNT_2_BIT;
        case snap::rhi::SampleCount::Count4:
            return VK_SAMPLE_COUNT_4_BIT;
        case snap::rhi::SampleCount::Count8:
            return VK_SAMPLE_COUNT_8_BIT;
        case snap::rhi::SampleCount::Count16:
            return VK_SAMPLE_COUNT_16_BIT;
        case snap::rhi::SampleCount::Count32:
            return VK_SAMPLE_COUNT_32_BIT;
        case snap::rhi::SampleCount::Count64:
            return VK_SAMPLE_COUNT_64_BIT;
        default:
            snap::rhi::common::throwException("[getSampleCount] unsupported sample count");
    }
}

VkAttachmentLoadOp toVkAttachmentLoadOp(const snap::rhi::AttachmentLoadOp loadOp) {
    static constexpr std::array<VkAttachmentLoadOp, static_cast<size_t>(snap::rhi::AttachmentLoadOp::Count)> kTable = {
        VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        VK_ATTACHMENT_LOAD_OP_LOAD,
        VK_ATTACHMENT_LOAD_OP_CLEAR,
    };
    const auto idx = static_cast<size_t>(loadOp);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkAttachmentLoadOp] invalid AttachmentLoadOp: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkAttachmentStoreOp toVkAttachmentStoreOp(const snap::rhi::AttachmentStoreOp storeOp) {
    static constexpr std::array<VkAttachmentStoreOp, static_cast<size_t>(snap::rhi::AttachmentStoreOp::Count)> kTable =
        {
            VK_ATTACHMENT_STORE_OP_DONT_CARE,
            VK_ATTACHMENT_STORE_OP_STORE,
        };
    const auto idx = static_cast<size_t>(storeOp);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkAttachmentStoreOp] invalid AttachmentStoreOp: " + std::to_string(idx));
    }
    return kTable[idx];
}

namespace {
constexpr auto kAccessMap = std::to_array<std::pair<snap::rhi::AccessFlags, VkAccessFlagBits>>({
    {snap::rhi::AccessFlags::IndexRead, VK_ACCESS_INDEX_READ_BIT},
    {snap::rhi::AccessFlags::VertexAttributeRead, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT},
    {snap::rhi::AccessFlags::UniformRead, VK_ACCESS_UNIFORM_READ_BIT},
    {snap::rhi::AccessFlags::ShaderRead, VK_ACCESS_SHADER_READ_BIT},
    {snap::rhi::AccessFlags::ShaderWrite, VK_ACCESS_SHADER_WRITE_BIT},
    {snap::rhi::AccessFlags::ColorAttachmentRead, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT},
    {snap::rhi::AccessFlags::ColorAttachmentWrite, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT},
    {snap::rhi::AccessFlags::DepthStencilAttachmentRead, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT},
    {snap::rhi::AccessFlags::DepthStencilAttachmentWrite, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT},
    {snap::rhi::AccessFlags::TransferRead, VK_ACCESS_TRANSFER_READ_BIT},
    {snap::rhi::AccessFlags::TransferWrite, VK_ACCESS_TRANSFER_WRITE_BIT},
    {snap::rhi::AccessFlags::HostRead, VK_ACCESS_HOST_READ_BIT},
    {snap::rhi::AccessFlags::HostWrite, VK_ACCESS_HOST_WRITE_BIT},
    {snap::rhi::AccessFlags::MemoryRead, VK_ACCESS_MEMORY_READ_BIT},
    {snap::rhi::AccessFlags::MemoryWrite, VK_ACCESS_MEMORY_WRITE_BIT},
    {snap::rhi::AccessFlags::IndirectCommandRead, VK_ACCESS_INDIRECT_COMMAND_READ_BIT},
});

constexpr auto kDependencyMap = std::to_array<std::pair<snap::rhi::DependencyFlags, VkDependencyFlagBits>>({
    {snap::rhi::DependencyFlags::ByRegion, VK_DEPENDENCY_BY_REGION_BIT},
});

constexpr auto kCommandPoolCreateMap =
    std::to_array<std::pair<snap::rhi::CommandPoolCreateFlags, VkCommandPoolCreateFlagBits>>({
        {snap::rhi::CommandPoolCreateFlags::Transient, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT},
    });

constexpr auto kCommandPoolResetMap =
    std::to_array<std::pair<snap::rhi::CommandPoolCreateFlags, VkCommandPoolResetFlagBits>>({
        {snap::rhi::CommandPoolCreateFlags::Transient, VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT},
    });

constexpr auto kCommandBufferResetMap =
    std::to_array<std::pair<snap::rhi::CommandPoolCreateFlags, VkCommandBufferResetFlagBits>>({
        {snap::rhi::CommandPoolCreateFlags::Transient, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT},
    });
} // namespace

VkAccessFlags toVkAccessFlags(const snap::rhi::AccessFlags bits) {
    return toVkFlags<kAccessMap>(bits);
}

VkDependencyFlags toVkDependencyFlags(const snap::rhi::DependencyFlags bits) {
    return toVkFlags<kDependencyMap>(bits);
}

VkCommandPoolCreateFlags toVkCommandPoolCreateFlags(const snap::rhi::CommandPoolCreateFlags flags) {
    auto result = toVkFlags<kCommandPoolCreateMap>(flags);
    if (shouldEnableNativeCommandBufferReset(flags)) {
        result |= VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    }
    return result;
}

VkCommandPoolResetFlags toVkCommandPoolResetFlags(const snap::rhi::CommandPoolCreateFlags flags) {
    return toVkFlags<kCommandPoolResetMap>(flags);
}

VkCommandBufferResetFlags toVkCommandBufferResetFlags(const snap::rhi::CommandPoolCreateFlags flags) {
    return toVkFlags<kCommandBufferResetMap>(flags);
}

VkImageLayout toVkImageLayout(const snap::rhi::TextureLayout layout) {
    static constexpr std::array<VkImageLayout, static_cast<size_t>(snap::rhi::TextureLayout::Count)> kTable = {
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    };
    const auto idx = static_cast<size_t>(layout);
    return idx < kTable.size() ? kTable[idx] : VK_IMAGE_LAYOUT_UNDEFINED;
}

VkVertexInputRate toVkVertexInputRate(const snap::rhi::VertexInputRate rate) {
    static constexpr std::array<VkVertexInputRate, static_cast<size_t>(snap::rhi::VertexInputRate::Count)> kTable = {
        VK_VERTEX_INPUT_RATE_VERTEX,
        VK_VERTEX_INPUT_RATE_INSTANCE,
        VK_VERTEX_INPUT_RATE_VERTEX,
    };
    const auto idx = static_cast<size_t>(rate);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkVertexInputRate] invalid VertexInputRate: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkFormat toVkFormat(const snap::rhi::VertexAttributeFormat format) {
    switch (format) {
        case snap::rhi::VertexAttributeFormat::Float:
            return VK_FORMAT_R32_SFLOAT;

        case snap::rhi::VertexAttributeFormat::Float2:
            return VK_FORMAT_R32G32_SFLOAT;

        case snap::rhi::VertexAttributeFormat::Float3:
            return VK_FORMAT_R32G32B32_SFLOAT;

        case snap::rhi::VertexAttributeFormat::Float4:
            return VK_FORMAT_R32G32B32A32_SFLOAT;

        case snap::rhi::VertexAttributeFormat::Int:
            return VK_FORMAT_R32_SINT;

        case snap::rhi::VertexAttributeFormat::Int2:
            return VK_FORMAT_R32G32_SINT;

        case snap::rhi::VertexAttributeFormat::Int3:
            return VK_FORMAT_R32G32B32_SINT;

        case snap::rhi::VertexAttributeFormat::Int4:
            return VK_FORMAT_R32G32B32A32_SINT;

        case snap::rhi::VertexAttributeFormat::UInt:
            return VK_FORMAT_R32_UINT;

        case snap::rhi::VertexAttributeFormat::UInt2:
            return VK_FORMAT_R32G32_UINT;

        case snap::rhi::VertexAttributeFormat::UInt3:
            return VK_FORMAT_R32G32B32_UINT;

        case snap::rhi::VertexAttributeFormat::UInt4:
            return VK_FORMAT_R32G32B32A32_UINT;

        case snap::rhi::VertexAttributeFormat::HalfFloat2:
            return VK_FORMAT_R16G16_SFLOAT;
        case snap::rhi::VertexAttributeFormat::HalfFloat3:
            return VK_FORMAT_R16G16B16_SFLOAT;
        case snap::rhi::VertexAttributeFormat::HalfFloat4:
            return VK_FORMAT_R16G16B16A16_SFLOAT;

        case snap::rhi::VertexAttributeFormat::Short2:
            return VK_FORMAT_R16G16_SINT;
        case snap::rhi::VertexAttributeFormat::Short3:
            return VK_FORMAT_R16G16B16_SINT;
        case snap::rhi::VertexAttributeFormat::Short4:
            return VK_FORMAT_R16G16B16A16_SINT;

        case snap::rhi::VertexAttributeFormat::UnsignedShort2:
            return VK_FORMAT_R16G16_UINT;
        case snap::rhi::VertexAttributeFormat::UnsignedShort3:
            return VK_FORMAT_R16G16B16_UINT;
        case snap::rhi::VertexAttributeFormat::UnsignedShort4:
            return VK_FORMAT_R16G16B16A16_UINT;

        case snap::rhi::VertexAttributeFormat::Short2Normalized:
            return VK_FORMAT_R16G16_SNORM;
        case snap::rhi::VertexAttributeFormat::Short3Normalized:
            return VK_FORMAT_R16G16B16_SNORM;
        case snap::rhi::VertexAttributeFormat::Short4Normalized:
            return VK_FORMAT_R16G16B16A16_SNORM;

        case snap::rhi::VertexAttributeFormat::UnsignedShort2Normalized:
            return VK_FORMAT_R16G16_UNORM;
        case snap::rhi::VertexAttributeFormat::UnsignedShort3Normalized:
            return VK_FORMAT_R16G16B16_UNORM;
        case snap::rhi::VertexAttributeFormat::UnsignedShort4Normalized:
            return VK_FORMAT_R16G16B16A16_UNORM;

        case snap::rhi::VertexAttributeFormat::Byte2:
            return VK_FORMAT_R8G8_SINT;
        case snap::rhi::VertexAttributeFormat::Byte3:
            return VK_FORMAT_R8G8B8_SINT;
        case snap::rhi::VertexAttributeFormat::Byte4:
            return VK_FORMAT_R8G8B8A8_SINT;

        case snap::rhi::VertexAttributeFormat::UnsignedByte2:
            return VK_FORMAT_R8G8_UINT;
        case snap::rhi::VertexAttributeFormat::UnsignedByte3:
            return VK_FORMAT_R8G8B8_UINT;
        case snap::rhi::VertexAttributeFormat::UnsignedByte4:
            return VK_FORMAT_R8G8B8A8_UINT;

        case snap::rhi::VertexAttributeFormat::Byte2Normalized:
            return VK_FORMAT_R8G8_SNORM;
        case snap::rhi::VertexAttributeFormat::Byte3Normalized:
            return VK_FORMAT_R8G8B8_SNORM;
        case snap::rhi::VertexAttributeFormat::Byte4Normalized:
            return VK_FORMAT_R8G8B8A8_SNORM;

        case snap::rhi::VertexAttributeFormat::UnsignedByte2Normalized:
            return VK_FORMAT_R8G8_UNORM;
        case snap::rhi::VertexAttributeFormat::UnsignedByte3Normalized:
            return VK_FORMAT_R8G8B8_UNORM;
        case snap::rhi::VertexAttributeFormat::UnsignedByte4Normalized:
            return VK_FORMAT_R8G8B8A8_UNORM;

        default:
            snap::rhi::common::throwException("[toVkFormat] invalid VertexFormat: " +
                                              std::to_string(static_cast<uint32_t>(format)));
    }
}

bool isStripPrimitiveTopology(const snap::rhi::Topology topology) {
    switch (topology) {
        case snap::rhi::Topology::LineStrip:
        case snap::rhi::Topology::TriangleStrip:
            return true;

        case snap::rhi::Topology::Points:
        case snap::rhi::Topology::Lines:
        case snap::rhi::Topology::Triangles:
            return false;

        default:
            snap::rhi::common::throwException("[isStripPrimitiveTopology] invalid Topology: " +
                                              std::to_string(static_cast<uint32_t>(topology)));
    }
}

VkPrimitiveTopology toVkPrimitiveTopology(const snap::rhi::Topology topology) {
    static constexpr std::array<VkPrimitiveTopology, static_cast<size_t>(snap::rhi::Topology::Count)> kTable = {
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
        VK_PRIMITIVE_TOPOLOGY_POINT_LIST,
        VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
        VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,
    };
    const auto idx = static_cast<size_t>(topology);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkPrimitiveTopology] invalid Topology: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkPolygonMode toVkPolygonMode(const snap::rhi::PolygonMode mode) {
    static constexpr std::array<VkPolygonMode, static_cast<size_t>(snap::rhi::PolygonMode::Count)> kTable = {
        VK_POLYGON_MODE_FILL,
        VK_POLYGON_MODE_LINE,
    };
    const auto idx = static_cast<size_t>(mode);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkPolygonMode] invalid PolygonMode: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkCullModeFlags toVkCullModeFlags(const snap::rhi::CullMode mode) {
    static constexpr std::array<VkCullModeFlags, static_cast<size_t>(snap::rhi::CullMode::Count)> kTable = {
        VK_CULL_MODE_BACK_BIT,
        VK_CULL_MODE_FRONT_BIT,
        VK_CULL_MODE_NONE,
    };
    const auto idx = static_cast<size_t>(mode);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkCullModeFlags] invalid CullMode: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkFrontFace toVkFrontFace(const snap::rhi::Winding winding) {
    static constexpr std::array<VkFrontFace, static_cast<size_t>(snap::rhi::Winding::Count)> kTable = {
        VK_FRONT_FACE_COUNTER_CLOCKWISE,
        VK_FRONT_FACE_CLOCKWISE,
    };
    const auto idx = static_cast<size_t>(winding);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkFrontFace] invalid Winding: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkStencilOp toVkStencilOp(const snap::rhi::StencilOp op) {
    static constexpr std::array<VkStencilOp, static_cast<size_t>(snap::rhi::StencilOp::Count)> kTable = {
        VK_STENCIL_OP_KEEP,
        VK_STENCIL_OP_ZERO,
        VK_STENCIL_OP_REPLACE,
        VK_STENCIL_OP_INCREMENT_AND_CLAMP,
        VK_STENCIL_OP_DECREMENT_AND_CLAMP,
        VK_STENCIL_OP_INVERT,
        VK_STENCIL_OP_INCREMENT_AND_WRAP,
        VK_STENCIL_OP_DECREMENT_AND_WRAP,
    };
    const auto idx = static_cast<size_t>(op);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkStencilOp] invalid StencilOp: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkBlendFactor toVkBlendFactor(const snap::rhi::BlendFactor factor) {
    static constexpr std::array<VkBlendFactor, static_cast<size_t>(snap::rhi::BlendFactor::Count)> kTable = {
        VK_BLEND_FACTOR_ZERO,
        VK_BLEND_FACTOR_ONE,
        VK_BLEND_FACTOR_SRC_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
        VK_BLEND_FACTOR_DST_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
        VK_BLEND_FACTOR_SRC_ALPHA,
        VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        VK_BLEND_FACTOR_DST_ALPHA,
        VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
        VK_BLEND_FACTOR_CONSTANT_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR,
        VK_BLEND_FACTOR_CONSTANT_ALPHA,
        VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA,
        VK_BLEND_FACTOR_SRC_ALPHA_SATURATE,
    };
    const auto idx = static_cast<size_t>(factor);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkBlendFactor] invalid BlendFactor: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkBlendOp toVkBlendOp(const snap::rhi::BlendOp operation) {
    static constexpr std::array<VkBlendOp, static_cast<size_t>(snap::rhi::BlendOp::Count)> kTable = {
        VK_BLEND_OP_ADD,
        VK_BLEND_OP_SUBTRACT,
        VK_BLEND_OP_REVERSE_SUBTRACT,
        VK_BLEND_OP_MIN,
        VK_BLEND_OP_MAX,
    };
    const auto idx = static_cast<size_t>(operation);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkBlendOp] invalid BlendOp: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkStencilFaceFlags toVkStencilFaceFlags(const snap::rhi::StencilFace face) {
    static constexpr std::array<VkStencilFaceFlags, 3> kTable = {
        VK_STENCIL_FACE_FRONT_BIT,
        VK_STENCIL_FACE_BACK_BIT,
        VK_STENCIL_FACE_FRONT_AND_BACK,
    };
    const auto idx = static_cast<size_t>(face);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkStencilFaceFlags] invalid StencilFace: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkIndexType toVkIndexType(const snap::rhi::IndexType indexType) {
    switch (indexType) {
        case snap::rhi::IndexType::UInt16:
            return VK_INDEX_TYPE_UINT16;
        case snap::rhi::IndexType::UInt32:
            return VK_INDEX_TYPE_UINT32;
        case snap::rhi::IndexType::UInt8:
            return VK_INDEX_TYPE_UINT8_EXT;
        default:
            snap::rhi::common::throwException("[toVkIndexType] invalid IndexType: " +
                                              std::to_string(static_cast<uint32_t>(indexType)));
    }
}

VkImageCreateFlags toVkImageCreateFlags(snap::rhi::TextureType textureType) {
    if (textureType == snap::rhi::TextureType::TextureCubemap) {
        return VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    }

    return 0;
}

VkImageType toVkImageType(snap::rhi::TextureType textureType) {
    // Texture2D / 2DArray / Cubemap all use VK_IMAGE_TYPE_2D (cubemap is 6 faces of 2D). Texture3D
    // is the only one with a different image type.
    static constexpr std::array<VkImageType, static_cast<size_t>(snap::rhi::TextureType::Count)> kTable = {
        VK_IMAGE_TYPE_2D,
        VK_IMAGE_TYPE_3D,
        VK_IMAGE_TYPE_2D,
        VK_IMAGE_TYPE_2D,
    };
    const auto idx = static_cast<size_t>(textureType);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[toVkImageType] unsupported TextureType: " + std::to_string(idx));
    }
    return kTable[idx];
}

namespace {
constexpr auto kImageUsageMap = std::to_array<std::pair<snap::rhi::TextureUsage, VkImageUsageFlagBits>>({
    {snap::rhi::TextureUsage::Sampled, VK_IMAGE_USAGE_SAMPLED_BIT},
    {snap::rhi::TextureUsage::Storage, VK_IMAGE_USAGE_STORAGE_BIT},
    {snap::rhi::TextureUsage::ColorAttachment, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT},
    {snap::rhi::TextureUsage::DepthStencilAttachment, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT},
    {snap::rhi::TextureUsage::TransferSrc, VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
    {snap::rhi::TextureUsage::TransferDst, VK_IMAGE_USAGE_TRANSFER_DST_BIT},
});
} // namespace

VkImageUsageFlags toVkImageUsageFlags(const snap::rhi::TextureUsage usage) {
    return toVkFlags<kImageUsageMap>(usage);
}

VkComponentSwizzle toVkComponentSwizzle(const snap::rhi::ComponentSwizzle swizzle) {
    static constexpr std::array<VkComponentSwizzle, 6> kTable = {
        VK_COMPONENT_SWIZZLE_ZERO,
        VK_COMPONENT_SWIZZLE_ONE,
        VK_COMPONENT_SWIZZLE_R,
        VK_COMPONENT_SWIZZLE_G,
        VK_COMPONENT_SWIZZLE_B,
        VK_COMPONENT_SWIZZLE_A,
    };
    const auto idx = static_cast<size_t>(swizzle);
    return idx < kTable.size() ? kTable[idx] : VK_COMPONENT_SWIZZLE_IDENTITY;
}

VkComponentMapping toVkComponentMapping(const snap::rhi::ComponentMapping& mapping,
                                        const snap::rhi::PixelFormat viewFormat) {
    if (viewFormat == snap::rhi::PixelFormat::Grayscale) {
        static constexpr VkComponentMapping GrayscaleMapping{.r = VK_COMPONENT_SWIZZLE_R,
                                                             .g = VK_COMPONENT_SWIZZLE_R,
                                                             .b = VK_COMPONENT_SWIZZLE_R,
                                                             .a = VK_COMPONENT_SWIZZLE_ONE};
        return GrayscaleMapping;
    }

    const VkComponentMapping componentMapping{
        .r = toVkComponentSwizzle(mapping.r),
        .g = toVkComponentSwizzle(mapping.g),
        .b = toVkComponentSwizzle(mapping.b),
        .a = toVkComponentSwizzle(mapping.a),
    };
    return componentMapping;
}

VkImageViewType getImageViewType(const snap::rhi::TextureType textureType) {
    static constexpr std::array<VkImageViewType, static_cast<size_t>(snap::rhi::TextureType::Count)> kTable = {
        VK_IMAGE_VIEW_TYPE_2D,
        VK_IMAGE_VIEW_TYPE_3D,
        VK_IMAGE_VIEW_TYPE_2D_ARRAY,
        VK_IMAGE_VIEW_TYPE_CUBE,
    };
    const auto idx = static_cast<size_t>(textureType);
    if (idx >= kTable.size()) {
        snap::rhi::common::throwException("[getImageViewType] invalid TextureType: " + std::to_string(idx));
    }
    return kTable[idx];
}

VkImageAspectFlags getImageAspect(const snap::rhi::PixelFormat format) {
    VkImageAspectFlags result = 0;
    snap::rhi::DepthStencilFormatTraits info = snap::rhi::getDepthStencilFormatTraits(format);

    if (static_cast<bool>(info & snap::rhi::DepthStencilFormatTraits::HasDepthAspect)) {
        result |= VK_IMAGE_ASPECT_DEPTH_BIT;
    }

    if (static_cast<bool>(info & snap::rhi::DepthStencilFormatTraits::HasStencilAspect)) {
        result |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    if (!result) {
        result = VK_IMAGE_ASPECT_COLOR_BIT;
    }

    return result;
}

VkImageView resolveImageView(const Texture* texture, const snap::rhi::TextureSubresourceRange& range) {
    const auto& imageViewCache = texture->getImageViewCache();
    const auto baseInfo = texture->getCreateInfo();
    const auto* vkDevice = snap::rhi::backend::common::smart_cast<const Device>(texture->getDevice());

    snap::rhi::TextureType viewType = baseInfo.textureType;
    if (baseInfo.textureType == snap::rhi::TextureType::Texture3D && range.layerCount == 1 &&
        vkDevice->supportsImageView2DOn3DImage()) {
        viewType = snap::rhi::TextureType::Texture2D;
    }

    const auto key = buildTextureViewInfo(baseInfo, range, baseInfo.format, viewType, baseInfo.components);
    const VkImageView imageView = imageViewCache->acquire(key);
    return imageView;
}

snap::rhi::TextureViewInfo buildTextureViewInfo(const snap::rhi::TextureCreateInfo& info,
                                                const snap::rhi::TextureSubresourceRange& range,
                                                snap::rhi::PixelFormat viewFormat,
                                                snap::rhi::TextureType viewType,
                                                const snap::rhi::ComponentMapping& components) {
    snap::rhi::TextureViewInfo view{
        .format = viewFormat,
        .textureType = viewType,
        .range = range,
        .components = components,
    };

    // For 3D images, Vulkan requires baseArrayLayer==0 and layerCount==1.
    // For 2D-array/cubemap, layerCount is the number of layers/faces exposed by the view.
    if (viewType == snap::rhi::TextureType::Texture3D) {
        view.range.baseArrayLayer = 0;
        view.range.layerCount = 1;
    } else {
        view.range.layerCount = range.layerCount;
    }

    return view;
}

const char* vkResultToString(VkResult result) {
    switch (result) {
        case VK_SUCCESS:
            return "VK_SUCCESS";
        case VK_NOT_READY:
            return "VK_NOT_READY";
        case VK_TIMEOUT:
            return "VK_TIMEOUT";
        case VK_EVENT_SET:
            return "VK_EVENT_SET";
        case VK_EVENT_RESET:
            return "VK_EVENT_RESET";
        case VK_INCOMPLETE:
            return "VK_INCOMPLETE";
        case VK_ERROR_OUT_OF_HOST_MEMORY:
            return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY:
            return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED:
            return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST:
            return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED:
            return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT:
            return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT:
            return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT:
            return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER:
            return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS:
            return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED:
            return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_FRAGMENTED_POOL:
            return "VK_ERROR_FRAGMENTED_POOL";
        case VK_ERROR_UNKNOWN:
            return "VK_ERROR_UNKNOWN";
        case VK_ERROR_OUT_OF_POOL_MEMORY:
            return "VK_ERROR_OUT_OF_POOL_MEMORY";
        case VK_ERROR_INVALID_EXTERNAL_HANDLE:
            return "VK_ERROR_INVALID_EXTERNAL_HANDLE";
        case VK_ERROR_FRAGMENTATION:
            return "VK_ERROR_FRAGMENTATION";
        case VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS:
            return "VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS";
        case VK_PIPELINE_COMPILE_REQUIRED:
            return "VK_PIPELINE_COMPILE_REQUIRED";
        case VK_ERROR_SURFACE_LOST_KHR:
            return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR:
            return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_SUBOPTIMAL_KHR:
            return "VK_SUBOPTIMAL_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR:
            return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR:
            return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";
        case VK_ERROR_VALIDATION_FAILED_EXT:
            return "VK_ERROR_VALIDATION_FAILED_EXT";
        case VK_ERROR_INVALID_SHADER_NV:
            return "VK_ERROR_INVALID_SHADER_NV";
        case VK_ERROR_NOT_PERMITTED_KHR:
            return "VK_ERROR_NOT_PERMITTED_KHR";
        case VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT:
            return "VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT";
        case VK_THREAD_IDLE_KHR:
            return "VK_THREAD_IDLE_KHR";
        case VK_THREAD_DONE_KHR:
            return "VK_THREAD_DONE_KHR";
        case VK_OPERATION_DEFERRED_KHR:
            return "VK_OPERATION_DEFERRED_KHR";
        case VK_OPERATION_NOT_DEFERRED_KHR:
            return "VK_OPERATION_NOT_DEFERRED_KHR";
        case VK_ERROR_COMPRESSION_EXHAUSTED_EXT:
            return "VK_ERROR_COMPRESSION_EXHAUSTED_EXT";
        case VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT:
            return "VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT";
        default:
            return "VK_UNKNOWN_ERROR";
    }
}
} // namespace snap::rhi::backend::vulkan
