param([string]$Folder)
$ErrorActionPreference='Stop'
if(!$Folder){
    $Folder=(Get-ChildItem "$PSScriptRoot/build/live/state" -Directory -Filter '20*'|Sort-Object Name|Select-Object -Last 1).FullName
}
$results=foreach($name in '01-save','02-before','03-load','04-next','05-second','06-handoff'){
    $file=Get-ChildItem -LiteralPath $Folder -Filter "$name-*.png"
    if(!$file -or $file.Count -ne 1 -or $file.BaseName -notmatch '-f(\d+)-t(\d+)-v(\d+)-a(\d+)-p(\d+)$'){
        throw "Missing or ambiguous capture $name"
    }
    [pscustomobject]@{Phase=$name;Frame=[int]$Matches[1];Tick=[int]$Matches[2];Video=[int]$Matches[3];Audio=[long]$Matches[4];Polls=[int]$Matches[5];Image=(Get-FileHash $file.FullName).Hash.Substring(0,12)}
}
$results|Format-Table
$save,$before,$load,$next=$results[0..3]
if($load.Tick -ne $save.Tick -or $load.Video -ne $save.Video -or $load.Polls -ne $save.Polls -or $load.Audio -ne $save.Audio){
    throw 'The guest counters did not return to their saved values'
}
if($next.Polls -ge $before.Polls -and $next.Video -ge $before.Video -and $before.Video -gt $save.Video+120){
    Write-Warning 'Only miniBox was restored. The next frame resumed the live ReXGlue timeline.'
    exit 1
}
Write-Output 'Compare the HUD in the captures before concluding that the game was restored.'
