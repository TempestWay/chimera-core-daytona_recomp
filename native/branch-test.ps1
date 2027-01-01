# Compare two native TAStudio branch states with the same following inputs.
param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Boot,
    [Parameter(Mandatory)][string]$Core,
    [Parameter(Mandatory)][string]$First,
    [Parameter(Mandatory)][string]$Second,
    [Parameter(Mandatory)][string]$Movie,
    [ValidateRange(0,1000000)][int]$Start,
    [ValidateRange(1,600)][int]$Frames=60
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$package=(Resolve-Path -LiteralPath $Package).Path
$boot=(Resolve-Path -LiteralPath $Boot).Path
$core=(Resolve-Path -LiteralPath $Core).Path
$states=@((Resolve-Path -LiteralPath $First).Path,(Resolve-Path -LiteralPath $Second).Path)
if($states[0] -eq $states[1]){throw 'Choose two distinct branch files'}
$rows=@(Get-Content -LiteralPath $Movie)
if($Start+$Frames -gt $rows.Count){throw 'Missing subsequent input rows'}
$domains='CPU','RAM','Stack','Kernel','Heap','Physical','Pad','Scheduler','GPU','Ring','Media','Audio'
$work=New-Item -ItemType Directory "$PSScriptRoot/../build/native/branches-$([guid]::NewGuid())"
Push-Location $work
try {
    $work.FullName
    $rows[$Start..($Start+$Frames-1)]|Set-Content -Encoding ascii input.txt
    & $runner --new-project check.chimeraProject $Core --file "xbla=$package" --file "boot=$boot" --movie input.txt --settings '{"renderer":"vulkan-hw"}'
    $hashes=@{}
    foreach($i in 0,1){
        $opts=@('--project','check.chimeraProject',$core,'--gpu','--files',(Split-Path -LiteralPath $package),
            '--files',(Split-Path -LiteralPath $boot),'--state-file',$states[$i],'--frames',$Frames,
            '--save-state-file',"$($Frames-1)=$i.state")
        foreach($name in $domains){$opts+=@('--dump',"$name=$i.$name")}
        for($f=0;$f -lt $Frames;$f++){$opts+=@('--screenshot',"$f=$i.$f.tga")}
        & $runner @opts
        if([IO.File]::ReadAllBytes("$work/$i.CPU")[4]){throw "PPC fault for $i"}
        foreach($suffix in ($domains+@(0..($Frames-1)|ForEach-Object {"$_.tga"}))){
            $hash=(Get-FileHash "$i.$suffix").Hash
            if($i -and $hashes[$suffix] -ne $hash){throw "Mismatch in $suffix"}
            $hashes[$suffix]=$hash
        }
    }
    "PASS $Frames images and $($domains.Count) final domains"
    "Identical complete state files: $((Get-FileHash 0.state).Hash -eq (Get-FileHash 1.state).Hash)"
} finally {Pop-Location}
