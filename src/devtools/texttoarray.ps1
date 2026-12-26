# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
# Embed a script as bytes, preserving its original encoding and line endings.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$InputFile,
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z_][A-Za-z0-9_]*$')][string]$Symbol,
    [Parameter(Mandatory = $true)][string]$OutputFile
)

$ErrorActionPreference = 'Stop'
$inputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($InputFile)
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile)
$bytes = [IO.File]::ReadAllBytes($inputPath)
$header = [Text.StringBuilder]::new()
[void]$header.AppendLine("static unsigned char $Symbol[] = {").Append('    ')
for ($i = 0; $i -lt $bytes.Length; ++$i) {
    [void]$header.Append(('0x{0:x2},' -f $bytes[$i]))
    if (($i % 20) -eq 19) {
        [void]$header.AppendLine().Append('    ')
    }
}
[void]$header.AppendLine('0x00').AppendLine('};')

# A failed conversion must not leave a truncated header up to date for MSBuild.
$tempPath = Join-Path ([IO.Path]::GetDirectoryName($outputPath)) ([IO.Path]::GetRandomFileName())
try {
    [IO.File]::WriteAllText($tempPath, $header.ToString(), [Text.Encoding]::ASCII)
    if ([IO.File]::Exists($outputPath)) {
        [IO.File]::Replace($tempPath, $outputPath, [NullString]::Value)
    } else {
        [IO.File]::Move($tempPath, $outputPath)
    }
} finally {
    [IO.File]::Delete($tempPath)
}
