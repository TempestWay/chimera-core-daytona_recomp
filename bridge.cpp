// Local Daytona runtime. The game window and the Chimera core share no pointers.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <bit>
#include <atomic>

namespace {
constexpr unsigned W=640,H=360,N=8192;
struct Frame {
    volatile LONG sequence;
    uint32_t polls;
    volatile LONG audio;
    uint32_t pad;
    uint32_t reserved[12];
    int16_t pcm[N][2];
    uint32_t pixels[H][W];
    volatile LONG end;
};
static_assert(sizeof(Frame)==954436);
struct Input {
    uint32_t magic, tick, buttons;
    int32_t steer;
    uint32_t video, audio, peak, polls;
};
template<class T> T* section(const wchar_t *name) {
    HANDLE h=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(T),name);
    if(!h) return nullptr;
    auto *p=static_cast<T*>(MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(T)));
    CloseHandle(h);
    return p;
}
Frame* frame() {
    static auto* p=section<Frame>(L"DaytonaChimera12AV");
    return p;
}
std::atomic<uint32_t> polls{},keys{};
}

#include "checkpoint.h"
extern "C" void daytona_picture(const uint8_t* rgba,unsigned w,unsigned h,unsigned stride) {
    auto *p=frame();
    if(!p || !w || !h) return;
    LONG& seq=pictureNumber;
    InterlockedExchange(&p->sequence,++seq);
    p->polls=polls.load();
    p->pad=keys.load();
    for(unsigned y=0;y<H;y++){
        const auto* row=(const uint32_t*)rgba+((2*y+1)*h/(2*H))*stride;
        if(w==W*2) {
            for(unsigned x=0;x<W;x++) p->pixels[y][x]=row[2*x+1]|0xff000000;
        } else {
            for(unsigned x=0;x<W;x++) p->pixels[y][x]=row[(2*x+1)*w/(2*W)]|0xff000000;
        }
    }
    InterlockedExchange(&p->end,seq);
}

extern "C" void daytona_sound(float* data,unsigned count) {
    auto *p=frame();
    if(!p) return;
    uint32_t at=p->audio;
    for(unsigned i=0;i<count;i++) {
        float v=data[i];
        p->pcm[(at+i/2)%N][i%2]=std::isfinite(v)?int16_t(std::clamp(v,-1.f,1.f)*32767.f):0;
        data[i]=0; // Only Chimera plays the mix.
    }
    InterlockedExchange(&p->audio,at+count/2);
}

extern "C" void daytona_pad(uint8_t* dest) {
    static volatile Input* p=section<Input>(L"DaytonaChimera12Pad");
    static uint32_t last=0;
    static ULONGLONG active=0;
    if(!p) return;
    if(p->tick!=last){last=p->tick;active=GetTickCount64();}
    bool live=p->magic==0x44545931 && GetTickCount64()-active<500;
    unsigned mask=live?p->buttons:0;
    int steer=live?std::clamp(int(p->steer),-32767,32767):0;
    keys=mask;
    constexpr uint16_t code[]={1,2,4,8,0x1000,0x2000,0x4000,0x8000,256,512,16,32};
    uint16_t btn=0;
    for(unsigned i=0;i<12;i++) if(mask&(1u<<i)) btn|=code[i];
    if(mask&12) steer=(((mask>>3)&1)*32767)-(((mask>>2)&1)*32767);
    uint32_t packet=std::byteswap(++polls);
    std::memset(dest,0,16);
    std::memcpy(dest,&packet,4);
    dest[4]=btn>>8;dest[5]=btn;dest[6]=(mask&4096)?255:0;dest[7]=(mask&8192)?255:0;
    dest[8]=uint16_t(steer)>>8;dest[9]=uint8_t(steer);
    dest[10]=(mask&1)?127:(mask&2)?128:0;
}

bool ChimeraClosing() {
    static HANDLE stop=OpenEventW(SYNCHRONIZE,FALSE,L"DaytonaChimera12Stop");
    return stop && WaitForSingleObject(stop,0)==WAIT_OBJECT_0;
}
