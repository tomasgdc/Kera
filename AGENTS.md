<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera coding conventions

Keep changes focused. Leave unrelated code alone.

**Developers should be able to follow the rendering process without knowing
how shaders store data.** Write samples that teach by example.

## Structure and readability

- Show the main steps first. Group declarations and definitions by responsibility.
  Keep them in the same order in headers and source files where practical.
- Name functions after their purpose. Prefer `setCameraAndLighting` and
  `setSurfaceMaterial` to a catch-all `makeSceneUniforms`.
- Use named functions for loops, branching and reusable logic. Keep lambdas
  short and local. Delegate complex render callbacks to named draw functions.
- Write one operation per statement. Name complex conditions. Avoid nested
  ternaries, long Boolean chains and nested calls with side effects.
- Explain why a decision matters, not what the next line does.

## C++ style

Use C++20. Follow [.clang-format](.clang-format) and [.clang-tidy](.clang-tidy).
Use four spaces, no tabs, Allman braces and a 120-column limit. Always use
braces for control flow, even for a single statement.

| Construct | Naming convention |
| --- | --- |
| Types and template parameters | `PascalCase` |
| Scoped enums and enumerators | `ECullModeKind::BACK` |
| Functions, methods and namespaces | `lowerCamelCase` |
| Parameters, locals and public fields | `snake_case` |
| Private and protected fields | `m_snake_case` |
| Global constants and local `constexpr` variables | `kPascalCase` |
| Mutable globals | `g_lowerCamelCase` |
| Macros | `UPPER_CASE` |

Prefer `enum class`. Handle unexpected values explicitly in the `default` case
of a `switch`. Use brace initialisation and designated initialisers for descriptors.
Use `const` for values that do not change and `auto` when the type is clear.

## Ownership and errors

- Use RAII when an owning type exists. Copying a handle neither duplicates the
  resource nor transfers ownership. Destroy resources through the renderer
  that created them.
- Check `Result<T>` before accessing its value. Preserve diagnostic messages.
- If a step fails, close open scopes, release resources acquired by the failed
  operation and return before running dependent steps.

```cpp
if (!renderShadowMaps(frame))
{
    return false;
}

return renderMainScene(frame);
```

Use `&=` only for independent calls that should all run. Unlike `&&`, it does
not short-circuit, so both shader loads can report errors in the same run.

```cpp
bool ok = true;
ok &= loadSceneShader();
ok &= loadShadowShader();
return ok;
```

## Rendering samples

- Use only public Kera APIs. Do not include private headers or bypass the renderer.
- Keep pass order, attachments, sample counts and resource choices visible.
  Explain dependencies such as why a later pass needs stored depth.
- Compute shared camera and lighting data once per frame. Set transforms and
  materials per draw. Read material properties from the source material.
- Separate animation from GPU data packing. Keep channel assignments, padding
  and conversions near the shader contract. Share helpers only when the
  contracts match.
- Check the descriptor set handle before writing. Bind one resource per line,
  then validate the writer once. Do not nest bindings inside the check.

```cpp
auto writer = m_renderer.updateDescriptors(descriptor_set);
writer.uniformSlot(shader::kHelmetParams, m_uniform_buffer, slot);
writer.sampledImage(shader::kSkyboxTexture, m_ibl_environment.skybox_texture);
writer.sampler(shader::kSkyboxSampler, m_ibl_environment.sampler);

if (!checkDescriptorUpdate(writer))
{
    return false;
}
```

## Public APIs and the C ABI

Follow the [renderer ABI policy](docs/RENDERER_ABI.md). Keep the C contract in
[abi.h](include/kera/renderer/abi.h). Prefer a C++ wrapper in
[api.h](include/kera/renderer/api.h) when the existing ABI supports the operation.

- Keep installed headers, including C++ wrappers, free of STL types, smart
  pointers and virtual renderer interfaces. [Policy tests](tests/repo_policy_tests.cpp)
  scan comments too. Internal C++ code may use the STL.
- Keep C headers valid in both C and C++. Guard C++ helpers and `extern "C"`
  blocks with `#ifdef __cplusplus`. Use `KERA_API` for exports and `(void)` for
  C functions without parameters. Never let exceptions cross the C boundary.
- Use `Kera` types, `kera` exports, `KERA_` constants and `snake_case` fields and
  callbacks. Use plain C structs and enums, fixed-width integers, opaque
  handles, Kera views or pointer/count pairs.
- Preserve field order, widths, alignment, enum values and callback signatures.
  Only append members to `KeraRendererApiV1`. Incompatible changes require a new
  ABI version.
- Check the table pointer and `abi_version`. Use
  `KERA_RENDERER_API_HAS_MEMBER(api, member)` before calling optional functions.
  Preserve fallbacks for older runtimes.
- Set `struct_size` to the descriptor size in bytes where applicable. Keep
  borrowed inputs alive until the call returns. Copy borrowed diagnostics
  before another call invalidates them. Map error enums explicitly by meaning,
  not by numeric value.

### Doxygen

Document new or changed public types, functions and non-obvious fields with
`///` on the declaration. Describe the purpose, ownership, lifetimes, defaults
and preconditions as appropriate. Use `@param` for units and constraints,
`@return` for success and failure, and `@note` or `@warning` for limitations.
Use `//` for implementation details. Update the guides when behaviour changes.

## Verification

For C and C++ changes, run these commands from the repository root in PowerShell.
Fix issues introduced by your changes rather than disabling checks.

```powershell
.\run-clang-format.ps1
.\run-clang-tidy.ps1 --local
.\build-windows.ps1 -Preset windows-debug
ctest --test-dir build/windows-debug -C Debug --output-on-failure
```

- **Formatting:** The script formats tracked files in place, normalises
  `KERA_STRUCT` registrations and exits with code 1 if it changes files.
  Review the diff and rerun it. Use `clang-format -i <file>` for focused edits.
  Both scripts skip untracked files, so check new files separately.
- **Static analysis:** `--local` configures Ninja. To reuse a compilation database,
  run `.\run-clang-tidy.ps1 --build-dir=build/clang-tidy` or
  `clang-tidy <file.cpp> -p build/clang-tidy` for one translation unit.
- **Public API or ABI:** Test success and failure, including missing callbacks.
  Add `-R "repo_policy_abi|renderer_public_api|repo_policy_sample_api"` to the
  CTest command for focused checks.
- **Rendering:** Set `$env:KERA_RUN_GPU_SMOKE = "1"` before running CTest on a
  Vulkan-capable machine. Filter by the affected sample when iterating, for
  example with `-R "multi_pass|attachment"`.

Before finishing, review the diff and run `git diff --check`. Can a new developer
follow the draw order and error handling? Are ownership and compatibility clear?
Report passed, failed and skipped checks. Explain any verification gaps.
