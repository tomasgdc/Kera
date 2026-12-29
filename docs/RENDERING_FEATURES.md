<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Renderer ABI](RENDERER_ABI.md) · [Struct registration](STRUCT_REGISTRATION.md) · [Testing and validation](VALIDATION.md)

# Rendering features

Use multiple passes when one rendering step needs the output of another.
For example, render a scene to a texture, then sample that texture to apply
a fullscreen effect. End the first pass before sampling its output.

**Which API should I use?**

- Use **render targets** for a color texture with optional depth. Start with
  the two-pass example below.
- Use [explicit attachments](#explicit-attachments) for depth-only passes,
  multisampling or control over which contents survive a pass.

| Goal | Start here | Sample |
| --- | --- | --- |
| Render offscreen, then display the result | [Two passes](#two-passes-in-one-frame) | [Many Lights](../samples/instanced_triangle_many_lights_sample.cpp) |
| Apply a grayscale filter | [Post-processing](#post-processing) | [Composite shader](../samples/shaders/multi_pass.slang) |
| Control visibility and transparency | [Pipeline state](#pipeline-state) | [Damaged Helmet](../samples/damaged_helmet_sample.cpp) |
| Render a depth map | [Shadows](#depth-only-shadows) | [Attachment Playground](../samples/multi_pass_rendering_sample.cpp) |
| Smooth edges before post-processing | [MSAA and resolve](#msaa-and-resolve) | [Attachment Playground](../samples/multi_pass_rendering_sample.cpp) |
| Handle a window size change | [Resize and cleanup](#resize-and-cleanup) | [Sample loop](../samples/samples.cpp) |
| Measure a pass on the GPU | [GPU timing](#gpu-timing) | [Attachment Playground](../samples/multi_pass_rendering_sample.cpp) |

## Two passes in one frame

Keep the renderer, shader program, registered `Vertex`, mesh and index buffer
from the [triangle guide](RENDERER_API.md#draw-a-triangle). Replace the original
pipeline and draw commands with two passes:

1. **Scene pass:** draw the mesh into a color texture. Use depth to determine
   which surfaces are visible.
2. **Fullscreen pass:** sample the color texture and display the result in the window.
   Change the fragment shader to apply an effect without redrawing the mesh.

The remaining sections are independent examples. You can follow them in any order.

### Create the offscreen target

At startup, use the drawable width and height in pixels for both textures.
Set `render_target` on both textures because the first pass writes to both.
Only the color texture needs `sampled` because the second pass does not read
the depth texture.

The setup examples assume that your function returns `bool`. Check each handle
with `isValid()` before use and [release partial allocations](#resize-and-cleanup)
if setup fails.

```cpp
KeraTextureHandle color{};
KeraTextureHandle depth{};
KeraRenderTargetHandle target{};
KeraGraphicsPipelineHandle scene{};

// Keep these handles and the helper in scope for resizing.
auto createScene = [&](uint32_t width, uint32_t height)
{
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

    return scene.isValid();
};

if (!createScene(width, height))
{
    return false;
}
```

### Prepare the fullscreen pass

The [composite shader](../samples/shaders/multi_pass.slang) expects a 2D
position and texture coordinates (UVs). Register this type at global scope,
next to `Vertex`:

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

At startup, upload one triangle large enough to cover the viewport. The GPU
clips the excess, so the visible area spans UV coordinates from 0 to 1.
This is the same geometry used by the [sample helpers](../samples/sample_utils.cpp).

```cpp
const ScreenVertex corners[] = {
    {{-1, -1}, {0,  1}},
    {{ 3, -1}, {2,  1}},
    {{-1,  3}, {0, -1}},
};

const uint16_t order[] = {0, 1, 2};

auto screen = renderer.createVertexBuffer(corners);
auto screenIndices = renderer.createIndexBuffer(order);
```

Create the display pipeline using the composite shader entry points.

```cpp
auto displayProgram = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/multi_pass.slang"),
    .vertex_entry_point = kera::stringView("compositeVertexMain"),
    .fragment_entry_point = kera::stringView("compositeFragmentMain"),
});

auto display = renderer.createGraphicsPipeline({
    .shader_program = displayProgram,
    .vertex_input = kera::vertexLayout<ScreenVertex>(),
    .cull_mode = kera::ECullModeKind::NONE,
});
```

Bind the offscreen color texture and its sampler to the display pipeline.

```cpp
auto sampler = renderer.createSampler();
auto displaySet = renderer.createDescriptorSet(display);

auto writer = renderer.updateDescriptors(displaySet);
writer.sampledImage("sceneTexture", color)
    .sampler("sceneSampler", sampler);

if (!writer)
{
    return false;
}
```

Omitting `render_target` selects the backbuffer. Bind the **color texture**,
not the target handle. The names `sceneTexture` and `sceneSampler` come from
the shader. The path assumes the repository root is the working directory.

### Record the passes

Use this in place of the original pass, between a successful `beginFrame()`
and `endFrame(frame)`. Bind the pipeline and buffers again for the second pass.

```cpp
const KeraRenderPassDesc clear{
    .clear_color = {0, 0, 0, 1},
    .clear_depth = 1.0f,
};

// Pass 1: write the scene to the offscreen target.
renderer.beginRenderPass(frame, target, clear);

renderer.bindPipeline(frame, scene);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

renderer.endRenderPass(frame);

// Pass 2: read the color texture and write to the backbuffer.
renderer.beginRenderPass(frame, clear);

renderer.bindPipeline(frame, display);
renderer.bindDescriptorSet(frame, display, displaySet);
renderer.bindVertexBuffer(frame, 0, screen);
renderer.bindIndexBuffer(frame, screenIndices);

renderer.drawIndexed(frame, screenIndices.count);

renderer.endRenderPass(frame);
```

If only the clear color appears, check the first pass in a
[frame capture](VALIDATION.md#capture-a-frame). If its output is correct,
check the texture bound to `sceneTexture` and the fullscreen UVs.

## Post-processing

A fullscreen effect changes the final image without touching the scene geometry.
For a grayscale preview, replace `compositeFragmentMain` in a copy of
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

Point `displayProgram` at the copy before creating the display pipeline.
Keep the same entry points, descriptor names and [second pass](#record-the-passes).
The weights assume linear RGB. The scene texture stays in color; only the
displayed image changes. No extra texture or cleanup is needed.

## Pipeline state

The **depth test** decides whether a fragment passes the depth comparison.
**Depth writes** update the stored depth for later draws. **Culling** skips
triangles based on winding, and **blending** combines a fragment's color with
the color already in the target.

Choose these settings at pipeline creation. The following are starting points,
not requirements:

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

At setup, create a second pipeline for the same offscreen target. The depth
test hides fragments behind opaque objects. Disabling depth writes lets
later transparent objects blend with the existing image.

```cpp
auto glassProgram = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/transparent.slang"),
});

if (!glassProgram.isValid())
{
    return false;
}

auto glass = renderer.createGraphicsPipeline({
    .shader_program = glassProgram,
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

Upload the transparent triangle once, alongside the opaque mesh.

```cpp
const Vertex overlay[] = {
    {{-0.9f, -0.8f, 0.2f}, {0, 1, 1}},
    {{ 0.9f, -0.8f, 0.2f}, {0, 1, 1}},
    {{ 0.0f,  0.9f, 0.2f}, {0, 1, 1}},
};

auto glassMesh = renderer.createVertexBuffer(overlay);

if (!glassMesh.isValid())
{
    return false;
}
```

Insert this draw **before the first** `endRenderPass(frame)`. The larger
triangle sits behind the opaque triangle at depth zero. Its exposed edges
blend with the background. Reuse the original three indices.

```cpp
renderer.bindPipeline(frame, glass);
renderer.bindVertexBuffer(frame, 0, glassMesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);
```

Draw multiple transparent surfaces back to front. Kera uses straight alpha:
the shader outputs unscaled RGB and the blend stage applies alpha. Recreate `glass` if the target changes.
At shutdown, release these resources before destroying the target:

```cpp
renderer.destroyGraphicsPipeline(glass);
renderer.destroyBuffer(glassMesh);

renderer.destroyShaderProgram(glassProgram);
```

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
| Load: `CLEAR` | Starting with a known color or depth |
| Load: `LOAD` | Continuing from previously stored contents |
| Load: `DONT_CARE` | The result is temporary and will not be reused |
| Store: `STORE` | Another pass will sample, load or resolve this output |
| Store: `DONT_CARE` | The contents can be discarded after the pass |

**If a later pass needs the result, use `CLEAR` or `LOAD` with `STORE`.**
Kera treats contents as undefined after a `DONT_CARE` load, even with
`STORE`. Use `CLEAR` on first use; `LOAD` requires previously stored data.

## Depth-only shadows

A shadow map stores the nearest depth seen from the light. Render it first,
then compare each visible surface's depth against the map in the scene pass.

### Set up the two programs

Use the [capability check](#explicit-attachments) and create two programs
from [multi_pass.slang](../samples/shaders/multi_pass.slang). Set the entry
points as shown in the [fullscreen example](#prepare-the-fullscreen-pass).

| Program | Vertex entry point | Fragment entry point | Output |
| --- | --- | --- | --- |
| `shadowProgram` | `shadowVertexMain` | `shadowFragmentMain` | Depth only |
| Scene program | `sceneVertexMain` | `sceneFragmentMain` | Shaded color |

The shadow pipeline has no color attachments. Its vertex shader only needs
position, so reuse the original mesh without changing its stride.

```cpp
if (!caps.supports_depth_only_rendering)
{
    return false;
}

auto shadowProgram = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/multi_pass.slang"),
    .vertex_entry_point = kera::stringView("shadowVertexMain"),
    .fragment_entry_point = kera::stringView("shadowFragmentMain"),
});

auto litProgram = renderer.createGraphicsShaderProgram({
    .path = kera::stringView("samples/shaders/multi_pass.slang"),
    .vertex_entry_point = kera::stringView("sceneVertexMain"),
    .fragment_entry_point = kera::stringView("sceneFragmentMain"),
});

if (!shadowProgram.isValid() || !litProgram.isValid())
{
    return false;
}
```

Create a depth texture that the scene shader can sample.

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
    return false;
}
```

Build the depth-only pipeline using just the position field.

```cpp
constexpr auto positions = kera::vertexLayout<Vertex>().only("position");
static_assert(positions);

auto shadowPipeline = renderer.createAttachmentGraphicsPipeline({
    .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
    .shader_program = shadowProgram,
    .vertex_input = positions.view(),
    .depth_format = KERA_TEXTURE_FORMAT_DEPTH32,
    .has_depth_attachment = 1,
    .sample_count = KERA_ATTACHMENT_SAMPLE_COUNT_1,
    .topology = KERA_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    .cull_mode = KERA_CULL_MODE_NONE,
    .depth_test = 1,
    .depth_write = 1,
}, &error);

if (!shadowPipeline.isValid())
{
    return false;
}
```

### Bind the shadow map at setup

Create the scene pipeline with the scene program and the full vertex layout.
Allocate `sceneSet` from that pipeline, not from `shadowPipeline`. Use a
sampler created with `renderer.createSampler()`.

```cpp
auto lit = renderer.createGraphicsPipeline({
    .shader_program = litProgram,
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

auto sceneSet = renderer.createDescriptorSet(lit);

if (!sceneSet.isValid())
{
    return false;
}

auto shadowWriter = renderer.updateDescriptors(sceneSet);
shadowWriter.sampledImage("shadowTexture", shadow)
    .sampler("shadowSampler", sampler);

if (!shadowWriter)
{
    return false;
}
```

### Record the shadow pass before the scene

If the helper below returns `false`, skip any draws that depend on the shadow
map and handle the failure in the outer frame loop.

```cpp
const KeraDepthAttachmentDesc lightDepth{
    .texture = shadow,
    .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
    .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
    .clear_depth = 1.0f,
};

if (!renderer.beginAttachmentRendering(frame, {
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
        .depth_attachment = &lightDepth,
    }, &error))
{
    return false;
}

renderer.bindPipeline(frame, shadowPipeline);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

if (!renderer.endAttachmentRendering(frame, &error))
{
    return false;
}
```

Replace the original scene pass with this draw, then run the fullscreen
pass unchanged. Reuse the `clear` descriptor from [the two-pass example](#record-the-passes).

```cpp
renderer.beginRenderPass(frame, target, clear);

renderer.bindPipeline(frame, lit);
renderer.bindDescriptorSet(frame, lit, sceneSet);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

renderer.endRenderPass(frame);
```

A single flat triangle has nothing to cast a visible shadow onto. Use geometry
at different depths for both draws to see the effect.

The scene shader compares projected depth with the stored light depth.
Use matching light transforms in both passes. For cutout materials, the
[glTF shadow pass](../samples/multi_pass_rendering_sample.cpp) also needs UVs
and an alpha test; position alone would cast a solid silhouette.

After the last frame, release the shadow resources before the shared target
and sampler. If you used `lit` instead of `scene`, only destroy pipelines you created.

```cpp
renderer.destroyDescriptorSet(sceneSet);
renderer.destroyGraphicsPipeline(lit);
renderer.destroyGraphicsPipeline(shadowPipeline);
renderer.destroyTexture(shadow);

renderer.destroyShaderProgram(litProgram);

renderer.destroyShaderProgram(shadowProgram);
```

## MSAA and resolve

Multisample anti-aliasing (MSAA) stores several samples per pixel. Resolve
the color to a single-sample texture before the fullscreen pass. Check both
the resolve API and the device's sample-count mask using `caps` from the
[attachment capability check](#explicit-attachments):

```cpp
const bool use4x = renderer.supportsAttachmentResolve() &&
                   (caps.supported_sample_counts & KERA_ATTACHMENT_SAMPLE_COUNT_4);
const auto samples = use4x
    ? KERA_ATTACHMENT_SAMPLE_COUNT_4
    : KERA_ATTACHMENT_SAMPLE_COUNT_1;
```

Follow the [Attachment Playground](../samples/multi_pass_rendering_sample.cpp)
resource setup. Use `createAttachmentTexture()` for each texture:

| Texture | Format | Samples | Usage |
| --- | --- | --- | --- |
| `resolved` | RGBA8 | 1 | Color attachment and sampled |
| `msaaColor` (only at 4x) | RGBA8 | 4 | Color attachment |
| `sceneDepth` | DEPTH32 | `samples` | Depth/stencil attachment |

Give all three textures the same width and height. Do not request `SAMPLED` or
`TRANSFER_SRC` usage on `msaaColor`. Kera enables the transfer operations
needed for the resolve internally.

### Allocate the textures and pipeline

This recipe replaces the fixed offscreen target and scene pipeline. Keep the
triangle program and fullscreen resources. In the fullscreen setup, **omit**
the original descriptor writes to `color`; bind `resolved` below instead.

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

constexpr auto rgba = KERA_TEXTURE_FORMAT_RGBA8;
constexpr auto colorUsage = KERA_ATTACHMENT_TEXTURE_USAGE_COLOR_ATTACHMENT;

auto resolved = makeAttachment(rgba, colorUsage | KERA_ATTACHMENT_TEXTURE_USAGE_SAMPLED,
                               KERA_ATTACHMENT_SAMPLE_COUNT_1);

if (!resolved.isValid())
{
    return false;
}

KeraTextureHandle msaaColor{};

if (use4x)
{
    msaaColor = makeAttachment(rgba, colorUsage, samples);

    if (!msaaColor.isValid())
    {
        return false;
    }
}

auto sceneDepth = makeAttachment(KERA_TEXTURE_FORMAT_DEPTH32,
    KERA_ATTACHMENT_TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT, samples);

if (!sceneDepth.isValid())
{
    return false;
}
```

Create the pipeline with the same formats and sample count as the attachments.

```cpp
constexpr auto layout = kera::vertexLayout<Vertex>();

auto msaaPipeline = renderer.createAttachmentGraphicsPipeline({
    .struct_size = sizeof(KeraAttachmentGraphicsPipelineDesc),
    .shader_program = program,
    .vertex_input = layout.view(),
    .color_formats = &rgba,
    .color_format_count = 1,
    .depth_format = KERA_TEXTURE_FORMAT_DEPTH32,
    .has_depth_attachment = 1,
    .sample_count = samples,
    .topology = KERA_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    .cull_mode = KERA_CULL_MODE_NONE,
    .depth_test = 1,
    .depth_write = 1,
}, &error);

if (!msaaPipeline.isValid())
{
    return false;
}
```

Bind the single-sample output to the fullscreen pass in both modes.

```cpp
auto resolveWriter = renderer.updateDescriptors(displaySet);
resolveWriter.sampledImage("sceneTexture", resolved)
    .sampler("sceneSampler", sampler);

if (!resolveWriter)
{
    return false;
}
```

### Draw and resolve

Record this instead of the first pass. Clear both attachments, keep color
for the resolve and discard depth because no later pass reads it.

```cpp
const KeraColorAttachmentDesc output{
    .texture = use4x ? msaaColor : resolved,  // At 1x, no resolve is needed.
    .load_op = KERA_ATTACHMENT_LOAD_OP_CLEAR,
    .store_op = KERA_ATTACHMENT_STORE_OP_STORE,
    .clear_color = {0, 0, 0, 1},
};

const KeraDepthAttachmentDesc z{
    .texture = sceneDepth,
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
    return false;
}

renderer.bindPipeline(frame, msaaPipeline);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

if (!renderer.endAttachmentRendering(frame, &error))
{
    return false;
}

if (use4x && !renderer.resolveAttachmentTexture(frame, msaaColor, resolved, &error))
{
    return false;
}
```

Bind `resolved` to `sceneTexture` in both modes. At 1x, the pass writes directly
to it. At 4x, resolve **after** ending the pass. This operation resolves color,
not depth; the source and destination must be distinct and match in format and size.

### Continue a stored pass

To add another draw without clearing the color, insert this **after**
`endAttachmentRendering` and **before** the resolve. This example clears
depth again, so the new draw ignores the first pass's depth. To preserve
occlusion instead, store depth in the first pass and load it in the second.

```cpp
auto continued = output;
continued.load_op = KERA_ATTACHMENT_LOAD_OP_LOAD;

if (!renderer.beginAttachmentRendering(frame, {
        .struct_size = sizeof(KeraAttachmentRenderingDesc),
        .color_attachments = &continued,
        .color_attachment_count = 1,
        .depth_attachment = &z,
    }, &error))
{
    return false;
}

renderer.bindPipeline(frame, msaaPipeline);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

if (!renderer.endAttachmentRendering(frame, &error))
{
    return false;
}
```

This repeats the triangle to show the call order. Substitute a different
mesh for a visible change. After the resolve, run the fullscreen pass.
At shutdown, destroy `displaySet` first, then release these resources
instead of the fixed target, scene pipeline and their textures:

```cpp
renderer.destroyGraphicsPipeline(msaaPipeline);
renderer.destroyTexture(sceneDepth);

if (msaaColor.isValid())
{
    renderer.destroyTexture(msaaColor);
}

renderer.destroyTexture(resolved);
```

## Resize and cleanup

For the original two-pass example, keep the fullscreen geometry, sampler,
display pipeline and programs. Rebuild only the resources tied to the old
target. Call this helper between frames with the new drawable size in pixels.
Skip drawing while either dimension is zero.

First, release the resources that depend on the old dimensions:

```cpp
auto releaseScene = [&]()
{
    // Release the old set before replacing its texture.
    if (!renderer.destroyDescriptorSet(displaySet))
    {
        return false;
    }
    displaySet = {};

    // Release the pipeline, then the target, then its textures.
    if (!renderer.destroyGraphicsPipeline(scene))
    {
        return false;
    }
    scene = {};

    if (!renderer.destroyRenderTarget(target))
    {
        return false;
    }
    target = {};

    if (!renderer.destroyTexture(depth))
    {
        return false;
    }
    depth = {};

    if (!renderer.destroyTexture(color))
    {
        return false;
    }
    color = {};

    return true;
};
```

Next, resize the backbuffer, rebuild the scene and reconnect its color
texture to the fullscreen pass:

```cpp
auto resizeScene = [&](uint32_t w, uint32_t h)
{
    if (!w || !h)
    {
        return true; // Defer until the window is visible.
    }

    if (!renderer.resize({w, h}))
    {
        return false;
    }

    if (!releaseScene())
    {
        return false;
    }

    // Rebuild the target and bind its new color texture.
    if (!createScene(w, h))
    {
        return false;
    }

    displaySet = renderer.createDescriptorSet(display);

    if (!displaySet.isValid())
    {
        return false;
    }

    auto writer = renderer.updateDescriptors(displaySet);
    writer.sampledImage("sceneTexture", color)
          .sampler("sceneSampler", sampler);

    return static_cast<bool>(writer);
};
```

If you added a transparent or shadowed scene pipeline, release it before
destroying the target and rebuild it for the replacement. For MSAA, repeat
the [attachment setup](#allocate-the-textures-and-pipeline) at the new size
and bind the new resolved texture.

A fixed-size shadow map does not need to follow the window size. See
[Many Lights](../samples/instanced_triangle_many_lights_sample.cpp) for resource
recreation. Do not keep drawing with a partially rebuilt configuration.

Release descriptor sets before the resources they reference. Destroy pipelines
before their render targets, and targets before their textures. For the
two-pass example, add this to the [triangle cleanup](RENDERER_API.md#at-shutdown)
instead of destroying the original pipeline:

```cpp
renderer.destroyDescriptorSet(displaySet);
renderer.destroyGraphicsPipeline(display);
renderer.destroyGraphicsPipeline(scene);

renderer.destroyRenderTarget(target);
renderer.destroyTexture(depth);
renderer.destroyTexture(color);

renderer.destroySampler(sampler);
renderer.destroyBuffer(screen);
renderer.destroyBuffer(screenIndices);

renderer.destroyShaderProgram(displayProgram);
```

On partial failure, release only valid handles. Attachment pipelines and
textures use the same destroy methods. Keep the original mesh, index buffer
and shader program until their last use.

## GPU timing

Give each timed pass a unique numeric ID within the frame. Begin the scope
before the pass and end it after the pass with the same ID. Do not reuse an
ID until the next frame. Always record the pass, even if timing is unavailable.
Replace the first pass in [the two-pass example](#record-the-passes) with
this timed version. Keep the original clear descriptor and fullscreen pass.

```cpp
constexpr uint32_t sceneScope = 1;
const bool timing = renderer.supportsGpuTiming() &&
                    renderer.beginGpuTimingScope(frame, sceneScope);
renderer.beginRenderPass(frame, target, clear);

renderer.bindPipeline(frame, scene);
renderer.bindVertexBuffer(frame, 0, mesh);
renderer.bindIndexBuffer(frame, triangles);

renderer.drawIndexed(frame, triangles.count);

renderer.endRenderPass(frame);

if (timing && !renderer.endGpuTimingScope(frame, sceneScope))
{
    return false;
}
```

Results arrive asynchronously. Poll on later frames, identify samples by
`scope_id`, and release the returned list after copying any data you need.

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

            if (sample.scope_id == sceneScope)
            {
                const double sceneMs = sample.milliseconds;
                // Display sceneMs alongside result.frame_index.
            }
        }
    }

    renderer.destroyGpuTimings(completed);
}
```

If a timing result is missing, do not report the pass as taking zero time. For an end-to-end timing
check, use the [performance smoke option](../README.md#other-build-options).
