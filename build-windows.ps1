# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

param(
    [ValidateSet("windows-debug", "windows-release")]
    [string] $Preset = "windows-debug"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path $PSScriptRoot
Push-Location $repoRoot
try {
    cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed for preset '$Preset'."
    }

    cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) {
        throw "CMake build failed for preset '$Preset'."
    }
}
finally {
    Pop-Location
}
