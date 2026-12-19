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
        throw "CMake project generation failed for preset '$Preset'."
    }

    Write-Host "Generated the Visual Studio project in build/$Preset."
}
finally {
    Pop-Location
}
