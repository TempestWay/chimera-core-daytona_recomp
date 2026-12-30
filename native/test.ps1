$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$run='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
& "$PSScriptRoot/build.ps1"
$dir=(Resolve-Path "$PSScriptRoot/../build/native").Path
$core="$dir/daytona_cpu_test.chimeraCore"
$work=New-Item -ItemType Directory "$dir/run-$(Get-Random)"
Push-Location $work
try {
    if((Get-FileHash "$dir/boot.img").Hash -ne 'BE2948416C6B68680C545229F53ED69DA85875456EF8BE579F8D2CE9AC4C646A'){throw 'Unexpected local CPU fixture'}
    $neutral='||    0,..............|'
    @($neutral)*885|Set-Content -Encoding ascii neutral.txt
    & $run --new-project boot.chimeraProject $core "$dir/boot.img" neutral.txt
    function Invoke-Boot([string]$name,[int]$steps,[string[]]$extra=@()){
        & $run --project boot.chimeraProject $core --files $dir --frames $steps --dump CPU=$name.cpu --dump RAM=$name.ram --dump Stack=$name.stack --dump Heap=$name.heap --dump Kernel=$name.kernel @extra | Out-Host
        $data=[IO.File]::ReadAllBytes("$work/$name.cpu")
        $count=[BitConverter]::ToUInt64($data,16)
        $pc=[BitConverter]::ToUInt32($data,0)
        if([BitConverter]::ToUInt32($data,4)){throw "CPU stopped at $pc"}
        "$name steps=$count PC={0:X8}" -f $pc |Write-Host
        return $count
    }
    if((Invoke-Boot save 389 @('--save-state-file','388=boot.state')) -ne 389){throw 'save position'}
    foreach($end in 390,640,885){
        if((Invoke-Boot "cold$end" $end) -ne $end){throw 'power-on'}
        if((Invoke-Boot "resume$end" ($end-389) @('--state-file','boot.state')) -ne $end){throw 'resume'}
        foreach($domain in 'cpu','ram','stack','kernel','heap'){
            if((Get-FileHash "cold$end.$domain").Hash -ne (Get-FileHash "resume$end.$domain").Hash){throw "Mismatch $domain at $end"}
        }
    }
    if((Invoke-Boot seek 885 @('--greenzone-period','8','--seek','390','--stop-at-seek')) -ne 390){throw 'seek'}
    foreach($domain in 'cpu','ram','stack','kernel','heap'){
        if((Get-FileHash "cold390.$domain").Hash -ne (Get-FileHash "seek.$domain").Hash){throw "Seek mismatch $domain"}
    }
    $last=[IO.File]::ReadAllBytes("$work/resume885.cpu")
    if([BitConverter]::ToUInt32($last,0) -ne 0x824feb2cu){throw 'Unexpected next instruction'}
    'PASS boot CPU / RAM / stack / kernel / heap'
} finally {Pop-Location}
