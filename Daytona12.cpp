// Local Windows adapter for the dedicated Chimera 414da0c9 build.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstring>
#include <cstdint>
namespace fs=std::filesystem;
#include <thread>
#include "dt_prepare.h"
#include "slot.hpp"
int EmbeddedDaytonaMain(std::string root);
namespace {
struct Region {uint8_t *p;};
uint32_t word(const uint8_t* p,unsigned i=0){uint32_t v;memcpy(&v,p+4*i,4);return v;}
struct Session {
    fs::path root,dir;
    DiskSlot disk;
    Region av{local().av},pad{local().pad},race{local().race},load{local().load},sync{local().sync},request{local().request};
    std::ofstream log;
    std::vector<uint8_t> video=std::vector<uint8_t>(954436),snapshot=std::vector<uint8_t>(raceSize);
    struct Mark { uint32_t seq{}, mask{}; uint8_t tag[32]{}; };
    std::vector<Mark> history=std::vector<Mark>(4096);
    uint32_t replayEnd{};
    uint32_t tick{},lastSeq{},lastButtons{};
    bool f5{},f8{},wasFocused{},discardQueuedPicture{};
    unsigned notice{};
    uint32_t color{};
    ~Session()=default;
    bool open(const wchar_t* file){
        wchar_t exe[32768];
        DWORD n=GetModuleFileNameW(nullptr,exe,32768);
        if(!n || n>=32768)return false;
        root=fs::path(exe).parent_path();
        dir=root/L"Data"/L"Daytona";
        fs::create_directories(dir);
        disk.file=dir/L"Daytona-World-v3.state";
        log.open(dir/L"session.log",std::ios::app);
        log<<"embedded "<<GetCurrentProcessId()<<std::endl;
        static std::once_flag launch;
        std::call_once(launch,[&]{
            HMODULE module{};
            if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&daytona_local),&module))throw std::runtime_error("runtime module");
            _putenv_s("DT_PLUME_WINDOW","0");
            _putenv_s("DT_AUTOPILOT","0");
            _putenv_s("RECOMP_NO_BOXES","1");
            if(dt_prepare::Run(file,dir))throw std::runtime_error("XBLA preparation");
            std::thread([path=dir]{
                try {
                    auto code=EmbeddedDaytonaMain(path.u8string());
                    std::ofstream(path/L"session.log",std::ios::app)<<"runtime returned "<<code<<std::endl;
                } catch(...) {std::ofstream(path/L"session.log",std::ios::app)<<"runtime exception"<<std::endl;}
            }).detach();
        });
        return true;
    }
    bool focused(){
        DWORD pid=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        return pid==GetCurrentProcessId() && !GetWindow(GetForegroundWindow(),GW_OWNER)
            && !(GetAsyncKeyState(VK_CONTROL)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000);
    }
    bool key(int k){return (GetAsyncKeyState(k)&(wasFocused?0x8001:0x8000))!=0;}
    LONG value(unsigned i){return InterlockedCompareExchange(reinterpret_cast<LONG*>(sync.p)+i,0,0);}
    int action(uint8_t* state){
        bool active=focused(),save=active && key(VK_F5),restore=active && key(VK_F8);
        int k=save&&!f5?5:restore&&!f8?8:0;
        f5=save;f8=restore;wasFocused=active;
        if(!k)return 0;
        if(value(3)!=2 || !word(state,3)){
            color=0xffdf3948;notice=45;log<<"unavailable F"<<k<<std::endl;return 0;
        }
        return k;
    }
    void exchange(uint8_t* dst,const uint8_t* input,uint8_t* state,bool restored){
        auto& gate=local();
        std::unique_lock hold(gate.clock);
        auto arrived=[&]{return gate.parked;};
        if(!gate.parked && !gate.ready.wait_for(hold,std::chrono::milliseconds(25),arrived)) {
            if(restored){log<<"load without frame"<<std::endl;disk.imported=false;}
            return;
        }
        // Only the movie/core owns P1. Do not mix physical keys into replay.
        memcpy(pad.p,input,32);
        if(restored) {
            if(!word(state,3)||value(3)!=2){
                disk.imported=false;log<<"inactive load"<<std::endl;return;
            }
            LONG id=value(1)+1;
            memcpy(load.p,state,raceSize);
            bool fromFile=disk.imported;
            gate.pending=fromFile;
            if(gate.pending)memcpy(gate.expected,disk.data.data()+sizeof DiskSlot::header,raceSize);
            disk.imported=false;
            InterlockedExchange(reinterpret_cast<LONG*>(request.p),id);
            gate.command=2;
            gate.parked=false;
            gate.ready.notify_all();
            bool ok=gate.ready.wait_for(hold,std::chrono::milliseconds(250),arrived)
                && value(1)==id && value(2)==1 && uint32_t(value(0))==word(state,1)
                && !memcmp(state,race.p,raceSize);
            replayEnd=ok && !fromFile ? lastSeq : 0;
            discardQueuedPicture=ok;
            color=ok?0xff469aff:0xffdf3948;notice=45;
            log<<"restore "<<word(state,1)<<" ack "<<value(1)<<" result "<<value(2)<<" video "<<value(0)<<" verified "<<ok<<std::endl;
            // Keep the loaded picture until the movie requests another step.
            return;
        }
        gate.command=1;
        gate.parked=false;
        gate.ready.notify_all();
        if(!gate.ready.wait_for(hold,std::chrono::milliseconds(55),arrived))return;
        for(int retry=0;retry<4;retry++){
            auto seq=uint32_t(value(0));
            if(!seq)continue;
            memcpy(snapshot.data(),race.p,raceSize);
            memcpy(video.data(),av.p,954436);
            if(uint32_t(value(0))!=seq || word(snapshot.data(),1)!=seq || word(video.data())!=seq ||
               word(video.data()+954432)!=seq)continue;
            auto& m=history[seq%history.size()];
            auto* tag=snapshot.data()+raceSize-32;
            if(replayEnd && seq<=replayEnd && m.seq==seq) {
                if(m.mask!=word(video.data(),3) || memcmp(m.tag,tag,32)) {
                    log<<"replay divergence "<<seq<<" buttons "<<word(video.data(),3)<<" expected "<<m.mask<<std::endl;
                    replayEnd=0;
                } else if(seq==replayEnd || seq%300==0)log<<"replay match "<<seq<<std::endl;
            }
            m.seq=seq;m.mask=word(video.data(),3);memcpy(m.tag,tag,32);
            if(discardQueuedPicture){
                // The asynchronous renderer still has one pre-load scene.
                // Retain the loaded pixels for this swap, but advance audio,
                // input and the guest normally.
                memcpy(dst,video.data(),32832);
                memcpy(dst+954432,video.data()+954432,4);
                discardQueuedPicture=false;
            } else memcpy(dst,video.data(),954436);
            memcpy(state,snapshot.data(),raceSize);
            if(notice){
                --notice;
                for(int y=5;y<10;++y)std::fill_n(reinterpret_cast<uint32_t*>(dst+65600)+640*y+6,52,color);
            }
            if(!lastSeq || lastButtons!=word(dst,3) || ++tick%300==0)
                log<<"frame "<<seq<<" pcm "<<word(dst,2)<<" pad "<<word(dst,1)<<" buttons "<<word(dst,3)<<" input "<<word(input,2)<<" tick "<<word(input,1)<<" active "<<word(state,3)<<std::endl;
            lastButtons=word(dst,3);lastSeq=seq;
            return;
        }
    }
};
}
extern "C" __declspec(dllexport) int DaytonaSession(void** instance,int op,const wchar_t* file,
    uint8_t* video,const uint8_t* pad,uint8_t* race) noexcept {
    try {
        auto *s=static_cast<Session*>(*instance);
        if(op==0){
            auto next=std::make_unique<Session>();
            if(!next->open(file)){
                next->log<<"open failed "<<GetLastError()<<std::endl;return 0;
            }
            *instance=next.release();
        } else if(op==3){delete s;*instance=nullptr;}
        else if(op==4)return s->action(race);
        else if(op==5){
            uint64_t len;memcpy(&len,pad,8);
            bool ok=s->disk.save(video,len,race);
            s->notice=45;s->color=ok?0xff24d087:0xffdf3948;
            s->log<<(ok?"saved ":"save failed ")<<word(race,1)<<" bytes "<<len<<" race "<<word(race,3)<<std::endl;
        } else if(op==6){
            int n=s->disk.read();s->log<<"disk read "<<n<<std::endl;return n;
        } else if(op==7){
            auto& disk=s->disk;
            if(disk.data.size()!=DiskSlot::prefix+word(pad))return 0;
            memcpy(video,disk.data.data()+DiskSlot::prefix,word(pad));disk.imported=true;
        } else if(op==9){
            s->disk.imported=false;s->log<<"load rejected"<<std::endl;s->notice=45;s->color=0xffdf3948;
        }
        else s->exchange(video,pad,race,op==2);
        return 1;
    } catch(...) {return 0;}
}
