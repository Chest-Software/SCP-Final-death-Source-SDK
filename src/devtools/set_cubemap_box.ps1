# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
# Run from the mod root. Coordinates are absolute Source units.
param(
    [Parameter(Mandatory)][ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Map,
    [Parameter(Mandatory)][int[]]$Origin,
    [Parameter(Mandatory)][float[]]$Min,
    [Parameter(Mandatory)][float[]]$Max,
    [string]$Mod = '.'
)
$ErrorActionPreference = 'Stop'
foreach ($v in @($Origin,$Min,$Max)) {
    if ($v.Length -ne 3) { throw 'Expected XYZ triples' }
}
for ($i=0;$i -lt 3;$i++) {
    if (!($Min[$i] -ge -131072 -and $Max[$i] -le 131072 -and
          $Min[$i]+0.01 -lt $Origin[$i] -and $Max[$i]-0.01 -gt $Origin[$i])) {
        throw 'Probe must be strictly inside the box'
    }
}
$dir = Join-Path $Mod "cfg/probes/maps/$Map"
New-Item -ItemType Directory -Force $dir | Out-Null
$key = 'c'+($Origin -join '_')
$values = ($Min + $Max + $Origin | ForEach-Object { $_.ToString([cultureinfo]::InvariantCulture) }) -join ' '
foreach ($suffix in '.box','.hdr.box') {
    Set-Content -LiteralPath (Join-Path $dir ($key+$suffix)) -Value $values -Encoding ascii
}
