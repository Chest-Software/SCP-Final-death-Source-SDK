# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
param([string]$Fxc="fxc.exe")
Push-Location $PSScriptRoot
try {
    $out=@()
    # <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
    foreach ($entry in 'Extract','Tent','Grade','Flow','Mid','Meter','TraceGloss','VHS') {
        $profile=if ($entry -in 'Flow','Meter') {'cs_5_0'} else {'ps_5_0'}
        & $Fxc /nologo /O3 /WX /T $profile /E $entry /D "BUILD_$entry=1" /Vn "fx$entry" /Fh "fx$entry.tmp" post.hlsl
    # ---> Chest-Software
        if ($LASTEXITCODE) {throw "FXC failed for $entry"}
        $data=Get-Content "fx$entry.tmp" -Raw
        if ($entry -eq 'VHS') { $data = ($data -replace '[ ]+\r?\n', "`r`n").TrimEnd() }
        $out+=$data.Substring($data.IndexOf("const BYTE"))
        Remove-Item -LiteralPath "fx$entry.tmp"
    }
    Set-Content post_bytecode.inc $out -Encoding ascii
} finally { Pop-Location }
