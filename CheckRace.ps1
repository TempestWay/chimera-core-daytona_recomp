param([string]$Folder)
$ErrorActionPreference='Stop'
if(!$Folder){
    $Folder=(Get-ChildItem "$PSScriptRoot/build/live/test" -Directory -Filter '20*'|Sort-Object Name|Select-Object -Last 1).FullName
}
$rows=Import-Csv "$Folder/frames.csv"
foreach($buttons in 1024,16,8192,8196,8200,4096){
    if($rows.echo -notcontains "$buttons"){throw "Missing controller report $buttons"}
}
$drive=@($rows|Where-Object {([int]$_.echo -band 8192) -ne 0})
$first=$drive[0]
$last=$drive[-1]
$duration=([int]$last.ms-[int]$first.ms)/1000
$peak=($drive|Measure-Object peak -Maximum).Maximum
if($duration -lt 10 -or $peak -le 0 -or [int]$last.audio -le [int]$first.audio){throw 'Missing PCM or insufficient driving time'}
$fps=([int]$last.video-[int]$first.video)/$duration
if($fps -lt 1){throw 'Video stalled'}
if((Get-FileHash "$Folder/race-070.png").Hash -eq (Get-FileHash "$Folder/race-085.png").Hash){throw 'Identical screenshots'}
[pscustomobject]@{Folder=$Folder;ThrottleSeconds=$duration;GameFramesPerSecond=[Math]::Round($fps,2);PcmPeak=$peak;TestedButtons='Start, A, RT, Left, Right, LT'}
Write-Output 'Inspect race-070.png and race-085.png to confirm the car and HUD.'
