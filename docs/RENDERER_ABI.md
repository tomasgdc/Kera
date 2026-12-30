<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Rendering features](RENDERING_FEATURES.md) · Renderer ABI · [Struct registration](STRUCT_REGISTRATION.md) · [Testing and validation](VALIDATION.md)

# Renderer ABI policy

For C++ applications, start with the [renderer guide](RENDERER_API.md).
Use this page when calling the C function table directly or changing the
interface between the application and the shared library.

- `kera/kera.h` and `kera/renderer/api.h` are public entry points.
- `kera/renderer/abi.h` contains the concrete C ABI types and `KeraRendererApiV1`.
- Internal C++ headers may use the STL. Kera does not install them as part of the public API.

## ABI version

The current renderer ABI is:

```c
#define KERA_RENDERER_ABI_VERSION 1u
```

Call `keraGetRendererApiV1()` and check that the returned pointer is not null
and that `api->abi_version` matches `KERA_RENDERER_ABI_VERSION`. Before calling
an optional function, use `KERA_RENDERER_API_HAS_MEMBER(api, member)`. It checks
both the table size and the function pointer.

## ABI types

| Type | Purpose |
| --- | --- |
| `KeraRenderer` | Opaque renderer instance |
| `KeraRendererApiV1` | Function table for creating the renderer, managing resources and submitting frames |
| `KeraHandle` and typed handles | References to renderer resources |
| `KeraStringView` and `KeraByteView` | Borrowed strings and byte ranges |
| Plain data structures | Resource descriptions, render passes, statistics and validation reports |

## Shader and pipeline errors

The optional `create_graphics_shader_program_checked` and
`create_graphics_pipeline_checked` callbacks accept a pointer to a
caller-owned `KeraError`. Check that the callback is available before calling
it. If the returned handle is invalid, inspect `error.code` and `error.message`.
The message is a null-terminated copy, so subsequent renderer calls do not
invalidate it.

Older tables provide only the original creation callbacks. These return an
invalid handle on failure without identifying the cause.

## Vertex layout validation

`KeraVertexInputLayout` describes how C++ stores vertex data. `KeraVertexInputBindingDesc`
specifies buffer slots and strides. `KeraVertexInputFieldDesc` maps each shader field to a
slot, byte offset and format. Set `parameter_name` only when multiple vertex parameters
use the same field name. Use `KERA_VERTEX_FORMAT_FLOAT4` for one vector and
`KERA_VERTEX_FORMAT_FLOAT4X4` for a packed matrix (four locations, 64 bytes).
The program descriptor specifies the entry points. Kera compiles those stages
and stores their reflection data. Pipeline creation uses that data to resolve
vertex locations and derive descriptor set layouts.

For diagnostics before pipeline creation, call `validate_vertex_input_layout` to get a
`KeraRendererValidationReport`. The `create_graphics_pipeline` callback runs the same
checks and rejects invalid layouts.

## Uniform layout validation

Use `validate_uniform_layout` to check a uniform block against a shader program.
Use `validate_descriptor_uniform_layout` to check it against a descriptor set
before writing to that set.

The program callback searches all sets by binding name. The descriptor
callback limits the search to the specified set. A layout with no members
requests a size-only check. Supply member metadata for field-level checks.

Keep the member descriptors and their names alive until the callback returns.
Raw C descriptor writes do not carry C++ type information. Call the validation
callback explicitly if you need a layout check before writing.

## Lifetime rules

- Keep the data referenced by borrowed views alive until the call returns.
- Treat handles as opaque values. Pass them back to the renderer unchanged.
- Destroy each resource through the renderer that created it.
- Call `KeraRendererApiV1::destroy` to release the renderer.
- The renderer owns validation reports. Copy any messages you need before the next
  validation call or before destroying the renderer.

## Shared library policy

Keep STL types, smart pointers and virtual renderer interfaces out of installed
headers. Pass data across the shared library boundary using the [ABI types](#abi-types).

## Validation

Run the [quick tests](VALIDATION.md#default-validation). These three tests check the public interface:

- `kera_unit_repo_policy_abi_tests`
- `kera_unit_renderer_public_api_tests`
- `kera_unit_repo_policy_sample_api_tests`

The policy tests scan the public headers for forbidden STL patterns and check
that samples include only public Kera headers. The public API tests exercise
the C++ wrapper and its calls through the function table.

## Resource lifetimes and descriptor updates

**Set up one descriptor set per ring slot.** For a 128-byte uniform with a
256-byte stride, the first three offsets are 0, 256 and 512. Do not align them again.

```c
// sets contains one allocated set per slot. Bind only the element, not its padding.
const KeraUniformRingBufferInfo info = api->get_uniform_ring_buffer_info(renderer, ring);
const KeraStringView name = {"camera", 6};
for (uint32_t slot = 0; slot < info.slot_count; ++slot)
{
    const size_t offset = api->get_uniform_ring_buffer_slot_offset(renderer, ring, slot);
    if (!api->update_descriptor_buffer(renderer, sets[slot], name, ring, offset, info.element_size))
    {
        return 0;
    }
}
```

A zero range binds all remaining bytes. The offset must be less than the buffer size.

**During a pass**, bind the set for the acquired frame. Do not rewrite a set
while a recording frame or pending GPU work references it.

```c
const uint32_t slot = api->get_uniform_ring_buffer_slot(renderer, ring, frame);
if (slot >= info.slot_count)
{
    return 0;
}
api->bind_descriptor_set(renderer, frame, pipeline, 0, sets[slot]);
```

**After recording**, destroy the sets before their buffer. The backend defers
physical deletion until GPU use ends.

```c
for (uint32_t slot = 0; slot < info.slot_count; ++slot)
{
    if (!api->destroy_descriptor_set(renderer, sets[slot]))
    {
        return 0;
    }
}
return api->destroy_buffer(renderer, ring);
```

If a failed frame leaves a swapchain image acquired, Kera blocks further
image acquisition. Destroy and recreate the renderer before continuing.
