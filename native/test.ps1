param([Parameter(Mandatory)][string]$Package,[switch]$InstructionBatches,[switch]$GreenzoneSeek,
      [ValidateRange(0,100000)][int]$ReplayTo=0,[string]$Movie)
if($ReplayTo -and ($InstructionBatches -or $ReplayTo -lt 2)){
    throw 'ReplayTo needs at least two advances on the frame clock'
}
if($Movie){
    if(!$ReplayTo){throw 'Use -Movie with -ReplayTo'}
    $frames=@(Get-Content -LiteralPath $Movie -ErrorAction Stop)
    if($frames.Count -lt $ReplayTo){throw 'Movie ends before the requested frame'}
    $frames=$frames[0..($ReplayTo-1)]
    foreach($line in $frames){
        if($line -notmatch '^\|\| *-?[0-9]+,[A-Za-z.]{14}\|$'){throw 'Expected one Chimera P1 movie row per frame'}
    }
}
$Package=(Resolve-Path -LiteralPath $Package).Path
$files=Split-Path -LiteralPath $Package
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$run='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
if($InstructionBatches){
    $batch=1048576
    $point=139
    $seek=142
    $last=143
    $period=100
}else{
    $batch=0
    $point=14
    $seek=23
    $last=66
    $period=7
}
& "$PSScriptRoot/build.ps1" -Steps $batch
$dir=(Resolve-Path "$PSScriptRoot/../build/native").Path
$core="$dir/daytona_cpu_test.chimeraCore"
$work=New-Item -ItemType Directory "$dir/run-$(Get-Random)"
Push-Location $work
try {
    if((Get-FileHash "$dir/boot.img").Hash -ne 'BE2948416C6B68680C545229F53ED69DA85875456EF8BE579F8D2CE9AC4C646A'){throw 'Unexpected local CPU fixture'}
    $neutral='||    0,..............|'
    if(!$Movie){$frames=@($neutral)*[Math]::Max($last,$ReplayTo)}
    $frames|Set-Content -Encoding ascii movie.txt
    & $run --new-project boot.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie movie.txt
    $results=@{}
    $domains='CPU','State','GPU','Video','Audio','Media'
    function Invoke-Boot([string]$name,[int]$steps,[string[]]$extra=@(),[string]$project="boot.chimeraProject"){
        & $run --project $project $core --files $dir --files $files --frames $steps --dump CPU=$name.cpu --dump GPU=$name.gpu --dump Audio=$name.audio --dump Media=$name.media --screenshot "$($steps-1)=$name.tga" --save-state-file "$($steps-1)=$name.state" @extra | Out-Host
        $data=[IO.File]::ReadAllBytes("$work/$name.cpu")
        $results["$name.CPU"]=(Get-FileHash "$work/$name.cpu").Hash
        $results["$name.Video"]=(Get-FileHash "$work/$name.tga").Hash
        $results["$name.GPU"]=(Get-FileHash "$work/$name.gpu").Hash
        $results["$name.Audio"]=(Get-FileHash "$work/$name.audio").Hash
        $results["$name.Media"]=(Get-FileHash "$work/$name.media").Hash
        $state=[IO.File]::ReadAllBytes("$work/$name.state")
        if([Text.Encoding]::ASCII.GetString($state,0,8) -ne 'CESTATE2'){throw 'Unknown state format'}
        $tag=21+[BitConverter]::ToUInt32($state,12)
        $offset=$tag+[BitConverter]::ToUInt32($state,($tag-4))
        if([BitConverter]::ToUInt32($state,$offset) -ne 0xfd2fb528u){throw 'Unknown state payload'}
        $sha=[Security.Cryptography.SHA256]::Create()
        try {$results["$name.State"]=[Convert]::ToHexString($sha.ComputeHash($state,$offset,($state.Length-$offset)))}finally{$sha.Dispose()}
        $count=[BitConverter]::ToUInt64($data,16)
        $pc=[BitConverter]::ToUInt32($data,0)
        $fault=[BitConverter]::ToUInt32($data,4)
        if($fault){
            $gpu=[IO.File]::ReadAllBytes("$work/$name.gpu")
            throw ('{0} fault={1} PC={2:X8} address={3:X8} PM4={4:X8} dumps={5}' -f $name,$fault,$pc,
                [BitConverter]::ToUInt32($data,12),[BitConverter]::ToUInt32($gpu,68),$work)
        }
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
    if($ReplayTo){
        # Record the checkpoint during the uninterrupted run. The runner
        # reads movie row zero on a new invocation even with --state-file.
        $distance=[Math]::Min(150,[int][Math]::Floor($ReplayTo/2))
        $checkpoint=$ReplayTo-$distance
        $cold=Invoke-Boot baseline $ReplayTo @('--save-state-file',"$($checkpoint-1)=checkpoint.state")
        $frames[$checkpoint..($ReplayTo-1)]|Set-Content -Encoding ascii tail.txt
        & $run --new-project tail.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie tail.txt
        $continued=Invoke-Boot continued $distance @('--state-file','checkpoint.state') 'tail.chimeraProject'
        $results|ConvertTo-Json|Set-Content hashes.json
        if(!$cold -or $continued -ne $cold){throw 'Instruction count changed after load'}
        Compare-Domains baseline continued
        "PASS $checkpoint -> $ReplayTo CPU, GPU, video, audio, media and state payload in $work"
        return
    }
    $saved=Invoke-Boot save $point
    if($InstructionBatches -and ($saved -lt 145700000 -or $saved -gt 145760000)){throw 'save position'}
    foreach($end in $seek,$last){
        $cold=Invoke-Boot "cold$end" $end
        if($cold -le $saved){throw 'power-on'}
        if((Invoke-Boot "resume$end" ($end-$point) @('--state-file','save.state')) -ne $cold){throw 'resume'}
        Compare-Domains "cold$end" "resume$end"
    }
    if($GreenzoneSeek){
        & $run --project boot.chimeraProject $core --files $dir --files $files --frames $last --greenzone-period $period --seek $seek --stop-at-seek --dump CPU=seek.cpu |Out-Host
        if((Get-FileHash seek.cpu).Hash -ne $results["cold$seek.CPU"]){throw 'seek'}
        "PASS CPU after Greenzone seek"
    }
    @('||16384,....A........R|','||    0,..............|','||-32767,UDLRABXYLRSBLR|','||-32767,UDLRABXYLRSBLR|')|Set-Content -Encoding ascii pad.txt
    & $run --new-project pad.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie pad.txt
    & $run --project pad.chimeraProject $core --files $dir --files $files --frames 1 --dump Pad=press.bin --dump Scheduler=sched.bin --state-file save.state
    & $run --project pad.chimeraProject $core --files $dir --files $files --frames 2 --dump Pad=release.bin --state-file save.state
    $sched=[IO.File]::ReadAllBytes("$work/sched.bin")
    if([BitConverter]::ToUInt32($sched,4) -lt 4 -or ![BitConverter]::ToUInt32($sched,12)){throw 'Scheduler'}
    if([Convert]::ToHexString([IO.File]::ReadAllBytes("$work/press.bin")) -ne '00000001100000FF4000000000000000'){throw 'A/RT/LX'}
    if([Convert]::ToHexString([IO.File]::ReadAllBytes("$work/release.bin")) -ne '00000002000000000000000000000000'){throw 'Release'}
    # Hold all digital inputs across a state boundary. The packet counter
    # must not advance again until a button or the steering value changes.
    & $run --project pad.chimeraProject $core --files $dir --files $files --frames 4 --state-file save.state --save-state-file 2=held.state --dump Pad=held.bin
    if([Convert]::ToHexString([IO.File]::ReadAllBytes("$work/held.bin")) -ne '00000003F33FFFFF8001000000000000'){throw 'Buttons/LX/packet counter'}
    '||-32767,UDLRABXYLRSBLR|'|Set-Content -Encoding ascii held.txt
    & $run --new-project held.chimeraProject $core --file "xbla=$Package" --file "boot=$dir/boot.img" --movie held.txt
    & $run --project held.chimeraProject $core --files $dir --files $files --frames 1 --state-file held.state --dump Pad=continued.bin
    if((Get-FileHash held.bin).Hash -ne (Get-FileHash continued.bin).Hash){throw 'Held input after load'}
    $gpu=[IO.File]::ReadAllBytes("$work/cold$last.gpu")
    $swaps=[BitConverter]::ToUInt32($gpu,$gpu.Length-12)
    $minimum=if($InstructionBatches){2}else{48}
    if($swaps -lt $minimum){throw "Too few swaps ($swaps)"}
    $media=[IO.File]::ReadAllBytes("$work/cold$last.media")
    $audio=[IO.File]::ReadAllBytes("$work/cold$last.audio")
    if([BitConverter]::ToUInt32($media,12) -lt 41674){throw 'Media read'}
    if(!$InstructionBatches){
        $before=[IO.File]::ReadAllBytes("$work/save.media")
        if([BitConverter]::ToUInt32($before,8) -ge 3){throw 'Saved too late for the directory test'}
        if([BitConverter]::ToUInt32($media,8) -lt 6 -or [BitConverter]::ToUInt32($media,12) -lt 225872){throw 'Graphics files missing'}
        $tga=[IO.File]::ReadAllBytes("$work/cold$last.tga")
        $blue=$false
        for($i=18;$i+3 -lt $tga.Length;$i+=4){
            if($tga[$i] -gt $tga[$i+2]+32){$blue=$true;break}
        }
        if(!$blue){throw 'Expected blue pixels in the first logo'}
    }
    if(![BitConverter]::ToUInt32($audio,4)){throw 'Audio callback'}
    $results|ConvertTo-Json|Set-Content hashes.json
    if(!$InstructionBatches){
        & "$PSScriptRoot/build.ps1" -PollTest
        & $run --new-project poll.chimeraProject "$dir/poll_test.chimeraCore" --file "xbla=$Package" --file "boot=$dir/boot.img" --movie movie.txt
        & $run --project poll.chimeraProject "$dir/poll_test.chimeraCore" --files $dir --files $files --frames 1 --dump CPU=poll.cpu
        $poll=[IO.File]::ReadAllBytes("$work/poll.cpu")
        if($poll[4] -or [BitConverter]::ToUInt64($poll,16) -ne 4031){throw "Poll/notification test failed ($($poll[4]))"}
        'PASS VMX audio operations, mesh depth and shadows, tiled textures, scanout, tiled resolve, display poll, pending interrupt, local P1 profile, offline permissions and notifications'
    }
    'PASS CPU, GPU, video, audio, media, state payload and P1'
} finally {Pop-Location}
