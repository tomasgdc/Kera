# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

param(
    [ValidateSet("CI", "Full")]
    [string] $Mode = "CI",
    [string] $BuildDir = "build/windows-release-shared",
    [ValidateSet("Debug", "Release")]
    [string] $Configuration = "Release",
    [ValidateRange(0, 2147483647)]
    [int] $SampleIndex,
    [switch] $UpdateReferences
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
if ($UpdateReferences -and ($env:CI -or $env:GITHUB_ACTIONS)) {
    throw "Reference updates are local only."
}

$root = Split-Path $PSScriptRoot -Parent
$build = (Resolve-Path (Join-Path $root $BuildDir)).Path
$report = Join-Path $build "gpu-validation"
New-Item -ItemType Directory -Force -Path $report | Out-Null
$indices = @()
if ($PSBoundParameters.ContainsKey("SampleIndex")) {
    $indices = @($SampleIndex)
}
$results = @()

function Invoke-Captures {
    foreach ($index in $indices) {
        $directory = Join-Path $report "sample-$index"
        New-Item -ItemType Directory -Force -Path $directory | Out-Null
        Get-ChildItem $directory -File | Where-Object Name -Match '^capture.*\.rdc$|\.png$|^replay\.json$' | Remove-Item
    }
    $prefix = $report
    if ($indices.Count -eq 1) { $prefix = Join-Path $directory "capture" }
    & "$PSScriptRoot/CaptureKeraFrame.ps1" -SampleIndex $indices[0] -AllSamples:($indices.Count -gt 1) `
        -BuildDir $BuildDir -Configuration $Configuration -Output $prefix -NoValidation
}

function Invoke-FrameCheck([int] $Index) {
    $directory = Join-Path $report "sample-$Index"
    $prefix = Join-Path $directory "capture"
    $captures = @(Get-ChildItem "$prefix*.rdc")
    if ($captures.Count -ne 1) { throw "Expected one fresh capture, found $($captures.Count)." }

    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = Join-Path $env:ProgramFiles "RenderDoc/qrenderdoc.exe"
    $start.Arguments = "--python `"$PSScriptRoot/src/ReplayKeraFrame.py`""
    $start.UseShellExecute = $false
    $start.WindowStyle = "Hidden"
    $start.EnvironmentVariables["KERA_CAPTURE_PATH"] = $captures[0].FullName
    $start.EnvironmentVariables["KERA_SAMPLE_INDEX"] = "$Index"
    $start.EnvironmentVariables["KERA_REFERENCE_DIR"] = "$root/tests/gpu_references"
    $start.EnvironmentVariables["KERA_UPDATE_REFERENCES"] = [string][int]$UpdateReferences.IsPresent
    $process = [Diagnostics.Process]::Start($start)
    try {
        if (-not $process.WaitForExit(90000)) {
            $process.Kill()
            throw "Replay timed out."
        }
        $details = Get-Content "$directory/replay.json" -Raw | ConvertFrom-Json
        if ($process.ExitCode -ne 0) { throw $details.error }
        Write-Host "Sample $Index replay: $($details.draws) draws, $($details.changedPixels) changed pixels."
    } finally {
        $process.Dispose()
    }
}

function Invoke-SmokeChecks {
    $previous = $env:KERA_RUN_GPU_SMOKE
    try {
        $env:KERA_RUN_GPU_SMOKE = "1"
        $options = @("--test-dir", $build, "-C", $Configuration, "-L", "vulkan", "--no-tests=error",
                     "--output-on-failure", "--output-junit", "$report/smoke.xml")
        if ($Mode -eq "Full") { $options += @("--repeat", "until-fail:3") }
        & ctest @options
        if ($LASTEXITCODE) { throw "Vulkan smoke tests failed." }
        [xml]$suite = Get-Content "$report/smoke.xml" -Raw
        if ([int]$suite.testsuite.skipped -ne 0) { throw "Vulkan smoke tests were skipped." }
    } finally {
        $env:KERA_RUN_GPU_SMOKE = $previous
    }
}

function Invoke-Check([string] $Name, [scriptblock] $Check) {
    try {
        & $Check | Out-Host
        return [pscustomobject]@{ Check = $Name; Status = "Passed"; Error = "" }
    } catch {
        Write-Warning "$Name : $_"
        return [pscustomobject]@{ Check = $Name; Status = "Failed"; Error = "$_" }
    }
}

if (-not $PSBoundParameters.ContainsKey("SampleIndex")) {
    $catalog = Join-Path $build "samples/$Configuration/kera_validation_smoke.log"
    if (Test-Path $catalog) { Remove-Item -LiteralPath $catalog }
    $results += Invoke-Check "Synchronization" { Invoke-SmokeChecks }
    if (Test-Path $catalog) {
        foreach ($line in Get-Content $catalog) {
            if ($line -match '\[INFO\]\s+(\d+): (.+)$') {
                $indices += [int]$Matches[1]
            }
        }
    }
    if (-not $indices.Count) {
        $results += Invoke-Check "Sample discovery" { throw "No registered samples in $catalog." }
    }
}
if ($indices.Count) {
    $results += Invoke-Check "Capture" { Invoke-Captures }
}
foreach ($index in $indices) {
    $results += Invoke-Check "Sample $index replay and image" { Invoke-FrameCheck $index }
}
ConvertTo-Json -InputObject $results | Set-Content "$report/results.json" -Encoding UTF8
$summary = @("## GPU validation", "", "| Check | Result |", "|---|---|")
foreach ($row in $results) {
    $summary += "| $($row.Check) | $($row.Status) |"
}
$summary | Set-Content "$report/results.md" -Encoding UTF8
if ($env:GITHUB_STEP_SUMMARY) {
    $summary | Out-File $env:GITHUB_STEP_SUMMARY -Append -Encoding utf8
}
if ($results.Status -contains "Failed") { throw "GPU validation failed. See $report/results.json." }
