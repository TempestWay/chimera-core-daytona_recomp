$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$kit=(Resolve-Path "$PSScriptRoot/../../lp-kit").Path
$llvm="C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin"
$dir=New-Item -ItemType Directory -Force "$PSScriptRoot/../build/native"
Push-Location $dir
try {
    & "$llvm/clang.exe" --target=x86_64-linux-musl -ffreestanding -fno-pic -fno-stack-protector -mcmodel=large -mno-red-zone -O2 -fvisibility=hidden "-I$kit/extern/emulibc" -c "$PSScriptRoot/guest.c" -o guest.o
    & "$llvm/ld.lld.exe" -static --no-relax -T "$PSScriptRoot/mini.ld" guest.o -o core.wbx
    $buttons='Up Down Left Right A B X Y LB RB Start Back LT RT'.Split(' ')
    @{
        coreName='daytona_cpu_test';kind='game';systemId='DAYTONACPU'
        systemNames=@{DAYTONACPU='Daytona PPC instruction test'}
        author='TempestWay';version='0.0.1';runsOn=@('windows-x86_64')
        romFile='rom';deterministic=$false;memoryLayoutMiB=@(4,4,4,4,4)
        video=@{drawEveryFrame=$true;width=64;height=64;vsyncNumerator=60;vsyncDenominator=1;getBgra='GetVideoBgra'}
        audio=@{samplesPerFrame=800;channels=2;rate=48000;get='GetAudio'}
        input=@{name='Xbox 360';buttons=@($buttons|ForEach-Object {"P1 $_"})
            axes=@(@{name='P1 Steering';min=-32767;max=32767;neutral=0;header='LX'})}
        settings=@();firmware=@()
    }|ConvertTo-Json -Depth 8|Set-Content waterbox.config
    if(Test-Path daytona_cpu_test.chimeraCore){Remove-Item -LiteralPath daytona_cpu_test.chimeraCore}
    $zip=[IO.Compression.ZipFile]::Open("$dir/daytona_cpu_test.chimeraCore",'Create')
    try {foreach($name in 'core.wbx','waterbox.config'){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/$name",$name)
    }} finally {$zip.Dispose()}
} finally {Pop-Location}
