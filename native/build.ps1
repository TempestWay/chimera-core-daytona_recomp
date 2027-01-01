param([ValidateRange(0,1048576)][int]$Steps=0,[switch]$Probe,[switch]$Interactive,[switch]$PollTest)
if($PollTest -and ($Steps -or $Probe -or $Interactive)){throw 'PollTest needs a separate test build'}
$source=if($PollTest){'poll_test.c'}else{'guest.c'}
if($Interactive -and ($Probe -or $Steps)){throw 'Interactive builds require the frame clock'}
$coreName=if($Interactive){'daytona_recomp'}else{'daytona_cpu_test'}
$displayName=if($Interactive){'Daytona USA XBLA (native, experimental)'}else{'Daytona PPC instruction test'}
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$kit=(Resolve-Path "$PSScriptRoot/../../lp-kit").Path
$llvm="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin"
$dir=New-Item -ItemType Directory -Force "$PSScriptRoot/../build/native"
Push-Location $dir
try {
    & "$llvm/clang.exe" --target=x86_64-linux-musl -ffreestanding "-DSTEPS=$Steps" -fno-pic -fno-stack-protector -mcmodel=large -mno-red-zone -O2 -fvisibility=hidden "-I$kit/extern/emulibc" "-I$kit/extern/jsmn" -c "$PSScriptRoot/$source" -o guest.o
    & "$llvm/ld.lld.exe" -static --no-relax -T "$PSScriptRoot/mini.ld" guest.o -o core.wbx
    $buttons='Up Down Left Right A B X Y LB RB Start Back LT RT'.Split(' ')
    @{
        coreName=$coreName;kind='game';systemId='DAYTONACPU'
        systemNames=@{DAYTONACPU=$displayName}
        author='TempestWay';version='0.0.1';runsOn=@('windows-x86_64')
        romFile='rom';deterministic=$false;memoryLayoutMiB=@(4,4,4,4,4)
        video=@{drawEveryFrame=$true;width=960;height=540;vsyncNumerator=60;vsyncDenominator=1;getBgra='GetVideoBgra'}
        audio=@{samplesPerFrame=800;channels=2;rate=48000;get='GetAudio'}
        input=@{name='Xbox 360';buttons=@($buttons|ForEach-Object {"P1 $_"})
            axes=@(@{name='P1 Steering';min=-32767;max=32767;neutral=0;header='LX'})}
        settings=@();firmware=@()
    }|ConvertTo-Json -Depth 8|Set-Content waterbox.config
    @{slots=@(
        @{id='xbla';title='pkg';min=1;max=1;formats=@();help='live'}
        @{id='boot';title='img';min=1;max=1;formats=@('img');help='local'}
    )}|ConvertTo-Json -Depth 8|Set-Content file_slots.json
    @{texts=@{pkg='Daytona USA World';img='CPU image';live='Original LIVE package 58410B1D';local='Local boot.img from the same XEX'}}|ConvertTo-Json|Set-Content en.json
    Get-Content "$kit/extern/jsmn/LICENSE"|Set-Content LICENSES.md
    $name=if($Probe){'probe.chimeraCore'}elseif($PollTest){'poll_test.chimeraCore'}else{"$coreName.chimeraCore"}
    if(Test-Path $name){Remove-Item -LiteralPath $name}
    $zip=[IO.Compression.ZipFile]::Open("$dir/$name",'Create')
    try {[void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/en.json","languages/en.json")
    foreach($name in 'core.wbx','waterbox.config','file_slots.json','LICENSES.md'){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/$name",$name)
    }} finally {$zip.Dispose()}
} finally {Pop-Location}
