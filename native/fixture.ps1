$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$dir=New-Item -ItemType Directory -Force "$PSScriptRoot/../build/native"
Push-Location $dir
try {
$vs="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=amd64 -host_arch=amd64'|Out-Null
$env:Path="$vs\VC\Tools\Llvm\x64\bin;$env:Path"
$src=(Resolve-Path ../../../daytona-source).Path
$n=Get-Content "$src/out/build/win-amd64-release/build.ninja"
$flags=foreach($key in 'DEFINES','INCLUDES','FLAGS','LINK_LIBRARIES'){
$line=($n -match "^  $key = " |Where-Object {$_ -notmatch 'smol-v/source' -and $_ -notmatch '^  FLAGS = .*source=\.$'})[0]
(($line -split ' = ')[1] -split ' +')|Where-Object {$_ -notmatch 'plume|menu|smolv' }
}
$flags=$flags -join ' ' -replace '-Xlinker -Xlinker','-Xlinker'
Set-Content args.rsp ($flags.Replace("-Xlinker /WHOLEARCHIVE:",""))
clang++ -fuse-ld=lld -D_CRT_SECURE_NO_WARNINGS '@args.rsp' "$PSScriptRoot/fixture.cpp" -o fixture.exe
$xex="$src/extracted/default.xex"
if((Get-FileHash $xex -Algorithm SHA1).Hash -ne 'DC1542A916016138980DF77BF6AE84ACA94F2D58'){throw 'Wrong XEX'}
.\fixture.exe "$src\extracted" $xex
Get-FileHash boot.img
} finally {Pop-Location}
