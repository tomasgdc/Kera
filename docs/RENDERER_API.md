<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera Renderer Public API

Kera's public renderer API is the STL-free surface exposed through `kera/kera.h` and
`kera/renderer/api.h`. It is designed for DLL/shared-library consumers: opaque handles, POD
descriptors, borrowed string views, pointer/count arrays, and an explicit `KeraRendererApiV1`
function table.

The implementation still uses richer C++ types internally, but those headers are not installed and
are not sample/user API.

## Public Boundary

- Include `kera/renderer/api.h` for renderer usage.
- Create a renderer through `KeraRendererCreateDesc` or the header-only `kera::Renderer` wrapper.
- The wrapper is STL-free and owns only `KeraRenderer*` plus `const KeraRendererApiV1*`.
- All strings are `KeraStringView`; callers own the pointed-to bytes for the duration of the call.
- Handles are opaque values and are released through the renderer.

## Shader Programs And Pipelines

The common Slang path uses a one-file vertex/fragment shader program:

```cpp
kera::Renderer renderer = kera::Renderer::create({
    .backend = kera::GraphicsBackend::Vulkan,
    .sdlWindow = sdlWindow,
    .width = width,
    .height = height,
});

auto program = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/triangle.slang"),
    .vertexEntryPoint = kera::stringView("vertexMain"),
    .fragmentEntryPoint = kera::stringView("fragmentMain"),
    .source = KERA_SHADER_SOURCE_SLANG_FILE,
});
```

### Automatic vertex layouts

Register the vertex at global scope, then use `kera::vertexLayout<Vertex>()` as
the pipeline's `vertex_input`. The default is binding zero with per-vertex input.

```cpp
#include <kera/renderer/api.h>

struct Vertex
{
    float position[3];
    float color[3];
};

KERA_STRUCT(Vertex,
    KERA_MEMBER(position),
    KERA_MEMBER(color)
);

constexpr auto vertexInput = kera::vertexLayout<Vertex>();
constexpr auto instanceInput = kera::vertexLayout<Vertex>(1, KERA_VERTEX_INPUT_RATE_INSTANCE);
static_assert(vertexInput.fields[0].format == KERA_VERTEX_FORMAT_FLOAT3);
static_assert(instanceInput.bindings[0].binding == 1);
```

`kera::VertexStruct<T>` requires 1–32 registered fields with float32 vector
formats of two, three or four components. [Custom vector types](STRUCT_REGISTRATION.md)
must store those components contiguously at the start of each member.
Kera uses the actual member offsets and `sizeof(T)` for the stride, including
padding. Omit padding fields from registration. Use `VertexInputLayoutBuilder`
for multiple bindings, matrix inputs or parameter-qualified names.

Fields are matched against reflected Slang vertex input struct field names, not shader semantic
strings. `parameterName` is optional and only needed when two vertex entry parameters expose the
same field name. `createGraphicsPipeline()` validates the layout against the reflected vertex entry
point stored on the shader program, including missing fields, unknown fields, duplicate mappings,
wrong formats, zero strides, duplicate binding slots, and matrix expansion such as `float4x4` to
four `Float4` locations.

Use the preflight API when you want diagnostics before creating a pipeline:

```cpp
KeraRendererValidationReport report =
    renderer.validateVertexInputLayout(program, vertexInput);
```

Descriptor set layouts are derived from reflected descriptor names, kinds, sets, and bindings.

Bind resources by shader variable name. Pass the same `frame` you used for
the upload so Kera selects the correct offset for a typed uniform buffer.

```cpp
auto update = renderer.updateDescriptors(descriptorSet, frame)
    .uniform("globalParams", camera)
    .sampledImage("sceneTexture", texture)
    .sampler("sceneSampler", sampler);

if (!update.ok())
{
    const auto& issue = update.validationReport().issues[0];
    keraLog(KERA_LOG_LEVEL_ERROR, issue.message);
    return; // Skip the draw.
}
```

`issue.name` identifies the failed binding. Earlier writes still apply.
Read the report before the next validation, while the writer and names are alive.

## Typed buffers

Use `createVertexBuffer` and `createIndexBuffer` for geometry with initial data.
Both accept C arrays, contiguous containers with `data()` and `size()`, or a
pointer and element count. Pass an optional debug name as the final argument,
for example `renderer.createVertexBuffer(vertices, kera::stringView("Scene vertices"))`.
The renderer allocates CPU-writable memory and
uploads the data before returning. Empty input, allocation failure or upload
failure returns an invalid buffer. Check `isValid()` before binding.

```cpp
const Vertex vertices[] = {
    {{-0.5f, -0.5f, 0}, {1, 0, 0}},
    {{ 0.5f, -0.5f, 0}, {0, 1, 0}},
    {{ 0.0f,  0.5f, 0}, {0, 0, 1}},
};
const uint16_t indices[] = {0, 1, 2};
auto mesh = renderer.createVertexBuffer(vertices);
auto triangles = renderer.createIndexBuffer(indices);
if (mesh.isValid() && triangles.isValid())
{
    renderer.bindVertexBuffer(frame, 0, mesh);
    renderer.bindIndexBuffer(frame, triangles);
    renderer.drawIndexed(frame, triangles.count);
}
```

Indices must be `uint16_t` or `uint32_t`. Binding selects the corresponding
format. Vertex and uniform elements must be standard-layout, trivially
copyable values. Creating a buffer does not require structure registration.

```cpp
auto camera = renderer.createUniformBuffer<Uniforms>(); // Three ring slots by default
if (camera.isValid() && renderer.uploadUniformBuffer(camera, frame, uniforms))
{
    const bool updated = renderer.updateDescriptors(descriptorSet, frame)
        .uniform("globalParams", camera).ok();
    // Check updated before drawing with this descriptor set.
}
```

Pass the slot count to `createUniformBuffer<Uniforms>(slotCount)`; `camera.count`
reports it. Uploads and bindings use `sizeof(Uniforms)`.

Choose a descriptor set the GPU is no longer using.
Raw handles and frameless writes default to offset zero. Explicit byte offsets
take precedence. To prepare sets ahead of time, use
`.uniformSlot("globalParams", camera, slot)`.

Typed handles follow the same lifetime rules as raw handles. Release each
successful allocation once with `renderer.destroyBuffer(buffer)` when finished,
including on partial initialization failure. Copies refer to the same allocation.
Use `.handle` for APIs that accept only raw handles.

## Uniform layout validation

Check the C++ layout after compiling the shader and before creating the
pipeline. **Without registration, Kera checks only the total byte size**,
including padding.

### 1. Register the uniform block

The Instanced Triangle shader binds two matrices as `globalParams`.
In a shared header, map the matrix type once, then register the fields
at global scope. Skip the GLM mappings if your project already defines them.

```cpp
#include <glm/glm.hpp>
#include <kera/kera.h>

KERA_SHADER_TYPE(glm::mat4, FLOAT32, 4, 4);
KERA_MATRIX_STORAGE(glm::mat4, COLUMN_MAJOR, sizeof(glm::vec4));

struct Camera
{
    glm::mat4 projection;
    glm::mat4 view;
};

KERA_STRUCT(Camera,
    KERA_MEMBER(projection),
    KERA_MEMBER(view)
);
```

### 2. Validate by binding name

Pass the shader variable name (`"globalParams"`), not the C++ type name
(`"Camera"`). In a setup function that returns `bool`:

```cpp
const auto report = renderer.validateUniformLayout<Camera>(program, "globalParams");
if (report.issue_count != 0)
{
    for (size_t i = 0; i < report.issue_count; ++i)
    {
        keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
    }
    return false;
}
```

Kera matches fields by name, then checks offsets, sizes, scalar types and
dimensions. Changing registration order does not change the memory layout.
If names differ, use `KERA_MEMBER_AS(view_matrix, "view")`.

See [struct registration](STRUCT_REGISTRATION.md) for vectors, nested
structs, array strides and matrix storage.

### Descriptor writes

The overload you choose determines whether Kera checks the layout before writing.

| Call | Layout check |
| --- | --- |
| `writer.uniform("globalParams", cameraBuffer)` | Infers `Camera` from `UniformBuffer<Camera>` |
| `writer.uniform<Camera>("globalParams", handle)` | Uses the explicit `Camera` type |
| `writer.uniform("globalParams", handle, offset, range)` | Skips layout validation |

On a mismatch, `writer.ok()` returns `false` and `writer.validationReport()`
lists the issues. The writer skips that write and the rest of the chain.
Earlier writes remain in effect.

Copy any messages you need before the next validation call on the same renderer
or before destroying it.

## Resources And Frames

The public API covers the sample path:

- buffers, uniform ring buffers, textures, samplers, render targets.
- graphics pipelines and reflected descriptor-set allocation.
- descriptor updates by reflected shader variable name.
- frame begin/end, render-pass begin/end, binding, and indexed draws.
- resize, stats, UI forwarding, logging, validation reports, and debug names.
- DamagedHelmet glTF loading through an ABI-safe `KeraGltfLoadedModel`.

A typical frame:

```cpp
auto frame = renderer.beginFrame();
renderer.beginRenderPass(frame, {.clearColor = {0.02f, 0.02f, 0.03f, 1.0f}, .clearDepth = 1.0f});
renderer.bindPipeline(frame, pipeline);
renderer.bindVertexBuffer(frame, 0, vertexBuffer);
renderer.bindIndexBuffer(frame, indexBuffer, kera::IndexFormat::UInt16);
renderer.bindDescriptorSet(frame, pipeline, descriptorSet);
renderer.drawIndexed(frame, indexCount);
renderer.endRenderPass(frame);
renderer.endFrame(frame);
```

## Internal Headers

Headers such as `interfaces.h`, `factory.h`, `descriptors.h`, `result.h`,
`reflection_contracts.h`, `gltf_loader.h`, Slang helpers, Vulkan backend headers, utility headers,
and core SDL wrappers are implementation/internal headers. They may use STL and are not part of the
installed DLL-safe API.
