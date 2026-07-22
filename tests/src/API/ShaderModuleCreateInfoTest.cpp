#include "snap/rhi/Limits.h"
#include "snap/rhi/ShaderLibrary.hpp"
#include "snap/rhi/ShaderModule.hpp"

#include <catch2/catch.hpp>

#include <array>
#include <cstring>
#include <memory>
#include <string>

namespace {
class TestShaderModule final : public snap::rhi::ShaderModule {
public:
    explicit TestShaderModule(const snap::rhi::ShaderModuleCreateInfo& info) : snap::rhi::ShaderModule(nullptr, info) {}
};
} // namespace

TEST_CASE("ShaderModule owns non-owning create-info payloads", "[api][shader-module]") {
    auto library = std::make_shared<snap::rhi::ShaderLibrary>(nullptr, snap::rhi::ShaderLibraryCreateInfo{});
    std::string entryPoint = "main";
    snap::rhi::SpecializationMapEntry entry{
        .constantID = 3,
        .offset = 1,
        .format = snap::rhi::SpecializationConstantFormat::UInt32,
    };
    std::array<uint8_t, 5> data{};
    const uint32_t value = 0x12345678u;
    std::memcpy(data.data() + 1, &value, sizeof(value));

    auto module = std::make_shared<TestShaderModule>(snap::rhi::ShaderModuleCreateInfo{
        .name = entryPoint,
        .specializationInfo =
            {
                .mapEntryCount = 1,
                .pMapEntries = &entry,
                .dataSize = data.size(),
                .pData = data.data(),
            },
        .shaderLibrary = library.get(),
    });

    entryPoint.assign("changed");
    entry = {};
    data.fill(0);

    const auto& stored = module->getCreateInfo();
    CHECK(stored.name == "main");
    REQUIRE(stored.specializationInfo.mapEntryCount == 1);
    CHECK(stored.specializationInfo.pMapEntries[0].constantID == 3);
    uint32_t storedValue = 0;
    std::memcpy(&storedValue, static_cast<const uint8_t*>(stored.specializationInfo.pData) + 1, sizeof(storedValue));
    CHECK(storedValue == value);
    CHECK(stored.shaderLibrary == library.get());
    CHECK(module->weak_from_this().lock().get() == module.get());
}

TEST_CASE("ShaderModule rejects malformed specialization payloads", "[api][shader-module]") {
    auto library = std::make_shared<snap::rhi::ShaderLibrary>(nullptr, snap::rhi::ShaderLibraryCreateInfo{});
    CHECK_THROWS(TestShaderModule({.specializationInfo = {.mapEntryCount = 1}, .shaderLibrary = library.get()}));
    CHECK_THROWS(TestShaderModule({.specializationInfo = {.dataSize = 4}, .shaderLibrary = library.get()}));

    const snap::rhi::SpecializationMapEntry entry{
        .offset = 1,
        .format = snap::rhi::SpecializationConstantFormat::UInt32,
    };
    const uint32_t data = 0;
    CHECK_THROWS(TestShaderModule({.specializationInfo =
                                       {
                                           .mapEntryCount = 1,
                                           .pMapEntries = &entry,
                                           .dataSize = sizeof(data),
                                           .pData = &data,
                                       },
                                   .shaderLibrary = library.get()}));

    CHECK_THROWS(TestShaderModule({}));

    const std::array duplicateEntries{
        snap::rhi::SpecializationMapEntry{.constantID = 7, .format = snap::rhi::SpecializationConstantFormat::UInt32},
        snap::rhi::SpecializationMapEntry{.constantID = 7, .format = snap::rhi::SpecializationConstantFormat::UInt32},
    };
    CHECK_THROWS(TestShaderModule({.specializationInfo =
                                       {
                                           .mapEntryCount = static_cast<uint32_t>(duplicateEntries.size()),
                                           .pMapEntries = duplicateEntries.data(),
                                           .dataSize = sizeof(data),
                                           .pData = &data,
                                       },
                                   .shaderLibrary = library.get()}));

    const snap::rhi::SpecializationMapEntry outOfRangeID{
        .constantID = snap::rhi::SupportedLimit::MaxSpecializationConstants,
        .format = snap::rhi::SpecializationConstantFormat::UInt32,
    };
    CHECK_THROWS(TestShaderModule({.specializationInfo =
                                       {
                                           .mapEntryCount = 1,
                                           .pMapEntries = &outOfRangeID,
                                           .dataSize = sizeof(data),
                                           .pData = &data,
                                       },
                                   .shaderLibrary = library.get()}));
}
