param([ValidateRange(0,1048576)][int]$Steps=0,[switch]$Probe,[switch]$Interactive,[switch]$PollTest,
    [switch]$Vulkan,[switch]$CollectProfile,[string]$Profile,[ValidateRange(1,8192)][int]$Sites=2400,[string]$Python="python",[string]$Dxc="dxc")
if($Vulkan -and !$Interactive){throw 'Use -Interactive with -Vulkan'}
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
if($Profile){
    if($CollectProfile -or !$Interactive){throw 'Use -Profile with -Interactive and without -CollectProfile'}
    $Profile=(Resolve-Path -LiteralPath $Profile).Path
}
Push-Location $dir
try {
    $extra=@()
    $settings=@()
    if($Vulkan){
        $gen=New-Item -ItemType Directory -Force vkgen
        & $Python "$kit/source/vk/gen-vk-bridge.py" "$kit/extern/vulkan-headers/registry/vk.xml" "$kit/source/vk/vk-entry-points.txt" $gen.FullName
        & $Dxc -HV 2018 -spirv -T cs_6_0 -E main -Gis -O3 -Fo vkgen/mesh.spv "$PSScriptRoot/mesh.hlsl"
        $b=[IO.File]::ReadAllBytes("$gen/mesh.spv")
        $w=[uint32[]]::new($b.Length/4)
        [Buffer]::BlockCopy($b,0,$w,0,$b.Length)
        ('static const uint32_t mesh_spv[]={'+($w -join ',')+'};')|Set-Content vkgen/mesh_spv.h -Encoding ascii
        $extra=@('-DDAYTONA_VULKAN',"-I$kit/source/vk","-I$kit/extern/vulkan-headers/include","-I$gen","-I$PSScriptRoot/vk_libc")
        $settings=@(@{name='renderer';display='rendererLabel';type='enum';options=@('vulkan-hw','software');default='vulkan-hw';description='rendererInfo'})
        $displayName='Daytona USA XBLA (native, Vulkan test)'
    }
    if($CollectProfile){$extra+='-DDAYTONA_PROFILE'}
    if($Profile){
        & $Python "$PSScriptRoot/blocks.py" boot.img $Profile $Sites blocks.h
        if($LASTEXITCODE){throw 'Block generation failed'}
        $extra+=@('-DDAYTONA_BLOCKS',"-I$dir")
    }
    & "$llvm/clang.exe" --target=x86_64-linux-musl -ffreestanding "-DSTEPS=$Steps" -fpie -fno-stack-protector -mcmodel=small -mno-red-zone -O2 -fvisibility=hidden "-I$kit/extern/emulibc" "-I$kit/extern/jsmn" @extra -c "$PSScriptRoot/$source" -o guest.o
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
        settings=$settings;firmware=@()
    }|ConvertTo-Json -Depth 8|Set-Content waterbox.config
    @{slots=@(
        @{id='xbla';title='pkg';min=1;max=1;formats=@();help='live'}
        @{id='boot';title='bootImageLabel';min=1;max=1;formats=@('img');help='local'}
    )}|ConvertTo-Json -Depth 8|Set-Content file_slots.json
    # Chimera also localizes matching strings in file extensions and setting names.
    @{texts=@{pkg='Daytona USA World';bootImageLabel='Boot image (boot.img)';live='Original LIVE package 58410B1D';local='Local boot.img from the same XEX';rendererLabel='Renderer';rendererInfo='Experimental Vulkan mesh rendering or CPU rasterization. Keep the same setting for a movie.'}}|ConvertTo-Json|Set-Content en.json
    Get-Content "$kit/extern/jsmn/LICENSE"|Set-Content LICENSES.md
    if($Vulkan){Get-Content "$kit/LICENSE"|Add-Content LICENSES.md}
    $name=if($Probe){'probe.chimeraCore'}elseif($PollTest){'poll_test.chimeraCore'}else{"$coreName.chimeraCore"}
    if(Test-Path $name){Remove-Item -LiteralPath $name}
    $zip=[IO.Compression.ZipFile]::Open("$dir/$name",'Create')
    try {[void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/en.json","languages/en.json")
    foreach($name in 'core.wbx','waterbox.config','file_slots.json','LICENSES.md'){
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/$name",$name)
    }} finally {$zip.Dispose()}
} finally {Pop-Location}
