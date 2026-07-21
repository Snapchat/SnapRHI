//
//  RenderResourceHelper.h
//  unitest-catch2
//
//  Shared builder for a minimal passthrough render pipeline (target, framebuffer,
//  pipeline, vertex/uniform buffers, descriptor set) used by render-path tests.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#pragma once

#include "DeviceTestFixture.h"
#include "ShaderHelper.h"
#include "snap/rhi/Buffer.hpp"
#include "snap/rhi/DescriptorPool.hpp"
#include "snap/rhi/DescriptorSet.hpp"
#include "snap/rhi/DescriptorSetLayout.hpp"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/Framebuffer.hpp"
#include "snap/rhi/PipelineLayout.hpp"
#include "snap/rhi/RenderPass.hpp"
#include "snap/rhi/RenderPipeline.hpp"
#include "snap/rhi/Texture.hpp"

#include <cstring>
#include <memory>
#include <optional>

namespace test_harness {

/**
 * @brief All resources needed for a basic passthrough render pipeline test.
 *
 * Render target is a 64×64 R8G8B8A8Unorm texture (ColorAttachment | TransferSrc | Sampled).
 * The pipeline draws a single triangle whose vertices carry per-vertex color; a UBO at
 * set 0 / binding 0 supplies a colorMultiplier (white, identity).
 */
struct RenderTestResources {
    RenderShaderSet shaders;
    std::shared_ptr<snap::rhi::DescriptorSetLayout> dsLayout;
    std::shared_ptr<snap::rhi::PipelineLayout> pipelineLayout;
    std::shared_ptr<snap::rhi::RenderPass> renderPass;
    std::shared_ptr<snap::rhi::Texture> renderTarget;
    std::shared_ptr<snap::rhi::Framebuffer> framebuffer;
    std::shared_ptr<snap::rhi::RenderPipeline> pipeline;
    std::shared_ptr<snap::rhi::Buffer> vertexBuffer;
    std::shared_ptr<snap::rhi::Buffer> uniformBuffer;
    std::shared_ptr<snap::rhi::DescriptorPool> descriptorPool;
    std::shared_ptr<snap::rhi::DescriptorSet> descriptorSet;
};

inline std::optional<RenderTestResources> createRenderResources(snap::rhi::Device* device,
                                                                const DeviceTestContext& ctx) {
    (void)ctx;
    auto shaders = createPassthroughShaders(device);
    if (!shaders)
        return std::nullopt;

    RenderTestResources res;
    res.shaders = *shaders;

    // DS layout
    snap::rhi::DescriptorSetLayoutCreateInfo dsLayoutInfo{};
    dsLayoutInfo.bindings.push_back({
        .binding = 0,
        .descriptorType = snap::rhi::DescriptorType::UniformBuffer,
        .stageBits = snap::rhi::ShaderStageBits::AllGraphics,
    });
    res.dsLayout = device->createDescriptorSetLayout(dsLayoutInfo);

    // Pipeline layout
    snap::rhi::DescriptorSetLayout* layouts[] = {res.dsLayout.get()};
    snap::rhi::PipelineLayoutCreateInfo plInfo{};
    plInfo.setLayouts = layouts;
    res.pipelineLayout = device->createPipelineLayout(plInfo);

    // Render pass
    snap::rhi::RenderPassCreateInfo rpInfo{};
    rpInfo.attachments.resize(1);
    rpInfo.attachments[0].format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
    rpInfo.attachments[0].samples = snap::rhi::SampleCount::Count1;
    rpInfo.attachments[0].loadOp = snap::rhi::AttachmentLoadOp::Clear;
    rpInfo.attachments[0].storeOp = snap::rhi::AttachmentStoreOp::Store;
    rpInfo.attachments[0].initialLayout = snap::rhi::TextureLayout::Undefined;
    rpInfo.attachments[0].finalLayout = snap::rhi::TextureLayout::ColorAttachmentOptimal;

    rpInfo.subpasses.resize(1);
    rpInfo.subpasses[0].colorAttachments.resize(1);
    rpInfo.subpasses[0].colorAttachments[0] = {.attachment = 0,
                                               .layout = snap::rhi::TextureLayout::ColorAttachmentOptimal};
    res.renderPass = device->createRenderPass(rpInfo);

    // Render target texture
    snap::rhi::TextureCreateInfo texInfo{};
    texInfo.format = snap::rhi::PixelFormat::R8G8B8A8Unorm;
    texInfo.textureType = snap::rhi::TextureType::Texture2D;
    texInfo.textureUsage = snap::rhi::TextureUsage::ColorAttachment | snap::rhi::TextureUsage::TransferSrc |
                           snap::rhi::TextureUsage::Sampled;
    texInfo.sampleCount = snap::rhi::SampleCount::Count1;
    texInfo.mipLevels = 1;
    texInfo.size = {64, 64, 1};
    res.renderTarget = device->createTexture(texInfo);

    // Framebuffer
    snap::rhi::FramebufferCreateInfo fbInfo{};
    fbInfo.renderPass = res.renderPass.get();
    fbInfo.attachments = {res.renderTarget.get()};
    fbInfo.width = 64;
    fbInfo.height = 64;
    res.framebuffer = device->createFramebuffer(fbInfo);

    // Pipeline
    snap::rhi::RenderPipelineCreateInfo pipeInfo{};
    pipeInfo.stages = {res.shaders.vertexShader.get(), res.shaders.fragmentShader.get()};
    pipeInfo.pipelineLayout = res.pipelineLayout.get();
    pipeInfo.renderPass = res.renderPass.get();
    pipeInfo.subpass = 0;

    pipeInfo.vertexInputState.attributeDescription.resize(2);
    pipeInfo.vertexInputState.attributeDescription[0] = {
        .location = 0, .binding = 0, .offset = 0, .format = snap::rhi::VertexAttributeFormat::Float2};
    pipeInfo.vertexInputState.attributeDescription[1] = {
        .location = 1, .binding = 0, .offset = 8, .format = snap::rhi::VertexAttributeFormat::Float4};
    pipeInfo.vertexInputState.bindingDescription.resize(1);
    pipeInfo.vertexInputState.bindingDescription[0] = {.binding = 0, .stride = 24};

    pipeInfo.rasterizationState.rasterizationEnabled = true;
    pipeInfo.rasterizationState.cullMode = snap::rhi::CullMode::None;
    pipeInfo.colorBlendState.colorAttachmentsBlendState.resize(1);
    pipeInfo.colorBlendState.colorAttachmentsBlendState[0].colorWriteMask = snap::rhi::ColorMask::All;

    if (res.shaders.glPipelineInfo) {
        pipeInfo.glRenderPipelineInfo = res.shaders.glPipelineInfo;
    }

    res.pipeline = device->createRenderPipeline(pipeInfo);

    // Vertex buffer (3 verts: pos vec2 + color vec4 = 24 bytes each)
    snap::rhi::BufferCreateInfo vbInfo{};
    vbInfo.bufferUsage = snap::rhi::BufferUsage::VertexBuffer;
    vbInfo.memoryProperties = snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
    vbInfo.size = 3 * 24; // 3 vertices * 24 bytes
    res.vertexBuffer = device->createBuffer(vbInfo);
    {
        float verts[] = {
            // pos.x, pos.y, r, g, b, a
            0.0f,
            0.5f,
            1.0f,
            0.0f,
            0.0f,
            1.0f, //
            -0.5f,
            -0.5f,
            0.0f,
            1.0f,
            0.0f,
            1.0f, //
            0.5f,
            -0.5f,
            0.0f,
            0.0f,
            1.0f,
            1.0f, //
        };
        auto* mapped = res.vertexBuffer->map(snap::rhi::MemoryAccess::Write, 0, sizeof(verts));
        std::memcpy(mapped, verts, sizeof(verts));
        res.vertexBuffer->unmap();
    }

    // Uniform buffer (vec4 colorMultiplier = white)
    snap::rhi::BufferCreateInfo ubInfo{};
    ubInfo.bufferUsage = snap::rhi::BufferUsage::UniformBuffer;
    ubInfo.memoryProperties = snap::rhi::MemoryProperties::HostVisible | snap::rhi::MemoryProperties::HostCoherent;
    ubInfo.size = 16;
    res.uniformBuffer = device->createBuffer(ubInfo);
    {
        float ubo[] = {1.0f, 1.0f, 1.0f, 1.0f};
        auto* mapped = res.uniformBuffer->map(snap::rhi::MemoryAccess::Write, 0, sizeof(ubo));
        std::memcpy(mapped, ubo, sizeof(ubo));
        res.uniformBuffer->unmap();
    }

    // Descriptor pool & set
    snap::rhi::DescriptorPoolCreateInfo poolInfo{};
    poolInfo.maxSets = 1;
    poolInfo.descriptorCount[static_cast<size_t>(snap::rhi::DescriptorType::UniformBuffer)] = 1;
    res.descriptorPool = device->createDescriptorPool(poolInfo);

    snap::rhi::DescriptorSetCreateInfo dsInfo{};
    dsInfo.descriptorPool = res.descriptorPool.get();
    dsInfo.descriptorSetLayout = res.dsLayout.get();
    res.descriptorSet = device->createDescriptorSet(dsInfo);
    res.descriptorSet->bindUniformBuffer(0, res.uniformBuffer.get());

    return res;
}

} // namespace test_harness
