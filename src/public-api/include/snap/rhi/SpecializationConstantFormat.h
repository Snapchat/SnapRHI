//
//  SpecializationConstantFormat.h
//  SnapRHI
//
//  Created by Vladyslav Deviatkov on 20.05.2021.
//

#pragma once

#include <cstdint>

namespace snap::rhi {

/**
 * @brief Data format of a specialization constant.
 *
 * Specialization constants are provided through `snap::rhi::SpecializationInfo` as a raw byte buffer.
 * Each `SpecializationMapEntry` specifies the constant's @ref SpecializationConstantFormat so the value can be
 * interpreted and uploaded correctly.
 *
 * All formats are stored as 32-bit scalars in the data buffer; boolean values use 32-bit unsigned integer storage.
 */
enum class SpecializationConstantFormat : uint32_t {
    /**
     * @brief The format is not specified.
     */
    Undefined = 0,

    /**
     * @brief 32-bit boolean value stored as a 32-bit unsigned integer.
     *
     * Interpreted as a boolean scalar: zero means false, any non-zero value means true.
     */
    Bool32,

    /**
     * @brief 32-bit IEEE-754 floating point value.
     */
    Float,

    /**
     * @brief 32-bit signed integer value.
     */
    Int32,

    /**
     * @brief 32-bit unsigned integer value.
     */
    UInt32,

    /**
     * @brief Sentinel value.
     */
    Count,
};
} // namespace snap::rhi
