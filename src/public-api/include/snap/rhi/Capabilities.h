#pragma once

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/Memory.h"
#include "snap/rhi/PixelFormat.h"
#include "snap/rhi/VertexAttributeFormat.h"
#include <array>
#include <bitset>
#include <compare>

namespace snap::rhi {
/**
 * @brief Per-format capability description.
 *
 * Describes which operations are supported for a particular `snap::rhi::PixelFormat`.
 * Backends populate these fields during device initialization.
 *
 * @note For most formats, these values are conservative: an operation may be available on some hardware but not
 * advertised if the backend cannot guarantee it across supported devices.
 */
struct PixelFormatProperties {
    /**
     * @brief Supported texture operations for this format.
     *
     * This is a bitmask of `snap::rhi::FormatFeatures` describing sampling, blitting, transfer, renderability, etc.
     *
     * @note Used for validation and for selecting fallback paths (e.g., mipmap generation filter choice).
     */
    snap::rhi::FormatFeatures textureFeatures = snap::rhi::FormatFeatures::None;

    /**
     * @brief Sample counts supported when the format is used as a framebuffer attachment.
     *
     * Applies to `TextureUsage::ColorAttachment` and `TextureUsage::DepthStencilAttachment`.
     */
    snap::rhi::SampleCount framebufferSampleCounts = snap::rhi::SampleCount::Count1;

    /**
     * @brief Sample counts supported when the format is used as a sampled 2D texture.
     *
     * Applies when `TextureUsage` contains `TextureUsage::Sampled` for `TextureType::Texture2D`.
     */
    snap::rhi::SampleCount sampledTexture2DColorSampleCounts = snap::rhi::SampleCount::Count1;

    /**
     * @brief Sample counts supported when the format is used as a sampled 2D-array texture.
     *
     * Applies when `TextureUsage` contains `TextureUsage::Sampled` for `TextureType::Texture2DArray` / array-like
     * types.
     */
    snap::rhi::SampleCount sampledTexture2DArrayColorSampleCounts = snap::rhi::SampleCount::Count1;

    constexpr friend auto operator<=>(const PixelFormatProperties&, const PixelFormatProperties&) noexcept = default;
};

/**
 * @brief Properties of a device queue family.
 *
 * Describes the capabilities of a single queue family. A device exposes one or more families; see
 * `Capabilities::queueFamilyProperties` and `Capabilities::queueFamiliesCount`.
 */
struct QueueFamilyProperties {
    /**
     * @brief Feature flags supported by queues in this family (graphics/compute/transfer).
     */
    CommandQueueFeatures queueFlags = CommandQueueFeatures::None;

    /**
     * @brief Number of queues available in this family.
     */
    uint32_t queueCount = 0;

    /**
     * @brief Whether timestamp queries are supported on this queue family.
     *
     * This affects `QueryPool`/timestamp availability and may be used for profiling features.
     * When `true`, pass-boundary timestamps (`PassTimestampWrites`) can be recorded.
     */
    bool isTimestampQuerySupported = false;

    /**
     * @brief Whether timestamps can be written at an arbitrary point between commands.
     *
     * When `true`, `CommandEncoder::writeTimestamp(QueryPool*, uint32_t)` records a timestamp
     * mid-encoder, enabling fine-grained timing of individual command spans. When `false`, only
     * pass-boundary timestamps (`PassTimestampWrites`) are available. Implies
     * @ref isTimestampQuerySupported.
     */
    bool isInlineTimestampWriteSupported = false;

    constexpr friend auto operator<=>(const QueueFamilyProperties&, const QueueFamilyProperties&) noexcept = default;
};

/**
 * @brief Device capabilities and limits.
 *
 * This is a snapshot of backend/device features and numeric limits, filled at device creation time.
 * Obtain it via `snap::rhi::Device::getCapabilities()`.
 *
 * The intent is:
 * - Feature flags (`is*Supported`) answer "can I use this feature on the current backend/device?"
 * - Numeric limits (`max*`, `min*`) provide safe upper/lower bounds for validation and resource creation.
 * - Per-format/per-stage arrays describe *capability families* (formats, shader stages, queue families).
 */
struct Capabilities {
    /**
     * @brief Constructs a capabilities snapshot with safe defaults.
     *
     * Backends overwrite these fields during device initialization.
     */
    Capabilities() = default;

    /** @brief Whether rasterizer discard / rasterization disable is supported. */
    bool isRasterizerDisableSupported = false;
    /** @brief Whether non-power-of-two textures support wrap addressing modes. */
    bool isNPOTWrapModeSupported = false;
    /** @brief Whether clamp-to-border sampler addressing is supported. */
    bool isClampToBorderSupported = false;
    /** @brief Whether clamp-to-zero sampler addressing is supported. */
    bool isClampToZeroSupported = false;
    /** @brief Whether texture arrays are supported. */
    bool isTextureArraySupported = false;
    /** @brief Whether 3D textures are supported. */
    bool isTexture3DSupported = false;
    /** @brief Whether min/max blend equations are supported. */
    bool isMinMaxBlendModeSupported = false;
    /** @brief Whether rendering directly to non-zero mip levels is supported. */
    bool isRenderToMipmapSupported = false;
    /** @brief Whether the mipmap-generation command supports non-power-of-two textures. */
    bool isNPOTGenerateMipmapCmdSupported = false;
    /** @brief Whether depth cube map textures are supported. */
    bool isDepthCubeMapSupported = false;
    /** @brief Whether polygon offset clamp is supported (if applicable). */
    bool isPolygonOffsetClampSupported = false;
    /** @brief Whether alpha-to-coverage is supported. */
    bool isAlphaToCoverageSupported = false;
    /** @brief Whether alpha-to-one is supported. */
    bool isAlphaToOneEnableSupported = false;
    /** @brief Whether MRT blend settings can differ per render target. */
    bool isMRTBlendSettingsDifferent = false;
    /** @brief Whether sampler min/max LOD clamping is supported. */
    bool isSamplerMinMaxLodSupported = false;
    /** @brief Whether unnormalized texture coordinates are supported in samplers. */
    bool isSamplerUnnormalizedCoordsSupported = false;
    /** @brief Whether compare samplers (depth compare) are supported. */
    bool isSamplerCompareFuncSupported = false;
    /** @brief Whether creating texture views (aliasing subresources) is supported. */
    bool isTextureViewSupported = false;
    /** @brief Whether format swizzle in texture views/images is supported. */
    bool isTextureFormatSwizzleSupported = false;
    /** @brief Whether non-fill polygon modes (line/point) are supported. */
    bool isNonFillPolygonModeSupported = false;
    /** @brief Whether shader storage buffers (SSBO / storage buffers) are supported. */
    bool isShaderStorageBufferSupported = false;
    /** @brief Whether 32-bit index buffers are supported. */
    bool isUInt32IndexSupported = false;
    /** @brief Whether 8-bit index buffers (`IndexType::UInt8`) are supported. */
    bool isUInt8IndexSupported = false;
    /** @brief Descriptor types usable as bindless descriptor arrays; `BindlessSupportBits::None` when unsupported. */
    snap::rhi::BindlessSupportBits bindlessSupport = snap::rhi::BindlessSupportBits::None;

    /** @brief `DescriptorBindingFlags` usable on bindless bindings — a device may support arrays without every flag
     * (e.g. no VariableDescriptorCount). `None` when `bindlessSupport` is `None`. */
    snap::rhi::DescriptorBindingFlags bindlessBindingFlags = snap::rhi::DescriptorBindingFlags::None;

    /**
     * @brief Whether dynamic rendering is supported.
     *
     * If true, rendering can be encoded directly from a `RenderingInfo` description without creating
     * `RenderPass`/`Framebuffer` objects.
     */
    bool isDynamicRenderingSupported = false;

    /**
     * @brief Whether imageless framebuffers are supported.
     *
     * When true, a @ref snap::rhi::Framebuffer can be created with
     * FramebufferCreateInfo::imageless — attachment *descriptions* only, no textures — and the
     * concrete attachment textures are supplied per render pass via
     * RenderPassBeginInfo::imagelessAttachments. Lets one framebuffer serve render targets whose
     * backing textures change every frame.
     */
    bool isImagelessFramebufferSupported = false;

    /**
     * @brief Whether 16-bit float (`half`) types are usable in shaders.
     */
    bool isShaderFloat16Supported = false;

    /**
     * @brief Whether 16-bit integer (`short/ushort`) types are usable in shaders.
     */
    bool isShaderInt16Supported = false;

    /**
     * @brief Vertex attribute data types that can be used with `VertexInputRate::Constant`.
     */
    FormatDataTypeBits constantInputRateSupportingBits = FormatDataTypeBits::Float;

    /** @brief Whether `VertexInputRate::PerInstance` is supported (instancing). */
    bool isVertexInputRatePerInstanceSupported = false;

    /** @brief Whether `baseInstance` parameter on `RenderCommandEncoder::draw{Indexed}` accepts non-zero values. */
    bool isBaseInstanceSupported = false;

    /**
     * @brief Whether indirect draws are supported.
     *
     * If true, `RenderCommandEncoder::drawIndirect` / `drawIndexedIndirect` may be used to source draw
     * arguments from a GPU buffer.
     */
    bool isIndirectDrawSupported = false;

    /**
     * @brief Whether the GPU natively honors a non-zero base-instance inside an indirect draw's
     * argument record (`drawIndirect` / `drawIndexedIndirect`).
     *
     * Distinct from `isBaseInstanceSupported`, which applies only to direct draws: an indirect draw's
     * arguments live in GPU memory and cannot be emulated, so a non-zero base-instance needs native
     * support. Where this is false, set the args' base-instance to 0.
     */
    bool isIndirectDrawBaseInstanceSupported = false;

    /**
     * @brief Whether multiple indirect draws can be issued from one argument buffer in a single call.
     *
     * If true, `RenderCommandEncoder::multiDrawIndirect` / `multiDrawIndexedIndirect` issue `drawCount`
     * argument records (spaced `stride` bytes apart) from a GPU buffer. Implies `isIndirectDrawSupported`;
     * a per-record non-zero base-instance follows `isIndirectDrawBaseInstanceSupported`.
     */
    bool isMultiDrawIndirectSupported = false;

    /**
     * @brief Whether the draw count of a multi-draw-indirect can be read from a GPU buffer.
     *
     * If true, `RenderCommandEncoder::multiDrawIndirectCount` / `multiDrawIndexedIndirectCount` read the draw count
     * from a `countBuffer` (clamped to `maxDrawCount`). Implies `isMultiDrawIndirectSupported`. There is no CPU-side
     * fallback, so callers must gate on this capability; backends without GPU-sourced draw counts report false.
     */
    bool isDrawIndirectCountSupported = false;

    /**
     * @brief Whether framebuffer fetch / programmable blending is supported.
     *
     * If true, fragment shaders may read the current value of a color attachment at the fragment's position.
     */
    bool isFramebufferFetchSupported = false;

    /**
     * @brief Whether primitive restart is enabled and which restart index values apply.
     *
     * If true, the restart index depends on the bound index type:
     * - UINT32: 0xFFFFFFFF
     * - UINT16: 0xFFFF
     * - UINT8:  0xFF
     */
    bool isPrimitiveRestartIndexEnabled = false;

    /** @brief Maximum number of array layers that can be rendered to in a framebuffer. */
    uint32_t maxFramebufferLayers = 1;

    /** @brief Supported layer rendering approach (instancing vs other techniques). */
    LayerRenderingTypeBits layerRenderingType = LayerRenderingTypeBits::WithInstancing;

    /** @brief Maximum number of array layers for array/cubemap textures. */
    uint32_t maxTextureArrayLayers = 0;

    /** @brief Maximum supported size for 2D textures (max of width/height). */
    uint32_t maxTextureDimension2D = 0;

    /** @brief Maximum supported size for 3D textures (max of width/height/depth). */
    uint32_t maxTextureDimension3D = 0;

    /** @brief Maximum supported size for cube textures (max of width/height). */
    uint32_t maxTextureDimensionCube = 0;

    /** @brief Maximum number of multiview views supported. */
    uint32_t maxMultiviewViewCount = 0;

    /**
     * @brief Whether MSAA resolve is handled implicitly by the backend for multiview render targets.
     *
     * If true, do not populate `SubpassDescription::colorAttachments`: the multisampled texture is created and
     * resolved automatically, and `SubpassDescription::resolveAttachments` must contain the non-MSAA textures that
     * receive the resolved result.
     *
     * If false, populate `SubpassDescription::colorAttachments` with the MSAA color attachments and
     * `SubpassDescription::resolveAttachments` with the resolve targets.
     */
    bool isMultiviewMSAAImplicitResolveEnabled = false;

    /** @brief Maximum number of clip distances supported in a single shader stage. */
    uint32_t maxClipDistances = 0;
    /** @brief Maximum number of cull distances supported in a single shader stage. */
    uint32_t maxCullDistances = 0;

    /**
     * @brief Maximum combined number of clip + cull distances per stage.
     */
    uint32_t maxCombinedClipAndCullDistances = 0;

    /** @brief Maximum number of uniform buffers accessible per shader stage. */
    uint32_t maxPerStageUniformBuffers = snap::rhi::SupportedLimit::MaxPerStageUniformBuffers;

    /** @brief Maximum number of uniform buffers accessible by a pipeline across all stages. */
    uint32_t maxUniformBuffers = snap::rhi::SupportedLimit::MaxUniformBuffers;

    /** @brief Total uniform-buffer bytes available per stage across all bound UBOs. */
    std::array<uint64_t, static_cast<uint32_t>(snap::rhi::ShaderStage::Count)> maxPerStageTotalUniformBufferSize{
        snap::rhi::SupportedLimit::MaxVertexShaderTotalUniformBufferSize,
        snap::rhi::SupportedLimit::MaxFragmentShaderTotalUniformBufferSize,
        snap::rhi::SupportedLimit::MaxComputeShaderTotalUniformBufferSize,
    };

    /** @brief Maximum size in bytes of a single uniform buffer per stage. */
    std::array<uint64_t, static_cast<uint32_t>(snap::rhi::ShaderStage::Count)> maxPerStageUniformBufferSize{
        snap::rhi::SupportedLimit::MaxVertexShaderUniformBufferSize,
        snap::rhi::SupportedLimit::MaxFragmentShaderUniformBufferSize,
        snap::rhi::SupportedLimit::MaxComputeShaderUniformBufferSize,
    };

    /** @brief Maximum number of sampled textures accessible per stage. */
    std::array<uint32_t, static_cast<uint32_t>(snap::rhi::ShaderStage::Count)> maxPerStageTextures{
        snap::rhi::SupportedLimit::MaxVertexShaderTextures,
        snap::rhi::SupportedLimit::MaxFragmentShaderTextures,
        snap::rhi::SupportedLimit::MaxComputeShaderTextures,
    };

    /** @brief Maximum number of sampled textures accessible by a pipeline across all stages. */
    uint32_t maxTextures = snap::rhi::SupportedLimit::MaxTextures;

    /** @brief Maximum number of samplers accessible per stage. */
    std::array<uint32_t, static_cast<uint32_t>(snap::rhi::ShaderStage::Count)> maxPerStageSamplers{
        snap::rhi::SupportedLimit::MaxVertexShaderSamplers,
        snap::rhi::SupportedLimit::MaxFragmentShaderSamplers,
        snap::rhi::SupportedLimit::MaxComputeShaderSamplers,
    };

    /** @brief Maximum number of samplers accessible by a pipeline across all stages. */
    uint32_t maxSamplers = snap::rhi::SupportedLimit::MaxSamplers;

    /** @brief Maximum number of specialization constants supported in a pipeline. */
    uint32_t maxSpecializationConstants = snap::rhi::SupportedLimit::MaxSpecializationConstants;

    /** @brief Maximum number of vertex input attributes. */
    uint32_t maxVertexInputAttributes = snap::rhi::SupportedLimit::MaxVertexInputAttributes;

    /** @brief Maximum number of vertex input bindings (vertex buffers). */
    uint32_t maxVertexInputBindings = snap::rhi::SupportedLimit::MaxVertexInputBindings;

    /** @brief Maximum vertex attribute offset in bytes. */
    uint32_t maxVertexInputAttributeOffset = snap::rhi::SupportedLimit::MaxVertexInputAttributeOffset;

    /** @brief Maximum stride (bytes) for a vertex input binding. */
    uint32_t maxVertexInputBindingStride = snap::rhi::SupportedLimit::MaxVertexInputBindingStride;

    /** @brief Maximum supported vertex attribute divisor for instancing. */
    uint32_t maxVertexAttribDivisor = 1;

    /** @brief Maximum number of descriptor sets that can be bound simultaneously. */
    uint32_t maxBoundDescriptorSets = snap::rhi::SupportedLimit::MaxBoundDescriptorSets;

    /** @brief Maximum total number of descriptors (summed over all types) in a single descriptor set layout. */
    uint32_t maxPerSetDescriptors = snap::rhi::Unlimited;

    /**
     * @brief Maximum number of dynamic uniform-buffer descriptors that can appear across all sets of a
     * single pipeline layout.
     */
    uint32_t maxDescriptorSetUniformBuffersDynamic = 0;

    /**
     * @brief Maximum number of dynamic storage-buffer descriptors that can appear across all sets of a
     * single pipeline layout.
     */
    uint32_t maxDescriptorSetStorageBuffersDynamic = 0;

    /** @brief Maximum number of compute invocations in a single local workgroup. */
    uint32_t maxComputeWorkGroupInvocations = 0;

    /**
     * @brief Native execution width for compute (warp/wavefront-like size).
     *
     * For best performance, choose threadgroup sizes that are multiples of this value where applicable.
     */
    uint32_t threadExecutionWidth = 0;

    /** @brief Maximum number of compute workgroups that can be dispatched per dimension. */
    std::array<uint32_t, 3> maxComputeWorkGroupCount{0, 0, 0};

    /** @brief Maximum size of a compute workgroup per dimension. */
    std::array<uint32_t, 3> maxComputeWorkGroupSize{0, 0, 0};

    /** @brief Whether fragment-shader primitive ID is supported. */
    bool isFragmentPrimitiveIDSupported = false;

    /** @brief Whether fragment-shader barycentric coordinates are supported. */
    bool isFragmentBarycentricCoordinatesSupported = false;

    /**
     * @brief Minimum alignment for dynamic uniform-buffer offsets.
     *
     * Descriptor set updates using dynamic offsets must satisfy:
     * `offset % minUniformBufferOffsetAlignment == 0`.
     */
    uint64_t minUniformBufferOffsetAlignment = 1;

    /** @brief Maximum number of color attachments in a framebuffer. */
    uint32_t maxFramebufferColorAttachmentCount = 1;

    /** @brief Maximum anisotropic filtering level supported by the device. */
    snap::rhi::AnisotropicFiltering maxAnisotropic = snap::rhi::AnisotropicFiltering::None;

    /** @brief Queue family descriptions (up to `SupportedLimit::MaxQueueFamilies`). */
    std::array<QueueFamilyProperties, snap::rhi::SupportedLimit::MaxQueueFamilies> queueFamilyProperties{};

    /** @brief Number of populated entries in `queueFamilyProperties`. */
    uint32_t queueFamiliesCount = 0;

    /**
     * @brief Per-pixel-format capabilities.
     *
     * Indexed by `static_cast<uint32_t>(snap::rhi::PixelFormat)`.
     */
    std::array<snap::rhi::PixelFormatProperties, static_cast<uint32_t>(snap::rhi::PixelFormat::Count)>
        formatProperties{};

    /**
     * @brief Supported vertex attribute formats.
     *
     * Indexed by `static_cast<uint32_t>(snap::rhi::VertexAttributeFormat)`.
     */
    std::array<bool, static_cast<uint32_t>(snap::rhi::VertexAttributeFormat::Count)> vertexAttributeFormatProperties{};

    /**
     * @brief NDC (Normalized Device Coordinates) layout conventions used by the backend.
     *
     * After perspective division, coordinates are in NDC space.
     * This captures the active backend's conventions for Y-axis
     * direction and depth range in NDC.
     */
    snap::rhi::NDCLayout ndcLayout{snap::rhi::NDCLayout::YAxis::Up, snap::rhi::NDCLayout::DepthRange::MinusOneToOne};

    /** @brief Texture origin convention used by the backend (top-left vs bottom-left). */
    snap::rhi::TextureOriginConvention textureConvention = snap::rhi::TextureOriginConvention::BottomLeft;

    /** @brief Backend API identifier and version. */
    snap::rhi::APIDescription apiDescription{snap::rhi::API::Undefined, snap::rhi::APIVersionNone};

    /**
     * @brief The table of memory types supported by the physical device.
     *
     * @details
     * This structure provides a detailed inventory of the memory heaps and memory types available on the device.
     * Backends that do not expose explicit memory management populate the table with conservative approximations
     * (e.g., always reporting a coherent type), so it is always valid to query.
     */
    snap::rhi::PhysicalDeviceMemoryProperties physicalDeviceMemoryProperties{};

    /**
     * @brief Indicates whether buffers can remain mapped while the GPU is accessing them.
     *
     * @details
     * This capability determines the lifetime validity of the pointer returned by `snap::rhi::Buffer::map()`.
     *
     * - **true (Persistent Mapping):** You may hold the mapped pointer indefinitely. You do not need to call
     * `unmap()` before GPU execution. This enables "Zero-Copy" patterns and reduces driver overhead.
     * - **false (Must Unmap):** You **must** call `unmap()` before submitting any command buffer that
     * references the mapped resource. Failure to do so results in undefined behavior (often a crash or GPU hang).
     *
     * @note Even with persistent mapping, you must still ensure correct synchronization (fences/barriers)
     * to prevent race conditions between the CPU and GPU.
     */
    bool supportsPersistentMapping = false;

    /**
     * @brief The required alignment size for non-coherent memory operations.
     *
     * @details
     * This value specifies the granularity at which non-coherent memory must be flushed or invalidated.
     * When calling `flushMappedMemoryRanges` or `invalidateMappedMemoryRanges`:
     * 1. The `offset` must be a multiple of this value.
     * 2. The `size` must be a multiple of this value (unless the range extends to the end of the buffer).
     *
     * Backends that handle coherency automatically or do not enforce an alignment report 1.
     */
    uint64_t nonCoherentAtomSize = 1;

    constexpr friend auto operator<=>(const Capabilities&, const Capabilities&) noexcept = default;
};
} // namespace snap::rhi
