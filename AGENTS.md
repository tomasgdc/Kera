<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera coding conventions

Keep changes focused. Leave unrelated code alone.

## Readability

- Show the main steps first, in execution order. Group declarations and
  definitions by responsibility, in the same order where practical.
- Name functions for what they do. Keep lambdas short and local; give substantial
  logic a named function.
- **Write one operation per statement throughout the codebase.** Do not chain
  calls that perform work with `&&` or `||` in conditions or return expressions.
  Check dependent steps separately and return early on failure. Name complex
  conditions rather than nesting ternaries or Boolean expressions.
- Explain why a decision matters, not what the next line does.

Keep each command on its own line. For example:

```cpp
pass.bindPipeline(pipeline);
pass.bindDescriptorSet(set);
pass.draw(IndexedMesh{vertex_buffer, index_buffer});
```

If a later command depends on an earlier one succeeding, check the earlier
command before continuing. Use `&=` only for independent checks that should
all run, such as loading two shaders to report both errors.

## C++ style

Use C++20. Follow [.clang-format](.clang-format) and [.clang-tidy](.clang-tidy).
Use four spaces, no tabs, Allman braces and a 120-column limit. Always use
braces for control flow.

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

Prefer `enum class` and handle unexpected switch values explicitly in
`default`. Use brace initialisation and designated initialisers for
descriptors. Use `const` for values that do not change and `auto` when the type
is clear.

## Ownership and errors

- Use RAII when an owning type exists. Copying a handle does not duplicate the
  resource or transfer ownership. Destroy resources through the renderer that
  created them.
- Check `Result<T>` before accessing its value. Preserve diagnostic messages.
- On failure, close open scopes and release resources acquired by the failed
  operation. When replacing working resources, build the replacement before
  discarding the old one.

## Rendering samples

A developer should be able to follow a sample without knowing how its shaders
store data.

- Use only public Kera APIs. Do not include private headers or bypass the renderer.
- Make pass order, attachments and sample counts visible. Explain dependencies,
  such as why a later pass needs stored depth.
- Compute shared camera and lighting data once per frame. Set transforms and
  material properties per draw, using the source material.
- Keep animation separate from GPU data packing. Document channel assignments,
  padding and conversions next to the shader contract. Share helpers only when
  the contracts match.
- Check the descriptor set handle before writing. Bind one resource per
  statement, then validate the writer once.

## Public APIs and the C ABI

Follow the [renderer ABI policy](docs/RENDERER_ABI.md). Keep the C contract in
[abi.h](include/kera/renderer/abi.h). Prefer a C++ wrapper in
[api.h](include/kera/renderer/api.h) when the existing ABI supports the operation.

- Keep installed headers, including C++ wrappers, free of STL types, smart
  pointers and virtual renderer interfaces. The [policy tests](tests/repo_policy_tests.cpp)
  also scan comments. Internal C++ code may use the STL.
- Keep C headers valid in C and C++. Guard C++ helpers and `extern "C"` with
  `#ifdef __cplusplus`. Use `KERA_API` for exports and `(void)` for C functions
  without parameters. Do not let exceptions cross the C boundary.
- Use `Kera` types, `kera` exports, `KERA_` constants and `snake_case` fields
  and callbacks. Use plain C structs and enums, fixed-width integers, opaque
  handles, Kera views or pointer/count pairs.
- Preserve field order, widths, alignment, enum values and callback signatures.
  Only append members to `KeraRendererApiV1`. Incompatible changes require a
  new ABI version.
- Check the table pointer and `abi_version`. Use
  `KERA_RENDERER_API_HAS_MEMBER(api, member)` before calling optional functions.
  Preserve fallbacks for older runtimes.
- Set `struct_size` in bytes where applicable. Keep borrowed inputs alive until
  the call returns. Copy borrowed diagnostics before another call invalidates
  them. Map error enums by meaning, not by numeric value.

Document new or changed public types, functions and non-obvious fields with
Doxygen (`///`) on the declaration. Explain ownership, lifetimes, defaults and
preconditions where relevant. Use `@param` for units and constraints,
`@return` for outcomes, and `@note` or `@warning` for limitations. Use `//`
for implementation details. Update the guides when behaviour changes.

Leave one blank line between consecutive function declarations or definitions.
If a function has a Doxygen comment, put the blank line before the comment,
not between the comment and the function.

## Python tools

- Use uv for dependencies and commands. Keep code in `tools/src` and tests in
  `tools/tests`. Commit `tools/uv.lock` when dependencies change.
- Follow Ruff. Separate logical steps with blank lines. Prefer named helpers
  over dense expressions. Use short docstrings for behaviour and `#` comments
  for non-obvious decisions.
- Keep replay code compatible with RenderDoc's embedded Python 3.8.

Run from the repository root. Pre-commit checks the lockfile, lint and
formatting. CI requires at least 80% Python line coverage.

```powershell
uv run --directory tools --locked ruff format src tests
uv run --project tools --locked pre-commit run --all-files
uv run --directory tools --locked pytest tests --cov=src
```

## Verification

For C and C++ changes, run these commands from the repository root in PowerShell:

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
- **Static analysis:** `--local` configures Ninja. Reuse its compilation database
  with `.\run-clang-tidy.ps1 --build-dir=build/clang-tidy` or run
  `clang-tidy <file.cpp> -p build/clang-tidy` for one translation unit.
- **Public API or ABI:** Test success and failure, including missing callbacks.
  For focused checks, add `-R "repo_policy_abi|renderer_public_api|repo_policy_sample_api"` to CTest.
- **Rendering:** On a Vulkan-capable machine, set `$env:KERA_RUN_GPU_SMOKE = "1"`
  before running CTest. To iterate on affected samples, filter with a pattern
  such as `-R "multi_pass|attachment"`.

Review the diff and run `git diff --check`. Fix issues introduced by the change
rather than disabling checks. Report what passed, failed or was skipped.
