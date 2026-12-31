<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Rendering features](RENDERING_FEATURES.md) · [Renderer ABI](RENDERER_ABI.md) · Struct registration · [Testing and validation](VALIDATION.md)

# Register C++ structs

`KERA_STRUCT` records C++ field names, types, sizes and offsets at compile time.
Kera compares that layout with Slang reflection. Registration does not upload,
reorder or pad your data.

- **Vertices:** register the fields, then [generate a layout](RENDERER_API.md#automatic-vertex-layouts).
- **Uniforms:** register the struct for [field-by-field checks](RENDERER_API.md#uniform-layout-validation).
  Without registration, uniform validation checks only the total byte size.
- **Uploads only:** no registration is required.

[Member macros](#choose-a-member-macro) · [Custom types](#shader-type-deduction) ·
[Arrays and nested structs](#uniform-storage) · [Inspect a registration](#inspect-a-registration)

## Register a struct

Define a standard-layout, trivially copyable struct in a shared C++20 header.
Register it once at global scope, before using it with Kera.

```cpp
#include <kera/struct_layout.h>

namespace game
{
    struct Camera
    {
        float position[3];
        float exposure;
    };
}

KERA_STRUCT(game::Camera,
    KERA_VECTOR_MEMBER(position),
    KERA_MEMBER(exposure)
);
```

The matching Slang uniform block is:

```slang
struct Camera
{
    float3 position;
    float exposure;
};
ParameterBlock<Camera> camera;
```

For [vertex layouts](RENDERER_API.md#automatic-vertex-layouts), use `float2`,
`float3`, `float4` or a packed `float4x4`. A scalar such as `exposure` is not
a supported vertex attribute.

## Choose a member macro

| C++ field | Shader field | Registration |
| --- | --- | --- |
| `float exposure` | `float exposure` | `KERA_MEMBER(exposure)` |
| `uint32_t light_count` | `uint lightCount` | `KERA_MEMBER_AS(light_count, "lightCount")` |
| `float color[4]` | `float4 color` | `KERA_VECTOR_MEMBER(color)` |
| `float weights[4]` | `float weights[4]` | `KERA_MEMBER(weights)` |

**For uniforms, a vector is not an array.** Use `KERA_VECTOR_MEMBER` for
a raw C array of two to four scalars that represents one vector. Use
`KERA_MEMBER` for a mapped vector type such as `glm::vec4`.

Register each shader field once, by name. You can omit padding fields from
the registration, but their bytes still count towards `sizeof`. Do not register bit-fields.

## Shader type deduction

Kera recognises `float`, `double`, `int32_t` and `uint32_t`. Map custom types
once at global scope, before registering any struct that uses them:

```cpp
#include <glm/glm.hpp>
#include <kera/struct_layout.h>

KERA_SHADER_TYPE(glm::vec4, FLOAT32, 1, 4);
KERA_SHADER_TYPE(glm::mat4, FLOAT32, 4, 4);
KERA_MATRIX_STORAGE(glm::mat4, COLUMN_MAJOR, sizeof(glm::vec4));
```

`KERA_SHADER_TYPE` takes the C++ type, scalar kind (`FLOAT32`, `FLOAT64`,
`INT32` or `UINT32`), rows and columns. `KERA_MATRIX_STORAGE` describes the
byte stride between columns (`COLUMN_MAJOR`) or rows (`ROW_MAJOR`). It does not
transpose or repack the matrix.

A raw `float[4][4]` works as a vertex matrix. For a uniform matrix, use a
mapped type such as `glm::mat4`; a raw two-dimensional array describes an
array of arrays to the uniform validator.

## Uniform storage

Register nested structs first. With the GLM mappings above, register `Light`
once, then use it as the element type of the array:

```cpp
#include <array>

struct Light
{
    glm::vec4 position;
    glm::vec4 color;
};

KERA_STRUCT(Light,
    KERA_MEMBER(position),
    KERA_MEMBER(color)
);

struct LightingUniforms
{
    glm::vec4 ambient;
    std::array<Light, 64> lights;
};

KERA_STRUCT(LightingUniforms,
    KERA_MEMBER(ambient),
    KERA_MEMBER(lights)
);
```

`Light lights[64]` works the same way. Validation checks the element layout,
not the values of 64 lights. Each array dimension must match the shader's
length and byte stride. For example, `float weights[4]` has a 4-byte stride
in C++, so it fails validation if the shader expects 16 bytes.

[Validate the block](RENDERER_API.md#uniform-layout-validation) by its shader
binding name. This example assumes the shader declares `ParameterBlock<LightingUniforms> scene;`.

```cpp
#include <kera/renderer/api.h>

bool validateLighting(kera::Renderer& renderer, KeraShaderProgramHandle program)
{
    const auto report = renderer.validateUniformLayout<LightingUniforms>(program, "scene");
    for (size_t i = 0; i < report.issue_count; ++i)
    {
        keraLog(KERA_LOG_LEVEL_ERROR, report.issues[i].message);
    }
    return report.issue_count == 0;
}
```

For a `scene.lights[].color` offset mismatch, compare `offsetof(Light, color)`
with the shader's offset within one light, not within the whole buffer.

## Inspect a registration

```cpp
static_assert(kera::RegisteredStruct<game::Camera>);
using CameraLayout = kera::StructTraits<game::Camera>;
static_assert(CameraLayout::member_count == 2);
static_assert(CameraLayout::members[1].offset == offsetof(game::Camera, exposure));
```

The `members` array lists fields in registration order. Each array or nested
struct occupies one entry.
