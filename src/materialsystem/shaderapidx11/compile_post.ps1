# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
param([string]$Fxc="fxc.exe")
Push-Location $PSScriptRoot
try {
    $out=@()
    foreach ($entry in 'Extract','Tent','Grade','Flow','Mid') {
        $profile=if ($entry -eq 'Flow') {'cs_5_0'} else {'ps_5_0'}
        & $Fxc /nologo /O3 /WX /T $profile /E $entry /Vn "fx$entry" /Fh "fx$entry.tmp" post.hlsl
        if ($LASTEXITCODE) {throw "FXC failed for $entry"}
        $data=Get-Content "fx$entry.tmp" -Raw
        $out+=$data.Substring($data.IndexOf("const BYTE"))
        Remove-Item -LiteralPath "fx$entry.tmp"
    }
    Set-Content post_bytecode.inc $out -Encoding ascii
} finally { Pop-Location }
