<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Kera coding conventions

## All changes

- Keep changes focused. Leave unrelated code alone.
- Show steps in execution order. Group related declarations and definitions in the same order.
- One operation per statement. Never chain work with `&&` or `||`. Check dependent steps separately;
  return early on failure. Use `&=` only for independent checks that must all run.
- Name functions by intent. Give complex conditions descriptive names. Keep lambdas short and local.
- Explain why, not what. Update guides when behaviour changes.
- Review the diff and run `git diff --check`. Fix issues you introduce without disabling checks.
  Report what passed, failed or was skipped.

## C++ style

- Use C++20, [.clang-format](.clang-format) and [.clang-tidy](.clang-tidy).
  Four spaces, no tabs, Allman braces, braces on all control flow, 120 columns maximum.
- Leave one blank line between function declarations or definitions, before any Doxygen comment.
- Prefer `enum class`. Handle unexpected switch values in `default`.
- Use brace initialisation, designated descriptor initialisers and `const` for fixed values.
- Prefer explicit types, even when obvious. Reserve `auto` for long or unwieldy types such as `std::map` iterators.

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

## Ownership and errors

- Use RAII when an owning type exists. Copying a handle neither duplicates the resource nor transfers ownership.
  Destroy resources through their creating renderer.
- Check `Result<T>` before accessing its value. Preserve diagnostics.
- On failure, close scopes and release acquired resources. Build replacements before discarding working resources.

## Vulkan work

- Always consult the [Vulkan specification](https://docs.vulkan.org/spec/latest/chapters/introduction.html)
  and follow the best practices in the [Khronos Vulkan Guide](https://docs.vulkan.org/guide/latest/).
  Use the Vulkan skill and documentation tools when available. The specification takes precedence.
- Check the target Vulkan version, enabled features and extensions. Never assume OpenGL or DirectX
  behaviour for coordinates, depth, resource binding, image layouts or synchronization.
- Make resource lifetimes and dependencies explicit. Derive barriers from actual producer and consumer
  stages and accesses. Verify with Vulkan synchronization validation.
- For rendering changes, use the `renderdoc-mcp` skill to inspect a fresh capture of the affected path.
  Check pass order, draw or dispatch calls, pipeline state, bound resources and resulting output.
  For multi-pass work, trace attachments and resolves between passes.
- Report the key event IDs and findings. If capture or replay is unavailable, state what remains unverified.

## Rendering samples

- Use public Kera APIs only. Never include private headers or bypass the renderer.
- Show pass order, attachments and sample counts. Explain dependencies such as stored depth.
- Compute shared camera and lighting once per frame. Set transforms and source material properties per draw.
- Separate animation from GPU packing. Document channels, padding and conversions beside the shader contract.
  Share helpers only for matching contracts.
- Check the descriptor set handle before writing. Bind one resource per statement, then validate the writer once.

## Public APIs and the C ABI

- Follow the [ABI policy](docs/RENDERER_ABI.md). Keep the C contract in [abi.h](include/kera/renderer/abi.h).
  Prefer a wrapper in [api.h](include/kera/renderer/api.h) when the ABI already supports the operation.
- No STL types, smart pointers or virtual renderer interfaces in installed headers, including wrappers.
  [Policy tests](tests/repo_policy_tests.cpp) scan comments too. Internal C++ may use the STL.
- Keep C headers valid in C and C++. Guard C++ helpers and `extern "C"` with `#ifdef __cplusplus`.
  Use `KERA_API` for exports and `(void)` for parameterless C functions. Never let exceptions cross the ABI.
- Use `Kera` types, `kera` exports, `KERA_` constants and `snake_case` fields and callbacks.
  Use plain C structs and enums, fixed-width integers, opaque handles, Kera views or pointer/count pairs.
- Preserve field order, widths, alignment, enum values and callback signatures.
  Only append to `KeraRendererApiV1`. Incompatible changes require a new ABI version.
- Check the table pointer and `abi_version`. Guard optional calls with `KERA_RENDERER_API_HAS_MEMBER(api, member)`.
  Keep fallbacks for older runtimes.
- Set `struct_size` in bytes where applicable. Keep borrowed inputs alive through the call.
  Copy borrowed diagnostics before another call invalidates them. Map errors by meaning, not number.
- Use `///` on declarations of new or changed public types, functions and non-obvious fields.
  Cover ownership, lifetimes, defaults and preconditions. Use `@param` for units and constraints,
  `@return` for outcomes, and `@note` or `@warning` for limitations. Use `//` for implementation details.

## C and C++ checks

Run from the repository root in PowerShell. For rendering changes on a Vulkan-capable machine,
set `$env:KERA_RUN_GPU_SMOKE = "1"` before CTest.

```powershell
.\run-clang-format.ps1
.\run-clang-tidy.ps1 --local
.\build-windows.ps1 -Preset windows-debug
ctest --test-dir build/windows-debug -C Debug --output-on-failure
```

- Formatting rewrites tracked files and normalises `KERA_STRUCT`. If edits cause exit 1, review and rerun.
  Both scripts skip untracked files. Check new files separately.
- Focused checks: `clang-format -i <file>` and `clang-tidy <file.cpp> -p build/clang-tidy`.
  Reuse the Ninja database from `--local` with `.\run-clang-tidy.ps1 --build-dir=build/clang-tidy`.
- API/ABI: test success, failure and missing callbacks. Filter CTest with
  `-R "repo_policy_abi|renderer_public_api|repo_policy_sample_api"`.
- Rendering: use `-R "multi_pass|attachment"` for focused iteration.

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
