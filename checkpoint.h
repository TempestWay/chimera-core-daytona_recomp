// Included by the local ReXGlue integration. Keep OS threads, GPU resources,
// file handles and mixer queues live. Only the game thread accesses these ranges.
#include <bcrypt.h>
#include "dt_aspect.h"
#include <cstddef>

#pragma comment(lib, "bcrypt.lib")
namespace {
struct Range {uint32_t start, size;};
constexpr Range regions[]={
    {0x83252EF0,0x100000}, // Arcade work area, car and physics records
    {0x82B35E28,252*68}, // HUD sprite slots, including lap history
};
constexpr size_t usedBytes=512*1024;
constexpr size_t block=64, bitmap=regions[0].size/block/8;
constexpr size_t payload=bitmap+regions[1].size;
static_assert(payload<usedBytes);
struct Race {
    uint32_t magic, video, poll, active;
    uint8_t data[usedBytes];
    uint8_t signature[32];

};
static_assert(sizeof(Race)==usedBytes+48);
struct Sync {volatile LONG published,ack,status,ready;};
struct Request {volatile LONG id;};
static LONG pictureNumber;
static bool authRace(Race& race,bool check) {
    // Reject edited state data or data from a different instance. Use the Windows
    // provider exclusively. No address or length comes from the shared transport.
    struct Key {
        BCRYPT_ALG_HANDLE provider{};
        UCHAR secret[32];
        bool ok=BCryptGenRandom(nullptr,secret,sizeof secret,BCRYPT_USE_SYSTEM_PREFERRED_RNG)>=0 &&
            BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)>=0;
    };
    static Key key;
    UCHAR tag[32];
    if(!key.ok || BCryptHash(key.provider,key.secret,sizeof key.secret,reinterpret_cast<PUCHAR>(&race),
                             offsetof(Race,signature),tag,sizeof tag)<0) return false;
    if(!check){memcpy(race.signature,tag,sizeof tag);return true;}
    return !memcmp(tag,race.signature,sizeof tag);
}
static bool canCopy(uint8_t* base) {
    for(auto r:regions) {
        auto* ptr=base+r.start;
        auto* end=ptr+r.size;
        while(ptr<end) {
            MEMORY_BASIC_INFORMATION m{};
            if(!VirtualQuery(ptr,&m,sizeof m) || m.State!=MEM_COMMIT || (m.Protect&PAGE_GUARD) ||
               !(m.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
            ptr=static_cast<uint8_t*>(m.BaseAddress)+m.RegionSize;
        }
    }
    return true;
}
static bool transfer(uint8_t* base,Race& r,bool load) {
    // The emulated Model 2 work RAM is 1 MiB. Store nonzero cache lines
    // inside the fixed miniBox domain, rejecting overflow before any write.
    auto* ram=base+regions[0].start;
    auto* tail=r.data+payload;
    auto* end=r.data+usedBytes;
    constexpr uint8_t zeros[block]{};
    if(!load) memset(r.data,0,usedBytes);
    else {
        size_t count=0;
        for(size_t j=0;j<bitmap;j++)count+=std::popcount(unsigned(r.data[j]));
        if(count>(usedBytes-payload)/block)return false;
    }
    for(size_t i=0;i<regions[0].size/block;i++){
        auto* line=ram+i*block;
        auto& flags=r.data[i/8];
        uint8_t bit=1u<<(i%8);
        if(load){
            if(flags&bit){memcpy(line,tail,block);tail+=block;}
            else memset(line,0,block);
        }else if(memcmp(line,zeros,block)){
            if(end-tail<block)return false;
            flags|=bit;
            memcpy(tail,line,block);
            tail+=block;
        }
    }
    auto* cursor=r.data+bitmap;
    auto region=regions[1];
    // Numeric sprite and text only. Entity keys and transforms belong
    // to the live scene and can change as speed digits appear/disappear.
    for(size_t i=0;i<region.size;i+=68) {
        auto* slot=base+region.start+i;
        if(load) {
            memcpy(slot+4,cursor+i+4,4);
            memcpy(slot+40,cursor+i+40,16);
        } else {
            memset(cursor+i,0,68);
            memcpy(cursor+i+4,slot+4,4);
            memcpy(cursor+i+40,slot+40,16);
        }
    }
    return true;
}
}
extern "C" void daytona_checkpoint(uint8_t* base) {
    static auto *snap=section<Race>(L"DaytonaChimera12Race");
    static auto *restore=section<Race>(L"DaytonaChimera12Load");
    static auto *sync=section<Sync>(L"DaytonaChimera12Sync");
    static auto *request=section<Request>(L"DaytonaChimera12Request");
    static Race temp{};
    static LONG last=0;
    auto* av=frame();
    if(!av || !snap || !restore || !sync || !request || !pictureNumber)return;
    if(!canCopy(base)){InterlockedExchange(&sync->status,-2);return;}
    // The per-car records are active in a race, static in the front-end.
    // Require sustained activity, not just a level-load burst. Invalidate
    // a checkpoint after leaving the race or a long in-game pause.
    static uint32_t generation=0, running=0, still=0;
    static uint8_t previous[0x8000]{};
    unsigned changes=0;
    for(unsigned i=0x5000;i<0xd000 && changes<128;i++)
        changes+=previous[i-0x5000]!=base[regions[0].start+i];
    memcpy(previous,base+regions[0].start+0x5000,sizeof previous);
    if(changes>=128) {
        if(running==0) ++generation;
        if(running<90) ++running;
        still=0;
    } else if(++still>180) running=0;
    temp.active=running>=90 && dt_aspect::RaceHudIsUp() ? generation : 0;
    temp.magic=0x44545333;
    temp.video=pictureNumber;
    temp.poll=polls.load();
    if(!transfer(base,temp,false))temp.active=0;
    if(!authRace(temp,false)){InterlockedExchange(&sync->status,-3);return;}
    InterlockedExchange(&sync->published,0);
    memcpy(snap,&temp,sizeof temp);
    InterlockedExchange(&sync->ready,temp.active ? 2 : 1);
    InterlockedExchange(&sync->published,pictureNumber);

    while(daytona_wait()) {
        LONG id=request->id;
        if(!id || id==last) continue;
        last=id;
        static Race incoming{};
        memcpy(&incoming,restore,sizeof incoming);
        bool valid=incoming.magic==0x44545333 && incoming.active!=0 &&
            temp.active!=0 && ((incoming.active==temp.active && authRace(incoming,true))
            || daytona_import(&incoming,sizeof incoming));
        if(valid){
            valid=transfer(base,incoming,true) && transfer(base,temp,false) && !memcmp(temp.data,incoming.data,usedBytes);
            temp=incoming;
            pictureNumber=temp.video;
            polls=temp.poll;
            keys=0;
            memcpy(snap,&temp,sizeof temp);
            InterlockedExchange(&sync->published,pictureNumber);
        }
        InterlockedExchange(&sync->status,valid?1:-1);
        InterlockedExchange(&sync->ack,id);
    }
}
