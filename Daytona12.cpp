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
namespace {
struct Region {
    HANDLE file{};
    uint8_t *p{};
    bool create(const wchar_t* name,DWORD bytes) {
        file=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,bytes,name);
        if(!file || GetLastError()==ERROR_ALREADY_EXISTS)return false;
        p=static_cast<uint8_t*>(MapViewOfFile(file,FILE_MAP_ALL_ACCESS,0,0,bytes));
        return p!=nullptr;
    }
    ~Region(){if(p)UnmapViewOfFile(p);if(file)CloseHandle(file);}
};
uint32_t word(const uint8_t* p,unsigned i=0){uint32_t v;memcpy(&v,p+4*i,4);return v;}
struct Session {
    fs::path root,dir;
    HANDLE stop{},process{},job{};
    Region av,pad,race,load,sync,request;
    std::ofstream log;
    std::vector<uint8_t> video=std::vector<uint8_t>(954436),snapshot=std::vector<uint8_t>(73776);
    uint32_t course{},tick{},lastSeq{};
    bool f5{},f8{},wasFocused{},cruise{},cHeld{};
    unsigned pulse[14]{},notice{};
    uint32_t color{};
    ~Session(){
        if(process){
            SetEvent(stop);
            WaitForSingleObject(process,3000);
            CloseHandle(process);
        }
        if(job)CloseHandle(job);
        if(stop)CloseHandle(stop);
    }
    bool run(std::wstring args,bool prepare){
        auto path=root/L"lib"/L"DaytonaRuntime"/L"daytona.exe";
        std::wstring cmd=L"\""+path.wstring()+L"\" "+args+L" --data_root=\""+dir.wstring()+L"\"";
        STARTUPINFOW startup{sizeof startup};
        startup.dwFlags=STARTF_USESHOWWINDOW;
        startup.wShowWindow=SW_HIDE;
        PROCESS_INFORMATION pi{};
        auto env=GetEnvironmentStringsW();
        if(!env)return false;
        std::vector<std::wstring> vars;
        for(auto p=env;*p;p+=wcslen(p)+1){
            if(_wcsnicmp(p,L"DT_",3) && _wcsnicmp(p,L"RECOMP_NO_BOXES=",16))vars.emplace_back(p);
        }
        FreeEnvironmentStringsW(env);
        vars.insert(vars.end(),{L"DT_CHIMERA=1",L"DT_PLUME_WINDOW=0",L"DT_AUTOPILOT=0",L"RECOMP_NO_BOXES=1"});
        std::sort(vars.begin(),vars.end(),[](auto& a,auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
        std::wstring block;
        for(auto& v:vars){block+=v;block+=L'\0';}
        if(!CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_UNICODE_ENVIRONMENT|CREATE_SUSPENDED|CREATE_NO_WINDOW,
            block.data(),dir.c_str(),&startup,&pi))return false;
        bool ok=AssignProcessToJobObject(job,pi.hProcess) && ResumeThread(pi.hThread)!=DWORD(-1);
        CloseHandle(pi.hThread);
        if(!ok){TerminateProcess(pi.hProcess,1);CloseHandle(pi.hProcess);return false;}
        if(!prepare){process=pi.hProcess;return true;}
        DWORD status=1;
        if(WaitForSingleObject(pi.hProcess,60000)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&status);
        CloseHandle(pi.hProcess);
        log<<"prepare "<<status<<std::endl;
        return status==0;
    }
    bool open(const wchar_t* file){
        wchar_t exe[32768];
        DWORD n=GetModuleFileNameW(nullptr,exe,32768);
        if(!n || n>=32768)return false;
        root=fs::path(exe).parent_path();
        dir=root/L"Data"/L"Daytona";
        fs::create_directories(dir);
        log.open(dir/L"session.log",std::ios::app);
        log<<"open "<<GetCurrentProcessId()<<std::endl;
        job=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limits,sizeof limits))return false;
        stop=CreateEventW(nullptr,TRUE,FALSE,L"DaytonaChimera12Stop");
        if(!stop || GetLastError()==ERROR_ALREADY_EXISTS)return false;
        if(!av.create(L"DaytonaChimera12AV",954436) || !pad.create(L"DaytonaChimera12Pad",32) ||
           !race.create(L"DaytonaChimera12Race",73776) || !load.create(L"DaytonaChimera12Load",73776) ||
           !sync.create(L"DaytonaChimera12Sync",16) || !request.create(L"DaytonaChimera12Request",4))return false;
        return run(L"--prepare --game=\""+std::wstring(file)+L"\"",true) && run(L"",false);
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
        f5=save;f8=restore;
        if(!k)return 0;
        if(value(3)!=2 || !word(state,3) || (k==8 && course!=word(state,3))){
            color=0xffdf3948;notice=45;log<<"unavailable F"<<k<<std::endl;return 0;
        }
        return k;
    }
    void exchange(uint8_t* dst,const uint8_t* input,uint8_t* state,bool restored){
        uint32_t buttons=word(input,2);
        if(focused()){
            constexpr int keys[]={'I','K','A','D','J','L','U','O','Q','E',VK_RETURN,'H','W','S'};
            for(unsigned i=0;i<14;++i){
                if(key(keys[i]))pulse[i]=(i==2||i==3)?1:4;
                if(pulse[i]){buttons|=1u<<i;--pulse[i];}
            }
            bool c=key('C');
            if(c && !cHeld)cruise=!cruise;
            cHeld=c;
            if(buttons&8192)cruise=false;
            if(cruise)buttons|=4096;
            wasFocused=true;
        } else {
            wasFocused=false;
            std::fill_n(pulse,14,0u);
            cruise=false;
        }
        memcpy(pad.p,input,32);
        memcpy(pad.p+8,&buttons,4);
        if(restored) {
            if(!word(state,3)||value(3)!=2){log<<"inactive load"<<std::endl;return;}
            LONG id=value(1)+1;
            memcpy(load.p,state,73776);
            InterlockedExchange(reinterpret_cast<LONG*>(request.p),id);
            for(int i=0;i<300 && (value(1)!=id || !value(0));i++)Sleep(1);
            color=(value(1)==id && value(2)==1)?0xff469aff:0xffdf3948;notice=45;
            log<<"restore "<<word(state,1)<<" ack "<<value(1)<<" result "<<value(2)<<" video "<<value(0)<<std::endl;
        }
        for(int retry=0;retry<4;retry++){
            auto seq=uint32_t(value(0));
            if(!seq)continue;
            memcpy(snapshot.data(),race.p,73776);
            memcpy(video.data(),av.p,954436);
            if(uint32_t(value(0))!=seq || word(snapshot.data(),1)!=seq || word(video.data())!=seq ||
               word(video.data()+954432)!=seq)continue;
            memcpy(dst,video.data(),954436);
            memcpy(state,snapshot.data(),73776);
            if(notice){
                --notice;
                for(int y=5;y<10;++y)std::fill_n(reinterpret_cast<uint32_t*>(dst+65600)+640*y+6,52,color);
            }
            if(!lastSeq || restored || ++tick%300==0)
                log<<"frame "<<seq<<" pcm "<<word(dst,2)<<" pad "<<word(dst,1)<<" active "<<word(state,3)<<std::endl;
            lastSeq=seq;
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
        else if(op==5){s->course=word(race,3);s->notice=45;s->color=0xff24d087;s->log<<"saved "<<word(race,1)<<" race "<<s->course<<std::endl;}
        else s->exchange(video,pad,race,op==2);
        return 1;
    } catch(...) {return 0;}
}
