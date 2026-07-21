#include "snap/rhi/backend/metal/ShaderModule.h"
#include "snap/rhi/backend/metal/Device.h"
#include "snap/rhi/backend/metal/ShaderLibrary.h"
#include "snap/rhi/backend/metal/Utils.h"
#include <snap/rhi/common/Throw.h>

#include <cstring>

namespace {
snap::rhi::reflection::ShaderModuleInfo buildShaderReflection(const id<MTLFunction>& func) {
    snap::rhi::reflection::ShaderModuleInfo info{};

    for (size_t i = 0; i < func.vertexAttributes.count; ++i) {
        const auto& attrib = func.vertexAttributes[i];

        if (attrib.isActive == YES) {
            snap::rhi::reflection::VertexAttributeInfo vertexInfo{};
            vertexInfo.name = snap::rhi::backend::metal::getString(attrib.name);
            vertexInfo.location = static_cast<uint32_t>(attrib.attributeIndex);
            vertexInfo.format = snap::rhi::backend::metal::convertToVtxFormat(attrib.attributeType);

            info.vertexAttributes.push_back(vertexInfo);
        }
    }

    return info;
}

MTLFunctionConstantValues* prepareFunctionConstants(const snap::rhi::SpecializationInfo& info) {
    MTLFunctionConstantValues* constantValues = [MTLFunctionConstantValues new];
    for (uint32_t i = 0; i < info.mapEntryCount; ++i) {
        const auto* pData = static_cast<const uint8_t*>(info.pData) + info.pMapEntries[i].offset;
        auto loadValue = [pData]<typename T>() {
            T value;
            std::memcpy(&value, pData, sizeof(T));
            return value;
        };
        switch (info.pMapEntries[i].format) {
            case snap::rhi::SpecializationConstantFormat::Bool32: {
                assert(info.pMapEntries[i].offset <= info.dataSize &&
                       info.dataSize - info.pMapEntries[i].offset >= sizeof(uint32_t));
                const bool boolValue = loadValue.template operator()<uint32_t>() != 0;
                [constantValues setConstantValue:&boolValue
                                            type:MTLDataTypeBool
                                         atIndex:info.pMapEntries[i].constantID];
            } break;

            case snap::rhi::SpecializationConstantFormat::Float: {
                assert(info.pMapEntries[i].offset <= info.dataSize &&
                       info.dataSize - info.pMapEntries[i].offset >= sizeof(float));
                const float value = loadValue.template operator()<float>();
                [constantValues setConstantValue:&value type:MTLDataTypeFloat atIndex:info.pMapEntries[i].constantID];
            } break;

            case snap::rhi::SpecializationConstantFormat::Int32: {
                assert(info.pMapEntries[i].offset <= info.dataSize &&
                       info.dataSize - info.pMapEntries[i].offset >= sizeof(int32_t));
                const int32_t value = loadValue.template operator()<int32_t>();
                [constantValues setConstantValue:&value type:MTLDataTypeInt atIndex:info.pMapEntries[i].constantID];
            } break;

            case snap::rhi::SpecializationConstantFormat::UInt32: {
                assert(info.pMapEntries[i].offset <= info.dataSize &&
                       info.dataSize - info.pMapEntries[i].offset >= sizeof(uint32_t));
                const uint32_t value = loadValue.template operator()<uint32_t>();
                [constantValues setConstantValue:&value type:MTLDataTypeUInt atIndex:info.pMapEntries[i].constantID];
            } break;

            default:
                snap::rhi::common::throwException("[prepareFunctionConstants] invalid SpecializationConstantFormat");
        }
    }
    return constantValues;
}
} // unnamed namespace

namespace snap::rhi::backend::metal {
ShaderModule::ShaderModule(Device* mtlDevice, const snap::rhi::ShaderModuleCreateInfo& info)
    : snap::rhi::ShaderModule(mtlDevice, info) {
    const auto& storedInfo = getCreateInfo();
    auto mtlShaderLibrary =
        snap::rhi::backend::common::smart_cast<snap::rhi::backend::metal::ShaderLibrary>(storedInfo.shaderLibrary);

    const id<MTLLibrary>& library = mtlShaderLibrary->getMtlLibrary();
    MTLFunctionConstantValues* constantValues = prepareFunctionConstants(storedInfo.specializationInfo);
    NSString* entryName = snap::rhi::backend::metal::getString(storedInfo.name);

    auto onCompleteFunc = [this](id<MTLFunction> function, NSError* error) {
        try {
            if (error != nil || function == nil) {
                std::string description = "[ShaderModule] Failed to create shader module";
                if (error != nil) {
                    description += ": " + getString(error.description);
                }
                snap::rhi::common::throwException(description);
            }

            this->function = function;
            this->shaderReflection = buildShaderReflection(function);
            this->asyncPromise.set_value();
        } catch (...) {
            this->asyncPromise.set_exception(std::current_exception());
        }
    };

    asyncFuture = asyncPromise.get_future();

    bool isAsync =
        (info.createFlags & ShaderModuleCreateFlags::AllowAsyncCreation) == ShaderModuleCreateFlags::AllowAsyncCreation;
    if (isAsync) {
        [library newFunctionWithName:entryName constantValues:constantValues completionHandler:onCompleteFunc];
    } else {
        NSError* error = nil;
        function = [library newFunctionWithName:entryName constantValues:constantValues error:&error];
        onCompleteFunc(function, error);
    }
}

ShaderModule::~ShaderModule() {
    if (asyncFuture.valid()) {
        asyncFuture.wait();
    }
}

void ShaderModule::sync() const {
    std::call_once(syncFlag, [this]() {
        if (asyncFuture.valid()) {
            asyncFuture.get();
        }
    });
}

const std::optional<reflection::ShaderModuleInfo>& ShaderModule::getReflectionInfo() const {
    sync();
    return snap::rhi::ShaderModule::getReflectionInfo();
}

const id<MTLFunction>& ShaderModule::getFunction() const {
    sync();
    return function;
}

void ShaderModule::setDebugLabel(std::string_view label) {
#if SNAP_RHI_ENABLE_DEBUG_LABELS
    ObjectDebugMarkers::setDebugLabel(label);
    function.label = [NSString stringWithUTF8String:std::string(label).c_str()];
#endif
}

} // namespace snap::rhi::backend::metal
