#include "snap/rhi/backend/opengl/ErrorCheckGuard.hpp"

#include "snap/rhi/backend/common/ValidationLayer.hpp"
#include "snap/rhi/backend/opengl/Device.hpp"
#include "snap/rhi/backend/opengl/Exception.h"
#include "snap/rhi/backend/opengl/OpenGL.h"
#include "snap/rhi/backend/opengl/Profile.hpp"

namespace {
constexpr std::string_view getMessageFromCode(GLenum code) {
    switch (code) {
        case GL_NO_ERROR:
            return "{NoError}";
        case GL_INVALID_ENUM:
            return "{InvalidEnum}";
        case GL_INVALID_VALUE:
            return "{InvalidValue}";
        case GL_INVALID_OPERATION:
            return "{InvalidOperation}";
        case GL_STACK_OVERFLOW:
            return "{StackOverflow}";
        case GL_STACK_UNDERFLOW:
            return "{StackUnderflow}";
        case GL_OUT_OF_MEMORY:
            return "{OutOfMemory}";
        case GL_INVALID_FRAMEBUFFER_OPERATION:
            return "{InvalidFramebufferOperation}";

        default:
            return "{Undefined Error}";
    }
}

std::pair<GLenum, std::string> getGLErrorAndMessage() {
    std::pair<GLenum, std::string> result{GL_NONE, ""};

    constexpr int MaxErrorCheckIterations = 64; // Serves to prevent infinite loop on certain gpus
    GLenum glError = GL_NO_ERROR;
    int errorCheckIterations = 0;
    for (errorCheckIterations = 0, glError = glGetError();
         (errorCheckIterations < MaxErrorCheckIterations) && (glError != GL_NO_ERROR);
         errorCheckIterations++, glError = glGetError()) {
        if (result.first != GL_OUT_OF_MEMORY) {
            result.first = glError;
        }
        result.second += getMessageFromCode(glError);
    }

    return result;
}

} // unnamed namespace

namespace snap::rhi::backend::opengl {
template<>
void ErrorCheckGuard<true>::handleOpenGLErrors() {
    if (device == nullptr) {
        return;
    }

    auto errorWithMessage = getGLErrorAndMessage();
    if (errorWithMessage.first != GL_NO_ERROR) {
        onErrorCallback();
    }
    if (std::uncaught_exceptions() != 0) {
        return;
    }

    if (errorWithMessage.first == GL_OUT_OF_MEMORY) {
        snap::rhi::common::throwException<snap::rhi::backend::opengl::OpenGLOutOfMemoryException>(
            errorWithMessage.second);
    }
    if (errorWithMessage.first != GL_NO_ERROR) {
        snap::rhi::common::throwException<snap::rhi::backend::opengl::OpenGLErrorException>(errorWithMessage.first,
                                                                                            errorWithMessage.second);
    }
}

template<>
ErrorCheckGuard<true>::~ErrorCheckGuard() noexcept(false) {
    handleOpenGLErrors();
}
} // namespace snap::rhi::backend::opengl
