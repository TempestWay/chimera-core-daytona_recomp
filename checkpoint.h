// Included by the local ReXGlue integration. Keep OS threads, GPU resources,
// file handles and mixer queues live. Only the game thread accesses these ranges.
#include <bcrypt.h>
#include "dt_aspect.h"
#include <cstddef>

#pragma comment(lib, "bcrypt.lib")
namespace {
struct Range {uint32_t start, size;};
constexpr Range regions[]={
    {0x83253000,0x12000}, // Arcade work area, car and physics records
    {0x82B35E28,252*68}, // HUD sprite slots, including lap history
};
constexpr size_t usedBytes=[] {size_t n=0;for(auto r:regions)n+=r.size;return n;}();
struct Race {
    uint32_t magic, video, poll, active;
    uint8_t data[usedBytes];
    uint8_t signature[32];

};
static_assert(sizeof(Race)==90912);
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
static void transfer(uint8_t* base,Race& r,bool load) {
    auto* cursor=r.data;
    for(auto region:regions) {
        if(region.start==0x82B35E28) {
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
        } else if(load) memcpy(base+region.start,cursor,region.size);
        else memcpy(cursor,base+region.start,region.size);
        cursor+=region.size;
    }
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
    unsigned changes=0;
    for(unsigned i=0x5000;i<0xd000 && changes<128;i++)
        changes+=temp.data[i]!=base[regions[0].start+i];
    if(changes>=128) {
        if(running==0) ++generation;
        if(running<90) ++running;
        still=0;
    } else if(++still>180) running=0;
    temp.active=running>=90 && dt_aspect::RaceHudIsUp() ? generation : 0;
    temp.magic=0x44545332;
    temp.video=pictureNumber;
    temp.poll=polls.load();
    transfer(base,temp,false);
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
        bool valid=incoming.magic==0x44545332 && incoming.active!=0 &&
            temp.active!=0 && ((incoming.active==temp.active && authRace(incoming,true))
            || daytona_import(&incoming,sizeof incoming));
        if(valid){
            transfer(base,incoming,true);
            transfer(base,temp,false);
            valid=!memcmp(temp.data,incoming.data,usedBytes);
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
