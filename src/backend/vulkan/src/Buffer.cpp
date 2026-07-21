#include "snap/rhi/backend/vulkan/Buffer.h"
#include "snap/rhi/backend/vulkan/Device.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/VkDebugUtils.h"
#include "snap/rhi/common/small_vector.h"

namespace {
constexpr auto kBufferUsageMap = std::to_array<std::pair<snap::rhi::BufferUsage, VkBufferUsageFlagBits>>({
    {snap::rhi::BufferUsage::VertexBuffer, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT},
    {snap::rhi::BufferUsage::IndexBuffer, VK_BUFFER_USAGE_INDEX_BUFFER_BIT},
    {snap::rhi::BufferUsage::UniformBuffer, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT},
    {snap::rhi::BufferUsage::StorageBuffer, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT},
    {snap::rhi::BufferUsage::CopySrc, VK_BUFFER_USAGE_TRANSFER_SRC_BIT},
    {snap::rhi::BufferUsage::CopyDst, VK_BUFFER_USAGE_TRANSFER_DST_BIT},
    {snap::rhi::BufferUsage::TransferSrc, VK_BUFFER_USAGE_TRANSFER_SRC_BIT},
    {snap::rhi::BufferUsage::TransferDst, VK_BUFFER_USAGE_TRANSFER_DST_BIT},
    {snap::rhi::BufferUsage::IndirectBuffer, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT},
});

constexpr auto kMemoryPropertyMap = std::to_array<std::pair<snap::rhi::MemoryProperties, VkMemoryPropertyFlagBits>>({
    {snap::rhi::MemoryProperties::DeviceLocal, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT},
    {snap::rhi::MemoryProperties::HostVisible, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT},
    {snap::rhi::MemoryProperties::HostCoherent, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT},
    {snap::rhi::MemoryProperties::HostCached, VK_MEMORY_PROPERTY_HOST_CACHED_BIT},
});

VkBufferUsageFlags getVkBufferUsage(const snap::rhi::BufferUsage usage) {
    return snap::rhi::backend::vulkan::toVkFlags<kBufferUsageMap>(usage);
}

VkMemoryPropertyFlags toVkMemoryPropertyFlags(const snap::rhi::MemoryProperties bits) {
    return snap::rhi::backend::vulkan::toVkFlags<kMemoryPropertyMap>(bits);
}
} // unnamed namespace

namespace snap::rhi::backend::vulkan {
Buffer::Buffer(Device* vkDevice, const snap::rhi::BufferCreateInfo& info)
    : snap::rhi::Buffer(vkDevice, info), vkDevice(vkDevice->getVkLogicalDevice()) {
    const auto& validationLayer = vkDevice->getValidationLayer();
    {
        VkBufferCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        createInfo.pNext = nullptr;

        /**
         * https://registry.khronos.org/vulkan/specs/1.3-extensions/man/html/VkBufferCreateFlagBits.html
         * **/
        createInfo.flags = 0;

        createInfo.size = info.size;
        createInfo.usage = getVkBufferUsage(info.bufferUsage);

        /**
         * VK_SHARING_MODE_EXCLUSIVE specifies that access to any range or image subresource of the object will be
         * exclusive to a single queue family at a time
         *
         * SnapRHI always assume that subresource of the object will be exclusive to a single queue family at a
         * time
         * */
        createInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.queueFamilyIndexCount = 0;
        createInfo.pQueueFamilyIndices = nullptr;

        VkResult result = vkCreateBuffer(this->vkDevice, &createInfo, nullptr, &buffer);
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Buffer] cannot create buffer (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }

    {
        VkMemoryRequirements memRequirements{};
        vkGetBufferMemoryRequirements(this->vkDevice, buffer, &memRequirements);
        allocationSize = memRequirements.size;

        const auto memoryProperties = toVkMemoryPropertyFlags(info.memoryProperties);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.pNext = nullptr;
        allocInfo.allocationSize = memRequirements.size;
        allocInfo.memoryTypeIndex = vkDevice->chooseMemoryTypeIndex(memRequirements.memoryTypeBits, memoryProperties);

        const VkResult result = vkAllocateMemory(this->vkDevice, &allocInfo, nullptr, &memory);
        SNAP_RHI_VALIDATE(validationLayer,
                          result == VK_SUCCESS,
                          snap::rhi::ReportLevel::CriticalError,
                          snap::rhi::ValidationTag::CreateOp,
                          "[Vulkan::Buffer] cannot allocate memory for buffer (VkResult=%d, %s)",
                          static_cast<int>(result),
                          vkResultToString(result));
    }

    const VkResult bindResult = vkBindBufferMemory(this->vkDevice, buffer, memory, 0);
    SNAP_RHI_VALIDATE(validationLayer,
                      bindResult == VK_SUCCESS,
                      snap::rhi::ReportLevel::CriticalError,
                      snap::rhi::ValidationTag::CreateOp,
                      "[Vulkan::Buffer] cannot bind memory to buffer (VkResult=%d, %s)",
                      static_cast<int>(bindResult),
                      vkResultToString(bindResult));
}

Buffer::~Buffer() {
    vkDestroyBuffer(vkDevice, buffer, nullptr);
    vkFreeMemory(vkDevice, memory, nullptr);
}

std::byte* Buffer::map(const snap::rhi::MemoryAccess access, const uint64_t offset, const uint64_t size) {
    if (offset > info.size) {
        return nullptr;
    }
    const uint64_t fixedSize = size == WholeSize ? info.size - offset : size;

    void* data = nullptr;
    const VkResult result = vkMapMemory(vkDevice, memory, offset, fixedSize, 0, &data);
    if (result != VK_SUCCESS) {
        return nullptr;
    }

    assert(data);
    return static_cast<std::byte*>(data);
}

void Buffer::unmap() {
    vkUnmapMemory(vkDevice, memory);
}

namespace {
constexpr size_t kMappedRangesInlineCap = 8;

template<class Op>
void emitMappedMemoryOp(VkDevice vkDevice,
                        VkDeviceMemory memory,
                        std::span<const snap::rhi::MappedMemoryRange> ranges,
                        Op op) {
    if (ranges.empty()) {
        return;
    }

    snap::rhi::common::small_vector<VkMappedMemoryRange, kMappedRangesInlineCap> vkRanges;
    for (const auto& r : ranges) {
        vkRanges.push_back({
            .sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
            .pNext = nullptr,
            .memory = memory,
            .offset = r.offset,
            .size = (r.size == snap::rhi::WholeSize) ? VK_WHOLE_SIZE : r.size,
        });
    }
    op(vkDevice, static_cast<uint32_t>(vkRanges.size()), vkRanges.data());
}
} // namespace

void Buffer::flushMappedMemoryRanges(std::span<const snap::rhi::MappedMemoryRange> ranges) {
    emitMappedMemoryOp(vkDevice, memory, ranges, vkFlushMappedMemoryRanges);
}

void Buffer::invalidateMappedMemoryRanges(std::span<const snap::rhi::MappedMemoryRange> ranges) {
    emitMappedMemoryOp(vkDevice, memory, ranges, vkInvalidateMappedMemoryRanges);
}

uint64_t Buffer::getGPUMemoryUsage() const {
    return allocationSize;
}

void Buffer::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    setVkObjectDebugName(vkDevice, VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(buffer), label);
#endif
}
} // namespace snap::rhi::backend::vulkan
