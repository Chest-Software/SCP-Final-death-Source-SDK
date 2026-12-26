# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
param([string]$Fxc='fxc.exe')
$ErrorActionPreference='Stop'
# Extract only FXC's arithmetic, depth declaration and register relocations.
# The routine is linked at translation time. Fail closed on a different ABI.
$out=@('// Generated from contact.hlsl by compile_contact.ps1')
foreach($ms in 0,1) {
    $file=[IO.Path]::GetTempFileName()
    try {
        & $Fxc /nologo /WX /O3 /T ps_5_0 /E ContactPS /D "MULTISAMPLE=$ms" /Fo $file "$PSScriptRoot/contact.hlsl"
        if($LASTEXITCODE){throw 'FXC failed'}
        $b=[IO.File]::ReadAllBytes($file)
    } finally {Remove-Item -LiteralPath $file}
    $offset=[Text.Encoding]::ASCII.GetString($b).IndexOf('SHEX')
    if($offset -lt 0){throw 'Missing SM5 program'}
    $size=[BitConverter]::ToInt32($b,$offset+4)
    $words=[uint32[]]::new($size/4)
    [Buffer]::BlockCopy($b,$offset+8,$words,0,$size)
    $body=@()
    $temps=0
    $resource=@()
    $reads=0
    $writes=0
    for($i=2;$i -lt $words.Length;$i+=$n) {
        $op=$words[$i] -band 2047
        $n=($words[$i] -shr 24) -band 127
        if(!$n -or $i+$n -gt $words.Length){throw 'Bad instruction'}
        $ins=$words[$i..($i+$n-1)]
        if(!$temps){
            if($op -eq 88){$resource=$ins}
            elseif($op -eq 104){$temps=$ins[1]}
            elseif($op -notin 106,89,98,101){throw "Unexpected declaration $op"}
            continue
        }
        if($op -eq 62){
            if($i+1 -ne $words.Length){throw 'Early return'}
            continue
        }
        for($k=1;$k -lt $n;$k++){
            # Immediate-indexed v0 (with optional negate), o0.x. Redirect to
            # two private temps following FXC's own registers.
            $type=$ins[$k] -band 0x7ffff000
            if($type -eq 0x101000 -or $type -eq 0x102000){
                $j=$k+1+($ins[$k] -shr 31)
                if($j -ge $n -or $ins[$j] -ne 0){throw 'Unexpected I/O operand'}
                $ins[$k]=$ins[$k] -band 0xffffcfffL
                if($type -eq 0x101000){$ins[$j]=$temps;$reads++}
                else {$ins[$j]=$temps+1;$writes++}
            }
        }
        $body+=($ins | ForEach-Object {'0x{0:x8}u' -f $_}) -join ','
    }
    if(!$reads -or $writes -ne 1 -or $resource.Length -ne 4 -or $resource[2] -ne 16){throw 'Invalid contact shader ABI'}
    $out+="static constexpr uint32_t ContactTemps$ms = $temps;"
    $out+="static constexpr uint32_t ContactDepth$ms[] = {"+($resource -join ',')+'};'
    $out+="static constexpr uint32_t ContactCode$ms[] = {"
    $out+=($body -join ",$([Environment]::NewLine)")
    $out+='};'
}
Set-Content "$PSScriptRoot/contact_bytecode.inc" $out -Encoding ascii
