// The Vulkan loader needs explicit manifest paths when MoltenVK/VVL are not installed in a standard
// SDK location. Build-tree absolute paths are preferred; deployed binaries fall back to manifests
// co-located with the executable.

#include "snap/rhi/backend/vulkan/internal/Loader.h"

#include "snap/rhi/backend/common/Logging.hpp"
#include "snap/rhi/common/OS.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>

#if SNAP_RHI_OS_MACOS()
#include <mach-o/dyld.h>
#elif SNAP_RHI_OS_LINUX_BASED() && !SNAP_RHI_OS_ANDROID()
#include <climits>
#include <unistd.h>
#elif SNAP_RHI_OS_WINDOWS()
#include <windows.h>
#endif

namespace snap::rhi::backend::vulkan::loader {
namespace {
bool fileExists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0;
}

std::string getExecutableDir() {
#if SNAP_RHI_OS_MACOS()
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) == 0) {
        char resolved[PATH_MAX];
        if (realpath(buf.c_str(), resolved)) {
            std::string full(resolved);
            auto pos = full.rfind('/');
            return (pos != std::string::npos) ? full.substr(0, pos) : full;
        }
    }
#elif SNAP_RHI_OS_LINUX_BASED() && !SNAP_RHI_OS_ANDROID()
    char resolved[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", resolved, sizeof(resolved) - 1);
    if (len > 0) {
        resolved[len] = '\0';
        std::string full(resolved);
        auto pos = full.rfind('/');
        return (pos != std::string::npos) ? full.substr(0, pos) : full;
    }
#elif SNAP_RHI_OS_WINDOWS()
    char buf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        std::string full(buf, len);
        auto pos = full.rfind('\\');
        return (pos != std::string::npos) ? full.substr(0, pos) : full;
    }
#endif
    return {};
}
} // namespace

#if SNAP_RHI_OS_WINDOWS()
#define SNAP_RHI_SETENV_IF_ABSENT(name, value)                                                                         \
    do {                                                                                                               \
        if (!std::getenv(name))                                                                                        \
            _putenv_s(name, value);                                                                                    \
    } while (0)
#else
#define SNAP_RHI_SETENV_IF_ABSENT(name, value)                                                                         \
    do {                                                                                                               \
        if (!std::getenv(name))                                                                                        \
            setenv(name, value, 0);                                                                                    \
    } while (0)
#endif

void ensureVulkanManifests() {
#if SNAP_RHI_OS_ANDROID()
    // Android discovers layers from the debuggable APK's native lib directory, not VK_LAYER_PATH.
    SNAP_RHI_LOGI("[Vulkan][Device] Android: layer discovery via app native lib dir (VK_LAYER_PATH not used)");
#elif SNAP_RHI_OS_IOS()
    // iOS uses embedded frameworks or a static link; loader env vars would reference the build host.
#if SNAP_RHI_VULKAN_DYNAMIC_LOADING()
    SNAP_RHI_LOGI("[Vulkan][Device] iOS: MoltenVK via embedded framework (Vulkan Loader)");
#else
    SNAP_RHI_LOGI("[Vulkan][Device] iOS: MoltenVK via static link (env vars not used)");
#endif
#else
    if (!std::getenv("VK_ICD_FILENAMES") && !std::getenv("VK_DRIVER_FILES")) {
        bool icdFound = false;

#ifdef SNAP_RHI_VK_ICD_MANIFEST_PATH
        if (fileExists(SNAP_RHI_VK_ICD_MANIFEST_PATH)) {
            SNAP_RHI_SETENV_IF_ABSENT("VK_ICD_FILENAMES", SNAP_RHI_VK_ICD_MANIFEST_PATH);
            SNAP_RHI_SETENV_IF_ABSENT("VK_DRIVER_FILES", SNAP_RHI_VK_ICD_MANIFEST_PATH);
            SNAP_RHI_LOGI("[Vulkan][Device] VK_ICD_FILENAMES -> %s", SNAP_RHI_VK_ICD_MANIFEST_PATH);
            icdFound = true;
        } else {
            SNAP_RHI_LOGW("[Vulkan][Device] Compile-time ICD manifest not found: %s — trying fallback",
                          SNAP_RHI_VK_ICD_MANIFEST_PATH);
        }
#endif

        if (!icdFound) {
            std::string exeDir = getExecutableDir();
            if (!exeDir.empty()) {
                std::string colocatedIcd = exeDir + "/vulkan/icd.d/MoltenVK_icd.json";
                if (fileExists(colocatedIcd)) {
                    SNAP_RHI_SETENV_IF_ABSENT("VK_ICD_FILENAMES", colocatedIcd.c_str());
                    SNAP_RHI_SETENV_IF_ABSENT("VK_DRIVER_FILES", colocatedIcd.c_str());
                    SNAP_RHI_LOGI("[Vulkan][Device] VK_ICD_FILENAMES (fallback) -> %s", colocatedIcd.c_str());
                    icdFound = true;
                }
            }
        }

        if (!icdFound) {
            SNAP_RHI_LOGW("[Vulkan][Device] No ICD manifest found — Vulkan Loader may fail to find MoltenVK");
        }
    }

#ifdef SNAP_RHI_VK_LAYER_MANIFEST_DIR
    if (!std::getenv("VK_LAYER_PATH")) {
        if (fileExists(SNAP_RHI_VK_LAYER_MANIFEST_DIR)) {
            SNAP_RHI_SETENV_IF_ABSENT("VK_LAYER_PATH", SNAP_RHI_VK_LAYER_MANIFEST_DIR);
            SNAP_RHI_LOGI("[Vulkan][Device] VK_LAYER_PATH -> %s", SNAP_RHI_VK_LAYER_MANIFEST_DIR);
        } else {
            SNAP_RHI_LOGW("[Vulkan][Device] Compile-time VVL layer dir not found: %s — trying fallback",
                          SNAP_RHI_VK_LAYER_MANIFEST_DIR);
            std::string exeDir = getExecutableDir();
            if (!exeDir.empty()) {
                std::string colocatedLayerDir = exeDir + "/vulkan/explicit_layer.d";
                if (fileExists(colocatedLayerDir)) {
                    SNAP_RHI_SETENV_IF_ABSENT("VK_LAYER_PATH", colocatedLayerDir.c_str());
                    SNAP_RHI_LOGI("[Vulkan][Device] VK_LAYER_PATH (fallback) -> %s", colocatedLayerDir.c_str());
                } else {
                    SNAP_RHI_LOGW(
                        "[Vulkan][Device] No VVL layer manifest dir found — validation layers will be unavailable");
                }
            }
        }
    }
#else
    if (!std::getenv("VK_LAYER_PATH")) {
        std::string exeDir = getExecutableDir();
        if (!exeDir.empty()) {
            std::string colocatedLayerDir = exeDir + "/vulkan/explicit_layer.d";
            if (fileExists(colocatedLayerDir)) {
                SNAP_RHI_SETENV_IF_ABSENT("VK_LAYER_PATH", colocatedLayerDir.c_str());
                SNAP_RHI_LOGI("[Vulkan][Device] VK_LAYER_PATH (fallback) -> %s", colocatedLayerDir.c_str());
            }
        }
    }
#endif
#endif // platform selection
}

#undef SNAP_RHI_SETENV_IF_ABSENT

void logIcdManifestDiagnostics() {
    const char* icdFilenames = std::getenv("VK_ICD_FILENAMES");
    const char* driverFiles = std::getenv("VK_DRIVER_FILES");
    const char* manifestPath = driverFiles ? driverFiles : icdFilenames;

    if (!manifestPath) {
        SNAP_RHI_LOGW("[Vulkan][Diagnostics] Neither VK_ICD_FILENAMES nor VK_DRIVER_FILES is set");
        return;
    }

    SNAP_RHI_LOGI("[Vulkan][Diagnostics] ICD manifest path: %s", manifestPath);

    struct stat st{};
    if (stat(manifestPath, &st) != 0) {
        SNAP_RHI_LOGE("[Vulkan][Diagnostics] ICD manifest file DOES NOT EXIST: %s", manifestPath);
        return;
    }
    SNAP_RHI_LOGI("[Vulkan][Diagnostics] ICD manifest file exists (%lld bytes)", static_cast<long long>(st.st_size));

    std::ifstream jsonFile(manifestPath);
    if (!jsonFile.is_open()) {
        SNAP_RHI_LOGE("[Vulkan][Diagnostics] Failed to open ICD manifest for reading");
        return;
    }

    std::string jsonContents((std::istreambuf_iterator<char>(jsonFile)), std::istreambuf_iterator<char>());
    SNAP_RHI_LOGI("[Vulkan][Diagnostics] ICD manifest contents:\n%s", jsonContents.c_str());

    auto pos = jsonContents.find("library_path");
    if (pos != std::string::npos) {
        auto colonPos = jsonContents.find(':', pos);
        auto quoteStart = jsonContents.find('"', colonPos + 1);
        auto quoteEnd = jsonContents.find('"', quoteStart + 1);
        if (quoteStart != std::string::npos && quoteEnd != std::string::npos) {
            std::string libraryPath = jsonContents.substr(quoteStart + 1, quoteEnd - quoteStart - 1);
            SNAP_RHI_LOGI("[Vulkan][Diagnostics] ICD library_path: %s", libraryPath.c_str());

            struct stat libSt{};
            if (stat(libraryPath.c_str(), &libSt) != 0) {
                SNAP_RHI_LOGE("[Vulkan][Diagnostics] ICD library DOES NOT EXIST at: %s", libraryPath.c_str());
            } else {
                SNAP_RHI_LOGI("[Vulkan][Diagnostics] ICD library exists (%lld bytes)",
                              static_cast<long long>(libSt.st_size));
            }
        }
    }
}

} // namespace snap::rhi::backend::vulkan::loader
