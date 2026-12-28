<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera - Cross-Platform Rendering Library

Kera is a C++20 rendering library for Vulkan 1.3 and SDL3. Write a Slang shader,
register your C++ vertex fields, and Kera checks that the two agree when you
create a pipeline.

[Draw your first triangle](docs/RENDERER_API.md#draw-a-triangle) |
[Register a struct](docs/STRUCT_REGISTRATION.md) |
[Run tests](docs/VALIDATION.md) |
[Use the C ABI](docs/RENDERER_ABI.md)

## Run the triangle

Install Git, CMake 3.25+ and the Vulkan SDK. On Windows, install Visual Studio
2026 with **Desktop development with C++**. On Linux, use a C++20 compiler
and Ninja. Running samples requires a Vulkan 1.3 device and a display.

```bash
git clone --recursive https://github.com/tomasgdc/Kera.git
cd Kera
```

Already cloned? Run `git submodule update --init --recursive` from the repository root.
Choose your platform below. The first command configures and builds Debug.
**No GPU or display?** Stop after the build and [run the host tests](docs/VALIDATION.md#default-validation)
instead. This also works on WSL without Vulkan presentation support.

**Windows (PowerShell)**

```powershell
.\build-windows.ps1
.\run-windows-sample.ps1 -SampleIndex 0
```

**Linux (Bash)**

```bash
bash ./build-linux.sh
bash ./run-linux-sample.sh --sample-index 0
```

You should see a triangle with red, green and blue corners. Press **A/D** to
switch samples or **F1** to toggle statistics.

## What to try next

| Index | Sample | What to look for |
| --- | --- | --- |
| 0 | [Basic Triangle](samples/basic_triangle_sample.cpp) | Upload vertices and indices, then draw |
| 1 | [Instanced Triangle](samples/instanced_triangle_sample.cpp) | Add a transform per instance and a camera uniform |
| 2 | [Many Lights](samples/instanced_triangle_many_lights_sample.cpp) | Draw geometry and light it in a second pass |
| 3 | [Damaged Helmet](samples/damaged_helmet_sample.cpp) | Load a glTF mesh and textures |
| 4 | [Helmet IBL](samples/damaged_helmet_ibl_lighting_sample.cpp) | Light the mesh with an environment map |
| 5 | [Attachment Playground](samples/multi_pass_rendering_sample.cpp) | Explore Sponza, MSAA and shadow passes |

Change the index in the run command above. Omitting it opens sample 5.
For the shader side of sample 0, open [triangle.slang](samples/shaders/triangle.slang)
beside the [C++ vertex definition](samples/basic_triangle_sample.h). Kera matches
`position` and `color` by name. The [renderer guide](docs/RENDERER_API.md)
walks through setup, drawing and cleanup.

## Create a graphics pipeline

Once you have a renderer, a shader program and a [registered vertex type](docs/RENDERER_API.md#automatic-vertex-layouts),
the pipeline needs just two inputs:

```cpp
auto pipeline = renderer.createGraphicsPipeline({
    .shader_program = program,
    .vertex_input = kera::vertexLayout<Vertex>(),
});
```

Kera uses return values and validation reports rather than exceptions.
If `pipeline.isValid()` is false, [check the shader inputs](docs/RENDERER_API.md#diagnose-a-layout-error).

## Other build options

- **Release:** run `.\build-windows.ps1 -Preset windows-release` or
  `bash ./build-linux.sh linux-release`. Launch with `-Configuration Release`
  or `--preset linux-release`, respectively.
- **Configure only:** run `.\generate-windows-project.ps1` or
  `bash ./generate-linux-project.sh`.
- **CMake directly:** run `cmake --preset windows-debug` then
  `cmake --build --preset windows-debug`. Substitute `linux-debug` on Linux.
  The default is a shared library. See [presets](CMakePresets.json) for static builds.
- **GPU timing check:** pass `-PerformanceSmoke` or `--performance-smoke` to
  the run script. This checks timestamp collection, not a frame-time target.

## Screenshots

### Attachment Playground (Sponza)

![Attachment Playground screenshot](screenshots/Sponza-Playground-2026-12-19%20113812.png)

### Damaged Helmet IBL Lighting

![Damaged Helmet IBL screenshot](screenshots/Damaged-Helmet-IBL-2026-12-19%20113956.png)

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
See [Damaged Helmet](samples/assets/gltf/DamagedHelmet/ATTRIBUTION.md) and
[Autumn Field Pure Sky](samples/assets/ibl/autum_field_puresky/ATTRIBUTION.md) for asset credits.
