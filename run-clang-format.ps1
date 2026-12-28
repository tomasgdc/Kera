# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

$files = git ls-files "*.c" "*.cc" "*.cpp" "*.cxx" "*.h" "*.hpp" ":(exclude)third_party/" ":(exclude)*.slang.h"

if (-not $files) {
    Write-Host "No C/C++ source files to analyze."
    exit 0
}

# Match only plain registrations. Leave comments and complex expressions intact.
$member = 'KERA_(?:VECTOR_)?MEMBER(?:_AS)?\(\s*\w+\s*(?:,\s*"[^"\r\n]*"\s*)?\)'
$registration = "(?m)^KERA_STRUCT\(\s*([\w:]+)(?:\s*,\s*($member))+\s*\);"
function Format-KeraRegistration([string]$content) {
    $newline = if ($content.Contains("`r`n")) { "`r`n" } else { "`n" }
    return [regex]::Replace($content, $registration, {
        param($match)
        $members = @($match.Groups[2].Captures | ForEach-Object { $_.Value })
        "KERA_STRUCT(" + $match.Groups[1].Value + "," + $newline + "    " +
            ($members -join ("," + $newline + "    ")) + $newline + ");"
    })
}

$formattedFiles = @()
foreach ($f in $files) {
    Write-Host "Running clang-format on $f"
    $contentBeforeFormatting = Get-Content -Raw -LiteralPath $f
    if ($contentBeforeFormatting -cmatch 'KERA_STRUCT\(') {
        $updated = Format-KeraRegistration $contentBeforeFormatting
        if ($updated -cne $contentBeforeFormatting) {
            [System.IO.File]::WriteAllText((Resolve-Path -LiteralPath $f).Path, $updated)
        }
    }
    clang-format -i "$f"
    if ($LASTEXITCODE -ne 0) {
        Write-Error "clang-format failed on $f"
        exit 1
    }

    if((Get-Content -Raw -LiteralPath $f) -cne $contentBeforeFormatting) {
        $formattedFiles += $f
    }
}

if ($formattedFiles.count -gt 0) {
    Write-Error ("clang-format updated the following files. Commit the formatting changes: " + ($formattedFiles -join ", "))
    exit 1
}
