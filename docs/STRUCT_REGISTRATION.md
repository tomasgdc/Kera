<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Registering C++ structures

Registration tells Kera which C++ fields correspond to shader fields.
It does not upload data or change how your struct is stored.

- **Vertices:** register the fields, then [generate a layout](RENDERER_API.md#automatic-vertex-layouts).
- **Uniforms:** register for [field-by-field checks](RENDERER_API.md#uniform-layout-validation).
  Without registration, Kera checks only the total byte size.
- **Buffer uploads only:** registration is not required. Use standard-layout,
  trivially copyable values.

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

Here the shader expects `float3 position` and `float exposure`. Kera gets
each field's offset and size from C++. Registration does not rearrange data
or add padding.

## Choose a member macro

| C++ field | Shader field | Registration |
| --- | --- | --- |
| `float exposure` | `float exposure` | `KERA_MEMBER(exposure)` |
| `float light_count` | `float lightCount` | `KERA_MEMBER_AS(light_count, "lightCount")` |
| `float color[4]` | `float4 color` | `KERA_VECTOR_MEMBER(color)` |
| `float weights[4]` | `float weights[4]` | `KERA_MEMBER(weights)` |

For uniforms, **a vector is not an array**. Use `KERA_VECTOR_MEMBER` for
a raw C array of two to four scalars that represents one vector. Use
`KERA_MEMBER` for a mapped vector type such as `glm::vec4`.

List each shader field once. You can omit C++ padding fields, but their
bytes still count toward the total size. Use standard-layout, trivially
copyable structs without bit-fields.

## Shader type deduction

Kera knows `float`, `double`, `int32_t` and `uint32_t`. For other types,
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
Kera checks stride and order when Slang reports them.

Vertex layouts accept short float vectors and packed `float[4][4]` matrices.
For uniforms, wrap raw matrix storage in a named type and map it as above;
otherwise Kera treats it as a two-dimensional array.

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

`members` follows registration order. Each array or nested struct is one
entry.
