#pragma once

#include <span>

#include "snap/rhi/Descriptor.h"
#include "snap/rhi/DescriptorSetCreateInfo.h"
#include "snap/rhi/DeviceChild.hpp"

namespace snap::rhi {
class Device;
class Buffer;
class Texture;
class Sampler;

/**
 * @brief Descriptor set object.
 *
 * A descriptor set binds resources (buffers, textures, samplers) to shader-visible bindings defined by an associated
 * @ref snap::rhi::DescriptorSetLayout.
 *
 * Descriptor sets are created from a @ref snap::rhi::DescriptorPool via `Device::createDescriptorSet()`.
 *
 * @warning A descriptor set does not retain resources merely because they were written into it. A retained command
 * buffer snapshots strong references when the set is bound; an unretained command buffer requires the application to
 * keep the set, its pool, and every bound resource alive until GPU execution completes.
 */
class DescriptorSet : public snap::rhi::DeviceChild {
public:
    DescriptorSet(Device* device, const DescriptorSetCreateInfo& info);
    ~DescriptorSet() override = default;

    /**
     * @brief Resets the descriptor set to its initial (unbound) state.
     *
     * This clears all previously bound resources.
     */
    virtual void reset() = 0;

    /**
     * @brief Returns the immutable creation info used to allocate this descriptor set.
     */
    [[nodiscard]] const DescriptorSetCreateInfo& getCreateInfo() const {
        return info;
    }

    /**
     * @brief Binds a uniform buffer to the specified binding.
     *
     * Convenience overload that binds the full buffer range.
     */
    void bindUniformBuffer(uint32_t binding, snap::rhi::Buffer* buffer) {
        bindUniformBuffer(binding, buffer, 0u, WholeSize);
    }

    /**
     * @brief Binds a uniform buffer to the specified binding.
     *
     * @param binding Binding number as defined by the descriptor set layout.
     * @param buffer Buffer to bind.
     * @param offset Byte offset into @p buffer.
     * @param range Byte range of the bound region. Use `WholeSize` to indicate "until end of buffer" when supported.
     * @param arrayElement Element within the descriptor binding array.
     *
     * @note Alignment
     * `offset` must be a multiple of `Capabilities::minUniformBufferOffsetAlignment`.
     */
    virtual void bindUniformBuffer(
        uint32_t binding, snap::rhi::Buffer* buffer, uint64_t offset, uint64_t range, uint32_t arrayElement) = 0;
    void bindUniformBuffer(uint32_t binding, snap::rhi::Buffer* buffer, uint64_t offset, uint64_t range) {
        bindUniformBuffer(binding, buffer, offset, range, 0u);
    }

    /**
     * @brief Binds a storage buffer to the specified binding.
     *
     * Convenience overload that binds the full buffer range.
     */
    void bindStorageBuffer(uint32_t binding, snap::rhi::Buffer* buffer) {
        bindStorageBuffer(binding, buffer, 0u, WholeSize);
    }

    /**
     * @brief Binds a storage buffer to the specified binding.
     *
     * @param binding Binding number as defined by the descriptor set layout.
     * @param buffer Buffer to bind.
     * @param offset Byte offset into @p buffer.
     * @param range Byte range of the bound region. Use `WholeSize` to indicate "until end of buffer" when supported.
     * @param arrayElement Element within the descriptor binding array.
     *
     * @note Alignment
     * `offset` must be a multiple of `Capabilities::minShaderStorageBufferOffsetAlignment`.
     */
    virtual void bindStorageBuffer(
        uint32_t binding, snap::rhi::Buffer* buffer, uint64_t offset, uint64_t range, uint32_t arrayElement) = 0;
    void bindStorageBuffer(uint32_t binding, snap::rhi::Buffer* buffer, uint64_t offset, uint64_t range) {
        bindStorageBuffer(binding, buffer, offset, range, 0u);
    }

    /**
     * @brief Binds a sampled texture to the specified binding.
     *
     * @param binding Binding number as defined by the descriptor set layout.
     * @param texture Texture to bind.
     * @param layout Layout the texture must be in when sampled by the shader. Backends with a native layout concept
     *               will transition the texture into this layout before the descriptor is read by GPU work that uses
     *               this set. Backends without a native layout concept ignore this argument.
     * @param arrayElement Element within the descriptor binding array.
     */
    virtual void bindTexture(uint32_t binding,
                             snap::rhi::Texture* texture,
                             snap::rhi::TextureLayout layout,
                             uint32_t arrayElement) = 0;
    void bindTexture(uint32_t binding, snap::rhi::Texture* texture, snap::rhi::TextureLayout layout) {
        bindTexture(binding, texture, layout, 0u);
    }

    /**
     * @brief Binds a storage texture (image) to the specified binding.
     *
     * @param binding Binding number as defined by the descriptor set layout.
     * @param texture Texture to bind.
     * @param mipLevel Mip level to bind. Support for binding an individual mip level is backend-dependent; some
     *                 backends bind the full texture and ignore this value. For portable behavior, bind mip level 0.
     * @param layout Layout the texture must be in when accessed as a storage image. Backends with a native layout
     *               concept will transition the texture into this layout before the descriptor is read by GPU work
     *               that uses this set. Backends without a native layout concept ignore this argument.
     * @param arrayElement Element within the descriptor binding array.
     */
    virtual void bindStorageTexture(uint32_t binding,
                                    snap::rhi::Texture* texture,
                                    uint32_t mipLevel,
                                    snap::rhi::TextureLayout layout,
                                    uint32_t arrayElement) = 0;
    void bindStorageTexture(uint32_t binding,
                            snap::rhi::Texture* texture,
                            uint32_t mipLevel,
                            snap::rhi::TextureLayout layout) {
        bindStorageTexture(binding, texture, mipLevel, layout, 0u);
    }

    /**
     * @brief Binds a sampler to the specified binding.
     *
     * @param binding Binding number as defined by the descriptor set layout.
     * @param sampler Sampler to bind.
     * @param arrayElement Element within the descriptor binding array.
     */
    virtual void bindSampler(uint32_t binding, snap::rhi::Sampler* sampler, uint32_t arrayElement) = 0;
    void bindSampler(uint32_t binding, snap::rhi::Sampler* sampler) {
        bindSampler(binding, sampler, 0u);
    }

    /**
     * @brief Updates the descriptor set from a list of generic descriptor writes.
     *
     * This is a convenience API that applies a batch of descriptor writes described by `snap::rhi::Descriptor`.
     *
     * @param descriptorWrites Descriptor write entries.
     */
    virtual void updateDescriptorSet(std::span<const snap::rhi::Descriptor> descriptorWrites) = 0;

    [[nodiscard]] uint64_t getCPUMemoryUsage() const override {
        return 0;
    }

    [[nodiscard]] uint64_t getGPUMemoryUsage() const override {
        return 0;
    }

protected:
    DescriptorSetCreateInfo info{};
};
} // namespace snap::rhi
