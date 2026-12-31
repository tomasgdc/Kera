<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / Renderer API · [Rendering features](RENDERING_FEATURES.md) · [Renderer ABI](RENDERER_ABI.md) · [Struct registration](STRUCT_REGISTRATION.md) · [Testing and validation](VALIDATION.md)

# Kera renderer guide

[Build Kera](../README.md#build-kera), then [run sample 0](../README.md#run-samples) (Basic Triangle).

Your application owns the SDL window and event loop. You create and release
graphics resources. The C++ wrapper destroys the renderer when it goes out of scope.

| Task | Start here |
| --- | --- |
| Draw your first frame | [Layout](#automatic-vertex-layouts) → [Pipeline](#once-at-startup) → [Buffers](#typed-buffers) → [Draw](#every-frame) → [Cleanup](#at-shutdown) |
| Draw multiple copies of a mesh | [Instance buffer](#add-an-instance-buffer) → [Camera](#uniform-layout-validation) → [Descriptor sets](#descriptor-updates) |
| Reuse a mesh in a shadow pass | [Select vertex fields](#select-fields-for-a-shadow-pass) |
| Troubleshoot pipeline creation | [Diagnose a layout error](#diagnose-a-layout-error) |
| Render offscreen or combine passes | [Rendering features](RENDERING_FEATURES.md) |
| Check resource lifetimes | [Public API and ownership](#public-api-and-ownership) |

## How reflection works

Kera uses the compiled Slang declarations at three points:

| When | You supply | Kera does |
| --- | --- | --- |
| Create a pipeline | Vertex and instance layouts | Matches fields by name, checks formats and assigns the shader's attribute locations |
| Create a descriptor set | A pipeline and a set index (default: 0) | Allocates a set using the layout derived during pipeline creation |
| Update a descriptor | A shader variable name and a resource | Resolves the binding, checks the resource kind and writes the descriptor |

[Struct registration](STRUCT_REGISTRATION.md) supplies the C++ field names,
types and offsets. It does not change the bytes you upload.

## Draw a triangle

The [shader](../samples/shaders/triangle.slang) declares `float3 position`
and `float3 color`. **C++ supplies the bytes; Slang supplies the shader inputs.**
Kera matches field names, not the `POSITION` and `COLOR` semantics. This shader
has no uniforms or textures, so you don't need a descriptor set.

### Automatic vertex layouts

Put the type and registration in a header. Declare `KERA_STRUCT` at global
scope before using `vertexLayout<Vertex>()`.

```cpp
#include <kera/renderer/api.h>

struct Vertex
{
    float position[3];
    float color[3];
};

KERA_STRUCT(Vertex,
    KERA_VECTOR_MEMBER(position),
    KERA_VECTOR_MEMBER(color)
);
```

Kera reads each field's byte offset and uses `sizeof(Vertex)` as the stride
(the distance between vertices). Omit padding fields. Supported inputs are
`float2`, `float3`, `float4` and packed `float4x4`. For custom types or different
shader names, see [struct registration](STRUCT_REGISTRATION.md).

### Once at startup

Use an existing Vulkan-capable SDL window and its drawable size in pixels.
Run from the repository root or adjust the shader path. The default shader
entry points are `vertexMain` and `fragmentMain`.

The snippets show separate stages of a boolean-returning setup routine.
Keep the renderer and successful handles in application state. If setup
fails, the caller must [release any remaining resources](#at-shutdown).

```cpp
auto renderer = kera::Renderer::create({
    .backend = KERA_GRAPHICS_BACKEND_VULKAN,
    .sdl_window = sdl_window,
    .width = width,
    .height = height,
});

if (!renderer.isValid())
{
    return false;
}

const auto shader = renderer.loadShader("samples/shaders/triangle.slang");

if (!shader)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(shader.error().message()));
    return false;
}

const auto program = *shader;
const auto created = renderer.createPipeline({
    .shader_program = program,
    .vertex_input = kera::vertexLayout<Vertex>(),
});

if (!created)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(created.error().message()));
    renderer.destroyShaderProgram(program);
    return false;
}

const auto pipeline = *created;
```

| Return type | Check first | On success | On failure |
| --- | --- | --- | --- |
| Renderer or raw handle | `value.isValid()` | Use the object | Check the renderer log |
| `Result<T>` | `if (!result)` | `*result` or `result->member` | `result.error().code()` and `.message()` |
| `Result<void>` | `if (!result)` | Continue | Inspect `result.error()` |

Use error codes for decisions. Messages include up to 511 bytes of diagnostics.
Older runtimes without checked creation report `BACKEND_FAILURE` when no cause
is available. See [layout diagnostics](#diagnose-a-layout-error) for all mismatches.

A successful result holds a handle, not ownership of the GPU allocation.
Destroy the pipeline before its shader program.

### Typed buffers

Upload the geometry once, not every frame. The index values refer to
positions in the vertex array. The draw count is the number of **indices**,
not the number of bytes.

```cpp
const Vertex vertices[] = {
    {{-0.5f, -0.5f, 0}, {1, 0, 0}},
    {{ 0.5f, -0.5f, 0}, {0, 1, 0}},
    {{ 0.0f,  0.5f, 0}, {0, 0, 1}},
};

const uint16_t indices[] = {0, 1, 2};

auto mesh = renderer.createVertexBuffer(vertices);
auto triangles = renderer.createIndexBuffer(indices);
if (!mesh.isValid() || !triangles.isValid())
{
    // The caller releases any successfully created resources.
    return false;
}
```

The helpers upload immediately. Pass an array, a contiguous container or a
pointer and element count. Use `uint16_t` or `uint32_t` indices.

### Every frame

In a frame helper, check the pass, draw and submission separately.
`renderPass` reports whether the callback ran, not whether the draw succeeded.

```cpp
auto frame = renderer.beginFrame();
if (!frame)
{
    return false;
}

bool drawn = false;
const bool recorded = frame.renderPass([&](auto& pass)
{
    if (!pass.bindPipeline(pipeline))
    {
        return;
    }
    drawn = pass.draw(kera::IndexedMesh{mesh, triangles});
});

if (!recorded)
{
    return false;
}

const bool submitted = frame.submit();
return drawn && submitted;
```

The Vulkan backbuffer pass clears colour only. An offscreen target with
depth uses a default depth clear value of 1. Kera ends the pass when the callback
returns, even on an early return. If a draw fails, the completed clear pass
can still be submitted, but the helper reports failure. If the callback
never ran, stop the loop and tear down the renderer instead of submitting
an incomplete frame.

Do not retain `pass`, overlap passes or move the renderer. Backend submission
invalidates all frame copies. A successful command means it was forwarded,
not that the GPU has finished.

Retry a transient resize, not a persistent failure. If an acquired image
cannot be released, [recreate the renderer](RENDERER_ABI.md#resource-lifetimes-and-descriptor-updates).

The sample splits this work across the [event loop](../samples/samples.cpp),
[render pass helper](../samples/render_context.cpp) and
[triangle draw](../samples/basic_triangle_sample.cpp).

### At shutdown

Submit the last frame before releasing its resources. Copies of a handle
share one allocation. Keep the SDL window alive until the renderer goes out of scope.

```cpp
if (pipeline.isValid())
{
    renderer.destroyGraphicsPipeline(pipeline);
}

if (triangles.isValid())
{
    renderer.destroyBuffer(triangles);
}

if (mesh.isValid())
{
    renderer.destroyBuffer(mesh);
}

if (program.isValid())
{
    renderer.destroyShaderProgram(program);
}
```

## Draw an instanced triangle

Keep the triangle's renderer, vertex and index buffers, and frame loop.
Replace its shader program, pipeline and draw commands with the steps below.
The [instanced shader](../samples/shaders/instanced_triangle.slang) needs two
extra inputs: a transform for each instance and a camera shared by all instances.

### Add an instance buffer

Register the transform next to `Vertex` at global scope:

```cpp
struct InstanceData
{
    float model_matrix[4][4];
};

KERA_STRUCT(InstanceData, KERA_MEMBER(model_matrix));

constexpr auto streams = kera::VertexInputLayoutBuilder{}
    .vertex<Vertex>()          // Binding 0: one record per vertex.
    .instance<InstanceData>()  // Binding 1: one record per instance.
    .layout();
static_assert(streams);
```

Each builder call takes the lowest free slot. If both inputs have a field with the
same name, qualify them with the shader parameter names:
`.vertex<Vertex>("vertex").instance<InstanceData>("instance")`.
Use string literals or keep the names alive for the lifetime of the layout.

### Uniform layout validation

Register the camera at global scope for field checks. Without registration,
Kera checks only the total size. Define the GLM mappings once. If you include
[the sample helpers](../samples/sample_utils.h), omit both GLM macros
below because that header already defines them.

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

**At startup, compile the instanced shader and check the camera.**

The shader declares `ParameterBlock<Uniforms> globalParams`. Pass
`"globalParams"`, not `"Uniforms"` or `"Camera"`. This example belongs in a
setup function that returns `bool`:

```cpp
auto shader = renderer.loadShader("samples/shaders/instanced_triangle.slang");

if (!shader)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(shader.error().message()));
    return false;
}

const auto program = *shader;
const auto report = renderer.validateUniformLayout<Camera>(program, "globalParams");

if (report.issue_count != 0)
{
    for (size_t i = 0; i < report.issue_count; ++i)
    {
        keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
    }

    renderer.destroyShaderProgram(program);
    return false;
}
```

On older runtimes without the validation callback, `validateUniformLayout`
reports an unavailable check as one issue. Typed writes skip layout validation
if the descriptor validation callback is absent.

Program validation searches all sets. Typed writes validate just the selected
set when supported. Use [struct registration](STRUCT_REGISTRATION.md) to
map different field names, for example `KERA_MEMBER_AS(view_matrix, "view")`.

### Descriptor updates

**At startup**, upload one transform per instance. This one is the identity:

```cpp
const InstanceData instances[] = {
    {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}},
};

auto transforms = renderer.createVertexBuffer(instances);
if (!transforms.isValid())
{
    return false;
}
```

Allocate one set per frame slot. This example assumes at most three frames
in flight. On failure, the caller releases the sets already created, then
the buffers, pipeline and program.

```cpp
const auto created = renderer.createPipeline({
    .shader_program = program,
    .vertex_input = streams,
    .cull_mode = kera::ECullModeKind::NONE,
});

if (!created)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(created.error().message()));
    return false;
}

const auto pipeline = *created;
constexpr uint32_t kSlots = 3;

auto camera = renderer.createUniformBuffer<Camera>(kSlots);
KeraDescriptorSetHandle sets[kSlots]{};

if (!camera.isValid())
{
    return false;
}

for (uint32_t slot = 0; slot < kSlots; ++slot)
{
    sets[slot] = renderer.createDescriptorSet(pipeline);
    if (!sets[slot].isValid())
    {
        return false;
    }

    auto writer = renderer.updateDescriptors(sets[slot]);
    writer.uniformSlot("globalParams", camera, slot);
    if (!writer)
    {
        keraLog(KERA_LOG_LEVEL_ERROR, writer.validationReport().issues[0].message);
        return false;
    }
}
```

**Every frame**, replace the triangle callback body. Upload and bind using
the same frame. Leave `drawn` false on failure so the caller reports it.

```cpp
const Camera uniforms{glm::mat4(1.0f), glm::mat4(1.0f)};
const auto slot = renderer.getUniformRingBufferSlot(camera.handle, frame);
if (slot >= kSlots)
{
    return;
}

if (!renderer.uploadUniformBuffer(camera, frame, uniforms))
{
    return;
}

if (!pass.bindPipeline(pipeline))
{
    return;
}

if (!pass.bindVertexBuffer(transforms, 1))
{
    return;
}

if (!pass.bindDescriptorSet(sets[slot]))
{
    return;
}

drawn = pass.draw(kera::IndexedMesh{mesh, triangles}, transforms.count);
```

**For a textured shader**, write the image and sampler separately to a valid
set before recording. Never rewrite a set while recording or GPU work uses it.

```cpp
auto writer = renderer.updateDescriptors(set);
writer.sampledImage("sceneTexture", texture);
writer.sampler("sceneSampler", sampler);
if (!writer)
{
    keraLog(KERA_LOG_LEVEL_ERROR, writer.validationReport().issues[0].message);
    return false;
}
```

**At shutdown**, release the extra resources before [triangle cleanup](#at-shutdown).
On setup failure, release only the resources created so far.

```cpp
for (auto set : sets)
{
    if (set.isValid())
    {
        renderer.destroyDescriptorSet(set);
    }
}

if (camera.isValid())
{
    renderer.destroyBuffer(camera);
}

if (transforms.isValid())
{
    renderer.destroyBuffer(transforms);
}
```

See [Instanced Triangle](../samples/instanced_triangle_sample.cpp) for the full flow.

### Choose a uniform overload

Prefer a typed buffer for per-frame data. Passing a raw handle instead of the
typed buffer changes how Kera selects the byte offset, even if you specify a type.

| Call | Layout check | Buffer region |
| --- | --- | --- |
| `writer.uniform("globalParams", camera)` | Inferred `Camera` | Current frame's slot, or offset zero without a frame |
| `writer.uniformSlot("globalParams", camera, slot)` | Inferred `Camera` | Explicit ring slot |
| `writer.uniform<Camera>("globalParams", handle)` | Explicit `Camera` | Offset zero unless you pass a byte offset |
| `writer.uniform("globalParams", handle, offset, range)` | No C++ layout check | Explicit byte offset and range |

Typed writes bind `sizeof(Camera)` bytes. Kera can reuse a successful layout
check for the same descriptor set, binding name and C++ type.

A failed write stops later writes but does not undo earlier ones. Copy
`writer.validationReport()` messages before the next validation call or
before the writer goes out of scope.

## Pipeline and shader options

These are alternatives, not extra steps in the triangle setup.

### Create a pipeline for explicit attachments

For a pass with [explicit attachments](RENDERING_FEATURES.md#explicit-attachments),
specify the attachment formats and sample count instead of a render target.
The following example assumes that `program` accepts a registered `SceneVertex`
and that the pass uses one color attachment and one depth attachment:

```cpp
auto scene = renderer.createAttachmentPipeline({
    .shader_program = program,
    .vertex_input = kera::vertexLayout<SceneVertex>(),
    .color_formats = {kera::ETextureFormat::RGBA8},
    .depth_format = kera::ETextureFormat::DEPTH32,
    .depth_test = true,
    .depth_write = true,
});

if (!scene)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(scene.error().message()));
    return false;
}
const auto attachment_pipeline = *scene;
```

Match the pass's sample count (default: one) and list up to four colour formats
in attachment order. For depth only, omit `color_formats`. For colour only,
omit `depth_format` and leave both depth flags disabled.

| Error | Check |
| --- | --- |
| `INVALID_STATE` | Was the renderer created with a compatible ABI? |
| `UNSUPPORTED` | Does the runtime provide the attachment callback? |
| `VERTEX_LAYOUT_MISMATCH` | Can the wrapper construct the layout? |
| `VALIDATION_FAILED` | Do the fields match the shader? |
| `BACKEND_FAILURE` | Is shader reflection available? |

### Loading Slang shaders

`loadShader` uses `vertexMain` and `fragmentMain` by default. To use other
entry points, pass the vertex entry point first, followed by the fragment entry point.

```cpp
if (!renderer.addShaderSearchDirectory("samples/shaders"))
{
    return false;
}

auto triangle = renderer.loadShader("triangle.slang");
auto scene = renderer.loadShader("multi_pass.slang", "sceneVertexMain", "sceneFragmentMain");
```

If search directories are unavailable, use explicit paths instead.
Kera checks the given path first, then each search directory in order.
Slang imports are unaffected. To load several passes from one file:

```cpp
auto source = renderer.shaderFile("multi_pass.slang");
auto scene_program = source.graphics("sceneVertexMain", "sceneFragmentMain", "Scene");
auto shadow_program = source.graphics("shadowVertexMain", "shadowFragmentMain", "Shadow");
```

| Task | Example |
| --- | --- |
| Name a program with default entry points | `renderer.loadShader("triangle.slang", nullptr, nullptr, "Triangle")` |
| Check a `loadShader` result | If `!triangle`, read `triangle.error().message()`. |
| Check a raw `graphics` handle | If `!scene_program.isValid()`, check the renderer log. |
| Load a SPIR-V file | Set `desc.source` to `kera::EShaderSourceKind::SPIRV_FILE`, then call `renderer.createGraphicsShaderProgram(desc)`. |

The Vulkan backend reads both stages from the same SPIR-V file and uses
`main` for each stage. This path does not generate Slang reflection data.
Use Slang for the triangle examples: their non-empty vertex layouts
require reflected shader inputs.

`source` borrows its path and renderer. Destroy each valid program once,
after its pipelines.

### Offscreen targets

For an offscreen pass, use a valid target and compatible pipeline before
the backbuffer pass. Check both flags and submit the frame only once.

```cpp
bool scene_drawn = false;
const bool scene_recorded = frame.renderPass(target, [&](auto& pass)
{
    if (!pass.bindPipeline(scene_pipeline))
    {
        return;
    }
    scene_drawn = pass.draw(kera::IndexedMesh{mesh, triangles});
});
```

For both passes together, see [Two passes in one frame](RENDERING_FEATURES.md#two-passes-in-one-frame).

## Vertex layout reference

### Select fields for a shadow pass

Reuse the [registered mesh type](../samples/sample_utils.h) and its original
buffer. Choose the layout that matches the shadow shader:

```cpp
#include "samples/sample_utils.h" // Registers kera::GltfVertex in the samples.

constexpr auto meshLayout = kera::vertexLayout<kera::GltfVertex>();
constexpr auto opaque = meshLayout.only("position");
constexpr auto alphaTested = meshLayout.only("position", "uv");
static_assert(opaque && alphaTested);
```

`only()` takes registered shader field names, not C++ aliases or semantics.
Each requested name must match exactly one field across all streams.
The selected fields appear in the requested order and retain their original
bindings, offsets and strides. You do not need to repack the mesh.

### Diagnose a layout error

- **Construction:** If `!layout` is true, inspect `layout.error`. A layout can
  hold up to 16 bindings and 32 fields. Missing, repeated or ambiguous field
  names cause selection to fail.
- **Shader matching:** Pipeline creation checks names, formats and binding
  strides. To see diagnostics first, validate against the intended program:

```cpp
const auto report = renderer.validateVertexInputLayout(program, kera::vertexLayout<Vertex>());

for (size_t i = 0; i < report.issue_count; ++i)
{
    keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
}
```

**Manual layouts:** use `KERA_VERTEX_FORMAT_FLOAT4` for a vector and
`KERA_VERTEX_FORMAT_FLOAT4X4` for a matrix. A matrix occupies four consecutive
locations (64 bytes), all of which must fit within the binding stride.

## Public API and ownership

Use `<kera/renderer/api.h>` or the umbrella header `<kera/kera.h>`. The
C++ wrapper calls the [C function table](RENDERER_ABI.md). Internal headers
such as `interfaces.h` and `reflection_contracts.h` are not installed.

String views borrow their bytes. Keep names alive while any layout uses
them. For APIs accepting raw handles, pass the typed buffer's `.handle`.
