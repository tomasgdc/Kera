<!--
Copyright 2026 Tomas Mikalauskas
SPDX-License-Identifier: Apache-2.0
-->

# Testing and validation

- [Quick tests](#default-validation)
- [Filter tests](#ctest-labels)
- [Python tools](#check-python-tools)
- [GPU tests](#run-vulkan-smoke-tests)
- [Windows GPU validation](#validate-the-windows-build)
- [Frame capture](#capture-a-frame)
- [Shader checks](#shader-contracts)
- [CI](#github-actions)

## Default validation

[Build Kera](../README.md#build-kera), then run these commands from the repository
root. The quick tests do not require a GPU unless you set `KERA_RUN_GPU_SMOKE=1`.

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

Run the same Python checks as CI from the repository root.
You do not need RenderDoc or a GPU for these tests.
CI fails if line coverage across `tools/src` falls below 80%.

```powershell
uv run --project tools --locked pre-commit run --all-files
uv run --directory tools --locked pytest tests --cov=src
```

Ruff uses the project's minimum Python version (3.11) for linting and
formatting. Only [ReplayKeraFrame.py](../tools/src/ReplayKeraFrame.py) targets
Python 3.8 because qrenderdoc runs it with its embedded interpreter.

The hooks check the lockfile, lint Python files and verify formatting without
changing files. To apply formatting, run
`uv run --directory tools --locked ruff format src tests`.

To check staged files automatically, run `uv run --project tools --locked pre-commit install`
once. If Git uses a shared `core.hooksPath`, configure the existing hook
manager to run `uv run --project tools --locked pre-commit run` instead.

## Run Vulkan smoke tests

You need a Vulkan 1.3 physical device, a display and the Khronos validation layer.
On WSLg, check the hardware device's `apiVersion` in `vulkaninfo --summary`,
not the instance version or the version reported by llvmpipe.
CTest skips GPU samples unless you set `KERA_RUN_GPU_SMOKE=1`. Each sample
test checks that the layer reports synchronization validation as active.
Missing confirmation, synchronization hazards and validation errors all
cause the test to fail. A zero exit code alone is not enough: the sample must
reach its frame limit or complete the requested zero-size resize.

For software coverage on Ubuntu WSLg, run the nonvisual tests with Mesa
Lavapipe. Adjust the ICD filename to match your installation. This checks
rendering and synchronization, not hardware performance or screenshot parity.

```bash
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json \
VK_LAYER_VALIDATE_SYNC=1 KERA_RUN_GPU_SMOKE=1 \
ctest --test-dir build/linux-debug/samples -L vulkan -LE visual --output-on-failure
```

```powershell
$env:KERA_RUN_GPU_SMOKE = '1'
ctest --test-dir build/windows-debug -C Debug --output-on-failure
```

To run a subset, choose one of the commands below. The recording lifetime
regression test has the `quick` label, not `vulkan`, but still requires the GPU flag.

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
beside the executable. Review the exit code, expected log messages, validation
errors and screenshot results.

```powershell
$logs = 'build/windows-debug/samples/Debug'
Get-Content "$logs/kera_resize_smoke.log" -Tail 30
Select-String -Path "$logs/*_smoke.log" -SimpleMatch '[ERROR] Vulkan validation:'
```

## Validate the Windows build

Use an interactive Windows desktop and fetch the Git LFS assets.
Before configuring CMake, install:

- The Vulkan SDK, including the screenshot layer.
- RenderDoc in its default location, including the Vulkan capture layer, application header and GUI.

```powershell
cmake --preset windows-release-shared
cmake --build --preset windows-release-shared --target kera_samples kera_ppm_metrics --config Release
./tools/ValidateKeraSamples.ps1 -Mode CI
```

The script runs the Vulkan smoke tests, then captures each sample's second
frame with the UI and statistics hidden. During replay, it checks draw calls,
resource bindings and the final image. The Attachment Playground requests
4x MSAA. Animations advance by 1/60 of a second per frame.

- `-Mode Full`: run each smoke test up to three times, stopping on its first failure.
- `-SampleIndex 2`: capture and replay Many Lights without running the smoke tests.
- `-BuildDir build/windows-debug -Configuration Debug`: use a Debug build.

Find reports and captures in `gpu-validation` under the build directory.
The script compares images at 160 x 90 pixels. A pixel counts as changed
if any RGB channel differs by more than 12 on a scale of 0 to 255.
The check fails if more than 1% of pixels change.

If the check fails, inspect `actual.png`, `expected.png` and `difference.png`.
Only update a reference after reviewing the full-resolution image.
To update Many Lights locally, run the command below and review the Git LFS
diff. CI rejects reference updates.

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
| Windows style | Python hooks, tests and coverage, `run-clang-format.ps1` and `run-clang-tidy.ps1 --local` |
| Windows release static unit tests | Build unit tests and samples; run `-L quick` in `build/windows-release-static` |
| WSL Linux build and quick tests | Build in Ubuntu and run `-L quick` in `build/linux-debug` |
| Windows release shared Vulkan smoke | Run Vulkan smoke tests, replay RenderDoc captures and compare reference images |

If the Vulkan job fails, download the `windows-vulkan-smoke-diagnostics` artifact
for the sample logs, validation reports, RenderDoc captures and image comparisons.

## Related guides

- [Kera](../README.md)
- [Renderer API](RENDERER_API.md)
- [Rendering features](RENDERING_FEATURES.md)
- [Renderer ABI](RENDERER_ABI.md)
- [Struct registration](STRUCT_REGISTRATION.md)
