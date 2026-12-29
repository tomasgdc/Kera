<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Rendering features](RENDERING_FEATURES.md) · [Renderer ABI](RENDERER_ABI.md) · Struct registration · [Testing and validation](VALIDATION.md)

# Register C++ structs

Slang reflection describes the shader. Registration describes your C++ type.
`KERA_STRUCT` records member names, types, sizes and offsets at compile time.
It does not upload data, reorder members or add padding.

- **Vertices:** register the fields, then [generate a layout](RENDERER_API.md#automatic-vertex-layouts).
- **Uniforms:** register the struct to enable [field-by-field checks](RENDERER_API.md#uniform-layout-validation).
  Without registration, Kera checks only the total byte size.
- **Buffer uploads only:** you do not need to register the struct. Use standard-layout,
  trivially copyable values.

[Member macros](#choose-a-member-macro) · [Custom types](#shader-type-deduction) ·
[Arrays and nested structs](#uniform-storage) · [Inspect a registration](#inspect-a-registration)

## Register a struct

In a shared C++20 header, define the struct first. Put `KERA_STRUCT` outside
any namespace, before the first use of the registered type.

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

In this **uniform** example, the shader expects `float3 position` and
`float exposure`. For a [vertex layout](RENDERER_API.md#automatic-vertex-layouts),
use only supported vertex formats: `float2`, `float3`, `float4` or packed `float4x4`.

## Choose a member macro

| C++ field | Shader field | Registration |
| --- | --- | --- |
| `float exposure` | `float exposure` | `KERA_MEMBER(exposure)` |
| `float light_count` | `float lightCount` | `KERA_MEMBER_AS(light_count, "lightCount")` |
| `float color[4]` | `float4 color` | `KERA_VECTOR_MEMBER(color)` |
| `float weights[4]` | `float weights[4]` | `KERA_MEMBER(weights)` |

**For uniforms, a vector is not an array.** Use `KERA_VECTOR_MEMBER` for
a raw C array of two to four scalars that represents one vector. Use
`KERA_MEMBER` for a mapped vector type such as `glm::vec4`.

List each shader field once. You can omit C++ padding fields, but their
bytes still count toward the total size. Use standard-layout, trivially
copyable structs without bit-fields.

## Shader type deduction

Kera recognizes `float`, `double`, `int32_t` and `uint32_t`. For custom math types,
declare the scalar kind, row count and column count once, before registering
any struct that uses them. You do not need to edit the math library.

```cpp
#include <glm/glm.hpp>
#include <kera/struct_layout.h>

KERA_SHADER_TYPE(glm::vec4, FLOAT32, 1, 4);
KERA_SHADER_TYPE(glm::mat4, FLOAT32, 4, 4);
KERA_MATRIX_STORAGE(glm::mat4, COLUMN_MAJOR, sizeof(glm::vec4));
```

The scalar kinds are `FLOAT32`, `FLOAT64`, `INT32` and `UINT32`.
For a column-major matrix, the stride is the number of bytes from one
column to the next. For `ROW_MAJOR`, use the distance between rows.
Uniform validation checks matrix stride and storage order when Slang reports
them. These declarations describe the existing storage; they do not transpose
or repack the matrix.

A raw `float[4][4]` works as a vertex matrix. For a uniform matrix, use a
mapped type such as `glm::mat4`; a raw two-dimensional array describes an
array of arrays to the uniform validator.

## Uniform storage

Register nested structs **before** the structs that contain them. With the
GLM mappings above, this example checks all 64 lights using one shared layout:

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

`Light lights[64]` works the same way. For multidimensional arrays, Kera
checks the length and byte stride of each dimension. For example, consecutive
elements of `float weights[4]` are 4 bytes apart. If the shader expects a
16-byte stride, matching the element count alone is not enough.

[Validate the block](RENDERER_API.md#uniform-layout-validation) using its
shader binding name. If the report says `scene.lights[].color`, check
`Light::color` against the shader's `Light` definition. The offset is
relative to one light, not the start of the buffer.

## Inspect a registration

```cpp
static_assert(kera::RegisteredStruct<game::Camera>);
using CameraLayout = kera::StructTraits<game::Camera>;
static_assert(CameraLayout::member_count == 2);
static_assert(CameraLayout::members[1].offset == offsetof(game::Camera, exposure));
```

The `members` array lists fields in registration order. Each array or nested
struct occupies one entry.
