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

Use standard-layout, trivially copyable types. List each selected non-static data
member once. Bit-fields are unsupported. For template types whose names contain
commas, introduce a type alias before registration.

Use `if constexpr (kera::RegisteredStruct<T>)` in generic code to access these
traits only for registered types. Registration describes CPU memory only.
It does not check shader compatibility or change renderer behavior.
