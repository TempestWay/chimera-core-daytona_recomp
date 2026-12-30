"""Apply only to a dedicated Chimera 414da0c9 source checkout."""
from pathlib import Path
import subprocess
assert subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip()=='414da0c9bec8a994f3ed41e0c2044f04c3d8afdb'
p=Path('source/engine/source/session.cpp')
s=p.read_text()
def change(old,new):
    global s
    assert s.count(old)==1,old
    s=s.replace(old,new)
change('struct ce_session\n{', 'struct Daytona12;\nstatic void dayFrame(Daytona12*,ce_session*,bool);\nstatic void dayClose(Daytona12*);\nstatic Daytona12* dayOpen(ce_session*,const char*,const char*);\nstruct ce_session\n{\n\tDaytona12 *daytona=nullptr;')
change('applyFreezes();\n\tt_framing', 'applyFreezes();\n\tif(daytona) dayFrame(daytona,this,false);\n\tt_framing')
change('if (stateLoaded != nullptr) stateLoaded();','if (stateLoaded != nullptr) stateLoaded();\n\tif(daytona) dayFrame(daytona,this,true);')
change('if (s->stateLoaded != nullptr) s->stateLoaded();','if (s->stateLoaded != nullptr) s->stateLoaded();\n\tif(s->daytona) dayFrame(s->daytona,s,true);')

pos=s.index('\n\treturn s;\n}',s.index('s->properties.load(table, domains);'))
s=s[:pos]+"""
    if(s->cfg.coreName=="daytona_recomp" && s->cfg.systemId=="DAYTONA" && !s->precompile)
        s->daytona=dayOpen(s,package_path,rom_path);
"""+s[pos:]
change('delete s;', 'if(s->daytona) dayClose(s->daytona);\n\tdelete s;')
p.write_text(s+'\n'+Path(__file__).with_name('host12.hpp').read_text())
