// Copyright © 2024 Snap, Inc. All rights reserved.

#pragma once

#include "snap/rhi/Enums.h"

namespace snap::rhi {
class Buffer;
class Texture;
class Sampler;
class Device;

/**
 * @brief Descriptor payload for a sampler binding (`DescriptorType::Sampler`).
 */
struct DescriptorSamplerInfo {
    /** @brief Sampler object to bind. */
    snap::rhi::Sampler* sampler = nullptr;

    /**
     * @brief Defaulted three-way comparison.
     *
     * Useful for caching and deduplication of descriptor write data.
     */
    constexpr friend auto operator<=>(const DescriptorSamplerInfo&, const DescriptorSamplerInfo&) noexcept = default;
};

/**
 * @brief Descriptor payload for a sampled texture binding (`DescriptorType::SampledTexture`).
 */
struct DescriptorSampledTextureInfo {
    /** @brief Texture object to bind as a sampled image. */
    snap::rhi::Texture* texture = nullptr;

    /**
     * @brief Layout the texture must be in when sampled by the shader.
     *
     * Defaults to @ref snap::rhi::TextureLayout::ShaderReadOnlyOptimal — the typical layout for read-only sampling.
     * Set to @ref snap::rhi::TextureLayout::General when the texture is sampled in a layout that supports
     * simultaneous writes (e.g. ping-pong with storage access).
     *
     * @note Backends without a native layout concept ignore this field. Backends that do track layouts will ensure the
     * texture is in this layout before the descriptor is read by GPU work that uses this descriptor set.
     */
    snap::rhi::TextureLayout layout = snap::rhi::TextureLayout::ShaderReadOnlyOptimal;

    constexpr friend auto operator<=>(const DescriptorSampledTextureInfo&,
                                      const DescriptorSampledTextureInfo&) noexcept = default;
};

/**
 * @brief Descriptor payload for a storage texture binding (`DescriptorType::StorageTexture`).
 */
struct DescriptorStorageTextureInfo {
    /** @brief Texture object to bind as a storage image. */
    snap::rhi::Texture* texture = nullptr;

    /**
     * @brief Mip level to bind.
     *
     * @note Support for binding an individual mip level is backend-dependent; some backends bind the full texture
     * and ignore this value. For portable behavior, bind mip level 0.
     */
    uint32_t mipLevel = 0;

    /**
     * @brief Layout the texture must be in when accessed as a storage image.
     *
     * Defaults to @ref snap::rhi::TextureLayout::General — the layout that supports read/write storage access.
     *
     * @note Backends without a native layout concept ignore this field.
     */
    snap::rhi::TextureLayout layout = snap::rhi::TextureLayout::General;

    constexpr friend auto operator<=>(const DescriptorStorageTextureInfo&,
                                      const DescriptorStorageTextureInfo&) noexcept = default;
};

/**
 * @brief Descriptor payload for buffer bindings (`DescriptorType::UniformBuffer` / `DescriptorType::StorageBuffer`).
 */
struct DescriptorBufferInfo {
    /** @brief Buffer object to bind. */
    snap::rhi::Buffer* buffer = nullptr;

    /**
     * @brief Byte offset into the buffer.
     *
     * @note Must satisfy the device's offset alignment requirements for the buffer type (e.g.
     * `Capabilities::minUniformBufferOffsetAlignment` for uniform buffers).
     */
    uint64_t offset = 0;

    /**
     * @brief Byte range of the bound region.
     *
     * Use `snap::rhi::WholeSize` where supported to indicate "until end of buffer".
     */
    uint64_t range = 0;

    constexpr friend auto operator<=>(const DescriptorBufferInfo&, const DescriptorBufferInfo&) noexcept = default;
};

/**
 * @brief Describes a single descriptor write/update.
 *
 * Used as input to `DescriptorSet::updateDescriptorSet()`.
 *
 * The active @ref descriptorType determines which `*Info` member is read:
 * - `DescriptorType::Sampler`        -> @ref samplerInfo
 * - `DescriptorType::SampledTexture` -> @ref sampledTextureInfo
 * - `DescriptorType::StorageTexture` -> @ref storageTextureInfo
 * - `DescriptorType::UniformBuffer` / `DescriptorType::StorageBuffer` -> @ref bufferInfo
 */
struct Descriptor {
    uint32_t binding = 0;
    /** @brief Element index within an array binding (bindless). `0` for plain non-array bindings. */
    uint32_t arrayElement = 0;
    snap::rhi::DescriptorType descriptorType = snap::rhi::DescriptorType::Undefined;

    DescriptorSamplerInfo samplerInfo{};
    DescriptorSampledTextureInfo sampledTextureInfo{};
    DescriptorStorageTextureInfo storageTextureInfo{};
    DescriptorBufferInfo bufferInfo{};

    constexpr friend auto operator<=>(const Descriptor&, const Descriptor&) noexcept = default;
};
} // namespace snap::rhi
