#pragma once

#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/common/move_only_function.h"

#include <utility>

namespace snap::rhi::backend::opengl {
class Device;

template<bool IsCompiled = true>
class ErrorCheckGuard final {
public:
    template<typename Callback>
    ErrorCheckGuard(snap::rhi::backend::opengl::Device* glDevice, bool isEnabled, Callback&& callback)
        : device(isEnabled ? glDevice : nullptr), onErrorCallback(std::forward<Callback>(callback)) {
        handleOpenGLErrors();
    }

    ~ErrorCheckGuard() noexcept(false);

private:
    void handleOpenGLErrors();

    snap::rhi::backend::opengl::Device* device = nullptr;
    snap::rhi::common::move_only_function<void()> onErrorCallback;
};

template<>
void ErrorCheckGuard<true>::handleOpenGLErrors();

template<>
ErrorCheckGuard<true>::~ErrorCheckGuard() noexcept(false);

template<>
class ErrorCheckGuard<false> final {
public:
    template<typename Callback>
    ErrorCheckGuard(snap::rhi::backend::opengl::Device*, bool, Callback&&) noexcept {}
};

template<snap::rhi::ValidationTag Tag>
using ValidationErrorCheckGuard = ErrorCheckGuard<snap::rhi::backend::common::ValidationLayer::isValidationCompiled(
    snap::rhi::ReportLevel::Error, Tag)>;
} // namespace snap::rhi::backend::opengl
