"""Apply integration to a local, pinned source checkout. No game data goes into git."""
from pathlib import Path
import shutil, sys
root=Path(sys.argv[1]).resolve()
def patch(name,old,new):
    path=root/name
    data=path.read_text(encoding="utf-8")
    if new in data: return
    if data.count(old)!=1: raise ValueError((name,old))
    path.write_text(data.replace(old,new),encoding="utf-8")

bridge=Path(__file__).with_name("bridge.cpp")
dst=root/"src/chimera_bridge.cpp"
if not dst.exists() or dst.read_bytes()!=bridge.read_bytes():
    shutil.copyfile(bridge,dst)
patch("thirdparty/rexglue-sdk/src/audio/CMakeLists.txt","    audio_driver.cpp","    \"${CMAKE_CURRENT_SOURCE_DIR}/../../../../src/chimera_bridge.cpp\"\n    audio_driver.cpp")
plume="src/dt_plume.cpp"
patch(plume,"const bool report = (g_capture_resolve","const bool report = true || (g_capture_resolve")
patch(plume,"// The resolve path wants this frame's pixels CPU-side,", """// Published at Swap, after the HUD.
    // The resolve path wants this frame's pixels CPU-side,""")
patch(plume,'#include "dt_plume.h"','#include "dt_plume.h"\nextern "C" void daytona_picture(const uint8_t*,unsigned,unsigned,unsigned);')
stubs="src/stubs.cpp"
patch(stubs,'#include "dt_guest_mem.h"','#include "dt_guest_mem.h"\nextern "C" void daytona_pad(uint8_t*);')
patch(stubs,"dt_autopilot::AfterGetState(base, user, ctx.r3.u32, state_ea);","""if(user==0 && dt_guest_mem::Readable(state_ea,16)) {
        daytona_pad(base+state_ea);
        ctx.r3.u32=0;
    }""")
audio="thirdparty/rexglue-sdk/src/audio/sdl/sdl_audio_driver.cpp"
patch(audio,"if (obtained_spec.channels == 2) {","{ // always mix stereo for Chimera")
patch(audio,"namespace rex::audio::sdl {",'extern "C" void daytona_sound(float*,unsigned);\nnamespace rex::audio::sdl {')
patch(audio,"""      if (!SDL_PutAudioStreamData(stream, data, len)) {
        REXAPU_ERROR("SDL_PutAudioStreamData() failed: ""","""      daytona_sound(data,sample_count);
      if (!SDL_PutAudioStreamData(stream, data, len)) {
        REXAPU_ERROR("SDL_PutAudioStreamData() failed: """)


# Generate the SDK discovery file before codegen so CLI and game share the same build.
import re
template=root/"thirdparty/rexglue-sdk/resources/templates/init/rexglue_cmake.inja"
cm=re.sub(r'{{ cmake_var\("(\w+)"\) }}',r'${\1}',template.read_text())
cm=cm.replace('{{ entrypoint_out_dir }}','generated/default').replace('{{ sdk_version }}','0.9.3').replace('{{ names.snake_case }}','daytona')
assert '{{' not in cm
(root/"generated").mkdir(exist_ok=True)
helper=root/"generated/rexglue.cmake"
if not helper.exists() or helper.read_text()!=cm: helper.write_text(cm)
window="thirdparty/rexglue-sdk/src/ui/window_sdl.cpp"
if "// Only Chimera presents frames." not in (root/window).read_text(encoding="utf8"):
    patch(window,"  SDL_ShowWindow(sdl_window_);",
      '  if (!SDL_getenv("DT_CHIMERA")) SDL_ShowWindow(sdl_window_);')
patch("src/main.cpp","    void ArmQuitAfter() {","""    void ArmQuitAfter() {
        if (!quit_after_armed_ && std::getenv("DT_CHIMERA")) {
            SDL_AddTimer(200, [](void* app, SDL_TimerID, Uint32 period) -> Uint32 {

                if(!::ChimeraClosing()) return period;
                static_cast<DaytonaApp*>(app)->RequestQuit("Chimera closed");
                return 0;
            },this);
        }""")
patch("src/main.cpp",'#include "dt_plume.h"','#include "dt_plume.h"\nbool ChimeraClosing();')
# A game frame can have several resolves (track, mirror, HUD). Only Swap is complete.
patch(plume,"    // Between two guest frames: the one moment the frame target can change","""    if (g_readback && g_frame_index) {
        if (const auto *data=static_cast<const uint8_t*>(g_readback->map())) {
            daytona_picture(data,g_frame_w,g_frame_h,g_readback_row);
            g_readback->unmap();
        }
    }
    // Between two guest frames: the one moment the frame target can change""")


shutil.copyfile(Path(__file__).with_name("checkpoint.h"),root/"src/checkpoint.h")
patch("src/dt_fps_blend.cpp","REX_HOOK_RAW(sub_8219B320) {",'''extern "C" void daytona_checkpoint(uint8_t*);
REX_HOOK_RAW(sub_8219B320) {
    daytona_checkpoint(base);''')
