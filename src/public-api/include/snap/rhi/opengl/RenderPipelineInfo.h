#pragma once

#include "snap/rhi/Enums.h"
#include "snap/rhi/Limits.h"
#include "snap/rhi/opengl/PipelineInfo.h"

#include <vector>

namespace snap::rhi::opengl {
/**
 * @brief Maps a vertex shader input attribute name to its generic attribute index location.
 *
 * @details
 * In OpenGL, vertex data flows from buffers into the shader via "Generic Vertex Attributes."
 * These connections are established using an integer index (Location).
 *
 * This structure links the GLSL variable name (e.g., "in_Position") to that integer (e.g., 0),
 * allowing the engine to correctly configure `glVertexAttribPointer` and `glEnableVertexAttribArray`
 * inside the Vertex Array Object (VAO).
 */
struct VertexAttributeInfo {
    /**
     * @brief The name of the input variable in the Vertex Shader source code.
     * @note Used with `glGetAttribLocation` if the location is not explicitly set in the shader.
     */
    std::string name;

    /**
     * @brief The Generic Vertex Attribute Index.
     * @note Corresponds to `layout(location = X)` in GLSL.
     */
    uint32_t location = Undefined;

    friend auto operator<=>(const VertexAttributeInfo&, const VertexAttributeInfo&) noexcept = default;
};

/**
 * @brief Extended pipeline configuration specifically for Graphics (Render) pipelines.
 *
 * @details
 * Inherits the base resource reflection (UBOs, SSBOs) from `PipelineInfo` and adds
 * metadata specific to the vertex processing and rasterization stages.
 *
 * This structure provides the complete blueprint required to link an OpenGL `GLProgram`
 * with the engine's `VertexInputState` and descriptor management systems.
 */
struct RenderPipelineInfo : public PipelineInfo {
    /**
     * @brief The active vertex attributes discovered in the shader program.
     */
    std::vector<VertexAttributeInfo> vertexAttributes;

    friend auto operator<=>(const RenderPipelineInfo&, const RenderPipelineInfo&) noexcept = default;
};
} // namespace snap::rhi::opengl
