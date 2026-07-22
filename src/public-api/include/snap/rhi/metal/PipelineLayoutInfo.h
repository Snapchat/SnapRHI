#pragma once

#include "snap/rhi/Limits.h"

#include <compare>
#include <cstdint>

namespace snap::rhi::metal {
/**
 * @brief Metal-specific configuration for a Pipeline Layout.
 *
 * @details
 * Captures the Metal binding-table contract that pipelines built against this layout follow:
 * - the vertex-buffer base slot that shifts vertex buffers above the argument-buffer slots
 *   reserved for descriptor sets;
 * - the slot index of the auxiliary dynamic-offsets buffer.
 *
 * Both values describe the shader-binding ABI for *any* pipeline that uses this layout, so
 * they live on `PipelineLayoutCreateInfo` rather than on each pipeline's create info.
 */
struct PipelineLayoutInfo {
    /**
     * @brief Default binding slot for Vertex Buffers to avoid collision with Argument Buffers.
     * @note Metal reserves slots 0..30 for both resources and vertex buffers.
     */
    static constexpr uint32_t DefaultVertexBufferBindingBase = 23;

    /**
     * @brief The starting binding slot index for vertex buffers in the Metal Vertex Shader.
     *
     * @details
     * Metal shares the same binding table (slots 0-30) for both Buffer Resources (Argument Buffers, UBOs)
     * and Vertex Attributes (Vertex Buffers).
     *
     * To prevent collisions, we reserve the lower slots (e.g., 0-22) for Descriptor Sets/Argument Buffers
     * and shift all Vertex Buffers to the upper slots (e.g., 23+).
     *
     * Example:
     * - `vertexBufferBindingBase` = 23.
     * - Input Layout defines a vertex stream at binding 0.
     * - Engine binds the actual `MTLBuffer` to `vertex_buffer(23)`.
     */
    uint32_t vertexBufferBindingBase = DefaultVertexBufferBindingBase;

    /**
     * @brief The global binding slot index where the "Auxiliary Dynamic Offsets Buffer" is bound.
     *
     * @details
     * **The Implicit Packing Contract:**
     * The engine assumes dynamic offsets are packed linearly in this buffer, strictly following
     * the order of Set Index -> Binding Index -> Array Element defined in the Pipeline Layout.
     *
     * ### Packing Example
     * **Logical Layout (Descriptor Sets):**
     * - **Set 0**: Binding 5 (DynUBO), Binding 8 (DynUBO[2] Array)
     * - **Set 1**: Binding 2 (DynSSBO)
     *
     * **Physical Layout (Auxiliary Buffer Contents):**
     * The buffer must contain exactly 4 `uint32_t` values in this specific order:
     *
     * | Index | Value Origin                  | Description                      |
     * | :---  | :---                          | :---                             |
     * | `0`   | Set 0, Binding 5              | Offset for the first UBO         |
     * | `1`   | Set 0, Binding 8, Element `0` | Offset for first item in array   |
     * | `2`   | Set 0, Binding 8, Element `1` | Offset for second item in array  |
     * | `3`   | Set 1, Binding 2              | Offset for the SSBO              |
     *
     * When calling `bindDescriptorSet`, the engine copies the user-provided offsets into
     * the corresponding slice of this array (e.g., Set 1 writes to index 3).
     *
     * @note If `snap::rhi::Undefined`, dynamic buffers support is disabled for this layout.
     */
    uint32_t auxiliaryDynamicOffsetsBinding = snap::rhi::Undefined;

    friend auto operator<=>(const PipelineLayoutInfo&, const PipelineLayoutInfo&) noexcept = default;
};
} // namespace snap::rhi::metal
