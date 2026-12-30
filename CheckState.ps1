param([string]$Folder)
$ErrorActionPreference='Stop'
if(!$Folder){
    $Folder=(Get-ChildItem "$PSScriptRoot/build/live/state" -Directory -Filter '20*'|Sort-Object Name|Select-Object -Last 1).FullName
}
$results=foreach($name in '01-save','02-before','03-load','04-next','05-second','06-before2','07-load2','08-next2','09-second2','10-handoff'){
    $file=Get-ChildItem -LiteralPath $Folder -Filter "$name-*.png"
    if(!$file -or $file.Count -ne 1 -or $file.BaseName -notmatch '-f(\d+)-t(\d+)-v(\d+)-a(\d+)-p(\d+)-r(\d+)-id(\d+)-status(-?\d+)$'){
        throw "Missing or ambiguous capture $name"
    }
    [pscustomobject]@{Phase=$name;Frame=[int]$Matches[1];Tick=[int]$Matches[2];Video=[int]$Matches[3];Audio=[long]$Matches[4];Polls=[int]$Matches[5];Race=[int]$Matches[6];Request=[int]$Matches[7];Status=[int]$Matches[8];Image=(Get-FileHash $file.FullName).Hash.Substring(0,12)}
}
$results|Format-Table
$save=$results[0]
if(!$save.Video -or $save.Race -ne $save.Video){throw 'Unsynchronized save'}
foreach($i in 1,5){
    $before,$load,$next,$later=$results[$i..($i+3)]
    foreach($field in 'Frame','Tick','Video','Polls','Audio','Race'){
        if($load.$field -ne $save.$field){throw "Failed to restore $field at $($load.Phase)"}
    }
    if($before.Video -lt $save.Video+120 -or $next.Status -ne 1 -or $next.Request -ne $before.Request+1 -or
       $next.Race -ne $next.Video -or $next.Race -lt $save.Race -or $next.Race -gt $save.Race+5 -or
       $later.Race -le $next.Race -or $later.Audio -le $next.Audio -or $later.Polls -le $next.Polls){
        throw "Runtime acknowledgement or progress check failed at $($next.Phase)"
    }
}
if($results[9].Request -ne $save.Request+2 -or $results[9].Status -ne 1 -or $results[9].Race -le $results[8].Race){
    throw 'Unexpected loads or stalled simulation before handoff'
}
if($results[4].Image -eq $results[8].Image){throw 'Identical braking and acceleration captures'}
Write-Output 'Both loads acknowledged. Check the race HUD and position in the captures.'
