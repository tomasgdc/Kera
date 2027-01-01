<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

[Kera](../README.md) / [Renderer API](RENDERER_API.md) · [Rendering features](RENDERING_FEATURES.md) · [Renderer ABI](RENDERER_ABI.md) · [Struct registration](STRUCT_REGISTRATION.md) · Testing and validation

# Testing and validation

[Quick tests](#default-validation) · [Filter tests](#ctest-labels) ·
[GPU tests](#run-vulkan-smoke-tests) · [Frame capture](#capture-a-frame) ·
[Shader checks](#shader-contracts) · [CI](#github-actions)

## Default validation

[Build Kera](../README.md#build-kera), then run these commands from the repository
root. The quick tests need no GPU when `KERA_RUN_GPU_SMOKE` is unset.

**Windows (PowerShell)**

```powershell
$env:KERA_RUN_GPU_SMOKE = '0'
ctest --test-dir build/windows-debug -C Debug -L quick --output-on-failure
```

**Linux or WSL**

```bash
KERA_RUN_GPU_SMOKE=0 ctest --test-dir build/linux-debug -L quick --output-on-failure
```

## CTest labels

Use `-L` for labels, `-R` for test names and `-N` to preview a selection.
Omit the filters to run the full suite.

```powershell
# List the shader tests without running them.
ctest --test-dir build/windows-debug -C Debug -L shader -N

# Check the public API, ABI policy and sample API usage.
ctest --test-dir build/windows-debug -C Debug -R 'renderer_public_api|repo_policy_abi|repo_policy_sample_api' --output-on-failure

# Rerun failures from the last test run.
ctest --test-dir build/windows-debug -C Debug --rerun-failed --output-on-failure
```

On Linux, replace `--test-dir build/windows-debug -C Debug` with
`--test-dir build/linux-debug`.

## Check Python tools

From the repository root, install the Git hook once and run the same checks
as the Windows style job. uv manages pre-commit and Ruff in one environment.

```powershell
uv run --project tools --locked pre-commit install
uv run --project tools --locked pre-commit run --all-files
```

The hooks check the lockfile and lint and format-check staged Python tools
without rewriting them. Run `uv run --project tools --locked ruff format tools`
to apply formatting. If Git uses a shared `core.hooksPath`, use its hook
manager to chain `uv run --project tools --locked pre-commit run` instead of
replacing the shared hooks. The development environment uses Python
3.11 or newer. RenderDoc still runs its replay script with its own Python
interpreter and bindings, so Ruff targets Python 3.8 syntax.

Run the Python unit tests from the tools directory. They do not require
RenderDoc or a GPU. CI runs these separately from the pre-commit checks
and fails if total Python line coverage under `tools/src` is below 80%.

```powershell
Set-Location tools
uv run pytest tests --cov=src
```

## Run Vulkan smoke tests

Use a Vulkan device, a display and the Khronos validation layer. Each GPU
sample test enables synchronization validation and checks the layer's startup
message. A missing confirmation, a synchronization hazard or a validation
error fails the test. Without
`KERA_RUN_GPU_SMOKE=1`, CTest skips the GPU samples.

```powershell
$env:KERA_RUN_GPU_SMOKE = '1'
ctest --test-dir build/windows-debug -C Debug --output-on-failure
```

For a focused run, choose one command below. The recording lifetime regression
belongs to `quick`, not `vulkan`. It runs only when the GPU flag is set.

```powershell
# GPU samples only
ctest --test-dir build/windows-debug -C Debug -L vulkan --output-on-failure

# Multi-pass rendering and attachment changes
ctest --test-dir build/windows-debug -C Debug -R 'multi_pass|attachment' --output-on-failure

# Resource destruction during recording and failed submission
ctest --test-dir build/windows-debug -C Debug -R renderer_lifecycle -V
```

To return to host-only tests, run `$env:KERA_RUN_GPU_SMOKE = '0'`.

## GPU smoke logs

The [smoke runner](../cmake/RunKeraSampleSmoke.cmake) saves sample output
beside the executable. Check the exit code, required output, validation
messages and any screenshot checks.

```powershell
$logs = 'build/windows-debug/samples/Debug'
Get-Content "$logs/kera_resize_smoke.log" -Tail 30
Select-String -Path "$logs/*_smoke.log" -SimpleMatch '[ERROR] Vulkan validation:'
```

## Validate the Windows build

The Windows GPU job uses the same commands as a local Release build. The
runner needs an interactive desktop, Git LFS assets, the Vulkan SDK (including
the screenshot layer) and RenderDoc installed in its default location before
CMake configuration. Install the Vulkan capture layer, application header and
GUI together. Replay uses the Python runtime bundled with qrenderdoc, not a
separately installed Python module or an MCP server.

```powershell
cmake --preset windows-release-shared
cmake --build --preset windows-release-shared --target kera_samples kera_ppm_metrics --config Release
./tools/ValidateKeraSamples.ps1 -Mode CI
```

The driver runs the Vulkan tests first, then reads the registered sample list
from the validation smoke log. Each sample runs again with the RenderDoc layer
and without the sample UI or statistics. The driver captures frame two and
checks the draw calls, presentation and sample-specific resources on replay.
The attachment playground requests 4x MSAA. Bounded smoke runs advance the
animation by 1/60 second per frame.

Use `-Mode Full` to repeat each smoke test three times before replay.
Use `-SampleIndex 2` for **capture and replay only**. For a Debug build, add
`-BuildDir build/windows-debug -Configuration Debug`.

Reports and captures are in `gpu-validation` under the build directory.
The job uploads diagnostics on failure. Inspect the full-resolution
`actual.png` before accepting a change. The comparison averages the image
down to 160 x 90 and allows at most 1% of pixels to differ by more than 12
levels in any 8-bit RGB channel. A mismatch also produces `expected.png`
and `difference.png`. Existing screenshot metrics check additional scenes.

To replace a reviewed reference locally, run the following command and
inspect the resulting Git LFS change. CI rejects reference updates.

```powershell
./tools/ValidateKeraSamples.ps1 -SampleIndex 2 -UpdateReferences
```

## Capture a frame

Choose a command for sample 2 (Many Lights):

```powershell
# Preview the sample command without launching it.
./tools/CaptureKeraFrame.ps1 -Tool Print -SampleIndex 2 -Frames 3

# Launch the sample under RenderDoc.
./tools/CaptureKeraFrame.ps1 -Tool RenderDoc -SampleIndex 2 -Frames 3

# Write an Nsight Graphics launch sheet and open Nsight if available.
./tools/CaptureKeraFrame.ps1 -Tool Nsight -SampleIndex 2 -Frames 3
```

In the geometry pass, look for an offscreen colour target and a depth clear.
In the lighting pass, check that the sampled image is the **colour target**,
not the depth attachment.

## Shader contracts

Run a single check by name:

```powershell
ctest --test-dir build/windows-debug -C Debug -R '^kera_unit_struct_layout_tests$' --output-on-failure
```

| Symptom | Test name |
| --- | --- |
| Wrong generated vertex layout or typed descriptor write | `kera_unit_renderer_public_api_tests` |
| Invalid vertex fields, matrix locations or strides | `kera_unit_reflection_contracts_tests` |
| Registered uniform differs from its shader block | `kera_unit_struct_layout_tests` |
| Missing or misread JSON metadata | `kera_unit_uniform_metadata_tests` |
| Runtime reflection differs from compiler output | `kera_slang_reflection_tests` |

### What the reflection tests compare

When CMake finds `slangc`, it registers `kera_slang_reflection_tests`. The
test generates JSON and SPIR-V, then compares the camera matrices and the
64-light array with runtime reflection. The metadata unit tests use inline
JSON instead.

```powershell
ctest --test-dir build/windows-debug -C Debug -R '^kera_slang_reflection_tests$' -V
Get-ChildItem build/windows-debug/shader-reflection -Filter '*.reflection.json'
```

### How runtime reflection works

Kera compiles Slang stages at runtime. Applications do not need the test
outputs. When comparing [uniform layouts](RENDERER_API.md#uniform-layout-validation),
read the metadata as follows:

| Value | Meaning |
| --- | --- |
| Byte offset | Relative to the containing structure |
| Member size | Entire field, including all array elements |
| Array dimensions | Counts and byte strides, outermost first |
| `shader_type` | Element type; unsupported scalars retain their layout as `UNKNOWN` |
| Zero matrix stride | No stride reported |

See [vertex layout diagnostics](RENDERER_API.md#diagnose-a-layout-error)
and [descriptor updates](RENDERER_API.md#descriptor-updates).

## GitHub Actions

The [build workflow](../.github/workflows/build.yml) uses self-hosted Windows runners.
Local Debug paths differ from the Windows Release paths in CI.

| Job | Checks |
| --- | --- |
| Windows style | Ruff lint and formatting checks, `run-clang-format.ps1` and `run-clang-tidy.ps1 --local` |
| Windows release static unit tests | Build unit tests and samples; run `-L quick` in `build/windows-release-static` |
| WSL Linux build and quick tests | Build in Ubuntu and run `-L quick` in `build/linux-debug` |
| Windows release shared Vulkan smoke | Build samples and image metrics; run `-L vulkan` with GPU tests enabled in `build/windows-release-shared` |

On Vulkan job failure, download the workflow artifact for sample logs and
`visual_regression` captures from `build/windows-release-shared/samples/Release`.
