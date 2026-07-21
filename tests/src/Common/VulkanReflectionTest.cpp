#include <catch2/catch.hpp>

#if SNAP_RHI_TEST_VULKAN_SPIRV_AVAILABLE
#include "VulkanSPIRV.h"
#include "snap/rhi/backend/vulkan/Utils.hpp"

#include <algorithm>
#include <cstring>
#include <spirv_reflect.h>
#include <vector>

TEST_CASE("Vulkan reflection excludes built-ins without dropping vertex inputs", "[backend][vulkan][reflection]") {
    const auto byteCode = test_shaders::spirv::passthrough_vert;
    REQUIRE(byteCode.size() % sizeof(uint32_t) == 0);

    std::vector<uint32_t> wordCode(byteCode.size() / sizeof(uint32_t));
    std::memcpy(wordCode.data(), byteCode.data(), byteCode.size());

    SpvReflectShaderModule module{};
    REQUIRE(spvReflectCreateShaderModule(byteCode.size(), wordCode.data(), &module) == SPV_REFLECT_RESULT_SUCCESS);

    const auto reflections = snap::rhi::backend::vulkan::buildEntryPointReflection(wordCode, module);
    spvReflectDestroyShaderModule(&module);

    REQUIRE(reflections.size() == 1);
    CHECK(reflections.front().inputComponentCount == 6);
    CHECK(reflections.front().outputComponentCount == 4);
    const auto& attributes = reflections.front().vertexAttributes;
    REQUIRE(attributes.size() == 2);

    const auto position = std::ranges::find(attributes, 0u, &snap::rhi::reflection::VertexAttributeInfo::location);
    const auto color = std::ranges::find(attributes, 1u, &snap::rhi::reflection::VertexAttributeInfo::location);
    REQUIRE(position != attributes.end());
    REQUIRE(color != attributes.end());
    CHECK(position->name == "aPos");
    CHECK(color->name == "aColor");
}
#endif
