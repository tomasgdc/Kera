<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera - Cross-Platform Rendering Library

Kera is a rendering library built with runtime Slang reflection system for high-performance graphics applications.

## Features

- **Vulkan renderer**: Vulkan 1.3+ rendering backend with swapchain, render target, descriptor, synchronization, and validation hardening.
- **SDL3 integration**: Window management, input handling, and platform abstraction.
- **Slang shaders**: Runtime Slang compilation and reflection for graphics shader programs.
- **Reflection-driven pipelines**: C++ vertex/layout contracts are validated against Slang entry points and descriptor names.
- **GPU timestamp timing**: Optional Vulkan timestamp scopes are exposed through the renderer API, with completed frame timings collected asynchronously when the graphics queue supports timestamps.
- **No-exception build**: Kera targets no-exception C++ and routes diagnostics through the Kera logger facade.

## Documentation

- [Structure registration](docs/STRUCT_REGISTRATION.md) covers compile-time C++ member metadata.
- [Renderer API](docs/RENDERER_API.md): STL-free public renderer API, Slang reflection, descriptors, and frame flow.
- [Renderer ABI Policy](docs/RENDERER_ABI.md): installed public ABI headers and shared-build guardrails.
- [Validation](docs/VALIDATION.md): CTest labels, Vulkan smoke tests, shader contract checks, and capture lanes.
- [Damaged Helmet Attribution](samples/assets/gltf/DamagedHelmet/ATTRIBUTION.md): source and license note for the bundled glTF sample asset.
- [Autumn Field Pure Sky Attribution](samples/assets/ibl/autum_field_puresky/ATTRIBUTION.md): source and license note for the bundled EXR sample asset.

## Building

### Prerequisites

- CMake 3.25 or later
- Visual Studio 2026 with the C++ desktop development workload (Windows presets)
- C++20 compatible compiler
- Vulkan SDK
- Git for submodules

### Clone With Submodules

```bash
git clone --recursive https://github.com/tomasgdc/Kera.git
cd Kera
```

If you already cloned without `--recursive`, initialize submodules:

```bash
git submodule update --init --recursive
```

### Configure And Build

Generate the Visual Studio project files from PowerShell:

```powershell
.\generate-windows-project.ps1
```

Pass `-Preset windows-release` to generate the release project. This runs the matching CMake configure preset and writes the project files under `build/windows-debug` or `build/windows-release`.

To configure and build the debug preset in one step:

```powershell
.\build-windows.ps1
```

For a release build, pass the preset name:

```powershell
.\build-windows.ps1 -Preset windows-release
```

On Linux or WSL, use the matching Bash helpers:

```bash
bash ./generate-linux-project.sh                 # configure linux-debug
bash ./build-linux.sh                            # configure and build linux-debug
bash ./build-linux.sh linux-release              # configure and build linux-release
```

The equivalent CMake commands are:

```bash
# Configure
cmake --preset windows-debug

# Build
cmake --build --preset windows-debug
```

Default presets build Kera as a shared library so samples exercise the same STL-free DLL boundary
external users consume. Static build presets remain available with the `-static` suffix. See
[Renderer ABI Policy](docs/RENDERER_ABI.md) for the public ABI rules. Other configured presets are
listed in `CMakePresets.json`.

### Run Samples

After building the debug preset, launch the Attachment Playground:

```powershell
.\run-windows-sample.ps1
```

The helper launches sample 5 by default. Pass `-SampleIndex 3` to select another sample, or `-PerformanceSmoke` to run the finite GPU timing check. The equivalent executable command is:

```powershell
build/windows-debug/samples/Debug/kera_samples.exe --sample attachment-playground
```

For help or to launch a different sample directly:

```powershell
build/windows-debug/samples/Debug/kera_samples.exe --sample-index 3
build/windows-debug/samples/Debug/kera_samples.exe --help
```

The Attachment Playground (Sponza) is sample index `5`. Use A and D to switch samples and F1 to toggle the stats overlay. When the Vulkan graphics queue supports timestamp queries, the sample UI displays live GPU pass timings. To validate timing collection in a finite run:

```powershell
build/windows-debug/samples/Debug/kera_samples.exe --smoke-test --smoke-frames 10 --sample attachment-playground --attachment-performance-smoke --hide-stats-overlay --hide-sample-ui
```

The performance smoke mode checks that expected pass timings are collected; it does not assert a target frame time.

On Linux, launch a sample with `bash ./run-linux-sample.sh`; pass `--sample-index 3` to select another sample. The helper also accepts `--performance-smoke` on systems with a Vulkan 1.3 GPU and working swapchain presentation. In WSL, use the helpers for Linux compilation and host-side tests; the current WSL Vulkan driver may not meet Kera's renderer requirements for launching samples.

Sample indices:

- `0`: Basic Triangle
- `1`: Instanced Triangle
- `2`: Instanced Triangle Many Lights
- `3`: Damaged Helmet Texture Loading
- `4`: Damaged Helmet IBL Lighting
- `5`: Attachment Playground (Sponza), with configurable MSAA, shadows, and comparison views

## Screenshots

### Attachment Playground (Sponza)

![Attachment Playground screenshot](screenshots/Sponza-Playground-2026-12-19%20113812.png)

### Damaged Helmet IBL Lighting

![Damaged Helmet IBL screenshot](screenshots/Damaged-Helmet-IBL-2026-12-19%20113956.png)

## Validation

```powershell
ctest --test-dir build/windows-debug -C Debug --output-on-failure
```

GPU-backed Vulkan smoke tests are registered with CTest but skip by default. Set `KERA_RUN_GPU_SMOKE=1` to launch
them. See [Validation](docs/VALIDATION.md) for labels, shader contract checks, smoke log paths, and capture commands.

## Project Structure

```text
include/kera/          Public API/ABI headers and internal headers used by the build
src/                   Source files
  core/                SDL3 platform layer
  renderer/            Vulkan renderer and renderer-owned asset helpers
  utilities/           Logging, file I/O, validation, and common helpers
samples/               Sample application, shaders, and sample assets
docs/                  Renderer API, ABI, and validation documentation
third_party/           Vendored dependencies
CMakeLists.txt         Build configuration
```

## Renderer API Shape

The common Slang graphics path uses the STL-free public renderer wrapper in `kera/renderer/api.h`:

```cpp
ShaderProgramHandle program = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/triangle.slang"),
    .vertexEntryPoint = kera::stringView("vertexMain"),
    .fragmentEntryPoint = kera::stringView("fragmentMain"),
    .source = KERA_SHADER_SOURCE_SLANG_FILE,
});

const auto vertexInput =
    kera::VertexInputLayoutBuilder{}
        .vertexBinding<Vertex>(0)
        .field(KERA_VERTEX_FIELD(Vertex, position, 0, kera::VertexFormat::Float3))
        .field(KERA_VERTEX_FIELD(Vertex, color, 0, kera::VertexFormat::Float3))
        .layout();

KeraRendererValidationReport validation = renderer.validateVertexInputLayout(program, vertexInput);

GraphicsPipelineHandle pipeline = renderer.createGraphicsPipeline({
    .shaderProgram = program,
    .vertexInput = vertexInput,
});
```

`createGraphicsPipeline()` performs the same validation internally. Descriptor layouts and shader
entry points come from Slang reflection; the host only supplies vertex buffer slots, strides, and
field offsets that reflection cannot infer.

Descriptor updates use reflected shader variable names:

```cpp
const bool ok = renderer.updateDescriptors(descriptorSet)
    .uniform<Uniforms>("globalParams", uniformBuffer)
    .sampledImage("sceneTexture", sceneTexture)
    .sampler("sceneSampler", sceneSampler)
    .ok();
```

Samples use this same public API boundary. Internal renderer headers may still use STL, but they are not the installed
public API. See [Renderer API](docs/RENDERER_API.md) for the current flow.

## Dependencies

- **Vulkan SDK**: graphics API, validation layers, and shader tooling.
- **SDL3**: window management and input.
- **GLM**: math types.
- **Slang**: shader compilation and reflection.
- **Dear ImGui**: optional sample stats/debug overlay.
- **spdlog**: private implementation behind Kera's logger facade.
- **tinygltf/stb/nlohmann-json**: private renderer implementation dependencies for glTF loading.

## License

Kera-owned source code and documentation are licensed under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE) for
project attribution and distribution notes.
Third-party dependencies and bundled sample assets retain their own licenses.
