# Local inputs only. Expects one Chimera input log line per frame.
param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Boot,
    [Parameter(Mandatory)][string]$Movie,
    [Parameter(Mandatory)][string]$Core,
    [int]$Resume=4500,[int]$End=4676,[switch]$Vulkan,[switch]$Benchmark
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Package=(Resolve-Path -LiteralPath $Package).Path
$Boot=(Resolve-Path -LiteralPath $Boot).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$zip=[IO.Compression.ZipFile]::OpenRead($Core)
try {
    $reader=[IO.StreamReader]::new($zip.GetEntry("waterbox.config").Open())
    try {$hasRenderer=(($reader.ReadToEnd()|ConvertFrom-Json).settings.name -contains "renderer")}
    finally {$reader.Dispose()}
} finally {$zip.Dispose()}
if($Vulkan -and !$hasRenderer){throw "Vulkan build required"}
$inputRows=Get-Content -LiteralPath $Movie
if($Resume -lt 1 -or $Resume -ge $End -or $End -gt $inputRows.Count){throw 'Invalid frame range'}
$renderer=if($Vulkan){'vulkan-hw'}else{'software'}
$gpu=if($Vulkan){'--gpu'}
$dir=New-Item -ItemType Directory "$PSScriptRoot/../build/native/race-$([guid]::NewGuid())"
Push-Location $dir
try {
    $dir.FullName
    foreach($start in 0,$Resume){
        $count=$End-$start
        $inputRows[$start..($End-1)]|Set-Content "$start.txt" -Encoding ascii
        $settings=@()
        if($hasRenderer){$settings=@('--settings',(@{renderer=$renderer}|ConvertTo-Json -Compress))}
        & $runner --new-project "$start.chimeraProject" $Core --file "xbla=$Package" --file "boot=$Boot" --movie "$start.txt" @settings
        $opts=@('--project',"$start.chimeraProject",$Core,'--files',(Split-Path -LiteralPath $Package),
            '--files',(Split-Path -LiteralPath $Boot),'--frames',$count)
        if($gpu){$opts+=$gpu}
        if(!$start){$opts+=@('--save-state-file',"$($Resume-1)=resume.state")}
        else{$opts+=@('--state-file','resume.state')}
        $opts+=@('--save-state-file',"$($count-1)=$start.state")
        foreach($i in ([Math]::Max($Resume,$End-60))..($End-1)){
            $opts+=@('--screenshot',"$($i-$start)=$start-$i.tga")
        }
        foreach($domain in 'CPU','GPU','Audio','Pad','Media','Scheduler'){
            $opts+=@('--dump',"$domain=$start.$domain")
        }
        & $runner @opts
        if([IO.File]::ReadAllBytes("$dir/$start.CPU")[4]){throw 'PPC fault'}
        # Skip the frame label, which is relative to each run.
        $bytes=[IO.File]::ReadAllBytes("$dir/$start.state")
        $tag=21+[BitConverter]::ToUInt32($bytes,12)
        $off=$tag+[BitConverter]::ToUInt32($bytes,$tag-4)
        if([BitConverter]::ToUInt32($bytes,$off) -ne 0xfd2fb528u){throw 'Unknown state format'}
        $sha=[Security.Cryptography.SHA256]::Create()
        try{$hash=[Convert]::ToHexString($sha.ComputeHash($bytes,$off,$bytes.Length-$off))}
        finally{$sha.Dispose()}
        if(!$start){$first=$hash}
    }
    $suffixes=foreach($domain in 'CPU','GPU','Audio','Pad','Media','Scheduler'){".$domain"}
    foreach($i in ([Math]::Max($Resume,$End-60))..($End-1)){$suffixes+="-$i.tga"}
    foreach($suffix in $suffixes){
        if((Get-FileHash "0$suffix").Hash -ne (Get-FileHash "$Resume$suffix").Hash){throw "Mismatch in $suffix"}
    }
    if($first -ne $hash){throw "State payload mismatch $first / $hash"}
    "PASS $Resume..$($End-1), payload $hash"
    if($Benchmark){
        # Time a separate process without intermediate captures or state compression.
        $timed=@('--project',"$Resume.chimeraProject",$Core,'--files',(Split-Path -LiteralPath $Package),
            '--files',(Split-Path -LiteralPath $Boot),'--state-file','resume.state','--frames',$count,
            '--screenshot',"$($count-1)=timed.tga",'--dump','CPU=timed.cpu')
        if($gpu){$timed+=$gpu}
        $timer=[Diagnostics.Stopwatch]::StartNew()
        & $runner @timed
        $timer.Stop()
        if((Get-FileHash timed.tga).Hash -ne (Get-FileHash "0-$($End-1).tga").Hash -or
           (Get-FileHash timed.cpu).Hash -ne (Get-FileHash 0.CPU).Hash){throw 'Timed replay diverged'}
        '{0} {1} frames in {2:F2} s ({3:F2} fps including startup and restore)' -f $renderer,$count,$timer.Elapsed.TotalSeconds,($count/$timer.Elapsed.TotalSeconds)
    }
} finally {Pop-Location}
