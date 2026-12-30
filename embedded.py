"""Adapt a dedicated checkout after prepare.py. Re-run after updating the adapter."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1]).resolve()
here=Path(__file__).parent
sdk=root/'thirdparty/rexglue-sdk/src'
def replace(path,old,new):
    src=path.read_text(encoding='utf8')
    if new in src:return
    assert src.count(old)==1,(path,old)
    path.write_text(src.replace(old,new),encoding='utf8')
cm=root/'CMakeLists.txt'
if 'PRIVATE -shared)' in cm.read_text():replace(cm,'PRIVATE -shared)','PRIVATE -shared "LINKER:/MAP:Daytona12.map")')
if '# Daytona embedded runtime' not in cm.read_text():
    with cm.open('a') as f:f.write("""
# Daytona embedded runtime. Preserve the generated object list and build
# settings of the SDK, but link a DLL with DLL CRT startup on Windows.
target_sources(daytona PRIVATE src/Daytona12.cpp)
target_link_options(daytona PRIVATE -shared "LINKER:/MAP:Daytona12.map")
target_link_libraries(daytona PRIVATE crypt32)
set_target_properties(daytona PROPERTIES OUTPUT_NAME Daytona12 SUFFIX ".dll")
""")
for item in ['Daytona12.cpp','slot.hpp']:
    dst=root/'src'/item
    if not dst.exists() or (here/item).read_bytes()!=dst.read_bytes():shutil.copyfile(here/item,dst)
entry=sdk/'ui/windowed_app_main_sdl.cpp'
if 'EmbeddedDaytonaMain' not in entry.read_text():
    with entry.open('a') as f:f.write(r'''
int EmbeddedDaytonaMain(std::string root) {
    std::string name="Daytona12",arg="--data_root="+root;
    char* argv[]={name.data(),arg.data(),nullptr};
    return RunWindowedApp(2,argv);
}
''')
replace(root/'src/main.cpp','        FinishUpdate();','        // No executable updater in the embedded build.')
replace(root/'src/dt_prepare.cpp','    UseParentConsole();','    // The host owns the console.')
replace(sdk/'ui/window_sdl.cpp','  if (!SDL_getenv("DT_CHIMERA")) SDL_ShowWindow(sdl_window_);','  // Only Chimera presents frames.')
exitcpp=sdk/'core/process_exit.cpp'
replace(exitcpp,'  if (g_watching.exchange(true)) {','  return; // No process watchdog in a DLL.\n  if (g_watching.exchange(true)) {')
replace(exitcpp,'  HurryAllThreads();\n  EndNow(exit_code);','  // Never end the enclosing application.\n  ::ExitThread(static_cast<DWORD>(exit_code));')
bridge=(here/'bridge.cpp').read_text()
bridge=bridge[:bridge.index('template<class T>')]+'''template<class T> T* section(const wchar_t* name) {
    return static_cast<T*>(daytona_local(name));
}
'''+bridge[bridge.index('Frame* frame()'):]
bridge=bridge[:bridge.index('bool ChimeraClosing()')]+'''bool ChimeraClosing(){return false;}
'''
bridge='extern "C" void* daytona_local(const wchar_t*);\nextern "C" bool daytona_import(const void*,unsigned long long);\n'+bridge
if (root/'src/chimera_bridge.cpp').read_text()!=bridge:(root/'src/chimera_bridge.cpp').write_text(bridge)
cp=(here/'checkpoint.h').read_text()
cp=cp.replace('incoming.active==temp.active && authRace(incoming,true);','''temp.active!=0 && ((incoming.active==temp.active && authRace(incoming,true))
        || daytona_import(&incoming,sizeof incoming));''')
if (root/'src/checkpoint.h').read_text()!=cp:(root/'src/checkpoint.h').write_text(cp)

replace(sdk/'core/filesystem_win.cpp','''  wchar_t* path;
  auto error = _get_wpgmptr(&path);
  return !error ? std::filesystem::path(path) : std::filesystem::path();''','''  wchar_t path[32768];
  DWORD n=GetModuleFileNameW(nullptr,path,32768);
  return n && n<32768 ? std::filesystem::path(path) : std::filesystem::path();''')
