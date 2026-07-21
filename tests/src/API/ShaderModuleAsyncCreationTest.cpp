//
//  ShaderModuleAsyncCreationTest.cpp
//  unitest-catch2
//
//  Failure-path tests for asynchronous shader module creation.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "TestHarness/DeviceTestFixture.h"
#include "TestHarness/ShaderHelper.h"

#include <catch2/catch.hpp>

TEST_CASE("ShaderModule — async creation failure is reported on every access", "[api][shader-module]") {
    for (auto api : test_harness::getAvailableAPIs()) {
        if (api != snap::rhi::API::Metal) {
            continue;
        }
        auto ctx = test_harness::createTestContext(api);
        if (!ctx) {
            continue;
        }
        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto shaders = test_harness::createPassthroughShaders(ctx->device.get());
            REQUIRE(shaders.has_value());

            snap::rhi::ShaderModuleCreateInfo info{};
            info.shaderStage = snap::rhi::ShaderStage::Vertex;
            info.name = "nonexistent_entry_point";
            info.shaderLibrary = shaders->library.get();
            info.createFlags = snap::rhi::ShaderModuleCreateFlags::AllowAsyncCreation;

            auto module = ctx->device->createShaderModule(info);
            REQUIRE(module != nullptr);

            CHECK_THROWS(module->getReflectionInfo());
            CHECK_THROWS(module->getReflectionInfo());
        }
    }
}
