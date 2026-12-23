<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Registering C++ structures

Include `<kera/struct_layout.h>` or `<kera/kera.h>` in a C++20 project.
Put the registration at global scope in a shared header, after the type definition
and before the first use of its traits. You can register a type from another library
without editing it.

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
    KERA_MEMBER(position),
    KERA_MEMBER(exposure)
);

static_assert(kera::RegisteredStruct<game::Camera>);
using CameraLayout = kera::StructTraits<game::Camera>;
static_assert(CameraLayout::member_count == 2);
static_assert(CameraLayout::members[1].offset == offsetof(game::Camera, exposure));
```

`StructTraits<T>` exposes the registered `Type`, its spelling as `name`, its full
`size` and `alignment`, and a constexpr `members` array in registration order.
Each entry records the member's name, byte offset and byte size. Arrays and nested
structures occupy one entry each. You can omit fields such as padding.
The full structure size still includes them.

If field names differ, pass the C++ member first and the shader name second.
For example, `KERA_MEMBER_AS(camera_position, "cameraPosition")` uses
`cameraPosition` for vertex layouts and uniform checks. Kera still gets the
offset, size and type from `camera_position`.

Use standard-layout, trivially copyable types. List each selected non-static data
member once. Bit-fields are unsupported. For template types whose names contain
commas, introduce a type alias before registration.

Use `if constexpr (kera::RegisteredStruct<T>)` in generic code to access these
traits only for registered types.

## Shader type deduction

Each member's `shader_type` records a scalar kind, row count and column count.
Kera recognizes `float`, `double`, `int32_t` and `uint32_t`. A scalar has shape
1 × 1. By convention, a C array of two to four scalars represents a vector,
and a two-dimensional scalar array represents a matrix when both dimensions
are between two and four. For example, `float[3][4]` has three rows and four
columns. C++ cannot distinguish a vector from a short scalar array. Use an
unmapped wrapper type when the field represents separate array elements.

Map a math library type once at global scope, before using it in a registration.
Pass the scalar kind, logical rows and logical columns in that order.

```cpp
#include <kera/struct_layout.h>

struct Vec3 { float x, y, z; };
KERA_SHADER_TYPE(Vec3, FLOAT32, 1, 3);

struct Vertex
{
    Vec3 position;
    float uv[2];
};

KERA_STRUCT(Vertex, KERA_MEMBER(position), KERA_MEMBER(uv));

static_assert(kera::ShaderCompatibleType<Vec3>);
static_assert(kera::StructTraits<Vertex>::members[0].shader_type.columns == 3);
static_assert(kera::StructTraits<Vertex>::members[1].shader_type.columns == 2);
```

The available scalar kinds are `FLOAT32`, `FLOAT64`, `INT32` and `UINT32`.
For an unmapped type, `kera::ShaderTypeTraits<T>::kType.scalar` is
`kera::EShaderScalarType::UNKNOWN` and `ShaderCompatibleType<T>` is false.
The member still has its original name, offset and byte size.

These mappings describe logical types. They do not verify packing, matrix
storage order, GPU support or agreement with a compiled shader. Rebuild
consumers that use the extended `StructMember` layout.
