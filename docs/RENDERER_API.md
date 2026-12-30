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

When you create a shader program, Kera compiles the Slang stages and stores
their input and resource declarations. It uses that information at three points:

| When | You supply | Kera does |
| --- | --- | --- |
| Create a pipeline | Vertex and instance layouts | Matches fields by name, checks formats and assigns the shader's attribute locations |
| Create a descriptor set | A pipeline and a set index (default: 0) | Allocates a set using the layout derived during pipeline creation |
| Update a descriptor | A shader variable name and a resource | Resolves the binding, checks the resource kind and writes the descriptor |

Reflection cannot tell Kera how C++ stores your data. [Struct registration](STRUCT_REGISTRATION.md)
provides the member names, types and byte offsets. It does not allocate buffers,
upload data or change the order of fields in memory.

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

The following examples share a scope and assume that the setup function returns
`bool`. If a step fails, [release any resources you created](#at-shutdown)
before returning `false`.

```cpp
auto renderer = kera::Renderer::create({
    .backend = KERA_GRAPHICS_BACKEND_VULKAN,
    .sdl_window = sdlWindow,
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

Use `isValid()` to check the renderer returned by `Renderer::create()`.
Shader and pipeline creation work differently: `loadShader()`, `createPipeline()`
and `createAttachmentPipeline()` return a `kera::Result<T>`. Check the result
before using the handle:

- On success, use `*result` or `result.value()` to access the value, or
  `result->member` to access a member. To move an owned value out of a result,
  use `*std::move(result)`.
- On failure, use `result.error()` to inspect the error.

A `Result<void>` reports success or failure without returning a value.

Use `result.error().code()` to handle errors rather than matching the message text.
Each error stores up to 511 bytes of diagnostic text plus a null terminator.
If Slang compilation fails, the message includes the compiler diagnostics.

`createPipeline()` distinguishes between invalid shader programs, missing
reflection data and vertex layout mismatches. To see all layout issues,
[diagnose the layout error](#diagnose-a-layout-error). On older runtimes
without checked creation callbacks, `createPipeline()` reports `BACKEND_FAILURE`
if the backend returns an invalid handle without explaining why.

For `createAttachmentPipeline()`, the error code depends on where creation fails:

| Error code | Cause |
| --- | --- |
| `UNSUPPORTED` | The ABI version is incompatible or the attachment pipeline creation callback is missing. |
| `VERTEX_LAYOUT_MISMATCH` | The C++ wrapper cannot build a valid vertex layout. |
| `VALIDATION_FAILED` | The backend detects a mismatch between the vertex layout and the shader inputs. |
| `BACKEND_FAILURE` | The backend cannot find the shader reflection data. |

The shader and pipeline results contain raw handles. You must destroy the
pipeline before destroying its shader program. The lower-level methods
`shaderFile(path).graphics()` and `createGraphicsPipeline()` return handles directly.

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
```

The descriptor owns its vertex layout and stores up to four color formats.
List the formats in the same order as the pass's color attachments. The sample
count must also match the pass. It defaults to one sample per pixel.

- **Depth only:** omit `color_formats`.
- **Color only:** omit `depth_format` and leave depth testing and writing disabled.
- **Color and depth:** specify both formats. Enable depth testing and writing
  separately as needed. Setting `depth_format` alone enables neither.

Every pass needs at least one attachment. Choose vertex attributes that match
the shader, even for a depth-only pass. Topology, culling, front-face winding
and blending have the same defaults as in `createPipeline()`.

If you provide a debug name, keep its storage alive until the call returns.
The lower-level `createAttachmentGraphicsPipeline()` method remains available.

### Loading Slang shaders

`loadShader` uses `vertexMain` and `fragmentMain` by default. To use other
entry points, pass the vertex entry point first, followed by the fragment entry point.

```cpp
renderer.addShaderSearchDirectory("samples/shaders");
auto triangle = renderer.loadShader("triangle.slang");
auto scene = renderer.loadShader("multi_pass.slang", "sceneVertexMain", "sceneFragmentMain");
```

Check each result before using the program. Kera first checks the path as given. If a relative path doesn't match a file,
Kera tries each search directory in the order you added it. These directories
don't affect how Slang resolves imports.

For multiple passes in one file, use `shaderFile` to specify the path once.
Each `graphics` call creates a separate program. The last argument is an
optional debug name.

```cpp
auto source = renderer.shaderFile("multi_pass.slang");
auto sceneProgram = source.graphics("sceneVertexMain", "sceneFragmentMain", "Scene");
auto shadowProgram = source.graphics("shadowVertexMain", "shadowFragmentMain", "Shadow");
```

To name a program without changing its entry points, use
`renderer.loadShader("triangle.slang", nullptr, nullptr, "Triangle")`.
For SPIR-V, use `createGraphicsShaderProgram` instead.

- **Lifetime:** `source` borrows the path and renderer. Keep the path string
  alive and don't move or destroy the renderer while you use `source`.
- **Errors:** If `loadShader()` fails, read `result.error().message()`. For
  handles returned by `graphics()`, check `isValid()` and consult the renderer
  log if the handle is invalid.
- **Cleanup:** Call `renderer.destroyShaderProgram(program)` once for each
  valid program after destroying all pipelines that use it.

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
```

Check `mesh.isValid()` and `triangles.isValid()`. Both helpers upload immediately
and accept C arrays, contiguous containers or a pointer plus element count.
Empty input or a failed upload returns an invalid buffer. Typed index buffers
select the format from `uint16_t` or `uint32_t`.

### Every frame

After processing events, acquire a frame. If acquisition fails, skip drawing
and try again on the next iteration. By default, `bindVertexBuffer()` uses
slot 0, which matches `vertexLayout<Vertex>()`.

```cpp
if (auto frame = renderer.beginFrame())
{
    const KeraRenderPassDesc clear{
        .clear_color = {0.02f, 0.02f, 0.03f, 1.0f},
        .clear_depth = 1.0f,
    };

    frame.renderPass(clear, [&](auto& pass)
    {
        pass.bindPipeline(pipeline);
        pass.bindVertexBuffer(mesh);
        pass.bindIndexBuffer(triangles);
        pass.drawIndexed(triangles.count);
    });

    if (!frame.submit())
    {
        keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView("Could not submit frame."));
    }
}
```

To render to an offscreen target first, insert the following code inside the
`if` block, before the backbuffer callback:

```cpp
frame.renderPass(target, [&](auto& pass) {
    pass.bindPipeline(scenePipeline);
    pass.bindDescriptorSet(descriptors); // set 0, using the current pipeline
    pass.draw(kera::IndexedMesh{mesh, triangles});
});
```

Omit `target` to render to the backbuffer. The default clear depth is 1.
The pass reference is valid only during the callback. Kera ends the pass
when the callback returns, including on early returns.

- **Starting a pass:** Passes cannot overlap. If a pass is already open or
  the frame or target is invalid, `renderPass()` skips the callback and
  returns `false`.
- **Recording commands:** A `true` result from `renderPass()` means the
  callback ran. Check individual command results to detect invalid calls,
  such as drawing without first binding a pipeline and an index buffer.
  These results do not indicate whether the GPU completed the work.
- **Submitting a frame:** Call `frame.submit()` explicitly. If a pass is
  still open, submission returns `false`. Submit after the callback returns.
  Once the backend receives the submission, all copies of the frame become
  invalid, even if submission fails.

Do not move or destroy the renderer while using the frame or its passes.
You can pass a frame directly to functions that accept a `FrameHandle`,
such as uniform upload functions.

The sample splits this work across the [event loop](../samples/samples.cpp),
[render pass helper](../samples/render_context.cpp) and
[triangle draw](../samples/basic_triangle_sample.cpp).

### At shutdown

Release resources once, while the renderer is still alive. Copying a handle
does not copy its allocation. Keep the SDL window alive until the renderer
goes out of scope.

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

Pipeline creation does not inspect your C++ camera type. To catch mistakes
at startup, call `validateUniformLayout<Camera>()` after creating the program.
Typed descriptor writes also check the layout when the renderer supports it.

**Without registration, Kera checks only the total byte size**, including
padding. Two structs can have the same size but different field offsets.

**Register the camera at global scope.** Map the matrix type once in a
shared header. Skip the GLM mappings if your project already defines them.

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

Program validation searches all descriptor sets, so the binding name must
be unique across those sets. A typed descriptor write checks only the selected set. Both checks
support constant buffers and parameter blocks.

Kera matches registered fields by name, then checks offsets, sizes, scalar types and
dimensions. Changing registration order does not change the memory layout.
If names differ, use `KERA_MEMBER_AS(view_matrix, "view")`.

See [struct registration](STRUCT_REGISTRATION.md) for vectors, nested
structs, array strides and matrix storage.

### Descriptor updates

A descriptor set connects shader variables to resources. The camera buffer
uses a ring of slots. Allocate enough slots for all frames in flight so a new
upload does not overwrite data the GPU is still reading. This example uses
three slots and one descriptor set per slot.

Start with one identity transform so the triangle stays in its original position.
The layout tells Kera to read one transform per instance. To draw more copies,
add a transform for each one.

```cpp
const InstanceData instances[] = {
    {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}},
};

auto transforms = renderer.createVertexBuffer(instances);
```

**At startup**, create the pipeline with `streams` and allocate the camera
resources. Check every handle with `isValid()` before use.

```cpp
auto pipeline = renderer.createGraphicsPipeline({
    .shader_program = program,
    .vertex_input = streams,
    .cull_mode = kera::ECullModeKind::NONE,
});

constexpr uint32_t slotCount = 3;
auto camera = renderer.createUniformBuffer<Camera>(slotCount);

KeraDescriptorSetHandle sets[slotCount]{};

for (auto& set : sets)
{
    set = renderer.createDescriptorSet(pipeline);
}
```

**Every frame**, replace the body of the backbuffer callback with the
following code. Start with an identity camera. Use the
same frame for upload and binding so the shader reads the slot just written.
Inside the pass, bind the mesh and the transform buffer (`transforms`).
Draw one instance per uploaded transform. If the update fails, skip the draw
but still submit the frame after the callback returns.

```cpp
const Camera uniforms{glm::mat4(1.0f), glm::mat4(1.0f)};
const auto slot = renderer.getUniformRingBufferSlot(camera.handle, frame);

if (slot < slotCount && renderer.uploadUniformBuffer(camera, frame, uniforms))
{
    auto writer = renderer.updateDescriptors(sets[slot], frame);
    writer.uniform("globalParams", camera);

    if (writer)
    {
        pass.bindPipeline(pipeline);
        pass.bindVertexBuffer(mesh);
        pass.bindVertexBuffer(transforms, 1);
        pass.bindIndexBuffer(triangles);
        pass.bindDescriptorSet(sets[slot]);

        pass.drawIndexed(triangles.count, transforms.count);
    }
    else
    {
        keraLog(KERA_LOG_LEVEL_ERROR, writer.validationReport().issues[0].message);
    }
}
```

For shaders with textures, chain `.sampledImage("sceneTexture", texture)`
and `.sampler("sceneSampler", sampler)` using the shader's variable names.
To prepare sets ahead of time, use `.uniformSlot("globalParams", camera, slot)`.
Frameless writes default to offset zero unless you supply an explicit offset.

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

If a layout does not match, `if (!writer)` detects the failure. Inspect
`writer.validationReport()` for details. The writer skips the failed write
and all subsequent writes in the chain. Earlier writes remain in effect.

Copy diagnostics while the writer is alive and before the next validation
call on the same renderer.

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
