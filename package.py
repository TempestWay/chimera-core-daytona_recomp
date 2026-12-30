import json, subprocess
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

def rev(folder):
    return subprocess.check_output(['git','-C',folder,'rev-parse','HEAD'],text=True).strip()

url='https://github.com/TempestWay/chimera-core-daytona_recomp'
version='0.2.0-dev-'+rev('.')[:8]
buttons='Up Down Left Right A B X Y LB RB Start Back LT RT'.split()
config=dict(coreName='daytona_recomp',kind='game',systemId='DAYTONA',
    systemNames={'DAYTONA':'Daytona USA XBLA (ReXGlue bridge)'},
    author='TempestWay',url=url,version=version,runsOn=['windows-x86_64'],
    romFile='rom',deterministic=False,memoryLayoutMiB=[32,4,32,4,320],
    video=dict(drawEveryFrame=True,width=960,height=540,vsyncNumerator=60,
               vsyncDenominator=1,getBgra='GetVideoBgra'),
    audio=dict(samplesPerFrame=800,channels=2,rate=48000,get='GetAudio'),
    input=dict(name='Xbox 360',buttons=['P1 '+b for b in buttons],
               axes=[dict(name='P1 Steering',min=-32767,max=32767,neutral=0,header='LX')],
               mnemonics=dict(zip(buttons,'UDLRABXYpqSblr'))),settings=[],firmware=[])
with ZipFile('build/daytona_recomp.chimeraCore','w',ZIP_DEFLATED) as z:
    z.write('build/core.wbx','core.wbx')
    z.writestr('waterbox.config',json.dumps(config))
    z.writestr('build.json',json.dumps(dict(version=version,source=dict(commit=rev('.'),origin=url,dirty=False),
        guestKit=dict(name='miniBox',commit=rev('kit')),upstream=dict(name='daytona_recomp',pin=rev('upstream')))))
    z.writestr('file_slots.json',json.dumps(dict(slots=[dict(id='xbla',title='pkg',min=1,max=1,formats=[],help='hint')])))
    z.writestr('languages/en.json',json.dumps(dict(texts=dict(pkg='Daytona USA XBLA',hint='Original LIVE package 58410B1D. Use Play.ps1 to launch ReXGlue.'))))
    z.writestr('LICENSES.md','\n\n'.join(Path(p).read_text() for p in
        ['LICENSE','upstream/LICENSE','upstream/THIRD-PARTY-NOTICES.txt','kit/LICENSE','kit/NOTICE','/usr/share/doc/fonts-dejavu-core/copyright']))
