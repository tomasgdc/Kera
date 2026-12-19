# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

param(
    [ValidateSet("Debug", "Release")]
    [string] $Configuration = "Debug",

    [int] $SampleIndex = 5,
    [switch] $PerformanceSmoke,
    [int] $SmokeFrames = 10
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path $PSScriptRoot
$sampleExe = Join-Path $repoRoot "build/windows-$($Configuration.ToLowerInvariant())/samples/$Configuration/kera_samples.exe"
if (-not (Test-Path -LiteralPath $sampleExe)) {
    throw "Missing sample executable: $sampleExe. Build first with .\build-windows.ps1."
}

$sampleArgs = @("--sample-index", "$SampleIndex")
if ($PerformanceSmoke) {
    $sampleArgs = @(
        "--smoke-test",
        "--smoke-frames", "$SmokeFrames",
        "--sample", "attachment-playground",
        "--attachment-performance-smoke",
        "--hide-stats-overlay",
        "--hide-sample-ui"
    )
}

& $sampleExe @sampleArgs
if ($LASTEXITCODE -ne 0) {
    throw "Sample exited with code $LASTEXITCODE."
}
