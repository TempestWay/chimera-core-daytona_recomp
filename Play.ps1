param([Parameter(Mandatory)][string]$Package,
      [string]$Runtime="$PSScriptRoot/../daytona-source/out/build/win-amd64-release/daytona.exe",
      [string]$Core='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\cores\daytona_recomp.chimeraCore',
      [switch]$RaceTest,
      [switch]$StateTest,[switch]$FinishTest)
if($RaceTest -and $StateTest){throw 'Select one test only'}
$ErrorActionPreference='Stop'
$ch='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)'
$Package=(Resolve-Path -LiteralPath $Package).Path
$Runtime=(Resolve-Path -LiteralPath $Runtime).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
if((Get-FileHash -LiteralPath $Package).Hash -ne 'DB2381451A15A4E537154712213A0309E9DDC33D20BDC03421D80C9939893CEF'){throw 'Expected original World XBLA 58410B1D'}
$base=New-Item -ItemType Directory -Force "$PSScriptRoot/build/live"
$session=New-Item -ItemType Directory -Force "$base/$(if($RaceTest){'test'}elseif($StateTest){'state'}else{'play'})"
$rom=Join-Path $session.FullName '58410B1D.xbla'
if(!(Test-Path $rom)){Copy-Item -LiteralPath $Package -Destination $rom}
if((Get-FileHash $rom).Hash -ne (Get-FileHash $Package).Hash){throw 'Wrong local copy'}
$root=New-Item -ItemType Directory -Force "$session/runtime"
$project="$session/Daytona-$((Get-FileHash $Core).Hash.Substring(0,8)).chimeraProject"
if(!(Test-Path $project)){
    & "$ch/bin/chimera-run.exe" --new-project $project $Core --file "xbla=$rom"
    if($LASTEXITCODE){throw 'Project creation failed'}
}
$script="$PSScriptRoot/bridge.lua"
$style='Normal'
if($RaceTest -or $StateTest){
    $output=New-Item -ItemType Directory "$session/$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
    $script="$output/race.lua"
    $scenario=if($StateTest){'state.lua'}else{'race.lua'}
    (Get-Content "$PSScriptRoot/$scenario" -Raw).Replace('@OUT@',$output.FullName.Replace('\','/')) |Set-Content $script -Encoding ascii
    if($FinishTest){"autoCloseState=true"|Add-Content $script -Encoding ascii}
    Get-Content "$PSScriptRoot/bridge.lua" | Add-Content $script -Encoding ascii
    if($RaceTest){$style='Hidden'}
    Write-Output $output.FullName
}
$mm=[IO.MemoryMappedFiles.MemoryMappedFile]
$video=$mm::CreateNew('DaytonaChimera12AV',954436)
$pad=$mm::CreateNew('DaytonaChimera12Pad',32)
$maps=@(
    $mm::CreateNew('DaytonaChimera12Race',73776)
    $mm::CreateNew('DaytonaChimera12Load',73776)
    $mm::CreateNew('DaytonaChimera12Sync',16)
    $mm::CreateNew('DaytonaChimera12Request',4)
)
$view=$pad.CreateViewAccessor()
$av=$video.CreateViewAccessor()
$stop=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,'DaytonaChimera12Stop')
$gameProcess=$null
try {
    $env:RECOMP_NO_BOXES='1'
    $env:DT_PLUME_WINDOW='0'
    $env:DT_AUTOPILOT='0'
    $env:DT_CHIMERA='1'
    $prepare=Start-Process $Runtime -WorkingDirectory $root.FullName -ArgumentList "--prepare --game=`"$rom`" --data_root=`"$root`"" -PassThru -Wait -WindowStyle Hidden
    if($prepare.ExitCode){throw "XBLA preparation failed $($prepare.ExitCode)"}
    $ini="$root/daytona.ini"
    if((Test-Path $ini) -and !(Test-Path "$root/initialized")){
        (Get-Content $ini -Raw).Replace('resolution = 1920x1080','resolution = 640x360').Replace('startup_hint = true','startup_hint = false')|Set-Content $ini -Encoding ascii
        '1'|Set-Content "$root/initialized"
    }
    $gameProcess=Start-Process $Runtime -WorkingDirectory $root.FullName -ArgumentList "--data_root=`"$root`"" -WindowStyle Hidden -PassThru
    $app=Start-Process "$ch/chimera.exe" -WorkingDirectory $ch -ArgumentList "--project `"$project`" --core `"$Core`" --lua `"$script`"" -WindowStyle $style -PassThru
    "$($app.Id) $($gameProcess.Id)"|Set-Content "$session/pids.txt"
    if($RaceTest){
        $log=[IO.StreamWriter]::new("$output/frames.csv")
        $log.AutoFlush=$true
        $log.WriteLine('ms,tick,buttons,video,audio,peak,polls,echo')
        $watch=[Diagnostics.Stopwatch]::StartNew()
    }
    while(!$app.HasExited){
        if($gameProcess.HasExited){throw "ReXGlue exited $($gameProcess.ExitCode)"}
        if($RaceTest){
            $log.WriteLine( (@($watch.ElapsedMilliseconds,$view.ReadUInt32(4),$view.ReadUInt32(8),$view.ReadUInt32(16),$view.ReadUInt32(20),$view.ReadUInt32(24),$view.ReadUInt32(28),$av.ReadUInt32(12)) -join ',') )
            if($watch.Elapsed.TotalSeconds -gt 180){throw 'Race test timeout'}
        }
        Start-Sleep -Milliseconds $(if($RaceTest){40}else{500})
    }
} finally {
    if($RaceTest -and $log){$log.Dispose()}
    if($gameProcess -and !$gameProcess.HasExited){
        $null=$stop.Set()
        if(!$gameProcess.WaitForExit(4000)){Stop-Process -InputObject $gameProcess}
    }
    if(($RaceTest -or $FinishTest) -and $app -and !$app.HasExited){Stop-Process -InputObject $app}
    $maps | ForEach-Object {$_.Dispose()};$stop.Dispose();$av.Dispose();$view.Dispose();$video.Dispose();$pad.Dispose()
}
