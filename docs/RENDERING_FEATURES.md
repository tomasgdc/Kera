<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Renderer ABI](RENDERER_ABI.md) · [Struct registration](STRUCT_REGISTRATION.md) · [Testing and validation](VALIDATION.md)

# Rendering features

Start with the [basic triangle](RENDERER_API.md#draw-a-triangle). Instead of
drawing it straight to the window, draw it into a texture. A second pass
displays that texture. You can now change the image without changing the mesh.

## Two passes in one frame

```text
                         scene pass                 fullscreen pass
vertex + index buffers ───────────────► colour ───────────────────────► backbuffer
                              └──────► depth (used only in this pass)
```

| Change the frame | What changes |
| --- | --- |
| [Greyscale](#post-processing) | Change only the fullscreen fragment shader. |
| [Transparency](#draw-a-transparent-surface) | Draw a second mesh before the scene pass ends. |
| [Shadows](#depth-only-shadows) | Add a depth pass before the scene. |
| [MSAA](#msaa-and-resolve) | Replace the scene target and resolve its colour before displaying it. |

Try these variations **one at a time**. To see shadows and MSAA together,
[run sample 5](../README.md#run-samples). In
[Attachment Playground](../samples/multi_pass_rendering_sample.cpp),
follow `recordFrame` from shadow depth to the final composite.

[Resize and cleanup](#resize-and-cleanup) · [GPU timing](#gpu-timing)

### Record the passes

This is the per-frame code. The [setup below](#create-the-offscreen-target)
runs once. `scene` draws the mesh into `target`. The texture bound to
`display_set` is that target's colour output, not its depth texture.

Use this in a helper returning `bool` with an acquired `frame`:

```cpp
bool scene_drawn = false;
const bool recorded = frame.renderPass(target, [&](auto& pass)
{
    if (!pass.bindPipeline(scene))
    {
        return;
    }
    scene_drawn = pass.draw(kera::IndexedMesh{mesh, triangles});
});
if (!recorded || !scene_drawn)
{
    return false;
}

// The first pass has ended, so its colour texture can now be sampled.
bool displayed = false;
const bool composed = frame.renderPass([&](auto& pass)
{
    if (!pass.bindPipeline(display))
    {
        return;
    }
    if (!pass.bindDescriptorSet(display_set))
    {
        return;
    }
    displayed = pass.draw(kera::IndexedMesh{screen, screen_indices});
});
return composed && displayed;
```

**Expected result:** the same coloured triangle in the same orientation.
In a [frame capture](VALIDATION.md#capture-a-frame), inspect the offscreen
colour first. If it looks right but the window is blank, check `display_set`
and the fullscreen draw.

The caller submits the frame once, after the backbuffer pass succeeds.
If recording fails before the backbuffer is ready, stop the loop and tear
down the renderer. Do not submit an incomplete frame or acquire another
one. See [frame submission](RENDERER_API.md#every-frame).

### Create the offscreen target

Keep the triangle guide's `renderer`, `program`, `mesh` and `triangles`.
Replace its backbuffer pipeline with the following resources. Use the
drawable size in pixels and [clean up](#resize-and-cleanup) partial setup on failure.

| Resource | Format | Written by | Read by |
| --- | --- | --- | --- |
| `color` | RGBA8 | Scene fragment shader | Fullscreen fragment shader |
| `depth` | DEPTH32 | Scene depth test | Later fragments in the same scene pass |

<details>
<summary>Create both textures, the target and the scene pipeline</summary>

```cpp
KeraTextureHandle color{};
KeraTextureHandle depth{};
KeraRenderTargetHandle target{};
KeraGraphicsPipelineHandle scene{};

color = renderer.createTexture({
    .width = width,
    .height = height,
    .format = kera::ETextureFormat::RGBA8,
    .render_target = true,
    .sampled = true,
});

if (!color.isValid())
{
    return false;
}

depth = renderer.createTexture({
    .width = width,
    .height = height,
    .format = kera::ETextureFormat::DEPTH32,
    .render_target = true,
    .sampled = false,
    .depth_stencil = true,
});

if (!depth.isValid())
{
    return false;
}

target = renderer.createRenderTarget({
    .color_texture = color,
    .depth_texture = depth,
});

if (!target.isValid())
{
    return false;
}

scene = renderer.createGraphicsPipeline({
    .shader_program = program,
    .vertex_input = kera::vertexLayout<Vertex>(),
    .render_target = target,
    .cull_mode = kera::ECullModeKind::NONE,
    .depth_test = true,
    .depth_write = true,
});

if (!scene.isValid())
{
    return false;
}
```

</details>

### Prepare the fullscreen pass

Draw one oversized triangle. Clipping leaves a rectangle covering the
viewport. With Kera's positive-height Vulkan viewport, NDC `y = -1` is the
top edge. Map it to `v = 0` to preserve the offscreen image's orientation.

<details>
<summary>Register the screen vertex and upload the fullscreen triangle</summary>

Register the type at global scope next to `Vertex`.

```cpp
struct ScreenVertex
{
    float position[2];
    float uv[2];
};

KERA_STRUCT(ScreenVertex,
    KERA_VECTOR_MEMBER(position),
    KERA_VECTOR_MEMBER(uv)
);
```

Upload once at startup:

```cpp
const ScreenVertex corners[] = {
    {{-1, -1}, {0, 0}},
    {{ 3, -1}, {2, 0}},
    {{-1,  3}, {0, 2}},
};

const uint16_t order[] = {0, 1, 2};

auto screen = renderer.createVertexBuffer(corners);
auto screen_indices = renderer.createIndexBuffer(order);
```

</details>

<details>
<summary>Load the composite shader and create its backbuffer pipeline</summary>

Run from the repository root. Omit `render_target` for the backbuffer.

```cpp
if (!screen.isValid() || !screen_indices.isValid())
{
    return false;
}

const auto composite = renderer.loadShader("samples/shaders/multi_pass.slang",
                                           "compositeVertexMain", "compositeFragmentMain");
if (!composite)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(composite.error().message()));
    return false;
}
const auto display_program = *composite;
auto display = renderer.createGraphicsPipeline({
    .shader_program = display_program,
    .vertex_input = kera::vertexLayout<ScreenVertex>(),
    .cull_mode = kera::ECullModeKind::NONE,
});
if (!display.isValid())
{
    return false;
}
```

</details>

Bind `color` to the name the shader actually reads. Both writes happen at
setup, not once per draw. Keep the sampler and set alive across frames.

```cpp
auto sampler = renderer.createSampler();
if (!sampler.isValid())
{
    return false;
}

auto display_set = renderer.createDescriptorSet(display);
if (!display_set.isValid())
{
    return false;
}

auto writer = renderer.updateDescriptors(display_set);
writer.sampledImage("sceneTexture", color);
writer.sampler("sceneSampler", sampler);
if (!writer)
{
    keraLog(KERA_LOG_LEVEL_ERROR, writer.validationReport().issues[0].message);
    return false;
}
```

## Post-processing

A fullscreen effect changes the final image without touching the scene geometry.
For a greyscale preview, replace `compositeFragmentMain` in a copy of
[multi_pass.slang](../samples/shaders/multi_pass.slang) with this function:

```slang
[shader("fragment")]
float4 compositeFragmentMain(CompositeVertexOutput input) : SV_Target
{
    float4 color = sceneTexture.Sample(sceneSampler, input.uv);
    float luminance = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
    return float4(luminance, luminance, luminance, color.a);
}
```

Change the path passed to `loadShader` to the copy. In a capture the scene
texture should still be in colour. Only the backbuffer should be grey.
The luminance weights assume linear RGB.

## Pipeline state

Choose the depth, culling and blending settings when creating the pipeline.

| Draw | Depth test / write | Culling | Blending |
| --- | --- | --- | --- |
| Opaque geometry | On / on | Back faces for closed meshes | Opaque |
| Transparent surfaces | Usually on / off | Depends on the material | Alpha, usually drawn back to front |
| Fullscreen composite | Off / off | None | Opaque |

### Draw a transparent surface

In a copy of [triangle.slang](../samples/shaders/triangle.slang), replace
the fragment function with the following. Save the copy as
`samples/shaders/transparent.slang` for this example.

```slang
[shader("fragment")]
float4 fragmentMain(float3 fragColor : COLOR) : SV_Target
{
    return float4(fragColor, 0.5);
}
```

Draw the opaque mesh first. Then keep the depth test on but turn depth
writes off for the transparent mesh. Its shader returns straight RGB;
the blend stage applies the 0.5 alpha.

<details>
<summary>Create the alpha-blended pipeline and a larger triangle at depth 0.2</summary>

```cpp
auto glass_program = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/transparent.slang"),
    .vertex_entry_point = kera::stringView("vertexMain"),
    .fragment_entry_point = kera::stringView("fragmentMain"),
});

if (!glass_program.isValid())
{
    return false;
}

auto glass = renderer.createGraphicsPipeline({
    .shader_program = glass_program,
    .vertex_input = kera::vertexLayout<Vertex>(),
    .render_target = target,
    .cull_mode = kera::ECullModeKind::NONE,
    .blend_mode = kera::EBlendModeKind::ALPHA,
    .depth_test = true,
    .depth_write = false,
});

if (!glass.isValid())
{
    return false;
}
```

```cpp
const Vertex overlay[] = {
    {{-0.9f, -0.8f, 0.2f}, {0, 1, 1}},
    {{ 0.9f, -0.8f, 0.2f}, {0, 1, 1}},
    {{ 0.0f,  0.9f, 0.2f}, {0, 1, 1}},
};

auto glass_mesh = renderer.createVertexBuffer(overlay);

if (!glass_mesh.isValid())
{
    return false;
}
```

</details>

Insert this after the opaque draw, **inside the same scene callback**.
The opaque triangle at depth 0 hides the centre of the larger triangle.
Its exposed edges blend with the background.

```cpp
if (!scene_drawn)
{
    return;
}
scene_drawn = false;
if (!pass.bindPipeline(glass))
{
    return;
}
scene_drawn = pass.draw(kera::IndexedMesh{glass_mesh, triangles});
```

For several transparent surfaces, draw back to front. Rebuild `glass` when
the target changes. Release `glass`, `glass_mesh` and `glass_program` after
the last submission and before destroying the target.

## Explicit attachments

Use this alternative to a fixed render target when you need depth-only
rendering, control over retained contents or multisampling. The pipeline
declares **formats and sample count**; each pass supplies the actual textures.
Do not nest attachment rendering inside a render pass.

```cpp
if (!renderer.supportsAttachmentRendering())
{
    return false;
}

const auto caps = renderer.getAttachmentCapabilities();
KeraAttachmentError error{};
```

Check each returned handle or boolean result. If an operation fails, copy or
log `error.message` before the next attachment call can invalidate it. The
`validateAttachmentTextureDesc`, `validateAttachmentGraphicsPipelineDesc` and
`validateAttachmentRenderingDesc` methods let you check descriptors separately.

| Operation | Use it when |
| --- | --- |
| Load: `CLEAR` | Starting with a known colour or depth |
| Load: `LOAD` | Continuing from previously stored contents |
| Load: `DONT_CARE` | The result is temporary and will not be reused |
| Store: `STORE` | Another pass will sample, load or resolve this output |
| Store: `DONT_CARE` | The contents can be discarded after the pass |

Kera treats contents as undefined after a `DONT_CARE` load, even with
`STORE`. Use `CLEAR` on first use; `LOAD` requires previously stored data.

## Depth-only shadows

**Try it in the sample:** enable **Shadows**, then **Preview Shadow Map**.
The inset shows depth from the light, not the colour seen by the camera.

**Extend the two-pass frame.** A single triangle cannot cast a visible
shadow on itself in this example. Replace the original triangle with two:
a small caster at depth 0.20 and a larger receiver at 0.85. Draw both
from the light and again from the camera.

```text
Light view → shadow depth → scene shader → scene colour → fullscreen pass
```

The [scene shader](../samples/shaders/multi_pass.slang) shifts the two
triangles by different amounts in the light view. A fragment is in shadow
when its projected depth exceeds the stored depth plus the shader's bias
of 0.015. Look for a dark patch beside the smaller triangle.

<details>
<summary>Replace the original vertex and index arrays before uploading the mesh</summary>

```cpp
const Vertex vertices[] = {
    {{-0.95f, -0.82f, 0.85f}, {0.22f, 0.34f, 0.88f}},
    {{ 0.95f, -0.82f, 0.85f}, {0.24f, 0.52f, 0.92f}},
    {{ 0.00f,  0.92f, 0.85f}, {0.44f, 0.30f, 0.76f}},
    {{-0.65f, -0.50f, 0.20f}, {0.98f, 0.18f, 0.12f}},
    {{ 0.05f, -0.42f, 0.20f}, {0.96f, 0.74f, 0.12f}},
    {{-0.28f,  0.28f, 0.20f}, {0.16f, 0.86f, 0.36f}},
};
const uint16_t indices[] = {0, 1, 2, 3, 4, 5};
```

</details>

### Set up the two programs

Run the [capability check](#explicit-attachments) first. The depth pass
needs only `position` and a single-sample DEPTH32 texture with both
depth-attachment and sampled usage. The scene pass needs the full vertex
layout. For cutout materials, the shadow shader also needs UVs and an
alpha test or the whole silhouette will cast a shadow.

<details>
<summary>Load the light and camera programs and create the shadow resources</summary>

```cpp
if (!caps.supports_depth_only_rendering)
{
    return false;
}

auto source = renderer.shaderFile("samples/shaders/multi_pass.slang");
auto shadow_program = source.graphics("shadowVertexMain", "shadowFragmentMain");
if (!shadow_program.isValid())
{
    return false;
}
auto lit_program = source.graphics("sceneVertexMain", "sceneFragmentMain");
if (!lit_program.isValid())
{
    return false;
}
```

```cpp
auto shadow = renderer.createAttachmentTexture({
    .struct_size = sizeof(KeraAttachmentTextureDesc),
    .width = 1024,
    .height = 1024,
    .format = KERA_TEXTURE_FORMAT_DEPTH32,
    .usage_flags = KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT |
                   KERA_ATTACHMENT_TEXTURE_USAGE_SAMPLED,
    .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1,
}, &error);

if (!shadow.isValid())
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}
```

```cpp
constexpr auto positions = kera::vertexLayout<Vertex>().only("position");
static_assert(positions);

const auto depth_pipeline = renderer.createAttachmentPipeline({
    .shader_program = shadow_program,
    .vertex_input = positions,
    .depth_format = kera::ETextureFormat::DEPTH32,
    .cull_mode = kera::ECullModeKind::NONE,
    .depth_test = true,
    .depth_write = true,
});
if (!depth_pipeline)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(depth_pipeline.error().message()));
    return false;
}
const auto shadow_pipeline = *depth_pipeline;
```

</details>

### Bind the shadow map at setup

Keep `target` and the fullscreen resources. Use `lit` instead of `scene`.
Allocate `scene_set` from the pipeline that **reads** the shadow map, not
the one that writes it. Reuse the sampler from the fullscreen setup.

<details>
<summary>Create the lit pipeline and bind shadowTexture and shadowSampler</summary>

```cpp
auto lit = renderer.createGraphicsPipeline({
    .shader_program = lit_program,
    .vertex_input = kera::vertexLayout<Vertex>(),
    .render_target = target,
    .cull_mode = kera::ECullModeKind::NONE,
    .depth_test = true,
    .depth_write = true,
});

if (!lit.isValid())
{
    return false;
}

auto scene_set = renderer.createDescriptorSet(lit);

if (!scene_set.isValid())
{
    return false;
}

auto shadow_writer = renderer.updateDescriptors(scene_set);
shadow_writer.sampledImage("shadowTexture", shadow);
shadow_writer.sampler("shadowSampler", sampler);

if (!shadow_writer)
{
    keraLog(KERA_LOG_LEVEL_ERROR, shadow_writer.validationReport().issues[0].message);
    return false;
}
```

</details>

### Record the shadow pass before the scene

Insert this before `frame.renderPass(target, ...)`. Clear depth to 1 and
**store it** because the next pass samples it. End attachment rendering
before binding the shadow map for reading.

```cpp
const KeraDepthAttachmentDesc light_depth{
    .texture = shadow,
    .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
    .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
    .clear_depth = 1.0f,
};

if (!renderer.beginAttachmentRendering(frame, {
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
        .depth_attachment = &light_depth,
    }, &error))
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}

renderer.bindPipeline(frame, shadow_pipeline);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

if (!renderer.endAttachmentRendering(frame, &error))
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}
```

Replace the scene callback body with this draw. Leave the fullscreen pass unchanged.

```cpp
if (!pass.bindPipeline(lit))
{
    return;
}
if (!pass.bindDescriptorSet(scene_set))
{
    return;
}
scene_drawn = pass.draw(kera::IndexedMesh{mesh, triangles});
```

<details>
<summary>Release shadow resources after the final submission, before the shared target and sampler</summary>

```cpp
renderer.destroyDescriptorSet(scene_set);
renderer.destroyGraphicsPipeline(lit);
renderer.destroyGraphicsPipeline(shadow_pipeline);
renderer.destroyTexture(shadow);

renderer.destroyShaderProgram(lit_program);

renderer.destroyShaderProgram(shadow_program);
```

</details>

## MSAA and resolve

**Try it in the sample:** set **Requested MSAA** to **4x** and enable
**Preview MSAA Comparison**. Compare diagonal edges against the 1×
reference. The comparison requires an active sample count above 1×.

**Replace the original scene pass.** This variant uses the basic triangle
without the shadow extension. Keep the fullscreen pipeline, geometry,
sampler and descriptor set. Skip the old descriptor writes to `color`.

```text
1×   scene → resolved ──────────────────────────► fullscreen pass
4×   scene → msaa_color → resolve → resolved ───► fullscreen pass
```

The fullscreen shader always reads one colour per pixel. At 4× the scene
stores four samples per pixel, so resolve them first. Check the device mask
and resolve support after the [capability check](#explicit-attachments).

```cpp
const bool has_4x = (caps.supported_sample_counts & KERA_ATTACHMENT_SAMPLE_COUNT_4) != 0;
const bool can_resolve = renderer.supportsAttachmentResolve();
const bool use_4x = has_4x && can_resolve;
const auto samples = use_4x
    ? KERA_ATTACHMENT_SAMPLE_COUNT_4
    : KERA_ATTACHMENT_SAMPLE_COUNT_1;
```

### Allocate the textures and pipeline

| Texture | Format | Samples | Usage |
| --- | --- | --- | --- |
| `resolved` | RGBA8 | 1 | Colour attachment and sampled |
| `msaa_color` (only at 4x) | RGBA8 | 4 | Colour attachment |
| `scene_depth` | DEPTH32 | `samples` | Depth/stencil attachment |

Give all three textures the same width and height. Do not request `SAMPLED` or
`TRANSFER_SRC` usage on `msaa_color`. Kera enables the transfer operations
needed for the resolve internally.

<details>
<summary>Allocate attachments, match pipeline formats and sample count, then bind resolved</summary>

```cpp
auto makeAttachment = [&](KeraTextureFormat format, uint32_t usage,
                          KeraAttachmentSampleCount count)
{
    return renderer.createAttachmentTexture({
        .struct_size = sizeof(KeraAttachmentTextureDesc),
        .width = width,
        .height = height,
        .format = format,
        .usage_flags = usage,
        .sample_count = count,
    }, &error);
};

constexpr auto kRgba = KERA_TEXTURE_FORMAT_RGBA8;
constexpr auto kColorUsage = KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT;

auto resolved = makeAttachment(kRgba, kColorUsage | KERA_ATTACHMENT_TEXTURE_USAGE_SAMPLED,
                               KERA_ATTACHMENT_SAMPLE_COUNT_1);

if (!resolved.isValid())
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}

KeraTextureHandle msaa_color{};

if (use_4x)
{
    msaa_color = makeAttachment(kRgba, kColorUsage, samples);

    if (!msaa_color.isValid())
    {
        keraLog(KERA_LOG_LEVEL_ERROR, error.message);
        return false;
    }
}

auto scene_depth = makeAttachment(KERA_TEXTURE_FORMAT_DEPTH32,
    KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, samples);

if (!scene_depth.isValid())
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}
```

```cpp
const auto created_msaa = renderer.createAttachmentPipeline({
    .shader_program = program,
    .vertex_input = kera::vertexLayout<Vertex>(),
    .color_formats = {kera::ETextureFormat::RGBA8},
    .depth_format = kera::ETextureFormat::DEPTH32,
    .sample_count = samples,
    .cull_mode = kera::ECullModeKind::NONE,
    .depth_test = true,
    .depth_write = true,
});
if (!created_msaa)
{
    keraLog(KERA_LOG_LEVEL_ERROR, kera::stringView(created_msaa.error().message()));
    return false;
}
const auto msaa_pipeline = *created_msaa;
```

```cpp
auto resolve_writer = renderer.updateDescriptors(display_set);
resolve_writer.sampledImage("sceneTexture", resolved);
resolve_writer.sampler("sceneSampler", sampler);

if (!resolve_writer)
{
    keraLog(KERA_LOG_LEVEL_ERROR, resolve_writer.validationReport().issues[0].message);
    return false;
}
```

</details>

### Draw and resolve

Replace the first `frame.renderPass` call and its success check with this
block. Store colour for the resolve or fullscreen draw. Discard depth
because no later pass reads it.

```cpp
const KeraColorAttachmentDesc output{
    .texture = use_4x ? msaa_color : resolved,  // At 1x, no resolve is needed.
    .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
    .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
    .clear_color = {0, 0, 0, 1},
};

const KeraDepthAttachmentDesc z{
    .texture = scene_depth,
    .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
    .store_op = KERA_ATTACHMENT_STORE_OP_DONT_CARE,
    .clear_depth = 1.0f,
};

if (!renderer.beginAttachmentRendering(frame, {
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
        .color_attachments = &output,
        .color_attachment_count = 1,
        .depth_attachment = &z,
    }, &error))
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}

renderer.bindPipeline(frame, msaa_pipeline);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

if (!renderer.endAttachmentRendering(frame, &error))
{
    keraLog(KERA_LOG_LEVEL_ERROR, error.message);
    return false;
}

if (use_4x)
{
    if (!renderer.resolveAttachmentTexture(frame, msaa_color, resolved, &error))
    {
        keraLog(KERA_LOG_LEVEL_ERROR, error.message);
        return false;
    }
}
```

Now run the [fullscreen draw](#record-the-passes). At 4×, inspect diagonal
edges in a capture. Check that the resolve runs **after** the scene pass,
with distinct source and destination textures of the same format and size.

### Continue a stored pass

For a second mesh with the same pipeline and depth test, keep the pass
open. Insert this before `endAttachmentRendering`. The new mesh sees the
first mesh's depth without a second clear or a second resolve.

```cpp
renderer.bindVertexBuffer(frame, 0, second_mesh);
renderer.bindIndexBuffer(frame, second_indices);
renderer.drawIndexed(frame, second_indices.count);
```

If two passes must be separate, `STORE` followed by `LOAD` describes which
contents to preserve. It does **not** synchronise access. The current
Vulkan backend can skip the barrier when the layout stays the same.
Do not rely on a second pass loading the same multisampled attachment.

<details>
<summary>MSAA cleanup: destroy display_set first, then release the scene resources</summary>

```cpp
renderer.destroyGraphicsPipeline(msaa_pipeline);
renderer.destroyTexture(scene_depth);

if (msaa_color.isValid())
{
    renderer.destroyTexture(msaa_color);
}

renderer.destroyTexture(resolved);
```

</details>

## Resize and cleanup

Resize **between frames**. Keep the fullscreen geometry, display pipeline,
sampler and programs. Replace the scene textures, target, scene pipeline
and display set together.

| Variant | Keep | Rebuild |
| --- | --- | --- |
| Shadows | Fixed-size shadow map, shadow pipeline and sampler | Create `lit` for the new target. Allocate `scene_set` from the new `lit` and bind the retained shadow map and sampler. |
| MSAA | Fullscreen geometry and display pipeline | Recreate the size-dependent attachments and bind the new resolved texture to a new display set. |

For the original two-pass example, group `color`, `depth`, `target`, `scene`
and `display_set` in an application-defined `SceneResources`. Include `<utility>`
for `std::swap`. Have `buildScene` run the [target setup](#create-the-offscreen-target)
and [descriptor writes](#prepare-the-fullscreen-pass) into its output argument.
Have `releaseScene` destroy only valid handles, in the order shown below.

```cpp
if (width == 0 || height == 0)
{
    return true; // Pause drawing until the window has a drawable extent.
}

if (!renderer.resize({width, height}))
{
    return false;
}

SceneResources replacement{};
if (!buildScene(replacement, width, height))
{
    releaseScene(replacement);
    return false;
}

std::swap(current, replacement);
return releaseScene(replacement); // The previous scene.
```

See [Attachment Playground](../samples/multi_pass_rendering_sample.cpp)
for a complete example.

<details>
<summary>Shutdown order for the original two-pass example (all handles valid)</summary>

```cpp
renderer.destroyDescriptorSet(display_set);
renderer.destroyGraphicsPipeline(scene);
renderer.destroyRenderTarget(target);
renderer.destroyTexture(depth);
renderer.destroyTexture(color);

renderer.destroyGraphicsPipeline(display);
renderer.destroySampler(sampler);
renderer.destroyBuffer(screen);
renderer.destroyBuffer(screen_indices);
renderer.destroyShaderProgram(display_program);
```

</details>

Release `scene_set` before `lit` and all target-specific pipelines before their target. Finish with the
[triangle cleanup](RENDERER_API.md#at-shutdown), omitting the original pipeline.

## GPU timing

To measure the scene without the fullscreen draw, put just the first
[pass](#record-the-passes) in `recordScene(frame)`. Return `recorded && scene_drawn`.
Use each scope ID once per frame (0–63 on this Vulkan backend). End the
scope even if recording fails.

```cpp
constexpr uint32_t kSceneScope = 1;
bool timing = false;
if (renderer.supportsGpuTiming())
{
    timing = renderer.beginGpuTimingScope(frame, kSceneScope);
}

const bool scene_ok = recordScene(frame);
if (timing)
{
    if (!renderer.endGpuTimingScope(frame, kSceneScope))
    {
        return false;
    }
}
if (!scene_ok)
{
    return false;
}
// Record the fullscreen pass next, even when timing was unavailable.
```

Poll on later frames. Match `scope_id` and `frame_index` rather than
assuming the result belongs to the current frame. The value is elapsed
GPU time in milliseconds, not CPU recording time. Missing data is not zero.

<details>
<summary>Read completed timings and release the returned list</summary>

```cpp
KeraGpuTimingFrameList completed{};

if (renderer.takeCompletedGpuTimings(completed))
{
    for (size_t i = 0; i < completed.frame_count; ++i)
    {
        const auto& result = completed.frames[i];

        for (size_t j = 0; j < result.sample_count; ++j)
        {
            const auto& sample = result.samples[j];

            if (sample.scope_id == kSceneScope)
            {
                const double scene_ms = sample.milliseconds;
                // Display scene_ms alongside result.frame_index.
            }
        }
    }

    renderer.destroyGpuTimings(completed);
}
```

</details>

For an end-to-end check, run the [timing smoke test](../README.md#other-build-options).
It checks timestamp collection, not a performance target.
