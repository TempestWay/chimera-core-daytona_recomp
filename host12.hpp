// Linked into the dedicated Windows x64 engine only. Never resolve code from a ROM or a core.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
struct Daytona12 {
    HMODULE module{};
    void *instance{};
    using Call=int (*)(void**, int, const wchar_t*, uint8_t*,const uint8_t*,uint8_t*);
    Call call{};
    std::vector<uint8_t> slot;
};
static void dayClose(Daytona12 *d) {
    if(d->instance) d->call(&d->instance,3,nullptr,nullptr,nullptr,nullptr);
    if(d->module) FreeLibrary(d->module);
    delete d;
}
static Daytona12* dayOpen(ce_session* s,const char* package,const char* rom) {
    std::string id;
    if(!rom || !package || !chimera::sha1HexOfFile(package,nullptr,id) ||
       id!="8EE2AC53B4D6BC8D46BC77F1DF9A96FA1533B1B6" ||
       !chimera::sha1HexOfFile(rom,nullptr,id) || id!="02A15BC36229DB28C33EC61815E5822B02D556DD" ||
       s->mdCount()!=4 || s->mdSize(1)!=954436 || s->mdSize(2)!=32 || s->mdSize(3)<73776) return nullptr;
    wchar_t exe[32768];
    DWORD n=GetModuleFileNameW(nullptr,exe,32768);
    if(!n || n>=32768 || _wcsicmp(std::filesystem::path(exe).filename().c_str(),L"chimera.exe"))return nullptr;
    auto path=std::filesystem::path(exe).parent_path()/L"lib"/L"Daytona12.dll";
    auto *d=new Daytona12;
    d->module=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(d->module) d->call=reinterpret_cast<Daytona12::Call>(GetProcAddress(d->module,"DaytonaSession"));
    if(!d->call || !d->call(&d->instance,0,std::filesystem::u8path(rom).c_str(),nullptr,nullptr,nullptr)) {
        dayClose(d); return nullptr;
    }
    return d;
}
static void dayFrame(Daytona12 *d,ce_session *s,bool restored) {
    auto *av=reinterpret_cast<uint8_t*>(s->mdPtr(1));
    auto *pad=reinterpret_cast<const uint8_t*>(s->mdPtr(2));
    auto *race=reinterpret_cast<uint8_t*>(s->mdPtr(3));
    if(!av || !pad || !race)return;
    if(!restored) {
        int key=d->call(&d->instance,4,nullptr,av,pad,race);
        if(key==5) {
            uint64_t len=0;
            auto *bytes=ce_session_save_state(s,&len);
            if(bytes && len) {
                d->slot.assign(bytes,bytes+len);
                d->call(&d->instance,5,nullptr,d->slot.data(),reinterpret_cast<const uint8_t*>(&len),race);
            }
        } else if(key==8) {
            int n=d->call(&d->instance,6,nullptr,nullptr,nullptr,nullptr);
            if(n>0 && n<=128*1024*1024) {
                d->slot.resize(static_cast<size_t>(n));
                if(d->call(&d->instance,7,nullptr,d->slot.data(),reinterpret_cast<const uint8_t*>(&n),nullptr)
                    && ce_session_load_state(s,d->slot.data(),d->slot.size())==0)return;
            }
            d->call(&d->instance,9,nullptr,nullptr,nullptr,nullptr);
        }
    }
    d->call(&d->instance,restored?2:1,nullptr,av,pad,race);
}
