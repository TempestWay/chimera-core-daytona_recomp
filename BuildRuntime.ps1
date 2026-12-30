# PowerShell 7, Windows x64, Visual Studio 2022 Build Tools, LLVM and Python.
param([Parameter(Mandatory)][string]$Package,
      [string]$Source="$PSScriptRoot/../daytona-source",
      [string]$Python='python')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$Package=(Resolve-Path -LiteralPath $Package).Path
if ((Get-FileHash $Package).Hash -ne 'DB2381451A15A4E537154712213A0309E9DDC33D20BDC03421D80C9939893CEF'){throw 'Expected original World LIVE package'}
$pin='d7288bb540ec604c62392ad9ced70b6e73408ab9'
if(!(Test-Path $Source)){
    git init $Source
    git -C $Source remote add origin https://github.com/springah/daytona_recomp.git
    git -C $Source fetch --depth 1 origin $pin
    git -C $Source checkout --detach FETCH_HEAD
}
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products '*' -version '[17.0,18.0)' -latest -property installationPath
if(!$vs){throw 'Visual Studio 2022 Build Tools required'}
Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=amd64 -host_arch=amd64'|Out-Null
$env:Path="$vs\VC\Tools\Llvm\x64\bin;$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:Path"
Push-Location $Source
try {
    if ((git rev-parse HEAD) -ne $pin){throw 'Use a dedicated checkout at the pinned revision'}
    git -c core.longpaths=true submodule update --init --recursive --depth 1 --jobs 6
    $mp='thirdparty/rexglue-sdk/thirdparty/libmspack/cabextract/mspack'
    # Git on Windows can check out symlinks as one-line text files.
    Get-ChildItem $mp -File | Where-Object Length -lt 180 | ForEach-Object {
        $link=(Get-Content $_.FullName -Raw).Trim()
        if($link -match '^\.\./\.\./libmspack/mspack/[A-Za-z0-9_.]+$'){
            Copy-Item -LiteralPath (Join-Path $mp $link) -Destination $_.FullName -Force
        }
    }
    & $Python scripts/extract_game.py $Package
    & $Python "$PSScriptRoot/prepare.py" .
    & $Python "$PSScriptRoot/embedded.py" .
    cmake --preset win-amd64-release '-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG' '-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG'
    cmake --build out/build/win-amd64-release --target daytona_codegen -j 6
    cmake --preset win-amd64-release
    cmake --build out/build/win-amd64-release --target daytona -j 6
} finally {Pop-Location}
