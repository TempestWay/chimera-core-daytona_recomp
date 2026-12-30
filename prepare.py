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

shutil.copyfile(Path(__file__).with_name("bridge.cpp"),root/"src/chimera_bridge.cpp")
patch("CMakeLists.txt","    src/dt_autopilot.cpp","    src/chimera_bridge.cpp\n    src/dt_autopilot.cpp")
plume="src/dt_plume.cpp"
patch(plume,"const bool report = (g_capture_resolve","const bool report = true || (g_capture_resolve")
patch(plume,"// The resolve path wants this frame's pixels CPU-side,", """daytona_picture(pixels,g_frame_w,g_frame_h);
    // The resolve path wants this frame's pixels CPU-side,""")
patch(plume,'#include "dt_plume.h"','#include "dt_plume.h"\nextern "C" void daytona_picture(const uint8_t*,unsigned,unsigned);')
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
