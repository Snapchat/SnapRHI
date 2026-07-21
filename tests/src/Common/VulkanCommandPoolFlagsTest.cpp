#include "snap/rhi/Enums.h"

#include <catch2/catch.hpp>

#include <array>

#if SNAP_RHI_ENABLE_BACKEND_VULKAN
#include "snap/rhi/backend/vulkan/Utils.hpp"
#include "snap/rhi/backend/vulkan/vulkan.h"

TEST_CASE("Vulkan command pool - Native reset capability follows retention policy", "[backend][vulkan][command-pool]") {
    using Flags = snap::rhi::CommandPoolCreateFlags;
    struct Case {
        Flags flags;
        bool freeOnRelease;
    };

    constexpr std::array cases{
        Case{Flags::None, false},
        Case{Flags::AllowCommandBufferReset, false},
        Case{Flags::Transient, false},
        Case{Flags::UnretainedResources, true},
        Case{Flags::AllowCommandBufferReset | Flags::Transient, false},
        Case{Flags::AllowCommandBufferReset | Flags::UnretainedResources, false},
        Case{Flags::Transient | Flags::UnretainedResources, true},
        Case{Flags::All, false},
    };

    for (const auto& testCase : cases) {
        INFO("flags=" << static_cast<uint32_t>(testCase.flags));
        const auto nativeFlags = snap::rhi::backend::vulkan::toVkCommandPoolCreateFlags(testCase.flags);
        const bool hasNativeIndividualReset = (nativeFlags & VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT) != 0;
        CHECK(hasNativeIndividualReset == !testCase.freeOnRelease);
        CHECK(snap::rhi::backend::vulkan::shouldFreeNativeCommandBufferOnRelease(testCase.flags) ==
              testCase.freeOnRelease);
    }

    const auto transientFlags = snap::rhi::backend::vulkan::toVkCommandPoolCreateFlags(Flags::Transient);
    CHECK((transientFlags & VK_COMMAND_POOL_CREATE_TRANSIENT_BIT) != 0);
    CHECK((snap::rhi::backend::vulkan::toVkCommandPoolCreateFlags(Flags::None) &
           VK_COMMAND_POOL_CREATE_TRANSIENT_BIT) == 0);

    CHECK((snap::rhi::backend::vulkan::toVkCommandPoolResetFlags(Flags::Transient) &
           VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT) != 0);
    CHECK((snap::rhi::backend::vulkan::toVkCommandBufferResetFlags(Flags::Transient) &
           VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT) != 0);
    CHECK(snap::rhi::backend::vulkan::toVkCommandPoolResetFlags(Flags::None) == 0);
    CHECK(snap::rhi::backend::vulkan::toVkCommandBufferResetFlags(Flags::None) == 0);
}
#endif
