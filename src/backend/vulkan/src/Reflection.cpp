#include "snap/rhi/backend/vulkan/Utils.hpp"

#include <algorithm>
#include <functional>
#include <spirv_reflect.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
std::vector<snap::rhi::reflection::SpecializationInfo> buildSpecializationInfos(std::span<const uint32_t> code) {
    struct SpecConstFound {
        uint32_t resultId = 0;
        uint32_t typeId = 0;
    };

    static constexpr uint32_t SpvOpTypeBool = 20;
    static constexpr uint32_t SpvOpTypeInt = 21;
    static constexpr uint32_t SpvOpTypeFloat = 22;
    static constexpr uint32_t SpvOpSpecConstantTrue = 48;
    static constexpr uint32_t SpvOpSpecConstantFalse = 49;
    static constexpr uint32_t SpvOpSpecConstant = 50;
    static constexpr uint32_t SpvOpDecorate = 71;
    static constexpr uint32_t SpvDecorationSpecId = 1;
    static constexpr uint32_t SPIRV_HEADER_SIZE = 5;
    const uint32_t* ptr = code.data() + SPIRV_HEADER_SIZE;

    std::unordered_map<uint32_t, snap::rhi::SpecializationConstantFormat> typeNames;
    std::unordered_map<uint32_t, uint32_t> specIds;
    std::unordered_map<uint32_t, std::string> names;
    std::vector<SpecConstFound> constants;

    while (ptr < code.data() + code.size()) {
        if (ptr + 1 > code.data() + code.size())
            break;

        uint32_t opCodeAndSize = *ptr;
        uint32_t count = opCodeAndSize >> 16;
        uint32_t opCode = opCodeAndSize & 0xFFFF;

        if (count == 0 || ptr + count > code.data() + code.size()) {
            break;
        }

        if (opCode == SpvOpName) {
            uint32_t targetId = ptr[1];
            const char* namePtr = reinterpret_cast<const char*>(ptr + 2);
            names[targetId] = std::string(namePtr);
        } else if (opCode == SpvOpDecorate) {
            uint32_t targetId = ptr[1];
            uint32_t decoration = ptr[2];

            if (decoration == SpvDecorationSpecId) {
                uint32_t specIdVal = ptr[3];
                specIds[targetId] = specIdVal;
            }
        } else if (opCode == SpvOpTypeInt) {
            uint32_t resId = ptr[1];
            uint32_t width = ptr[2];
            uint32_t isSigned = ptr[3];

            snap::rhi::SpecializationConstantFormat format = isSigned ? snap::rhi::SpecializationConstantFormat::Int32 :
                                                                        snap::rhi::SpecializationConstantFormat::UInt32;
            assert(width == 32);
            if (width != 32) {
                format = snap::rhi::SpecializationConstantFormat::Undefined;
            }
            typeNames[resId] = format;
        } else if (opCode == SpvOpTypeFloat) {
            uint32_t resId = ptr[1];
            uint32_t width = ptr[2];

            snap::rhi::SpecializationConstantFormat format = snap::rhi::SpecializationConstantFormat::Float;
            assert(width == 32);
            if (width != 32) {
                format = snap::rhi::SpecializationConstantFormat::Undefined;
            }

            typeNames[resId] = format;
        } else if (opCode == SpvOpTypeBool) {
            uint32_t resId = ptr[1];
            const snap::rhi::SpecializationConstantFormat format = snap::rhi::SpecializationConstantFormat::Bool32;
            typeNames[resId] = format;
        } else if (opCode == SpvOpSpecConstant) {
            uint32_t typeId = ptr[1];
            uint32_t resultId = ptr[2];
            constants.push_back({resultId, typeId});
        } else if (opCode == SpvOpSpecConstantTrue || opCode == SpvOpSpecConstantFalse) {
            uint32_t typeId = ptr[1];
            uint32_t resultId = ptr[2];
            constants.push_back({resultId, typeId});
        }

        ptr += count;
    }

    std::vector<snap::rhi::reflection::SpecializationInfo> specInfos{};
    for (const auto& c : constants) {
        if (auto spIdItr = specIds.find(c.resultId); spIdItr != specIds.end()) {
            uint32_t id = spIdItr->second;

            auto format = snap::rhi::SpecializationConstantFormat::Undefined;
            if (auto typeNameItr = typeNames.find(c.typeId); typeNameItr != typeNames.end()) {
                format = typeNameItr->second;
            }

            std::string name;
            if (auto nameItr = names.find(c.resultId); nameItr != names.end()) {
                name = nameItr->second;
            }

            snap::rhi::reflection::SpecializationInfo specInfo{
                .name = name, .constantID = id, .format = format, .required = false};

            specInfos.push_back(specInfo);
        }
    }
    std::ranges::sort(specInfos, {}, &snap::rhi::reflection::SpecializationInfo::constantID);

    return specInfos;
}

snap::rhi::VertexAttributeFormat mapInputFormat(const SpvReflectInterfaceVariable* var) {
    if (!var) {
        return snap::rhi::VertexAttributeFormat::Undefined;
    }
    switch (var->format) {
        case SPV_REFLECT_FORMAT_R32_SFLOAT:
            return snap::rhi::VertexAttributeFormat::Float;
        case SPV_REFLECT_FORMAT_R32G32_SFLOAT:
            return snap::rhi::VertexAttributeFormat::Float2;
        case SPV_REFLECT_FORMAT_R32G32B32_SFLOAT:
            return snap::rhi::VertexAttributeFormat::Float3;
        case SPV_REFLECT_FORMAT_R32G32B32A32_SFLOAT:
            return snap::rhi::VertexAttributeFormat::Float4;

        case SPV_REFLECT_FORMAT_R32_SINT:
            return snap::rhi::VertexAttributeFormat::Int;
        case SPV_REFLECT_FORMAT_R32G32_SINT:
            return snap::rhi::VertexAttributeFormat::Int2;
        case SPV_REFLECT_FORMAT_R32G32B32_SINT:
            return snap::rhi::VertexAttributeFormat::Int3;
        case SPV_REFLECT_FORMAT_R32G32B32A32_SINT:
            return snap::rhi::VertexAttributeFormat::Int4;

        case SPV_REFLECT_FORMAT_R32_UINT:
            return snap::rhi::VertexAttributeFormat::UInt;
        case SPV_REFLECT_FORMAT_R32G32_UINT:
            return snap::rhi::VertexAttributeFormat::UInt2;
        case SPV_REFLECT_FORMAT_R32G32B32_UINT:
            return snap::rhi::VertexAttributeFormat::UInt3;
        case SPV_REFLECT_FORMAT_R32G32B32A32_UINT:
            return snap::rhi::VertexAttributeFormat::UInt4;

        case SPV_REFLECT_FORMAT_R16G16_SFLOAT:
            return snap::rhi::VertexAttributeFormat::HalfFloat2;
        case SPV_REFLECT_FORMAT_R16G16B16A16_SFLOAT:
            return snap::rhi::VertexAttributeFormat::HalfFloat4;

        case SPV_REFLECT_FORMAT_R16G16_SINT:
            return snap::rhi::VertexAttributeFormat::Short2;
        case SPV_REFLECT_FORMAT_R16G16B16A16_SINT:
            return snap::rhi::VertexAttributeFormat::Short4;

        case SPV_REFLECT_FORMAT_R16G16_UINT:
            return snap::rhi::VertexAttributeFormat::UnsignedShort2;
        case SPV_REFLECT_FORMAT_R16G16B16A16_UINT:
            return snap::rhi::VertexAttributeFormat::UnsignedShort4;

        default:
            return snap::rhi::VertexAttributeFormat::Undefined;
    }
}

snap::rhi::reflection::UniformFormat mapUniformFormat(const SpvReflectTypeDescription* type) {
    if (!type) {
        return snap::rhi::reflection::UniformFormat::Undefined;
    }

    const uint32_t flags = type->type_flags; // bitmask

    if ((flags & SPV_REFLECT_TYPE_FLAG_MATRIX) && type->traits.numeric.matrix.row_count > 0 &&
        type->traits.numeric.matrix.column_count > 0) {
        const uint32_t r = type->traits.numeric.matrix.row_count;
        const uint32_t c = type->traits.numeric.matrix.column_count;
        if (r == 2 && c == 2)
            return snap::rhi::reflection::UniformFormat::Float2x2;
        if (r == 3 && c == 3)
            return snap::rhi::reflection::UniformFormat::Float3x3;
        if (r == 4 && c == 4)
            return snap::rhi::reflection::UniformFormat::Float4x4;
        return snap::rhi::reflection::UniformFormat::Undefined;
    }

    const uint32_t vecCount =
        type->traits.numeric.vector.component_count == 0 ? 1 : type->traits.numeric.vector.component_count;
    auto pick = [&](snap::rhi::reflection::UniformFormat s,
                    snap::rhi::reflection::UniformFormat v2,
                    snap::rhi::reflection::UniformFormat v3,
                    snap::rhi::reflection::UniformFormat v4) {
        switch (vecCount) {
            case 1:
                return s;
            case 2:
                return v2;
            case 3:
                return v3;
            case 4:
                return v4;
            default:
                return snap::rhi::reflection::UniformFormat::Undefined;
        }
    };

    if (flags & SPV_REFLECT_TYPE_FLAG_BOOL) {
        return pick(snap::rhi::reflection::UniformFormat::Bool,
                    snap::rhi::reflection::UniformFormat::Bool2,
                    snap::rhi::reflection::UniformFormat::Bool3,
                    snap::rhi::reflection::UniformFormat::Bool4);
    }

    if (flags & SPV_REFLECT_TYPE_FLAG_INT) {
        const bool signedness = type->traits.numeric.scalar.signedness != 0; // 1 signed, 0 unsigned
        if (signedness) {
            return pick(snap::rhi::reflection::UniformFormat::Int,
                        snap::rhi::reflection::UniformFormat::Int2,
                        snap::rhi::reflection::UniformFormat::Int3,
                        snap::rhi::reflection::UniformFormat::Int4);
        } else {
            return pick(snap::rhi::reflection::UniformFormat::UInt,
                        snap::rhi::reflection::UniformFormat::UInt2,
                        snap::rhi::reflection::UniformFormat::UInt3,
                        snap::rhi::reflection::UniformFormat::UInt4);
        }
    }

    if (flags & SPV_REFLECT_TYPE_FLAG_FLOAT) {
        return pick(snap::rhi::reflection::UniformFormat::Float,
                    snap::rhi::reflection::UniformFormat::Float2,
                    snap::rhi::reflection::UniformFormat::Float3,
                    snap::rhi::reflection::UniformFormat::Float4);
    }

    return snap::rhi::reflection::UniformFormat::Undefined;
}

snap::rhi::reflection::TextureType mapTextureType(const SpvReflectDescriptorBinding* b) {
    if (!b)
        return snap::rhi::reflection::TextureType::Undefined;
    switch (b->image.dim) {
        case SpvDim1D:
            return b->image.arrayed ? snap::rhi::reflection::TextureType::Texture1DArray :
                                      snap::rhi::reflection::TextureType::Texture1D;
        case SpvDim2D:
            if (b->image.ms && b->image.arrayed)
                return snap::rhi::reflection::TextureType::Texture2DMSArray;
            if (b->image.ms)
                return snap::rhi::reflection::TextureType::Texture2DMS;
            return b->image.arrayed ? snap::rhi::reflection::TextureType::Texture2DArray :
                                      snap::rhi::reflection::TextureType::Texture2D;
        case SpvDim3D:
            return snap::rhi::reflection::TextureType::Texture3D;
        case SpvDimCube:
            return b->image.arrayed ? snap::rhi::reflection::TextureType::TextureCubeArray :
                                      snap::rhi::reflection::TextureType::TextureCube;
        default:
            return snap::rhi::reflection::TextureType::Undefined;
    }
}

snap::rhi::reflection::ImageAccess mapImageAccess(const SpvReflectDescriptorBinding* b) {
    if (!b || b->descriptor_type != SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
        return snap::rhi::reflection::ImageAccess::Undefined;
    }
    // SPIRV-Reflect does not reliably expose per-binding read/write access;
    // conservatively report ReadWrite for storage images.
    return snap::rhi::reflection::ImageAccess::ReadWrite;
}

snap::rhi::reflection::StorageBufferAccess mapStorageBufferAccess(const SpvReflectDescriptorBinding* b) {
    if (!b || b->descriptor_type != SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
        return snap::rhi::reflection::StorageBufferAccess::Undefined;
    }
    // SPIRV-Reflect does not expose NonWritable decoration; conservatively assume ReadWrite.
    return snap::rhi::reflection::StorageBufferAccess::ReadWrite;
}
} // namespace

namespace snap::rhi::backend::vulkan {
std::vector<EntryPointReflection> buildEntryPointReflection(std::span<const uint32_t> code,
                                                            const SpvReflectShaderModule& spvModule) {
    auto specInfos = buildSpecializationInfos(code);

    std::vector<EntryPointReflection> result;
    uint32_t entryPointCount = spvModule.entry_point_count;
    result.reserve(entryPointCount);

    auto buildBlockMembers = [](const SpvReflectBlockVariable& block) {
        std::vector<snap::rhi::reflection::BufferMemberInfo> members;
        members.reserve(block.member_count * 4);

        for (uint32_t i = 0; i < block.member_count; ++i) {
            const SpvReflectBlockVariable& m = block.members[i];
            snap::rhi::reflection::BufferMemberInfo info{};
            info.name = m.name ? m.name : (std::string("member") + std::to_string(i));
            info.offset = m.offset;
            info.stride = m.padded_size;
            info.arraySize = m.array.dims_count ? m.array.dims[0] : 0;
            info.format = mapUniformFormat(m.type_description);
            members.push_back(info);
        }

        struct StackEntry {
            const SpvReflectBlockVariable* var;
            std::string name;
            uint32_t baseOffset;
        };
        std::vector<StackEntry> stack;
        stack.reserve(block.member_count * 4);

        for (uint32_t i = 0; i < block.member_count; ++i) {
            const SpvReflectBlockVariable& m = block.members[i];
            if (m.member_count > 0 || (m.array.dims_count > 0 && m.array.dims[0] > 0)) {
                stack.push_back({&m, m.name ? m.name : (std::string("member") + std::to_string(i)), m.offset});
            }
        }

        auto pushLeaf = [&](const SpvReflectBlockVariable& var, const std::string& fullName, uint32_t offset) {
            snap::rhi::reflection::BufferMemberInfo leaf{};
            leaf.name = fullName;
            leaf.offset = offset;
            leaf.stride = var.padded_size;
            leaf.arraySize = var.array.dims_count ? var.array.dims[0] : 0;
            leaf.format = mapUniformFormat(var.type_description);
            members.push_back(leaf);
        };

        // Recursively expand multi-dimensional array preserving each dimension in name.
        // We only have top-level stride from SPIRV-Reflect (stride between elements of dim0). For inner dimensions
        // SPIR-V arr-of-arr layout implies stride(innerDimIdx) = stride(parent) / dimSize(parentIdx) (heuristic).
        std::function<void(const SpvReflectBlockVariable&,
                           uint32_t /*dimIdx*/,
                           uint32_t /*baseOffset*/,
                           const std::string& /*baseName*/,
                           uint32_t /*currentStride*/)>
            expandMultiDim;
        expandMultiDim = [&](const SpvReflectBlockVariable& var,
                             uint32_t dimIdx,
                             uint32_t baseOffset,
                             const std::string& baseName,
                             uint32_t currentStride) {
            if (dimIdx >= var.array.dims_count) {
                if (var.member_count > 0) {
                    for (uint32_t m = 0; m < var.member_count; ++m) {
                        const auto& child = var.members[m];
                        std::string childName =
                            baseName + "." + (child.name ? child.name : (std::string("member") + std::to_string(m)));
                        uint32_t childOffset = baseOffset + child.offset;
                        if (child.array.dims_count > 0) {
                            if (child.member_count > 0 || child.array.dims_count > 0) {
                                if (child.array.dims_count > 0) {
                                    uint32_t stride0 = child.array.stride ? child.array.stride : child.padded_size;
                                    expandMultiDim(child, 0, childOffset, childName, stride0);
                                    continue;
                                }
                            }
                        }
                        if (child.member_count > 0) {
                            stack.push_back({&child, childName, childOffset});
                        } else {
                            pushLeaf(child, childName, childOffset);
                        }
                    }
                } else {
                    pushLeaf(var, baseName, baseOffset);
                }
                return;
            }

            uint32_t dimSize = var.array.dims[dimIdx];
            if (dimSize == 0) {
                return;
            }
            uint32_t nextStride = currentStride;
            if (dimSize > 0) {
                if (dimIdx + 1 < var.array.dims_count && (currentStride % dimSize) == 0) {
                    nextStride = currentStride / dimSize;
                }
            }
            for (uint32_t idx = 0; idx < dimSize; ++idx) {
                uint32_t elementOffset = baseOffset + idx * currentStride;
                std::string elementName = baseName + "[" + std::to_string(idx) + "]";
                expandMultiDim(var, dimIdx + 1, elementOffset, elementName, nextStride);
            }
        };

        while (!stack.empty()) {
            StackEntry current = stack.back();
            stack.pop_back();
            const SpvReflectBlockVariable& var = *current.var;
            const bool isStruct = var.member_count > 0;
            const bool isArray = var.array.dims_count > 0 && var.array.dims[0] > 0;

            if (isArray) {
                uint32_t stride0 = var.array.stride ? var.array.stride : var.padded_size; // fallback
                expandMultiDim(var, 0, current.baseOffset, current.name, stride0);
            } else if (isStruct) {
                for (uint32_t m = 0; m < var.member_count; ++m) {
                    const SpvReflectBlockVariable& child = var.members[m];
                    std::string childName =
                        current.name + "." + (child.name ? child.name : (std::string("member") + std::to_string(m)));
                    uint32_t childOffset = current.baseOffset + child.offset;
                    if (child.member_count > 0 || (child.array.dims_count > 0 && child.array.dims[0] > 0)) {
                        stack.push_back({&child, childName, childOffset});
                    } else {
                        pushLeaf(child, childName, childOffset);
                    }
                }
            } else {
                pushLeaf(var, current.name, current.baseOffset);
            }
        }

        std::ranges::sort(members, std::ranges::less{}, &snap::rhi::reflection::BufferMemberInfo::offset);
        return members;
    };

    for (uint32_t epIndex = 0; epIndex < entryPointCount; ++epIndex) {
        const SpvReflectEntryPoint& spvEntryPoint = spvModule.entry_points[epIndex];
        EntryPointReflection reflection{};

        reflection.entryPointInfo.name = spvEntryPoint.name ? spvEntryPoint.name : "";
        switch (spvEntryPoint.shader_stage) {
            case SPV_REFLECT_SHADER_STAGE_VERTEX_BIT:
                reflection.entryPointInfo.stage = snap::rhi::ShaderStage::Vertex;
                break;
            case SPV_REFLECT_SHADER_STAGE_FRAGMENT_BIT:
                reflection.entryPointInfo.stage = snap::rhi::ShaderStage::Fragment;
                break;
            case SPV_REFLECT_SHADER_STAGE_COMPUTE_BIT:
                reflection.entryPointInfo.stage = snap::rhi::ShaderStage::Compute;
                break;
            default:
                reflection.entryPointInfo.stage = snap::rhi::ShaderStage::Vertex;
                break;
        }

        reflection.entryPointInfo.specializationsInfo = specInfos;

        if (spvEntryPoint.shader_stage == SPV_REFLECT_SHADER_STAGE_VERTEX_BIT) {
            uint32_t inputVarCount = 0;
            spvReflectEnumerateEntryPointInputVariables(&spvModule, spvEntryPoint.name, &inputVarCount, nullptr);
            if (inputVarCount) {
                std::vector<SpvReflectInterfaceVariable*> inputVars(inputVarCount);
                spvReflectEnumerateEntryPointInputVariables(
                    &spvModule, spvEntryPoint.name, &inputVarCount, inputVars.data());
                for (auto* var : inputVars) {
                    if (!var)
                        continue;
                    if ((var->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) != 0)
                        continue;
                    snap::rhi::reflection::VertexAttributeInfo attr{};
                    attr.name = var->name ? var->name : "";
                    attr.location = var->location;
                    attr.format = mapInputFormat(var);
                    reflection.vertexAttributes.push_back(attr);
                }
            }
        }

        {
            auto countUserComponents = [&](auto enumerateFn) -> uint32_t {
                uint32_t varCount = 0;
                enumerateFn(&spvModule, spvEntryPoint.name, &varCount, nullptr);
                if (varCount == 0) {
                    return 0;
                }
                std::vector<SpvReflectInterfaceVariable*> vars(varCount);
                enumerateFn(&spvModule, spvEntryPoint.name, &varCount, vars.data());
                uint32_t components = 0;
                for (const auto* var : vars) {
                    if (!var || (var->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) != 0) {
                        continue;
                    }
                    components += var->numeric.vector.component_count > 0 ? var->numeric.vector.component_count : 1;
                }
                return components;
            };
            reflection.inputComponentCount = countUserComponents(spvReflectEnumerateEntryPointInputVariables);
            reflection.outputComponentCount = countUserComponents(spvReflectEnumerateEntryPointOutputVariables);
        }

        uint32_t descriptorSetCount = 0;
        spvReflectEnumerateDescriptorSets(&spvModule, &descriptorSetCount, nullptr);
        if (descriptorSetCount) {
            std::vector<SpvReflectDescriptorSet*> spvSets(descriptorSetCount);
            spvReflectEnumerateDescriptorSets(&spvModule, &descriptorSetCount, spvSets.data());
            for (auto* spvSet : spvSets) {
                if (!spvSet)
                    continue;
                snap::rhi::reflection::DescriptorSetInfo setInfo{};
                setInfo.binding = spvSet->set;
                std::unordered_set<std::string> processedNames;

                for (uint32_t bindingIndex = 0; bindingIndex < spvSet->binding_count; ++bindingIndex) {
                    const SpvReflectDescriptorBinding* binding = spvSet->bindings[bindingIndex];
                    if (!binding)
                        continue;
                    const char* bindingName = binding->name ? binding->name : "";
                    if (processedNames.count(bindingName))
                        continue;
                    processedNames.insert(bindingName);

                    // SPIRV-Reflect `count`: 1 scalar, N fixed array, 0 runtime array — translate 0 to the RHI's
                    // DescriptorCountUnbounded sentinel (0 means "unset -> scalar" in the layout path).
                    const uint32_t reflectedDescriptorCount =
                        binding->count == 0u ? snap::rhi::DescriptorCountUnbounded : binding->count;

                    switch (binding->descriptor_type) {
                        case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER: {
                            snap::rhi::reflection::UniformBufferInfo ubo{};
                            ubo.name = bindingName;
                            ubo.binding = binding->binding;
                            ubo.size = binding->block.size;
                            ubo.descriptorCount = reflectedDescriptorCount;
                            if (binding->block.member_count) {
                                ubo.membersInfo = buildBlockMembers(binding->block);
                            }
                            setInfo.uniformBuffers.push_back(ubo);
                        } break;
                        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER: {
                            snap::rhi::reflection::StorageBufferInfo sb{};
                            sb.name = bindingName;
                            sb.binding = binding->binding;
                            sb.size = binding->block.size;
                            sb.access = mapStorageBufferAccess(binding);
                            sb.descriptorCount = reflectedDescriptorCount;
                            if (binding->block.member_count) {
                                sb.membersInfo = buildBlockMembers(binding->block);
                            }
                            setInfo.storageBuffers.push_back(sb);
                        } break;
                        case SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
                        case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLED_IMAGE: {
                            snap::rhi::reflection::SampledTextureInfo tex{};
                            tex.name = bindingName;
                            tex.binding = binding->binding;
                            tex.type = mapTextureType(binding);
                            tex.descriptorCount = reflectedDescriptorCount;
                            setInfo.sampledTextures.push_back(tex);
                        } break;
                        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE: {
                            snap::rhi::reflection::StorageTextureInfo st{};
                            st.name = bindingName;
                            st.binding = binding->binding;
                            st.type = mapTextureType(binding);
                            st.access = mapImageAccess(binding);
                            st.descriptorCount = reflectedDescriptorCount;
                            setInfo.storageTextures.push_back(st);
                        } break;
                        case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER: {
                            snap::rhi::reflection::SamplerInfo si{};
                            si.name = bindingName;
                            si.binding = binding->binding;
                            si.type = snap::rhi::reflection::SamplerType::Sampler;
                            si.descriptorCount = reflectedDescriptorCount;
                            setInfo.samplers.push_back(si);
                        } break;
                        default:
                            break;
                    }
                }

                reflection.descriptorSetInfo.push_back(setInfo);
            }
        }

        result.push_back(std::move(reflection));
    }

    return result;
}
} // namespace snap::rhi::backend::vulkan
