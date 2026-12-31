param([Parameter(Mandatory)][string]$Package)
$files=Split-Path -LiteralPath $Package
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$run='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$batch=107000
& "$PSScriptRoot/build.ps1" -Steps $batch
$dir=(Resolve-Path "$PSScriptRoot/../build/native").Path
$core="$dir/daytona_cpu_test.chimeraCore"
$work=New-Item -ItemType Directory "$dir/run-$(Get-Random)"
Push-Location $work
try {
    if((Get-FileHash "$dir/boot.img").Hash -ne 'BE2948416C6B68680C545229F53ED69DA85875456EF8BE579F8D2CE9AC4C646A'){throw 'Unexpected local CPU fixture'}
    $neutral='||    0,..............|'
    @($neutral)*1000|Set-Content -Encoding ascii neutral.txt
    & $run --new-project boot.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie neutral.txt
    $results=@{}
    $domains='CPU','State','GPU','Video'
    function Invoke-Boot([string]$name,[int]$steps,[string[]]$extra=@()){
        & $run --project boot.chimeraProject $core --files $dir --files $files --frames $steps --dump CPU=$name.cpu --dump GPU=$name.gpu --screenshot "$($steps-1)=$name.tga" --save-state-file "$($steps-1)=$name.state" @extra | Out-Host
        $data=[IO.File]::ReadAllBytes("$work/$name.cpu")
        $results["$name.CPU"]=(Get-FileHash "$work/$name.cpu").Hash
        $results["$name.Video"]=(Get-FileHash "$work/$name.tga").Hash
        $results["$name.GPU"]=(Get-FileHash "$work/$name.gpu").Hash
        $state=[IO.File]::ReadAllBytes("$work/$name.state")
        if([Text.Encoding]::ASCII.GetString($state,0,8) -ne 'CESTATE2'){throw 'Unknown state format'}
        $tag=21+[BitConverter]::ToUInt32($state,12)
        $offset=$tag+[BitConverter]::ToUInt32($state,($tag-4))
        if([BitConverter]::ToUInt32($state,$offset) -ne 0xfd2fb528u){throw 'Unknown state payload'}
        $sha=[Security.Cryptography.SHA256]::Create()
        try {$results["$name.State"]=[Convert]::ToHexString($sha.ComputeHash($state,$offset,($state.Length-$offset)))}finally{$sha.Dispose()}
        $count=[BitConverter]::ToUInt64($data,16)
        $pc=[BitConverter]::ToUInt32($data,0)
        if([BitConverter]::ToUInt32($data,4)){throw "CPU stopped at $pc"}
        "$name steps=$count PC={0:X8}" -f $pc |Write-Host
        return $count
    }
    function Compare-Domains($left,$right){
        foreach($domain in $domains){
            if(!$results["$left.$domain"] -or $results["$left.$domain"] -ne $results["$right.$domain"]){
                throw "Mismatch $domain ($left vs $right)"
            }
        }
    }
    $saved=Invoke-Boot save 998
    if($saved -lt 106750000 -or $saved -gt 106800000){throw 'save position'}
    foreach($end in 999,1000){
        $cold=Invoke-Boot "cold$end" $end
        if($cold -le $saved){throw 'power-on'}
        if((Invoke-Boot "resume$end" ($end-998) @('--state-file','save.state')) -ne $cold){throw 'resume'}
        Compare-Domains "cold$end" "resume$end"
    }
    & $run --project boot.chimeraProject $core --files $dir --files $files --frames 1000 --greenzone-period 100 --seek 999 --stop-at-seek --dump CPU=seek.cpu |Out-Host
    if((Get-FileHash seek.cpu).Hash -ne $results['cold999.CPU']){throw 'seek'}
    @('||16384,....A........R|','||    0,..............|')|Set-Content -Encoding ascii pad.txt
    & $run --new-project pad.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie pad.txt
    & $run --project pad.chimeraProject $core --files $dir --files $files --frames 1 --dump Pad=press.bin --dump Scheduler=sched.bin --state-file save.state
    & $run --project pad.chimeraProject $core --files $dir --files $files --frames 2 --dump Pad=release.bin --state-file save.state
    $sched=[IO.File]::ReadAllBytes("$work/sched.bin")
    if([BitConverter]::ToUInt32($sched,4) -lt 4 -or ![BitConverter]::ToUInt32($sched,12)){throw 'Scheduler'}
    if([Convert]::ToHexString([IO.File]::ReadAllBytes("$work/press.bin")) -ne '00000001100000FF4000000000000000'){throw 'A/RT/LX'}
    if([Convert]::ToHexString([IO.File]::ReadAllBytes("$work/release.bin")) -ne '00000002000000000000000000000000'){throw 'Release'}
    $gpu=[IO.File]::ReadAllBytes("$work/cold1000.gpu")
    if([BitConverter]::ToUInt32($gpu,$gpu.Length-12) -ne 2){throw 'Expected two swaps'}
    $results|ConvertTo-Json|Set-Content hashes.json
    'PASS boot CPU and full state payload, CPU after seek'
} finally {Pop-Location}
