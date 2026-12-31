<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera

Kera is a cross-platform C++20 rendering library built on Vulkan 1.3 and SDL3.
It compiles Slang shaders at runtime and uses reflection to read their
declarations. You do not need to repeat attribute locations or descriptor
binding numbers in C++.

[Build Kera](#build-kera) · [Run samples](#run-samples) · [Screenshots](#screenshots)

## What Slang reflection does

- **Vertex inputs:** Kera matches vertex and instance fields by name, checks
  their formats and assigns the attribute locations declared by the shader.
- **Uniforms:** Kera checks individual fields in registered structs and only
  the total size in unregistered types.
- **Resource bindings:** Kera derives descriptor layouts from the shader so
  you can bind buffers, textures and samplers by name.

Follow the [triangle walkthrough](docs/RENDERER_API.md#draw-a-triangle) or
see the [Basic Triangle sample](samples/basic_triangle_sample.cpp) and its
[event loop](samples/samples.cpp).

## Documentation

- [Renderer API](docs/RENDERER_API.md) — Create a pipeline and draw your first frame.
- [Rendering features](docs/RENDERING_FEATURES.md) — Combine passes, render shadows, resolve MSAA and measure GPU time.
- [Struct registration](docs/STRUCT_REGISTRATION.md) — Map C++ fields to shader inputs and uniforms.
- [Testing and validation](docs/VALIDATION.md) — Run host tests and Vulkan smoke tests.
- [Renderer ABI](docs/RENDERER_ABI.md) — Use the C interface across shared library boundaries.

## Build Kera

Install Git, Git LFS and the Vulkan SDK. Kera uses Git LFS for sample assets
and prebuilt Slang binaries. You also need:

- **Windows:** Visual Studio 2026 with the **Desktop development with C++**
  workload and CMake 4.2 or later for the Visual Studio 2026 generator.
- **Linux:** CMake 3.25 or later, a C++20 compiler and Ninja.

Enable Git LFS before cloning:

```bash
git lfs install
git clone --recursive https://github.com/tomasgdc/Kera.git
cd Kera
```

Already cloned? Run these commands from the repository root:

```bash
git lfs install
git lfs pull
git submodule update --init --recursive
```

Build the library and samples from the repository root:

| Platform | Debug build | Release build |
| --- | --- | --- |
| Windows (PowerShell) | `.\build-windows.ps1` | `.\build-windows.ps1 -Preset windows-release` |
| Linux (Bash) | `bash ./build-linux.sh` | `bash ./build-linux.sh linux-release` |

Without a GPU or display, you can still [run the host tests](docs/VALIDATION.md#default-validation).

## Run samples

The samples require a display and a Vulkan loader and device that both
support Vulkan 1.3 or later. Kera prefers a discrete GPU but also supports
integrated graphics.

| Sample | Windows (PowerShell) | Linux (Bash) |
| --- | --- | --- |
| Basic Triangle | `.\run-windows-sample.ps1 -SampleIndex 0` | `bash ./run-linux-sample.sh --sample-index 0` |
| Attachment Playground | `.\run-windows-sample.ps1` | `bash ./run-linux-sample.sh` |

Replace `0` with any index below. Press **A/D** to switch samples or **F1**
to toggle statistics. For a Release build, append `-Configuration Release`
on Windows or `--preset linux-release` on Linux.

| Index | Sample | What to look for |
| --- | --- | --- |
| 0 | [Basic Triangle](samples/basic_triangle_sample.cpp) | Upload vertices and indices, then draw |
| 1 | [Instanced Triangle](samples/instanced_triangle_sample.cpp) | Add a transform per instance and a camera uniform |
| 2 | [Many Lights](samples/instanced_triangle_many_lights_sample.cpp) | Draw geometry and light it in a second pass |
| 3 | [Damaged Helmet](samples/damaged_helmet_sample.cpp) | Load a glTF mesh and textures |
| 4 | [Helmet IBL](samples/damaged_helmet_ibl_lighting_sample.cpp) | Light the mesh with an environment map |
| 5 | [Attachment Playground](samples/multi_pass_rendering_sample.cpp) | Explore Sponza, MSAA and shadow passes |

## Other build options

- **Configure only:** run `.\generate-windows-project.ps1` or
  `bash ./generate-linux-project.sh`.
- **CMake directly:** run `cmake --preset windows-debug` then
  `cmake --build --preset windows-debug`. Substitute `linux-debug` on Linux.
  Kera builds a shared library by default. See [presets](CMakePresets.json) for static builds.
- **GPU timing check:** pass `-PerformanceSmoke` or `--performance-smoke` to
  the run script. This checks timestamp collection, not a frame-time target.

## Screenshots

### Attachment Playground (Sponza)

![Attachment Playground screenshot](screenshots/Sponza-Playground-2026-12-19%20113812.png)

### Damaged Helmet IBL Lighting

![Damaged Helmet IBL screenshot](screenshots/Damaged-Helmet-IBL-2026-12-19%20113956.png)

## Project structure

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
See [Sponza](samples/assets/gltf/Sponza/LICENSE.md),
[Damaged Helmet](samples/assets/gltf/DamagedHelmet/ATTRIBUTION.md) and
[Autumn Field Pure Sky](samples/assets/ibl/autum_field_puresky/ATTRIBUTION.md) for asset credits.
