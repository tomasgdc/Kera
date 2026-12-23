<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera Renderer ABI Policy

Kera's installed renderer ABI is the public boundary for users and samples.

- `kera/kera.h` and `kera/renderer/api.h` are public entry headers.
- `kera/renderer/abi.h` contains the concrete C ABI types and `KeraRendererApiV1`.
- Internal C++ headers may use STL, but they are not installed and are not public API.

## ABI Version

The current renderer ABI is:

```c
#define KERA_RENDERER_ABI_VERSION 1u
```

Check `KeraRendererApiV1::abi_version` before using the function table.

## ABI Shape

The installed ABI uses:

- `KeraStringView` and `KeraByteView` borrowed views.
- `KeraHandle` plus typed renderer handles for resources.
- POD descriptors for buffers, textures, samplers, render targets, shader programs, vertex input
  layouts, render passes, stats, validation reports, and glTF-loaded models.
- Opaque `KeraRenderer`.
- `KeraRendererApiV1` for create/destroy, resources, descriptors, frame lifecycle, UI forwarding,
  resize, stats, logging, validation, and glTF loading.

The ABI does not expose STL types, C++ ownership types, or virtual interfaces.

`KeraVertexInputLayout` describes how C++ stores vertex data. `KeraVertexInputBindingDesc`
specifies buffer slots and strides. `KeraVertexInputFieldDesc` maps each shader field to a
slot, byte offset and format. Set `parameter_name` only when multiple vertex parameters
use the same field name. Kera gets shader entry points and descriptor set layouts from
the reflection data that `create_graphics_shader_program` produces.

Call `validate_vertex_input_layout` before creating a pipeline to get a
`KeraRendererValidationReport`. The `create_graphics_pipeline` callback runs the same
checks and rejects invalid layouts.

## Uniform layout validation

Older V1 function tables may lack one or both uniform validation callbacks.
Use `KERA_RENDERER_API_HAS_MEMBER` to check each callback before calling it.

- If `validate_uniform_layout` is missing, `Renderer::validateUniformLayout<T>()`
  reports that validation is unavailable.
- If `validate_descriptor_uniform_layout` is missing, the descriptor writer
  proceeds without checking the layout.

Keep the member descriptors and their names alive until the callback returns.

## Lifetime Rules

- Borrowed views must stay alive for the duration of the call.
- Handles are opaque; consumers should pass them back unchanged.
- Renderer-owned resources must be destroyed through the same renderer.
- `KeraRendererApiV1::destroy` owns renderer teardown for ABI consumers.
- The renderer owns validation reports. Copy any messages you need before the next
  validation call or before destroying the renderer.

## Shared-Build Policy

Shared builds are allowed through the STL-free public ABI. Do not expose `std::string`,
`std::vector`, `std::span`, `std::function`, smart pointers, `std::optional`, STL containers, or
public virtual renderer interfaces from installed headers.

## Validation

The boundary is checked by:

- `kera_unit_repo_policy_abi_tests`
- `kera_unit_renderer_public_api_tests`
- `kera_unit_repo_policy_sample_api_tests`

These tests scan installed headers for forbidden STL patterns and verify samples use the public
renderer API instead of private/internal Kera renderer headers.
