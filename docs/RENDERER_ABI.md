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

Include `<kera/renderer/abi.h>`. Check the version before reading callbacks.
These C snippets return `0` on failure. The caller owns cleanup, including
resources created before a later step fails.

```c
const KeraRendererApiV1* api = keraGetRendererApiV1();
if (!api || api->abi_version != KERA_RENDERER_ABI_VERSION)
{
    return 0;
}

if (!KERA_RENDERER_API_HAS_MEMBER(api, create_renderer) ||
    !KERA_RENDERER_API_HAS_MEMBER(api, destroy))
{
    return 0;
}

KeraRenderer* renderer = api->create_renderer(&desc);
if (!renderer)
{
    return 0;
}
```

`desc` is a populated `KeraRendererCreateDesc`. The examples below assume a
valid V1 core table. `KERA_RENDERER_API_HAS_MEMBER` checks both the table's
byte size and the callback pointer. It does not check the ABI version.

## ABI types

| Type | Purpose |
| --- | --- |
| `KeraRenderer` | Opaque renderer instance |
| `KeraRendererApiV1` | Function table for creating the renderer, managing resources and submitting frames |
| `KeraHandle` and typed handles | References to renderer resources |
| `KeraStringView` and `KeraByteView` | Borrowed strings and byte ranges |
| Plain data structures | Resource descriptions, render passes, statistics and validation reports |

## Shader and pipeline errors

Prefer checked creation. Older runtimes return only a handle. Here `shader`
is a `KeraGraphicsShaderProgramDesc`.

```c
KeraError error = {0};
KeraShaderProgramHandle program;
if (KERA_RENDERER_API_HAS_MEMBER(api, create_graphics_shader_program_checked))
{
    program = api->create_graphics_shader_program_checked(renderer, &shader, &error);
}
else
{
    program = api->create_graphics_shader_program(renderer, &shader);
}

if (program.index == -1)
{
    fprintf(stderr, "%s\n", error.message[0] ? error.message : "Shader creation failed");
    return 0;
}
```

Include `<stdio.h>` for `fprintf`. Use the same fallback for
`create_graphics_pipeline_checked` and `create_graphics_pipeline`.
Only the checked callback populates `error.code`. A legacy call can fail
even when `error.code` is zero. `KeraError` owns its message;
`KeraAttachmentError` borrows one until the next attachment call on that renderer.

## Vertex layout validation

Match the [triangle shader](../samples/shaders/triangle.slang) by field
name. Use `offsetof` from `<stddef.h>` so the layout includes compiler padding.

```c
typedef struct Vertex
{
    float position[3];
    float color[3];
} Vertex;

const KeraVertexInputBindingDesc binding = {0, sizeof(Vertex), KERA_VERTEX_INPUT_RATE_VERTEX};
const KeraVertexInputFieldDesc fields[] = {
    {.field_name = {"position", 8}, .offset = offsetof(Vertex, position), .format = KERA_VERTEX_FORMAT_FLOAT3},
    {.field_name = {"color", 5}, .offset = offsetof(Vertex, color), .format = KERA_VERTEX_FORMAT_FLOAT3},
};

const KeraVertexInputLayout layout = {&binding, 1, fields, 2};
const KeraRendererValidationReport report = api->validate_vertex_input_layout(renderer, program, layout);

for (size_t i = 0; i < report.issue_count; ++i)
{
    keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
}

if (report.issue_count != 0)
{
    return 0;
}
```

Pipeline creation repeats these checks and derives attribute locations and
descriptor layouts. Set `parameter_name` to disambiguate duplicate field names.
`KERA_VERTEX_FORMAT_FLOAT4` uses one location; `KERA_VERTEX_FORMAT_FLOAT4X4` uses four (64 bytes).

## Uniform layout validation

Raw writes do not validate C types. For the [instanced shader](../samples/shaders/instanced_triangle.slang),
check the camera block against a specific set before writing:

```c
typedef struct Camera
{
    float projection[16];
    float view[16];
} Camera;

const KeraStringView camera_name = {"globalParams", 12};
const KeraUniformLayout camera_layout = {.size = sizeof(Camera)};
if (KERA_RENDERER_API_HAS_MEMBER(api, validate_descriptor_uniform_layout))
{
    const KeraRendererValidationReport report =
        api->validate_descriptor_uniform_layout(renderer, set, camera_name, camera_layout);
    if (report.issue_count != 0)
    {
        keraLog(KERA_LOG_LEVEL_ERROR, report.issues[0].message);
        return 0;
    }
}
```

This skips validation on older runtimes. Otherwise it checks only the total
size, not the matrix order or offsets. Supply `members` and
`member_count` for field checks. The optional `validate_uniform_layout`
searches the entire program instead, so the binding name must be unique.

## Ownership and borrowed data

- Keep the data referenced by borrowed views alive until the call returns.
- Treat handles as opaque values. Pass them back to the renderer unchanged.
- Destroy each resource through the renderer that created it.
- Call `api->destroy(renderer)` to release the renderer.
- The renderer owns validation reports. Copy any messages you need before the next
  validation call or before destroying the renderer.

## Uniform rings and descriptor updates

Create the ring with `api->create_uniform_ring_buffer(renderer, sizeof(Camera), 0)`
to use one slot per frame in flight. With fewer slots, an upload can overwrite
data the GPU is still reading.

**Allocate one descriptor set per slot.** If you explicitly request three slots
for a 128-byte uniform with a 256-byte stride, the offsets are 0, 256 and 512
bytes. Do not align them again.

```c
// Use the camera_name defined above and one allocated set per slot.
const KeraUniformRingBufferInfo info = api->get_uniform_ring_buffer_info(renderer, ring);
if (info.slot_count == 0 || info.element_size != sizeof(Camera))
{
    return 0;
}

for (uint32_t slot = 0; slot < info.slot_count; ++slot)
{
    const size_t offset = api->get_uniform_ring_buffer_slot_offset(renderer, ring, slot);
    if (!api->update_descriptor_buffer(renderer, sets[slot], camera_name, ring, offset, info.element_size))
    {
        return 0;
    }
}
```

A zero range binds all remaining bytes. The offset must be less than the buffer size.

**Before opening the pass**, upload a populated `Camera camera` using the
same acquired frame that selects the descriptor set. Do not rewrite a set
while recording or pending GPU work references it. If this helper fails,
the caller still owns the frame and must not acquire another one.

```c
const uint32_t slot = api->get_uniform_ring_buffer_slot(renderer, ring, frame);
if (slot >= info.slot_count)
{
    return 0;
}
if (!api->upload_uniform_ring_buffer(renderer, ring, frame, &camera, sizeof(camera)))
{
    return 0;
}
```

**Inside the pass**, after binding the pipeline:

```c
api->bind_descriptor_set(renderer, frame, pipeline, 0, sets[slot]);
```

**After the last submission**, destroy the sets before their buffer.
The backend defers physical deletion until GPU use ends.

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

## Frame recovery

If a failed frame leaves a swapchain image acquired, Kera blocks further
image acquisition. Destroy and recreate the renderer before continuing.

## Shared library policy

Append new callbacks to `KeraRendererApiV1`. Never reorder fields, change
existing signatures or renumber enum values. Incompatible changes require
a new ABI version. Set descriptor `struct_size` fields in bytes where present.

Use the [ABI types](#abi-types) across the library boundary. Keep STL types,
smart pointers and virtual renderer interfaces out of installed headers.
Do not let C++ exceptions cross the C boundary.

## Validation

Run the [public API, ABI and sample policy checks](VALIDATION.md#ctest-labels).
