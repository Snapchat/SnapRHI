#include "snap/rhi/ShaderModule.hpp"
#include "snap/rhi/Device.hpp"
#include "snap/rhi/Limits.h"
#include "snap/rhi/ShaderLibrary.hpp"
#include "snap/rhi/common/Throw.h"

#include <cstring>
#include <unordered_set>

namespace snap::rhi {
ShaderModule::ShaderModule(Device* device, const snap::rhi::ShaderModuleCreateInfo& info)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::ShaderModule), entryPointName(info.name), info(info) {
    if (info.shaderLibrary == nullptr) {
        snap::rhi::common::throwException("[SnapRHI] ShaderModuleCreateInfo::shaderLibrary must not be null");
    }
    if (info.shaderLibrary->getDevice() != device) {
        snap::rhi::common::throwException(
            "[SnapRHI] ShaderModuleCreateInfo::shaderLibrary must belong to the creating device");
    }
    const auto& specialization = info.specializationInfo;
    if (specialization.mapEntryCount != 0 && specialization.pMapEntries == nullptr) {
        snap::rhi::common::throwException(
            "[SnapRHI] SpecializationInfo::pMapEntries must not be null when mapEntryCount is non-zero");
    }
    if (specialization.dataSize != 0 && specialization.pData == nullptr) {
        snap::rhi::common::throwException(
            "[SnapRHI] SpecializationInfo::pData must not be null when dataSize is non-zero");
    }

    const uint32_t maxSpecializationConstants = device == nullptr ?
                                                    snap::rhi::SupportedLimit::MaxSpecializationConstants :
                                                    device->getCapabilities().maxSpecializationConstants;
    if (specialization.mapEntryCount > maxSpecializationConstants) {
        snap::rhi::common::throwException("[SnapRHI] SpecializationInfo::mapEntryCount exceeds the device capability");
    }

    std::unordered_set<uint32_t> constantIDs;
    constantIDs.reserve(specialization.mapEntryCount);
    for (uint32_t i = 0; i < specialization.mapEntryCount; ++i) {
        const auto& entry = specialization.pMapEntries[i];
        if (entry.format <= snap::rhi::SpecializationConstantFormat::Undefined ||
            entry.format >= snap::rhi::SpecializationConstantFormat::Count || entry.offset > specialization.dataSize ||
            specialization.dataSize - entry.offset < sizeof(uint32_t)) {
            snap::rhi::common::throwException("[SnapRHI] SpecializationMapEntry describes an invalid data range");
        }
        if (entry.constantID >= maxSpecializationConstants) {
            snap::rhi::common::throwException(
                "[SnapRHI] SpecializationMapEntry::constantID exceeds the device capability");
        }
        if (!constantIDs.insert(entry.constantID).second) {
            snap::rhi::common::throwException("[SnapRHI] SpecializationMapEntry::constantID values must be unique");
        }
    }

    if (specialization.mapEntryCount != 0) {
        specializationMapEntries.assign(specialization.pMapEntries,
                                        specialization.pMapEntries + specialization.mapEntryCount);
    }
    specializationData.resize(specialization.dataSize);
    if (specialization.dataSize != 0) {
        std::memcpy(specializationData.data(), specialization.pData, specialization.dataSize);
    }

    this->info.name = entryPointName;
    this->info.specializationInfo = {
        .mapEntryCount = static_cast<uint32_t>(specializationMapEntries.size()),
        .pMapEntries = specializationMapEntries.empty() ? nullptr : specializationMapEntries.data(),
        .dataSize = specializationData.size(),
        .pData = specializationData.empty() ? nullptr : specializationData.data(),
    };
}

ShaderModule::ShaderModule(Device* device, ShaderStage shaderStage)
    : snap::rhi::DeviceChild(device, snap::rhi::ResourceType::ShaderModule), info{.shaderStage = shaderStage} {}

ShaderStage ShaderModule::getShaderStage() const {
    return info.shaderStage;
}

const std::optional<reflection::ShaderModuleInfo>& ShaderModule::getReflectionInfo() const {
    return shaderReflection;
}

const snap::rhi::ShaderModuleCreateInfo& ShaderModule::getCreateInfo() const {
    return info;
}
} // namespace snap::rhi
