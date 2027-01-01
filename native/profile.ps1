# A profile only contains counts. Do not share the generated header or core.
param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Movie,
    [int]$Skip=3001,[int]$Frames=24,
    [string]$Python='python',[string]$Dxc='dxc'
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$package=(Resolve-Path -LiteralPath $Package).Path
$rows=@(Get-Content -LiteralPath $Movie)
if($Skip -lt 1 -or $Frames -lt 1 -or $Skip+$Frames -gt $rows.Count){throw 'Invalid profile range'}
& "$PSScriptRoot/build.ps1" -Interactive -Vulkan -CollectProfile -Python $Python -Dxc $Dxc
$base=(Resolve-Path "$PSScriptRoot/../build/native").Path
$dir=New-Item -ItemType Directory "$base/profile-$([guid]::NewGuid())"
Push-Location $dir
try {
    $core='daytona_recomp.chimeraCore'
    Copy-Item -LiteralPath "$base/$core" -Destination .
    foreach($start in 0,$Skip){
        $count=if($start){$Frames}else{$Skip}
        $rows[$start..($start+$count-1)]|Set-Content "$start.txt" -Encoding ascii
        & $runner --new-project "$start.chimeraProject" $core --file "xbla=$package" --file "boot=$base/boot.img" --movie "$start.txt"
        $opts=if($start){'--state-file';'start.state'}else{'--save-state-file';"$($Skip-1)=start.state"}
        & $runner --project "$start.chimeraProject" $core --files $base --files (Split-Path -LiteralPath $package) --gpu --frames $count @opts --dump "Freq=$start.bin" --dump "CPU=$start.cpu"
        if([IO.File]::ReadAllBytes("$dir/$start.cpu")[4]){throw "CPU fault after $($start+$count) frames"}
    }
    # Counters live in miniBox memory and are restored with the rest of the state.
    @'
from array import array
from pathlib import Path
import sys
before, after = (array("I", Path(f"{n}.bin").read_bytes()) for n in ("0", sys.argv[1]))
if len(before) != 0x180000 or len(after) != len(before):
    raise SystemExit("Missing Freq dump")
delta = array("I", (b-a for a,b in zip(before, after)))
if not any(delta):
    raise SystemExit("No instructions counted")
Path("race.bin").write_bytes(delta.tobytes())
'@ | & $Python - $Skip
    "Profile saved to $dir/race.bin"
} finally {Pop-Location}
