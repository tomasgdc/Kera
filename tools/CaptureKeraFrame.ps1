# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

param(
    [ValidateSet("RenderDoc", "Nsight", "Print")]
    [string] $Tool = "RenderDoc",

    [int] $SampleIndex = 2,
    [ValidateRange(1, 2147483647)]
    [int] $Frames = 3,
    [switch] $ResizeSmoke,
    [switch] $AllSamples,
    [switch] $NoValidation,
    [switch] $WhatIfCommand,
    [string] $BuildDir = "build/windows-debug",
    [string] $Configuration = "Debug",
    [string] $Output = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$sampleExe = Join-Path $repoRoot "$BuildDir/samples/$Configuration/kera_samples.exe"
if ($AllSamples) {
    $SampleIndex = 0
}

if (-not (Test-Path $sampleExe)) {
    throw "Missing sample executable: $sampleExe. Build the kera_samples target first."
}

$sampleArgs = @("--smoke-test", "--smoke-frames", "$Frames", "--sample-index", "$SampleIndex")
if ($ResizeSmoke) {
    $sampleArgs += "--resize-smoke"
}

if (-not $NoValidation -and $Tool -ne "RenderDoc") {
    $env:VK_INSTANCE_LAYERS = "VK_LAYER_KHRONOS_validation"
}

if ([string]::IsNullOrWhiteSpace($Output)) {
    $suffix = if ($ResizeSmoke) { "resize" } else { "frame" }
    $Output = Join-Path (Split-Path $sampleExe -Parent) "kera_sample_${SampleIndex}_${suffix}"
}

function Find-CommandPath {
    param(
        [string[]] $Names,
        [string[]] $Fallbacks
    )

    foreach ($name in $Names) {
        $command = Get-Command $name -ErrorAction SilentlyContinue
        if ($command) {
            return $command.Source
        }
    }

    foreach ($path in $Fallbacks) {
        if (Test-Path $path) {
            return $path
        }
    }

    return $null
}

function Format-CommandLine {
    param(
        [string] $Exe,
        [string[]] $Arguments
    )

    $quotedArgs = $Arguments | ForEach-Object {
        if ($_ -match "\s") {
            "`"$_`""
        } else {
            $_
        }
    }

    return "`"$Exe`" $($quotedArgs -join ' ')"
}

if ($Tool -eq "Print") {
    Write-Host "Sample command:"
    Write-Host (Format-CommandLine -Exe $sampleExe -Arguments $sampleArgs)
    Write-Host "VK_INSTANCE_LAYERS=$env:VK_INSTANCE_LAYERS"
    exit 0
}

if ($Tool -eq "RenderDoc") {
    if ($Frames -lt 2) { throw "RenderDoc requires at least two frames." }
    $sampleArgs += @("--hide-stats-overlay", "--hide-sample-ui")
    if ($AllSamples -or $SampleIndex -eq 5) {
        $sampleArgs += @("--attachment-msaa", "4")
    }
    Write-Host (Format-CommandLine -Exe $sampleExe -Arguments $sampleArgs)
    if ($WhatIfCommand) { return }

    # Use the installed Vulkan layer directly so the exit code belongs to the sample.
    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = $sampleExe
    $start.WorkingDirectory = Split-Path $sampleExe -Parent
    $start.Arguments = $sampleArgs -join " "
    $start.UseShellExecute = $false
    $start.EnvironmentVariables["ENABLE_VULKAN_RENDERDOC_CAPTURE"] = "1"
    $start.EnvironmentVariables["KERA_CAPTURE_FRAME"] = [IO.Path]::GetFullPath($Output)
    if ($AllSamples) {
        $start.EnvironmentVariables["KERA_CAPTURE_ALL"] = "1"
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(90000)) {
            $process.Kill()
            throw "Capture timed out."
        }
        if ($process.ExitCode -ne 0) { throw "Capture failed ($($process.ExitCode))." }
    } finally {
        $process.Dispose()
    }
    return
}

$nsight = Find-CommandPath `
    -Names @("ngfx.exe", "nsight-graphics.exe") `
    -Fallbacks @()

$nsightCommandPath = "$Output.nsight-launch.txt"
$nsightCommand = @(
    "Nsight Graphics capture target",
    "Executable: $sampleExe",
    "Arguments: $($sampleArgs -join ' ')",
    "Working directory: $repoRoot",
    "VK_INSTANCE_LAYERS=$env:VK_INSTANCE_LAYERS"
)
Set-Content -Path $nsightCommandPath -Value $nsightCommand

Write-Host "Wrote Nsight launch sheet: $nsightCommandPath"
if ($nsight) {
    Write-Host "Opening Nsight Graphics. Use the launch sheet values for the frame debugger target."
    if (-not $WhatIfCommand) {
        Start-Process -FilePath $nsight -WorkingDirectory $repoRoot
    }
} else {
    Write-Host "Nsight Graphics was not found on PATH. Open Nsight manually and use the launch sheet values."
}
