# SnapRHI Unit Tests

Cross-platform test suite for the SnapRHI rendering hardware interface.
A single `snap-rhi-tests` executable contains backend-facing tests plus
API-independent tests. Backend-facing tests iterate over all compile-time-enabled
backends (Metal, Vulkan, OpenGL) using **Catch2 v2**.

---

## Table of Contents

1. [Quick Start](#quick-start)
2. [Building Tests](#building-tests)
3. [Running Tests](#running-tests)
4. [Debugging](#debugging)
5. [Validation & GPU Diagnostics](#validation--gpu-diagnostics)
6. [Test Architecture](#test-architecture)
7. [Writing New Tests](#writing-new-tests)
8. [Vulkan SPIR-V Shaders](#vulkan-spir-v-shaders)

---

## Quick Start

```bash
# Configure with tests enabled (pick your backend)
cmake --preset macos-metal -DSNAP_RHI_BUILD_TESTS=ON

# Build
cmake --build build/macos-metal --target snap-rhi-tests --parallel

# Run
ctest --test-dir build/macos-metal --output-on-failure
```

Replace `macos-metal` with any preset matching your platform and desired
backend — see `cmake --list-presets` for the full list.

---

## Building Tests

Tests are gated behind `SNAP_RHI_BUILD_TESTS=ON` (default `OFF`).
Append it to any existing CMake preset.

### CMake Presets (Ninja / Make)

```bash
# macOS — Metal
cmake --preset macos-metal -DSNAP_RHI_BUILD_TESTS=ON
cmake --build build/macos-metal --target snap-rhi-tests --parallel

# macOS — Vulkan (via MoltenVK)
cmake --preset macos-vulkan -DSNAP_RHI_BUILD_TESTS=ON
cmake --build build/macos-vulkan --target snap-rhi-tests --parallel

# Linux — Vulkan
cmake --preset linux-vulkan -DSNAP_RHI_BUILD_TESTS=ON
cmake --build build/linux-vulkan --target snap-rhi-tests --parallel

# Windows — Vulkan
cmake --preset windows-vulkan -DSNAP_RHI_BUILD_TESTS=ON
cmake --build build/windows-vulkan --target snap-rhi-tests --parallel
```

### Multiple Backends in One Build

```bash
cmake -B build -S . \
  -DSNAP_RHI_BUILD_TESTS=ON \
  -DSNAP_RHI_ENABLE_METAL=ON \
  -DSNAP_RHI_ENABLE_VULKAN=ON
cmake --build build --target snap-rhi-tests --parallel
```

### CMake Options Reference

| Option | Default | Description |
|--------|---------|-------------|
| `SNAP_RHI_BUILD_TESTS` | `OFF` | Build the test executable |
| `SNAP_RHI_ENABLE_METAL` | `OFF` | Enable Metal backend (Apple only) |
| `SNAP_RHI_ENABLE_VULKAN` | `OFF` | Enable Vulkan backend |
| `SNAP_RHI_ENABLE_OPENGL` | `OFF` | Enable OpenGL backend |
| `SNAP_RHI_ENABLE_ALL_VALIDATION` | `OFF` | Master switch: all validation tags + layers + slow checks |
| `SNAP_RHI_VULKAN_ENABLE_LAYERS` | `OFF` | Vulkan validation layers only |

See `cmake/SnapRHIOptions.cmake` for the full set of validation flags.

---

## Running Tests

### CTest

```bash
ctest --test-dir build/macos-metal --output-on-failure
```

| Flag | Effect |
|------|--------|
| `--output-on-failure` | Show stdout/stderr only for failures |
| `--verbose` | Show all output |
| `--timeout 120` | Kill hangs after 120 s |
| `-R <regex>` | Run CTest names matching the pattern |

### Direct Executable

```bash
./build/macos-metal/tests/snap-rhi-tests                          # all tests
./build/macos-metal/tests/snap-rhi-tests "Buffer — Creation and lifecycle" # name filter
./build/macos-metal/tests/snap-rhi-tests "[api][buffer]"           # tag filter
./build/macos-metal/tests/snap-rhi-tests --list-tests              # list cases
./build/macos-metal/tests/snap-rhi-tests --list-tags               # list tags
```

---

## Debugging

### Xcode (macOS / iOS)

Generate an Xcode project, add tests, and debug with full GPU tooling:

```bash
cmake --preset macos-xcode-metal-demo -DSNAP_RHI_BUILD_TESTS=ON
open build/macos-xcode-metal-demo/snap-rhi.xcodeproj
```

1. Select the **`snap-rhi-tests`** scheme (or create one targeting the test executable).
2. **⌘R** to run, **⌘Y** to run with breakpoints.
3. Edit Scheme → Run → Arguments to pass Catch2 filters (e.g. `"[api][buffer]"`).
4. Edit Scheme → Run → Diagnostics → **Metal Validation** for GPU-side error checking.
5. For Vulkan via MoltenVK: add `VK_ICD_FILENAMES` and `VK_DRIVER_FILES` in
   the scheme's Environment Variables.

> Xcode presets: `macos-xcode-metal-demo`, `macos-xcode-vulkan-demo`, `macos-xcode-opengl-demo`,
> `ios-xcode-metal-demo`, `ios-xcode-vulkan-demo`.

For iOS CLI builds, Xcode treats `snap-rhi-tests` as an app bundle and requires
bundle/signing settings. For an unsigned local build, pass them explicitly:

```bash
xcodebuild \
  -project build/ios-xcode-metal-demo/snap-rhi.xcodeproj \
  -scheme snap-rhi-tests \
  -configuration Debug \
  -sdk iphoneos \
  CODE_SIGNING_ALLOWED=NO \
  PRODUCT_BUNDLE_IDENTIFIER=com.snap.snaprhi.tests \
  build
```

If you are debugging on a device, use your development team/signing settings
instead of `CODE_SIGNING_ALLOWED=NO`.

For iOS Vulkan presets, install the LunarG Vulkan SDK iOS component and set
`VULKAN_SDK` to the SDK's macOS directory. The configure step expects:

```text
${VULKAN_SDK}/../iOS/lib/vulkan.framework
```

### VS Code

Prerequisites: **CMake Tools**, **C/C++**, and **CodeLLDB** extensions.

1. Open the workspace root. CMake Tools auto-detects presets from `CMakePresets.json`.
2. Select a preset from the status bar, then add `-DSNAP_RHI_BUILD_TESTS=ON` in
   Settings → `cmake.configureArgs`.
3. Build the `snap-rhi-tests` target (**⌘⇧B** → select target).
4. Add a launch configuration to `.vscode/launch.json`:

```jsonc
{
    "name": "Debug Tests — Metal",
    "type": "lldb",                           // "cppdbg" on Linux, "cppvsdbg" on Windows
    "request": "launch",
    "program": "${workspaceFolder}/build/macos-metal/tests/snap-rhi-tests",
    "args": ["[api][buffer]"],                // optional Catch2 filter
    "cwd": "${workspaceFolder}",
    "env": {
        "MTL_DEBUG_LAYER": "1"                // optional: Metal validation
    }
}
```

5. **F5** to launch the debugger.

### CLion

1. **File → Open** the repository root. CLion reads `CMakePresets.json` automatically.
2. In **Settings → Build → CMake**, select a preset and add `-DSNAP_RHI_BUILD_TESTS=ON`
   to **CMake options**.
3. Select `snap-rhi-tests` from the Run Configurations dropdown.
4. **⌃D** (macOS) / **Shift+F9** (Linux/Windows) to debug.
5. Set Catch2 arguments via **Run → Edit Configurations → Program arguments**.
6. For Vulkan on macOS, add `VK_ICD_FILENAMES`, `DYLD_LIBRARY_PATH`, and
   `VK_DRIVER_FILES` in the configuration's Environment variables.

### Visual Studio (Windows)

**Option A — Open as CMake project:**

1. **File → Open → Folder** → select the repo root.
2. Visual Studio reads `CMakePresets.json` — pick a preset (e.g. `windows-vulkan`).
3. Add `-DSNAP_RHI_BUILD_TESTS=ON` in **CMake Settings**.
4. Right-click `snap-rhi-tests` in Solution Explorer → **Set as Startup Item**.
5. **F5** to debug.

**Option B — Generate a `.sln`:**

```powershell
cmake --preset windows-vs-vulkan-demo -DSNAP_RHI_BUILD_TESTS=ON
start build\windows-vs-vulkan-demo\snap-rhi.sln
```

Right-click `snap-rhi-tests` → **Set as Startup Project** → **F5**.

In both cases, set Catch2 arguments under **Debugging → Command Arguments** in the
project properties.

---

## Validation & GPU Diagnostics

### Metal Debug Layer

```bash
MTL_DEBUG_LAYER=1 \
MTL_DEBUG_LAYER_ERROR_MODE=assert \
MTL_DEBUG_LAYER_WARNING_MODE=nslog \
  ./build/macos-metal/tests/snap-rhi-tests
```

| Variable | Values | Recommended |
|----------|--------|-------------|
| `MTL_DEBUG_LAYER` | `0` / `1` | `1` during development |
| `MTL_DEBUG_LAYER_ERROR_MODE` | `assert` / `nslog` / `ignore` | `assert` |
| `MTL_DEBUG_LAYER_WARNING_MODE` | `assert` / `nslog` / `ignore` | `nslog` |

In Xcode: Edit Scheme → Run → Diagnostics → **Metal Validation**.

### Vulkan Validation Layers

```bash
cmake --preset macos-vulkan \
  -DSNAP_RHI_BUILD_TESTS=ON \
  -DSNAP_RHI_VULKAN_ENABLE_LAYERS=ON
cmake --build build/macos-vulkan --target snap-rhi-tests --parallel
./build/macos-vulkan/tests/snap-rhi-tests
```

### Enable Everything at Once

```bash
cmake --preset macos-metal \
  -DSNAP_RHI_BUILD_TESTS=ON \
  -DSNAP_RHI_ENABLE_ALL_VALIDATION=ON
```

This activates all validation tags, Vulkan layers, slow safety checks, full
logging, and `SNAP_RHI_REPORT_LEVEL=all`.

---

## Test Architecture

### Multi-Backend Execution

Backend-facing test cases use the harness to iterate over every compiled-in
backend:

```cpp
TEST_CASE("Buffer — Creation and lifecycle", "[api][buffer]") {
    for (auto api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx) continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            // ctx->device, ctx->commandQueue and ctx->commandPool are ready
        }
    }
}
```

| Component | Role |
|-----------|------|
| `getAvailableAPIs()` | Returns backends enabled at compile time |
| `createTestContext(api)` | Creates a GPU device; returns `std::nullopt` if unavailable at runtime |
| `SNAP_RHI_TEST_BACKEND_SECTION` | Opens a Catch2 `DYNAMIC_SECTION` per backend |

### Test Harness

| Header | Purpose |
|--------|---------|
| `TestHarness/DeviceTestFixture.h` | Context creation, API enumeration, backend section macro |
| `TestHarness/ShaderHelper.h` | Per-backend shader module factories |
| `TestHarness/ShaderSources.h` | Embedded GLSL / MSL source strings |
| `TestHarness/ReadbackHelper.h` | GPU → CPU pixel readback utilities |

### Shader Pipeline

| Backend | Format | Source |
|---------|--------|--------|
| Metal | MSL | Compiled at runtime; strings in `ShaderSources.h` |
| Vulkan | SPIR-V | Compiled from GLSL at build time (fallback: `tests/generated/VulkanSPIRV.h`) |
| OpenGL | GLSL | Compiled at runtime; strings in `ShaderSources.h` |

---

## Writing New Tests

1. **Create a `.cpp` file** in the appropriate `src/` subdirectory:
   - `API/` — resource creation, lifecycle, queries
   - `Blit/` — buffer/texture transfers
   - `Compute/` — compute dispatch
   - `Rendering/` — render pipeline, draw calls, framebuffer operations

   `CMakeLists.txt` uses `GLOB_RECURSE`; new files are picked up on the next
   configure — no manual registration needed.

2. **Follow the standard pattern:**

```cpp
#include <catch2/catch.hpp>
#include "TestHarness/DeviceTestFixture.h"

TEST_CASE("MyResource — Expected behavior", "[api][my-tag]") {
    for (auto api : test_harness::getAvailableAPIs()) {
        auto ctx = test_harness::createTestContext(api);
        if (!ctx) continue;

        SNAP_RHI_TEST_BACKEND_SECTION(ctx->apiName) {
            auto& device = ctx->device;
            auto* queue  = ctx->commandQueue;
            // Command buffers are allocated from the shared context pool:
            // device->createCommandBuffer({.commandPool = ctx->commandPool.get()})

            REQUIRE(device != nullptr);

            SECTION("Sub-case A") { CHECK(result == expected); }
            SECTION("Sub-case B") { REQUIRE(other == expected); }
        }
    }
}
```

3. **Add shaders** (if needed):
   - **Metal / OpenGL:** add source strings to `ShaderSources.h`, expose via `ShaderHelper.h`.
   - **Vulkan:** add GLSL files to `tests/shaders/vulkan/`, then regenerate the
     fallback: `tests/scripts/compile_vulkan_shaders.sh`.
     Commit `tests/generated/VulkanSPIRV.h` so builds without `glslc` still work.

4. **Assertion reference:**

| Macro | Behavior |
|-------|-----------|
| `REQUIRE(expr)` | Aborts on failure |
| `CHECK(expr)` | Reports failure, continues |
| `REQUIRE_FALSE(expr)` | Asserts false (aborts) |
| `REQUIRE_NOTHROW(expr)` | Asserts no exception |

---

## Vulkan SPIR-V Shaders

Vulkan tests need pre-compiled SPIR-V bytecode. Two mechanisms keep shaders
available in any build environment:

1. **Build-time compilation** — if `glslc` (Vulkan SDK) is on `PATH`, CMake
   compiles `tests/shaders/vulkan/*.{vert,frag,comp}` and writes
   `build/<preset>/tests/generated/VulkanSPIRV.h`.
2. **Checked-in fallback** — when `glslc` is absent, CMake uses
   `tests/generated/VulkanSPIRV.h` directly.

**Regenerate after modifying shaders** (requires Vulkan SDK `glslc` on `PATH`):

```bash
tests/scripts/compile_vulkan_shaders.sh
git add tests/generated/VulkanSPIRV.h
```

---
