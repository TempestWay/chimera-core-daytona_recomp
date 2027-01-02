// SPDX-License-Identifier: GPL-3.0-or-later
// Development target. One PPC instruction per debugger step, no video source.
#include <stdint.h>
#include <emulibc.h>
#define BASE 0x82000000u
#define STACK 0x70000000u
enum { HANDLE_FILE=6, HANDLE_NOTIFY=7, HANDLE_CONTENT_LIST=8 };
enum { THREADS=64, STACK_SIZE=0x100000 };
static uint8_t image[0x1460000], stack[THREADS*STACK_SIZE];
#define HEAP 0x10000000u
static uint8_t heap[0x2000000], physical[0x1e000000];
#define PHYS 0x01000000u
#define MODULE 0x30006000u
#define HEADER (MODULE+0x1000)
static uint8_t kernel[0x5000+THREADS*4096];
typedef union {uint64_t bits; double f;} FloatReg;
typedef struct {
    uint64_t lr,ctr,r[32],msr;
    FloatReg fp[32];
    uint32_t pc,cr,carry,fpscr;
    unsigned suspended,finished,refs,wait;
    uint64_t wake,deadline;
    int priority;
    unsigned affinity,event_count,any;
    uint32_t events[16];
    uint8_t vr[128][16];
} Thread;
static struct {
    uint32_t pc, fault, opcode, address;
    uint64_t retired, lr, ctr, r[32];
    uint32_t cr, buttons, carry;
    int32_t steering;
    uint8_t pad[16];
    FloatReg fp[32];
    Thread threads[THREADS];
    unsigned active,thread_count,slice,switches;
    uint32_t fpscr;
    uint64_t msr;
    struct {uint32_t kind,count,limit,owner;} handles[512];
    struct {uint32_t offset,size,address;} blocks[256];
    struct {uint32_t routine,priority;} terminate[32];
    uint64_t ticks;
    uint32_t gamer_tile[5];
    uint32_t context_count;
    struct {uint32_t id,value;} contexts[32];
    uint32_t offline_rng;
    uint32_t cache_elements;
    uint32_t physical_used;
    uint32_t reservation;
    uint16_t region[sizeof heap/4096];
    uint8_t has_reservation;
    uint8_t allocated[64];
    uint8_t committed[sizeof heap/4096];
} cpu;
// XMA configuration registers. Leave decoder commands unmapped until implemented.
static uint8_t xma[0x40];
static uint8_t *map(uint32_t a,unsigned n){
    if(a-0x7fea1800u<=sizeof xma-4 && n==4 && !(a&3)){
        if(a==0x7fea1818){
            unsigned next=xma[28]|xma[29]<<8;
            xma[24]=next;xma[25]=next>>8;
            next=(next+1)%320;xma[28]=next;xma[29]=next>>8;
        }
        return xma+(a-0x7fea1800u);
    }
    if(!n || n>sizeof physical){cpu.fault=2;cpu.address=a;return 0;}
    if(n<=sizeof image && a-BASE<=sizeof image-n)return image+(a-BASE);
    if(n<=sizeof stack && a-STACK<=sizeof stack-n)return stack+(a-STACK);
    if(n<=sizeof kernel && a-MODULE<=sizeof kernel-n)return kernel+(a-MODULE);
    if(a>=0xa0000000u){
        uint32_t offset=(a&0x1fffffff)+(a>=0xe0000000u?4096:0)-PHYS;
        if(n<=cpu.physical_used && offset<=cpu.physical_used-n)return physical+offset;
    }
    unsigned off=a-HEAP;
    if(n<=sizeof heap && off<=sizeof heap-n){
        unsigned page=off/4096,last=(off+n-1)/4096;
        while(page<=last && cpu.committed[page])page++;
        if(page>last)return heap+off;
    }
    cpu.fault=2;cpu.address=a;return 0;
}
static uint64_t read_be(uint8_t *p,unsigned n){
    if(n==4){uint32_t x;__builtin_memcpy(&x,p,4);return __builtin_bswap32(x);}
    if(n==8){uint64_t x;__builtin_memcpy(&x,p,8);return __builtin_bswap64(x);}
    if(n==2){uint16_t x;__builtin_memcpy(&x,p,2);return __builtin_bswap16(x);}
    if(n==1)return *p;
    uint64_t v=0;
    while(n--) v=v*256+*p++;
    return v;
}
static void store_be(uint8_t *p,uint32_t v){
    for(unsigned i=0;i<4;i++)p[3-i]=v>>(i*8);
}
static uint32_t header_field(uint32_t key){
    uint8_t *h=kernel+0x1000;
    unsigned count=read_be(h+20,4);
    for(unsigned i=24;count && i<=0x3ff8;count--,i+=8){
        if(read_be(h+i,4)!=key)continue;
        uint32_t v=read_be(h+i+4,4);
        if(!(key&255))return v;
        if((key&255)==1)return HEADER+i+4;
        return v<0x4000?HEADER+v:0;
    }
    return 0;
}
static void compare(unsigned field,int64_t x,int64_t y){
    unsigned shift=28-field*4;
    unsigned flags=x<y?8:x>y?4:2;
    cpu.cr=(cpu.cr&~(15u<<shift))|(flags<<shift);
}
__attribute__((target("fma"))) static double fused(double x,double z,double y){
    return __builtin_fma(x,z,y);
}
#include "live.h"
#include "threads.h"
#include "audio.h"
#include "video.h"

static unsigned profile_settings(uint64_t *r){
    unsigned count=r[7],keys[32];
    if(!count || count>32 || r[5] || r[6] || !r[8] || !r[9])return 87;
    uint8_t *ids=map(r[8],4*count),*len=map(r[9],4);
    if(!ids || !len)return 87;
    unsigned bytes=8+40*count;
    for(unsigned i=0;i<count;i++){
        keys[i]=read_be(ids+4*i,4);
        switch(keys[i]){
        case 0x10040003:case 0x10040015:case 0x10040026:case 0x10040027:break;
        default:return 87;
        }
    }
    if(!r[10] || read_be(len,4)<bytes){store_be(len,bytes);return 122;}
    if(r[4])return 1317;
    uint8_t *out=map(r[10],bytes);
    if(!out)return 87;
    for(unsigned i=0;i<bytes;i++)out[i]=0;
    store_be(out,count);store_be(out+4,r[10]+8);
    for(unsigned i=0;i<count;i++){
        uint8_t *item=out+8+i*40;
        store_be(item,1);store_be(item+16,keys[i]);
        item[24]=1; // Int32, profile source, local user index zero.
        store_be(item+32,keys[i]==0x10040003?3:0);
    }
    return 0;
}
static int xam_complete(unsigned addr,unsigned result){
    if(!addr || result==122){cpu.r[3]=result;return 1;}
    uint8_t *op=map(addr,28);
    if(!op || read_be(op+16,4))return 0;
    unsigned event=read_be(op+12,4),id=event>>2;
    if(event && ((event&3) || id>=512 || (cpu.handles[id].kind!=3 && cpu.handles[id].kind!=4)))return 0;
    store_be(op,result);store_be(op+4,0);
    store_be(op+24,result?0x80070000u|result:0);
    if(event)cpu.handles[id].count=1;
    cpu.r[3]=997;
    return 1;
}
static uint64_t frame_deadline;
// For ordinary instructions only the PC and counters change the dispatch
// decision. Stop before a vblank, at the inclusive frame or slice limit,
// or immediately after an instruction which can advance device time.
static inline unsigned dispatch_budget(void){
    if(video.irq_active || video.irq_mask || cpu.slice>=4095 ||
       cpu.threads[cpu.active].suspended || cpu.ticks>=frame_deadline ||
       cpu.ticks>=video.next_vblank)return 0;
    uint64_t left=frame_deadline-cpu.ticks;
    uint64_t blank=video.next_vblank-cpu.ticks-1;
    if(left>blank)left=blank;
    if(left>4095-cpu.slice)left=4095-cpu.slice;
    return (unsigned)left;
}
__attribute__((target("sse4.1"),always_inline)) static inline void execute_ppc(uint32_t pc,uint32_t w,unsigned *left);
#ifdef DAYTONA_PROFILE
static uint32_t freq[0x180000];
#define PROFILE_DOMAIN(value) if(i==12)return value;
#else
#define PROFILE_DOMAIN(value)
#endif
#ifdef DAYTONA_BLOCKS
#include "blocks.h"
#endif
__attribute__((target("sse4.1"))) static void run_instructions(int batch){
    unsigned budget=batch?dispatch_budget():0;
again:;
#ifdef DAYTONA_BLOCKS
    if(batch && cpu.pc-BASE<0x500000 && !(cpu.pc&3) &&
       (activeblocks[(cpu.pc-BASE)>>5]&(1u<<((cpu.pc>>2)&7))) && hot(&budget))
        goto retired;
#endif
    uint32_t pc=cpu.pc;
    if(pc==0x7ffe0200 && audio.worker && audio.worker==cpu.active){audio_return();return;}
    if(pc==0x7ffe0100 && video.irq_active==cpu.active+1){finish_irq();return;}
    if(pc<0x82120000 || pc>=0x824ff72c || (pc&3)){cpu.fault=3;return;}
    uint32_t w=cpu.opcode=read_be(image+(pc-BASE),4);
#ifdef DAYTONA_PROFILE
    uint32_t *count=&freq[(pc-BASE)/4];
    if(*count!=0xffffffffu)(*count)++;
#endif
    uint64_t *r=cpu.r;
    // Only import stubs can call kernel services. Ordinary instructions
    // need no import dispatch, even for a guest spinning on a status word.
    if(pc<0x824fe82c)goto decode;
    if(pc==0x824feebc || pc==0x824feeec){
        uint32_t len=(uint32_t)r[4]&~3u,match=0;
        if(len){
            uint8_t *p=map(r[3],len);if(!p)return;
            for(unsigned i=0;i<len;i+=4){
                if(pc==0x824feebc)store_be(p+i,r[5]);
                else if(read_be(p+i,4)==(uint32_t)r[5])match+=4;
            }
        }
        if(pc==0x824feeec)r[3]=match;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff22c){ // Offline XNetRandom for deterministic playback only.
        uint32_t n=r[5];
        uint8_t *p=map(r[4],n);
        if(!p || n>65536)goto unsupported;
        for(unsigned i=0;i<n;i++){
            cpu.offline_rng=1664525u*cpu.offline_rng+1013904223u;
            p[i]=cpu.offline_rng>>24;
        }
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fec0c){ // XexGetModuleSection
        uint8_t *name=map(r[4],8),*out=map(r[5],4),*size=map(r[6],4);
        if(r[3]!=MODULE+0x100 || !name || !out || !size)goto unsupported;
        uint32_t start=header_field(0x2ff);
        r[3]=0xc000000f;
        if(start && start<=HEADER+0x3ffc){
            uint8_t *table=kernel+(start-MODULE);
            unsigned bytes=read_be(table,4);
            if(bytes>HEADER+0x4000-start)goto unsupported;
            for(unsigned i=4;i+16<=bytes;i+=16){
                unsigned j=0;
                while(j<8 && name[j]==table[i+j]){if(!name[j++]){j=8;break;}}
                if(j!=8)continue;
                store_be(out,read_be(table+i+8,4));store_be(size,read_be(table+i+12,4));
                r[3]=0;break;
            }
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fee8c){ // RtlImageXexHeaderField, World import
        if(r[3]!=HEADER)goto unsupported;
        r[3]=header_field(r[4]);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feeac){ // NtAllocateVirtualMemory, startup reserve and commit
        uint8_t *addr=map(r[3],4),*size=map(r[4],4);
        if(!addr || !size)return;
        uint32_t start=read_be(addr,4),len=read_be(size,4),flags=r[5];
        if(!len || len>sizeof heap || r[6]!=4 || r[7] || (flags&~0x60003000u))goto unsupported;
        len=(len+4095)&~4095u;
        if((flags&0x2000) && !start){
            unsigned base=0;
            for(;base<=sizeof heap-len;base+=65536){
                unsigned i=0;
                while(i<len && !cpu.region[(base+i)/4096])i+=4096;
                if(i==len)break;
            }
            if(base>sizeof heap-len)goto unsupported;
            start=HEAP+base;
            for(unsigned i=0;i<len;i+=4096)cpu.region[(base+i)/4096]=1+base/4096;
        }else{
            if((flags&0x3000)!=0x1000 || (start&4095) || start-HEAP>sizeof heap-len)goto unsupported;
            unsigned first=(start-HEAP)/4096;
            if(!cpu.region[first] || cpu.region[first]!=cpu.region[first+len/4096-1])goto unsupported;
        }
        if(flags&0x1000)
            for(unsigned i=0;i<len;i+=4096)cpu.committed[(start-HEAP+i)/4096]=1;
        store_be(addr,start);store_be(size,len);
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feedc){
        uint8_t *addr=map(r[3],4),*size=map(r[4],4);
        if(!addr || !size)return;
        uint32_t start=read_be(addr,4),len=read_be(size,4),off=start-HEAP;
        if(r[6] || off>=sizeof heap || (off&4095) || !cpu.region[off/4096])goto unsupported;
        unsigned id=cpu.region[off/4096];
        if(r[5]==0x8000 && id==off/4096+1){
            len=0;
            while(off+len<sizeof heap && cpu.region[(off+len)/4096]==id)len+=4096;
        }else if(r[5]==0x4000 && len && len<=sizeof heap-off){
            len=(len+4095)&~4095u;
            if(cpu.region[(off+len)/4096-1]!=id)goto unsupported;
        }else goto unsupported;
        for(unsigned i=off;i<off+len;i+=4096){
            if(cpu.committed[i/4096])
                for(unsigned j=0;j<4096;j++)heap[i+j]=0;
            cpu.committed[i/4096]=0;
            if(r[5]==0x8000)cpu.region[i/4096]=0;
        }
        store_be(size,len);
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff18c || pc==0x824ff15c){
        uint8_t *apc=kernel+thread_base(cpu.active)+0x4b0;
        uint32_t depth=read_be(apc,4);
        if(!depth && pc==0x824ff15c)goto unsupported;
        store_be(apc,depth+(pc==0x824ff18c?-1:1));
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff1bc){
        kernel[thread_base(cpu.active)+0x473]=r[3];
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fed3c){
        r[3]=kernel[thread_base(cpu.active)+0x473];cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feb2c || pc==0x824ff56c || pc==0x824feb1c ||
       pc==0x824feb0c || pc==0x824ff47c){
        uint8_t *cs=map(r[3],28);
        if(!cs)return;
        uint32_t owner=read_be(cs+24,4),depth=read_be(cs+20,4);
        const uint32_t thread=MODULE+thread_base(cpu.active)+0x400;
        if(pc==0x824feb2c || pc==0x824ff56c){
            cs[0]=1;cs[1]=0;
            if(pc==0x824ff56c){
                cs[1]=r[4]>65280?255:(r[4]+255)>>8;
                r[3]=0;
            }
            store_be(cs+4,0);depth=0;
        }else if(pc==0x824feb0c){
            if(!depth || owner!=thread)goto unsupported;
            --depth;
        }else if(owner && owner!=thread){
            if(pc!=0x824ff47c){if(!schedule())cpu.fault=6;return;}
            r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
        }else{
            ++depth;
            if(pc==0x824ff47c)r[3]=1;
        }
        store_be(cs+16,depth-1);store_be(cs+20,depth);
        store_be(cs+24,depth?thread:0);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feb3c){ // MmQueryAddressProtect
        r[3]=map(r[3],1)?4:0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feb4c){
        r[3]=r[3]<32?((header_field(0x30000)>>r[3])&1):0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff1cc || pc==0x824ff1dc || pc==0x824ff1ec || pc==0x824ff1fc){
        unsigned i=r[3];
        if(pc==0x824ff1ec){
            for(i=0;i<64 && cpu.allocated[i];i++){}
            if(i<64){cpu.allocated[i]=1;store_be(kernel+thread_base(cpu.active)+0xb00+i*4,0);}
            r[3]=i<64?i:UINT32_MAX;
        }else if(i>=64 || !cpu.allocated[i])goto unsupported;
        else if(pc==0x824ff1cc)r[3]=read_be(kernel+thread_base(cpu.active)+0xb00+i*4,4);
        else{
            if(pc==0x824ff1fc)cpu.allocated[i]=0;
            else store_be(kernel+thread_base(cpu.active)+0xb00+i*4,r[4]);
            r[3]=1;
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fed4c){
        unsigned value=0,len=4;
        if(r[3]!=3)goto unsupported;
        switch(r[4]){
        case 9:value=1;break;
        case 10:value=0x40000;break;
        case 11:value=0x10001;break;
        case 12:value=0x40;break;
        case 14:value=103;len=1;break;
        case 25:value=3;len=1;break;
        default:goto unsupported;
        }
        if(r[7]){
            uint8_t *p=map(r[7],2);if(!p)return;
            p[0]=0;p[1]=len;
        }
        if(r[5] && r[6]>=len){
            uint8_t *p=map(r[5],len);if(!p)return;
            if(len==4)store_be(p,value);else *p=value;
            r[3]=0;
        }else r[3]=0xc0000023;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff02c){
        uint8_t *p=map(r[3],8);if(!p)return;
        unsigned routine=read_be(p,4),i=0;
        while(i<32 && cpu.terminate[i].routine!=routine)i++;
        if(i==32 && r[4])for(i=0;i<32 && cpu.terminate[i].routine;i++){}
        if(i==32)goto unsupported;
        cpu.terminate[i].routine=r[4]?routine:0;
        cpu.terminate[i].priority=r[4]?read_be(p+4,4):0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe82c || pc==0x824ff04c || pc==0x824ff12c){
        if(pc==0x824ff12c)r[3]=3;
        else{
            uint8_t *p=map(r[3],48);if(!p)return;
            static const uint32_t mode[12]={1280,720,0,1,1,0x42700000,1,0x8a,1,0,0,0};
            for(unsigned i=0;i<12;i++)store_be(p+4*i,mode[i]);
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff11c){
        uint8_t *p=map(r[3],28);if(!p)return;
        store_be(p,19u<<16);store_be(p+12,r[4]);store_be(p+16,r[5]);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fef5c || pc==0x824fef4c || pc==0x824fefac || pc==0x824fef9c){
        uint8_t *p=map(r[3],4),*irql=kernel+thread_base(cpu.active)+0x818;
        if(!p)return;
        if(pc==0x824fef5c || pc==0x824fefac){
            if(read_be(p,4)){if(!schedule())cpu.fault=6;return;}
            store_be(p,cpu.active+1);
            if(pc==0x824fef5c){r[3]=*irql;*irql=2;}
        }else{
            store_be(p,0);
            if(pc==0x824fef4c)*irql=r[4];
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff54c && r[3]==0){ // FPU exceptions are masked by default.
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fefbc){ // KiApcNormalRoutineNop
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fef0c){ // Debugger thread-name notification only.
        uint8_t *rec=map(r[3],36);if(!rec)return;
        if(read_be(rec,4)!=0x406d1388 || read_be(rec+16,4)!=4 ||
           read_be(rec+20,4)!=0x1000)goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fec5c){
        uint8_t *dest=map(r[3],8);if(!dest)return;
        unsigned n=0;
        if(r[4])while(n<65534){
            uint8_t *p=map(r[4]+n,1);if(!p)return;
            if(!*p)break;
            ++n;
        }
        store_be(dest,(n<<16)|(r[4]?n+1:0));store_be(dest+4,r[4]);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fed5c){ // RtlNtStatusToDosError
        switch((uint32_t)r[3]){
        case 0:break;
        case 0xc000007a:r[3]=127;break;
        case 0x103:r[3]=997;break;
        case 0x102:r[3]=1460;break;
        case 0x80000006:r[3]=18;break;
        case 0xc0000011:r[3]=38;break;
        case 0xc000000f:case 0xc0000034:r[3]=2;break;
        case 0xc000000d:r[3]=87;break;
        case 0xc0000022:r[3]=5;break;
        case 0xc0000008:r[3]=6;break;
        default:goto unsupported;
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fec6c){
        cpu.cache_elements=r[3];r[3]=0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    // Offline network stack. Initialize guest state without opening host sockets.
    if(pc==0x824ff2bc || pc==0x824ff20c || pc==0x824ff2cc || pc==0x824ff21c){
        if(pc==0x824ff2bc){
            uint8_t *p=map(r[5],400);if(!p)return;
            for(unsigned i=0;i<400;i++)p[i]=0;
            store_be(p,((r[4]&65535)<<16)|0x0202);
        }
        r[3]=0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe87c && r[3]==0xfb && r[4]==0xb0006 && !r[5] && r[7]==24){
        // Synchronous XGIUserSetContextEx for the local profile.
        uint8_t *p=map(r[6],24);if(!p)return;
        uint32_t key=read_be(p+16,4),i=0;
        if(read_be(p,4))r[3]=1317;
        else{
            while(i<cpu.context_count && cpu.contexts[i].id!=key)i++;
            if(i==32)r[3]=8;
            else{
                if(i==cpu.context_count)cpu.context_count++;
                cpu.contexts[i].id=key;
                cpu.contexts[i].value=read_be(p+20,4);
                r[3]=0;
            }
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe8ec){ // XamWriteGamerTile
        // Keep the offline tile selection in the same snapshot as the profile.
        if(!r[3])for(unsigned i=0;i<5;i++)cpu.gamer_tile[i]=r[3+i];
        if(!xam_complete(r[8],r[3]?1317:0))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fea7c){ // XamContentCreateEnumerator
        uint8_t *size=r[8]?map(r[8],4):0,*handle=map(r[9],4);
        if(!handle || cpu.fault)return;
        unsigned id=1;
        while(id<512 && cpu.handles[id].kind)id++;
        if(size)store_be(size,0);
        store_be(handle,0);
        if(r[4])r[3]=1167;
        else if(!r[7] || r[7]>UINT32_MAX/0x134)r[3]=87;
        else if(id==512)r[3]=8;
        else{
            if(size)store_be(size,0x134*r[7]);
            cpu.handles[id].kind=HANDLE_CONTENT_LIST;
            cpu.handles[id].count=0;
            store_be(handle,id*4);
            r[3]=0;
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feaac){ // XamEnumerate — no mounted writable content.
        unsigned id=(uint32_t)r[3]>>2;
        if(id>=512 || (r[3]&3) || cpu.handles[id].kind!=HANDLE_CONTENT_LIST)goto unsupported;
        if(r[7]){uint8_t *count=map(r[7],4);if(!count)return;store_be(count,0);}
        if(!xam_complete(r[8],259))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fea2c){ // XamContentCreateEx
        uint8_t *op=map(r[1]+84,4);if(!op)return;
        if(!xam_complete(read_be(op,4),1167))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fea6c){ // XamContentGetLicenseMask
        // The local-only profile has no verified Xbox marketplace grants.
        uint8_t *mask=map(r[3],4);if(!mask)return;
        store_be(mask,0);
        if(!xam_complete(r[4],0))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fea8c || pc==0x824fea9c || pc==0x824fe98c){
        // There is no writable Xbox content device mounted in miniBox.
        // Device data is synchronous. A selector with no devices available
        // completes as cancelled, leaving ownership of the dialog to the title.
        unsigned op=pc==0x824fea8c?r[4]:pc==0x824fe98c?r[8]:0;
        if(!xam_complete(op,pc==0x824fe98c?1223:1167))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824ff3ec){
        uint8_t *ptr=map(r[1]+84,4);if(!ptr)return;
        unsigned op=read_be(ptr,4),status=profile_settings(r);
        if(cpu.fault)return;
        if(!xam_complete(op,status))goto unsupported;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    // A fixed local-only P1 identity. No host account, network or wall clock.
    if(pc==0x824fe89c || pc==0x824fe86c || pc==0x824fe88c || pc==0x824fe8fc || pc==0x824fe8bc){
        unsigned user=r[3],error=0;
        const char name[]="Player 1";
        if(pc==0x824fe89c)error=user==0; // SignedInLocally
        else if(user)error=user<4?1317:87;
        else if(pc==0x824fe88c){
            unsigned len=(uint32_t)r[5];
            if(!len || !r[4])error=87;
            else{
                if(len>sizeof name)len=sizeof name;
                uint8_t *p=map(r[4],len);if(!p)return;
                for(unsigned i=0;i<len-1;i++)p[i]=name[i];
                p[len-1]=0;
            }
        }else if(!r[5])error=87;
        else if(pc==0x824fe8bc){
            uint8_t *p=map(r[5],4);if(!p)return;
            store_be(p,0); // No online privileges.
        }else{
            unsigned info=pc==0x824fe86c;
            uint8_t *p=map(r[5],info?40:8);if(!p)return;
            if(!info && !(r[4]&1)){store_be(p,0);store_be(p+4,0);error=1317;}
            else{
                store_be(p,0xe0000000);store_be(p+4,1);
                if(info){
                    for(unsigned i=8;i<40;i++)p[i]=0;
                    store_be(p+12,1);
                    for(unsigned i=0;i<sizeof name;i++)p[24+i]=name[i];
                }
            }
        }
        r[3]=error;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe9cc){
        unsigned id=1;
        while(id<512 && cpu.handles[id].kind)id++;
        if(id==512)goto unsupported;
        // Notification listener. Keep pending system events per handle
        // so polling one listener cannot consume another listener's event.
        cpu.handles[id].kind=HANDLE_NOTIFY;cpu.handles[id].count=0;
        cpu.handles[id].limit=(uint32_t)r[3];
        r[3]=id*4;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe90c){
        // Keep the offline player selected. Notify system listeners that
        // the local sign-in request completed and the dashboard closed.
        for(unsigned i=1;i<512;i++)
            if(cpu.handles[i].kind==HANDLE_NOTIFY && (cpu.handles[i].limit&1))
                cpu.handles[i].count|=3;
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe83c){
        unsigned id=(uint32_t)r[3]>>2,filter=r[4],event=0;
        uint8_t *out=r[5]?map(r[5],4):0,*param=r[6]?map(r[6],4):0;
        if(cpu.fault)return;
        if(out && !(r[3]&3) && id<512 && cpu.handles[id].kind==HANDLE_NOTIFY){
            uint32_t *bits=&cpu.handles[id].count;
            if((*bits&1) && (!filter || filter==10)){event=10;*bits&=~1u;}
            else if((*bits&2) && (!filter || filter==9)){event=9;*bits&=~2u;}
        }
        if(out)store_be(out,event);
        if(param)store_be(param,event==10);
        r[3]=!!event;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe84c){
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe8cc){ // No dashboard version advertised by this kernel.
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe9ec || pc==0x824fe9dc || pc==0x824fe9fc){
        unsigned user=r[3],flags=r[4];
        if(((flags&255) && !(flags&1)) || (user && (user&255)!=255 && !(flags&0x40000000)))r[3]=1167;
        else{
            if(pc==0x824fe9dc){
                uint8_t *p=map(r[5],20);if(!p)return;
                store_be(p,0x01010000); // Standard gamepad, no vibration.
                store_be(p+4,0xf33fffff); // Buttons and both triggers.
                store_be(p+8,0xffc00000); // LX only.
                store_be(p+12,0);store_be(p+16,0);
            }else if(pc==0x824fe9ec && r[5]){
                uint8_t *p=map(r[5],16);if(!p)return;
                for(unsigned i=0;i<16;i++)p[i]=cpu.pad[i];
            }
            r[3]=0;
        }
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fe85c){
        r[3]=0xffff;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feadc || pc==0x824feacc || pc==0x824fed2c){
        // Fixed VGA, English, 50 MHz time base.
        r[3]=pc==0x824feadc?6:pc==0x824feacc?1:50000000;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feafc){
        uint8_t *p=map(r[3],4);
        if(!p)return;
        store_be(p,header_field(0x40006));r[3]=0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fed1c){ // FILETIME epoch anchored at 2000-01-01 UTC.
        uint8_t *p=map(r[3],8);
        if(!p)return;
        uint64_t time=125911584000000000ull+cpu.ticks/320;
        store_be(p,time>>32);store_be(p+4,time);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824feccc || pc==0x824fef6c){
        int persist=pc==0x824fef6c;
        uint8_t *out=persist && r[4]?map(r[4],4):0;
        if(cpu.fault)return;
        if(persist && !out){r[3]=1;cpu.pc=cpu.lr&~3u;cpu.retired++;return;}
        uint32_t size=r[4],protect=r[5],align=r[8];
        if(persist){size=64;protect=4;align=4096;}
        uint32_t page=protect&0x20000000?65536:protect&0x80000000?16777216:4096;
        if(!(protect&6) || !size || size>sizeof physical || align>sizeof physical)goto unsupported;
        if(align<page)align=page;
        if(align&(align-1))goto unsupported;
        unsigned slot=0;
        while(slot<256 && cpu.blocks[slot].size)++slot;
        if(slot==256)goto unsupported;
        uint32_t offset=0;
        size=(size+page-1)&-page;
        for(;;){
            unsigned i;
            for(i=0;i<256;i++){
                uint32_t pos=cpu.blocks[i].offset,len=cpu.blocks[i].size;
                if(len && offset<pos+len && offset+size>pos){
                    offset=(pos+len+align-1)&-align;break;
                }
            }
            if(i==256)break;
        }
        if(offset>sizeof physical-size || (!persist && (PHYS+offset<r[6] ||
           PHYS+offset+size-1>(uint32_t)r[7])))goto unsupported;
        if(cpu.physical_used<offset+size)cpu.physical_used=offset+size;
        cpu.blocks[slot].offset=offset;cpu.blocks[slot].size=size;
        r[3]=PHYS+offset+(page==65536?0xa0000000u:page==4096?0xdffff000u:0xc0000000u);
        cpu.blocks[slot].address=r[3];
        if(persist){store_be(out,r[3]);r[3]=1;}
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fecdc){
        unsigned i=0;
        while(i<256 && (!cpu.blocks[i].size || cpu.blocks[i].address!=(uint32_t)r[4]))i++;
        if(i==256)goto unsupported;
        uint32_t off=cpu.blocks[i].offset;
        for(unsigned j=0;j<cpu.blocks[i].size;j++)physical[off+j]=0;
        cpu.blocks[i].offset=cpu.blocks[i].size=cpu.blocks[i].address=0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fefec){
        if((uint32_t)r[3]<0xa0000000u)goto unsupported;
        r[3]=(r[3]&0x1fffffff)+((uint32_t)r[3]>=0xe0000000u?4096:0);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc>=0x824fe82c && (file_call(pc) || thread_call(pc) || audio_call(pc) || video_call(pc)))return;
    if(pc==0x824fecec || pc==0x824fec7c || pc==0x824ff59c){
        if(r[4])goto unsupported;
        uint8_t *out=map(r[3],4);
        if(!out)return;
        unsigned id=1;
        while(id<512 && cpu.handles[id].kind)++id;
        if(id==512)goto unsupported;
        cpu.handles[id].kind=pc==0x824fecec?1:pc==0x824ff59c?2:r[5]?3:4;
        cpu.handles[id].count=pc==0x824fec7c?!!r[6]:r[5];
        cpu.handles[id].limit=r[6];cpu.handles[id].owner=cpu.active;
        store_be(out,id*4);
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fec2c || pc==0x824fec8c || pc==0x824fecfc || pc==0x824fee3c ||
       pc==0x824fee5c || pc==0x824ff5ac){
        unsigned id=(uint32_t)r[3]/4;
        if((r[3]&3) || id>=512 || !cpu.handles[id].kind)goto unsupported;
        unsigned kind=cpu.handles[id].kind,status=0;
        uint32_t *count=&cpu.handles[id].count;
        if(pc==0x824fec2c){cpu.handles[id].kind=0;*count=0;cpu.handles[id].limit=0;}
        else if(pc==0x824fec8c){
            if(kind==1 && (!*count || cpu.handles[id].owner==cpu.active)){
                cpu.handles[id].owner=cpu.active;(*count)++;
            }else if(kind==5 && cpu.threads[cpu.handles[id].limit].finished)status=0;
            else if(kind==HANDLE_NOTIFY && *count)status=0; // Polling consumes notifications, waiting does not.
            else if(kind>=2 && kind<=4 && *count){if(kind!=4)--*count;}
            else{
                if(!r[6]){
                    cpu.threads[cpu.active].wait=id;
                    if(!schedule())cpu.fault=6;
                    return;
                }
                uint8_t *t=map(r[6],8);
                if(!t)return;
                Thread *caller=&cpu.threads[cpu.active];
                if(!caller->deadline)caller->deadline=deadline(read_be(t,8));
                if(caller->deadline>cpu.ticks){
                    caller->wait=id;
                    if(!schedule())cpu.fault=6;
                    return;
                }
                status=0x102;
            }
            cpu.threads[cpu.active].deadline=0;
            cpu.threads[cpu.active].wait=0;
        }else if(pc==0x824fecfc && kind==1 && cpu.handles[id].owner==cpu.active && *count)--*count;
        else if(pc==0x824ff5ac && kind==2){
            if(r[4]>cpu.handles[id].limit-*count)goto unsupported;
            if(r[5]){uint8_t *p=map(r[5],4);if(!p)return;store_be(p,*count);}
            *count+=r[4];
        }else if(kind>=3 && (pc==0x824fee3c || pc==0x824fee5c)){
            if(pc==0x824fee5c && r[4]){uint8_t *p=map(r[4],4);if(!p)return;store_be(p,*count);}
            *count=pc==0x824fee5c;
        }else goto unsupported;
        r[3]=status;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824febdc){
        if(r[3]!=MODULE+0x300 && r[3]!=MODULE+0x600)goto unsupported;
        uint8_t *refs=map(r[3]+0x40,2);
        if(!refs)return;
        unsigned count=read_be(refs,2);
        if(count<2)goto unsupported;
        --count;refs[0]=count>>8;refs[1]=count;
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fec1c || pc==0x824febfc){
        uint8_t *out=map(pc==0x824febfc?r[6]:r[4],4);
        if(!out)return;
        uint32_t module=MODULE+0x100;
        if(r[3]){
            uint8_t *p=map(r[3],8);
            if(!p)return;
            if(read_be(p,8)==0x78616d2e78657800ull)module=MODULE+0x300;
            else if(read_be(p,8)==0x78626f786b726e6cull && map(r[3],13) &&
                    read_be(p+8,5)==0x2e65786500ull)module=MODULE+0x600;
            else goto unsupported;
        }
        if(pc==0x824febfc){
            uint8_t *refs=map(module+0x40,2);
            if(!refs)return;
            unsigned count=read_be(refs,2)+1;
            refs[0]=count>>8;refs[1]=count;
        }
        store_be(out,module);r[3]=0;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824febec){
        if((r[3]!=MODULE+0x300 && r[3]!=MODULE+0x600) || r[4]>=65536)goto unsupported;
        uint8_t *out=map(r[5],4);
        if(!out)return;
        uint32_t address=0;
        int krnl=r[3]==MODULE+0x600;
        for(unsigned i=0x4fe82c;i<=0x4ff71c;i+=16)
            if(read_be(image+i,4)==((krnl?0x01010000u:0x01000000u)|r[4])){address=BASE+i;break;}
        store_be(out,address);r[3]=address?0:0xc000007a;
        cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
decode:
    execute_ppc(pc,w,&budget);
#ifdef DAYTONA_BLOCKS
retired:
#endif
    // Continue in the interpreter until the next observable event. The
    // outer dispatcher owns the first tick, scheduling and all interrupts.
    if(budget && !cpu.fault && cpu.pc!=0x82130d90){
        budget--;
        cpu.slice++;cpu.ticks++;
        goto again;
    }
    return;
unsupported:
    cpu.fault=1;
}
__attribute__((target("sse4.1"),always_inline)) static inline void execute_ppc(uint32_t pc,uint32_t w,unsigned *left){
    uint32_t next=pc+4;
    unsigned op=w>>26,d=w>>21&31,a=w>>16&31,b=w>>11&31,xo=w>>1&1023;
    uint64_t *r=cpu.r,ra=a?r[a]:0;
    int64_t imm=(int16_t)w;
    switch(op){
    case 4:{
        uint8_t (*vr)[16]=cpu.threads[cpu.active].vr;
        unsigned vd=d+((w&12)<<3),fn=w&0x7f3;
        unsigned vx=w&2047;
        if(vx==0x24c){ // vsplth
            unsigned p=2*(a&7);
            uint8_t hi=vr[b][p],lo=vr[b][p+1];
            for(unsigned i=0;i<16;i+=2){vr[d][i]=hi;vr[d][i+1]=lo;}
            break;
        }
        if(vx==10 || vx==74){ // vaddfp / vsubfp
            for(unsigned i=0;i<16;i+=4){
                union {uint32_t u;float f;} x,y,t;
                x.u=read_be(vr[a]+i,4);y.u=read_be(vr[b]+i,4);
                t.f=(vx&64)?x.f-y.f:x.f+y.f;
                store_be(vr[d]+i,t.u);
            }
            break;
        }
        if(vx==0x080){ // vadduwm
            for(unsigned i=0;i<16;i+=4)
                store_be(vr[d]+i,(uint32_t)read_be(vr[a]+i,4)+(uint32_t)read_be(vr[b]+i,4));
            break;
        }
        if(vx==0x30c || vx==0x20c){
            uint8_t v=vx==0x30c?(a^16)-16:vr[b][a&15];
            for(unsigned i=0;i<16;i++)vr[d][i]=v;
            break;
        }
        if(vx==0x28c){
            uint32_t word=read_be(vr[b]+4*(a&3),4);
            for(unsigned i=0;i<4;i++)store_be(vr[d]+4*i,word);
            break;
        }
        if(vx==0x104 || vx==0x484 || vx==0x4c4 || vx==0x404){
            for(unsigned i=0;i<16;i++){
                unsigned x=vr[a][i],y=vr[b][i];
                vr[d][i]=vx==0x104?x<<(y&7):vx==0x484?x|y:vx==0x4c4?x^y:x&y;
            }
            break;
        }
        if((vx&1023)==0x206){ // vcmpgtub
            unsigned hits=0;
            for(unsigned i=0;i<16;i++){
                unsigned hit=vr[a][i]>vr[b][i];
                vr[d][i]=0u-hit;hits+=hit;
            }
            if(vx&1024)cpu.cr=(cpu.cr&~0xf0u)|(hits==16?128:hits?0:32);
            break;
        }
        if((vx&63)==42){ // vsel
            for(unsigned i=0;i<16;i++){
                unsigned mask=vr[(w>>6)&31][i];
                vr[d][i]=(vr[a][i]&~mask)|(vr[b][i]&mask);
            }
            break;
        }
        if((vx&63)==43){
            uint8_t tmp[16];
            for(unsigned i=0;i<16;i++){
                unsigned idx=vr[(w>>6)&31][i]&31;
                tmp[i]=vr[idx<16?a:b][idx&15];
            }
            for(unsigned i=0;i<16;i++)vr[d][i]=tmp[i];
            break;
        }
        if((vx&63)==46 || (vx&63)==47){
            for(unsigned i=0;i<16;i+=4){
                union {float f;uint32_t u;} x,y,z,t;
                x.u=read_be(vr[a]+i,4);y.u=read_be(vr[b]+i,4);
                z.u=read_be(vr[(w>>6)&31]+i,4);
                t.f=(vx&1)?y.f-x.f*z.f:x.f*z.f+y.f;
                store_be(vr[d]+i,t.u);
            }
            break;
        }
        if((vx&0x30)==0x30){
            unsigned va=a+(w&32)+((w&0x400)>>4),vb=b+((w&3)<<5),s=(w>>6)&15;
            uint8_t buf[16];
            for(unsigned j=0;j<16;j++)buf[j]=vr[j+s<16?va:vb][(j+s)&15];
            for(unsigned j=0;j<16;j++)vr[vd][j]=buf[j];
            break;
        }
        if(fn==0x183 || fn==0x83){
            unsigned addr=ra+r[b],idx=addr&12;
            uint8_t *p=map(addr&~3u,4);if(!p)return;
            for(unsigned i=0;i<4;i++){
                if(fn==0x183)p[i]=vr[vd][idx+i];
                else vr[vd][idx+i]=p[i];
            }
            break;
        }
        if(fn==0x403 || fn==0x443 || fn==0x603 || fn==0x643){
            uint32_t addr=ra+r[b],offset=addr&15;
            uint8_t *p=map(addr&~15u,16);if(!p)return;
            for(unsigned i=0;i<16;i++)
                vr[vd][i]=(fn&64)?(i+offset>=16?p[i+offset-16]:0):(i+offset<16?p[i+offset]:0);
            break;
        }
        if(fn!=0xc3 && fn!=0x1c3 && fn!=0x503 && fn!=0x543)goto unsupported;
        uint32_t addr=ra+r[b];
        uint8_t *p=map(addr&~15u,16);if(!p)return;
        unsigned x=addr&15;
        if(fn==0xc3)for(unsigned i=0;i<16;i++)vr[vd][i]=p[i];
        else if(fn==0x1c3)for(unsigned i=0;i<16;i++)p[i]=vr[vd][i];
        else if(fn==0x503)for(unsigned i=x;i<16;i++)p[i]=vr[vd][i-x];
        else if(fn==0x543)for(unsigned i=0;i<x;i++)p[i]=vr[vd][16-x+i];
        else goto unsupported;
        break;
    }
    case 6:{
        uint8_t (*vr)[16]=cpu.threads[cpu.active].vr;
        unsigned vd=d+((w&12)<<3),vb=b+((w&3)<<5);
        unsigned fn=(w>>4)&127;
        uint32_t value;
        if((w&0x630)==0x210){ // vpermwi128
            unsigned perm=a|((w>>1)&224);
            uint32_t tmp[4];
            for(unsigned i=0;i<4;i++)
                tmp[i]=read_be(vr[vb]+4*((perm>>(6-2*i))&3),4);
            for(unsigned i=0;i<4;i++)store_be(vr[vd]+4*i,tmp[i]);
            break;
        }
        if((w&0x390)==0x300){ // vmrghw128 / vmrglw128
            unsigned va=a+(w&32)+((w&0x400)>>4),start=(w&64)?8:0;
            uint32_t tmp[4];
            for(unsigned i=0;i<4;i++)
                tmp[i]=read_be(vr[i&1?vb:va]+start+4*(i/2),4);
            for(unsigned i=0;i<4;i++)store_be(vr[vd]+4*i,tmp[i]);
            break;
        }
        if((w&0x730)==0x710){ // vrlimi128
            unsigned rot=(w>>6)&3;
            uint32_t temp[4];
            for(unsigned i=0;i<4;i++)temp[i]=read_be(vr[vb]+4*((i+rot)&3),4);
            for(unsigned i=0;i<4;i++)if(a&(8>>i))store_be(vr[vd]+4*i,temp[i]);
            break;
        }
        unsigned cmp=w&0x390;
        if(cmp==0 || cmp==0x80 || cmp==0x100 || cmp==0x200){
            unsigned va=a+(w&32)+((w&0x400)>>4),hits=0;
            for(unsigned i=0;i<16;i+=4){
                union {uint32_t u;float f;} x,y;
                x.u=read_be(vr[va]+i,4);y.u=read_be(vr[vb]+i,4);
                unsigned hit=cmp==0?x.f==y.f:cmp==0x80?x.f>=y.f:cmp==0x100?x.f>y.f:x.u==y.u;
                hits+=hit;store_be(vr[vd]+i,0u-hit);
            }
            if(w&64)cpu.cr=(cpu.cr&~0xf0u)|(hits==4?128:hits?0:32);
            break;
        }
        if(!a && (fn==0x7a || fn==0x7e || fn==0x38 || fn==0x3c)){
            uint8_t tmp[8];
            for(unsigned i=0;i<8;i++)tmp[i]=vr[vb][i+((w&64)?8:0)];
            if(w&32){ // vupkhsh128 / vupklsh128
                for(unsigned i=0;i<4;i++)
                    store_be(vr[vd]+4*i,(int16_t)read_be(tmp+2*i,2));
            }else{ // vupkhsb128 / vupklsb128
                for(unsigned i=0;i<8;i++){
                    vr[vd][2*i]=0u-(tmp[i]>>7);
                    vr[vd][2*i+1]=tmp[i];
                }
            }
            break;
        }
        if((w&0x3d0)==0xd0 || (w&0x3d0)==0x1d0){ // vslw128 / vsrw128
            unsigned va=a+(w&32)+((w&0x400)>>4);
            for(unsigned i=0;i<16;i+=4){
                uint32_t x=read_be(vr[va]+i,4),n=vr[vb][i+3]&31;
                store_be(vr[vd]+i,(w&256)?x>>n:x<<n);
            }
            break;
        }
        if((w&0x3d0)==0x280 || (w&0x3d0)==0x2c0 || fn==0x37 || fn==0x23 ||
           fn==0x27 || fn==0x2b || fn==0x2f || fn==0x33 || fn==0x3b || fn==0x3f){
            unsigned va=a+(w&32)+((w&0x400)>>4);
            for(unsigned i=0;i<16;i+=4){
                union {uint32_t u;float f;} x,y,v;
                x.u=read_be(vr[va]+i,4);y.u=read_be(vr[vb]+i,4);
                if(!(w&16))v.f=(w&64)?(x.f<y.f?x.f:y.f):(x.f>y.f?x.f:y.f);
                else if(fn==0x37)v.f=__builtin_nearbyintf(y.f);
                else if(fn==0x33)v.f=__builtin_floorf(y.f);
                else if(fn==0x3b)v.f=__builtin_ceilf(y.f);
                else if(fn==0x3f)v.f=__builtin_truncf(y.f);
                else if(fn==0x2b)v.f=(float)(int32_t)y.u/(1u<<a);
                else if(fn==0x2f)v.f=(float)y.u/(1u<<a);
                else{
                    float f=y.f*(1u<<a);
                    if(fn==0x23)v.u=!(f>=-0x1p31f)?INT32_MIN:f>=0x1p31f?INT32_MAX:(int32_t)f;
                    else v.u=!(f>=0)?0:f>=0x1p32f?UINT32_MAX:(uint32_t)f;
                }
                store_be(vr[vd]+i,v.u);
            }
            break;
        }
        if(fn==0x7f && a==0){
            uint32_t color=read_be(vr[vb]+12,4);
            for(unsigned i=0;i<4;i++)
                store_be(vr[vd]+i*4,0x3f800000|((color>>((2-i)&3)*8)&255));
            break;
        }
        if(fn==0x77)value=(a^16)-16;
        else if(fn==0x73)value=read_be(vr[vb]+4*(a&3),4);
        else goto unsupported;
        for(unsigned i=0;i<4;i++)store_be(vr[vd]+i*4,value);
        break;
    }
    case 5:{

        uint8_t (*vr)[16]=cpu.threads[cpu.active].vr;
        unsigned vd=d+((w&12)<<3),va=a+(w&32)+((w&0x400)>>4),vb=b+((w&3)<<5);
        uint8_t tmp[16];
        if(w&16){
            unsigned fn=(w>>6)&15;
            if(fn==6 || fn==7){
                union {float f;uint32_t u;} x,y,v;
                float term[4]={0};
                for(unsigned i=0;i<fn-3;i++){
                    x.u=read_be(vr[va]+i*4,4);y.u=read_be(vr[vb]+i*4,4);
                    term[i]=x.f*y.f;
                }
                v.f=(term[0]+term[1])+(term[2]+term[3]);
                for(unsigned i=0;i<4;i++)store_be(vr[vd]+4*i,v.u);
                break;
            }
            for(unsigned i=0;i<16;i+=4){
                union {float f;uint32_t u;} x,y,z,t;
                x.u=read_be(vr[va]+i,4);y.u=read_be(vr[vb]+i,4);z.u=read_be(vr[vd]+i,4);
                switch(fn){
                case 0:t.f=x.f+y.f;break;
                case 1:t.f=x.f-y.f;break;
                case 2:t.f=x.f*y.f;break;
                case 3:t.f=fused(x.f,y.f,z.f);break;
                case 4:t.f=fused(x.f,z.f,y.f);break;
                case 5:t.f=-fused(x.f,y.f,-z.f);break;
                case 8:t.u=x.u&y.u;break;
                case 10:t.u=~(x.u|y.u);break;
                case 11:t.u=x.u|y.u;break;
                case 12:t.u=x.u^y.u;break;
                case 13:t.u=(x.u&~z.u)|(y.u&z.u);break;
                default:goto unsupported;
                }
                store_be(vr[vd]+i,t.u);
            }
            break;
        }
        if(w&0x200)goto unsupported;
        for(unsigned i=0;i<16;i++){
            unsigned idx=vr[(w>>6)&7][i]&31;
            tmp[i]=vr[idx<16?va:vb][idx&15];
        }
        for(unsigned i=0;i<16;i++)vr[vd][i]=tmp[i];
        break;
    }
    case 2:{
        int64_t x=r[a],y=imm;
        unsigned flags=(x<y?16:x>y?8:4)|((uint64_t)x<(uint64_t)y?2:(uint64_t)x>(uint64_t)y?1:0);
        if(flags&d){cpu.fault=4;return;}
        break;
    }
    case 3:{
        int32_t x=r[a],y=imm;
        unsigned flags=(x<y?16:x>y?8:4)|((uint32_t)x<(uint32_t)y?2:(uint32_t)x>(uint32_t)y?1:0);
        if(flags&d){cpu.fault=4;return;}
        break;
    }
    case 10:case 11:{
        if(d&1){
            if(op==11)compare(d>>2,(int64_t)r[a],imm);
            else compare(d>>2,(int64_t)(r[a]^1ull<<63),(int64_t)((uint16_t)w^1ull<<63));
            break;
        }
        int64_t x=(uint32_t)r[a],y=(uint16_t)w;
        if(op==11){x=(int32_t)r[a];y=imm;}
        compare(d>>2,x,y);
        break;
    }
    case 19:
        if(xo==150)break; // isync
        if(xo!=16 && !(xo==528 && (d&4)))goto unsupported;
        // fall through
    case 16:{
        if(!(d&4))cpu.ctr--;
        int ctr_ok=(d&4)||((cpu.ctr!=0)!=!!(d&2));
        int cr_ok=(d&16)||(((cpu.cr>>(31-a))&1)==!!(d&8));
        if(ctr_ok && cr_ok)next=op==19?((xo==528?cpu.ctr:cpu.lr)&~3u):((w&2)?0:pc)+(imm&~3);
        if(w&1)cpu.lr=pc+4;
        break;
    }
    case 7:r[d]=r[a]*imm;break;
    case 26:r[a]=r[d]^(uint16_t)w;break;
    case 27:r[a]=r[d]^(w<<16);break;
    case 29:r[a]=r[d]&(w<<16);compare(0,r[a],0);break;
    case 8:
        cpu.carry=(uint64_t)imm>=r[a];r[d]=imm-r[a];break;
    case 12:case 13:
        cpu.carry=r[a]>UINT64_MAX-(uint64_t)imm;
        r[d]=r[a]+imm;
        if(op==13)compare(0,(int32_t)r[d],0);
        break;
    case 14:r[d]=ra+imm;break;
    case 15:r[d]=ra+imm*65536;break;
    case 24:r[a]=r[d]|(uint16_t)w;break;
    case 25:r[a]=r[d]|(w<<16);break;
    case 18:
        next=((w&2)?0:pc)+((int32_t)(w<<6)>>6 & ~3);
        if(w&1)cpu.lr=pc+4;
        break;
    case 20:case 21:case 23:{
        unsigned mb=w>>6&31,me=w>>1&31;
        uint32_t lo=~0u>>mb,hi=~0u<<(31-me);
        uint32_t val=r[d];
        unsigned sh=op==23?r[b]&31:b;
        uint32_t mask=mb<=me?(lo&hi):(lo|hi);
        uint32_t rot=(val<<sh)|(val>>((32-sh)&31));
        r[a]=(rot&mask)|(op==20?r[a]&~(uint64_t)mask:0);
        if(w&1)compare(0,r[a],0);
        break;
    }
    case 28:r[a]=r[d]&(uint16_t)w;compare(0,r[a],0);break;
    case 48:case 49:case 50:case 51:case 52:case 53:case 54:case 55:{
        uint32_t address=ra+imm,n=(op&2)?8:4;
        if((op&1) && !a)goto unsupported;
        uint8_t *p=map(address,n);
        if(!p)return;
        union {float f;uint32_t bits;} v;
        if(op<52){
            if(n==8)cpu.fp[d].bits=read_be(p,8);
            else{v.bits=read_be(p,4);cpu.fp[d].f=v.f;}
        }else if(n==8){
            store_be(p,cpu.fp[d].bits>>32);store_be(p+4,cpu.fp[d].bits);
        }else{v.f=cpu.fp[d].f;store_be(p,v.bits);}
        if(op&1)r[a]=address;
        break;
    }
    case 59:case 63:{
        double x=cpu.fp[a].f,y=cpu.fp[b].f,z=cpu.fp[(w>>6)&31].f,v;
        if(w&1)goto unsupported;
        if(op==63 && (xo==0 || xo==32)){
            unsigned shift=28-(d>>2)*4;
            unsigned flags=x<y?8:x>y?4:x==y?2:1;
            cpu.cr=(cpu.cr&~(15u<<shift))|(flags<<shift);break;
        }
        if(op==63 && xo==583){cpu.fp[d].bits=cpu.fpscr;break;}
        if(op==63 && xo==711){
            for(unsigned i=0;i<8;i++)if(w&(1u<<(17+i))){
                unsigned mask=15u<<(4*i);
                cpu.fpscr=(cpu.fpscr&~mask)|(cpu.fp[b].bits&mask);
            }
            break;
        }
        if(op==63 && xo==15){
            int32_t n=!(y>=-2147483648.)?INT32_MIN:y>=2147483648.?INT32_MAX:(int32_t)y;
            cpu.fp[d].bits=0xfff8000000000000ull|(uint32_t)n;break;
        }
        if(op==63 && (xo==814 || xo==14)){
            double rounded;
            switch(cpu.fpscr&3){
            case 1:rounded=__builtin_trunc(y);break;
            case 2:rounded=__builtin_ceil(y);break;
            case 3:rounded=__builtin_floor(y);break;
            default:rounded=__builtin_nearbyint(y);break;
            }
            if(xo==814)cpu.fp[d].bits=!(rounded>=-0x1p63)?INT64_MIN:rounded>=0x1p63?INT64_MAX:(int64_t)rounded;
            else cpu.fp[d].bits=0xfff8000000000000ull|(uint32_t)(!(rounded>=-0x1p31)?INT32_MIN:rounded>=0x1p31?INT32_MAX:(int32_t)rounded);
            break;
        }
        if(op==63 && xo==815){
            cpu.fp[d].bits=!(y>=-0x1p63)?INT64_MIN:y>=0x1p63?INT64_MAX:(int64_t)y;break;
        }
        if(op==63 && xo==846){cpu.fp[d].f=(int64_t)cpu.fp[b].bits;break;}
        if(op==63 && xo==72){cpu.fp[d].bits=cpu.fp[b].bits;break;}
        if(op==63 && xo==12)v=(float)y;
        else if(op==63 && xo==40)v=-y;
        else if(op==63 && xo==264)v=__builtin_fabs(y);
        else if(xo==18)v=x/y;
        else if(xo==20)v=x-y;
        else if(xo==21)v=x+y;
        else if(xo==22)__asm__("sqrtsd %1,%0":"=x"(v):"x"(y));

        else if((xo&31)>=28){
            v=fused(x,z,(xo&1)?y:-y);
            if(xo&2)v=-v;
        }
        else if((xo&31)==25)v=x*z;
        else if((xo&31)==23 && op==63)v=x>=0?z:y;
        else goto unsupported;
        cpu.fp[d].f=op==59?(double)(float)v:v;
        break;
    }
    case 30:{
        unsigned form=(w>>2)&7,sh=b|((w&2)<<4),m=((w>>6)&31)|(w&32);
        if(form>=4){if(form!=4)goto unsupported;sh=r[b]&63;form=(w>>1)&1;}
        uint64_t val=r[d],rot=(val<<sh)|(val>>((64-sh)&63));
        unsigned mb=form==1?0:m,me=form==0?63:form==1?m:63-sh;
        uint64_t lo=UINT64_MAX>>mb,hi=UINT64_MAX<<(63-me);
        uint64_t mask=mb<=me?(lo&hi):(lo|hi);
        r[a]=(rot&mask)|(form==3?r[a]&~mask:0);
        if(w&1)compare(0,(int64_t)r[a],0);
        break;
    }
    case 31:
        // Low-priority spin hint (or r1,r1,r1). Allow virtual time to
        // progress between polls without crossing a display interrupt.
        if(w==0x7c210b78 && !video.irq_active && (cpu.msr&0x8000) &&
           video.callback && video.pending && cpu.ticks<video.next_vblank){
            uint64_t remaining=video.next_vblank-cpu.ticks;
            cpu.ticks+=remaining<32000?remaining:32000;
            *left=0;
            break;
        }
        if((xo==0 || xo==32) && (d&1)){
            uint64_t bias=xo==32?1ull<<63:0;
            compare(d>>2,(int64_t)(r[a]^bias),(int64_t)(r[b]^bias));break;
        }
        if(xo==0 || xo==32){
            if(xo==0) compare(d>>2,(int32_t)r[a],(int32_t)r[b]);
            else compare(d>>2,(uint32_t)r[a],(uint32_t)r[b]);
            break;
        }
        if(xo==371 || (xo==339 && b==8 && (a==12 || a==13))){
            if(b!=8 || (a!=12 && a!=13))goto unsupported;
            r[d]=(cpu.ticks/64)>>(a==13?32:0);break;
        }
        if(xo==58){
            r[a]=r[d]?__builtin_clzll(r[d]):64;
            if(w&1)compare(0,r[a],0);break;
        }
        if(xo==73 || xo==9){
            if(xo==73)r[d]=((__int128)(int64_t)r[a]*(int64_t)r[b])>>64;
            else r[d]=((unsigned __int128)r[a]*r[b])>>64;
            if(w&1)compare(0,(int64_t)r[d],0);break;
        }
        if(xo==826 || xo==827 || xo==794 || xo==27 || xo==539){
            unsigned n=xo>=826?(b|((xo&1)<<5)):r[b]&127;
            uint64_t v=r[d];
            if(xo==27)v=n<64?v<<n:0;
            else if(xo==539)v=n<64?v>>n:0;
            else{
                cpu.carry=(int64_t)v<0 && (n>=64 || (v&((1ull<<n)-1)));
                v=(int64_t)v>>(n>63?63:n);
            }
            r[a]=v;if(w&1)compare(0,(int64_t)v,0);break;
        }
        if(xo==457 || xo==489 || xo==233){
            uint64_t x=r[a],y=r[b];
            if(xo==457)r[d]=y?x/y:0;
            if(xo==489)r[d]=(!y || (x==(1ull<<63) && y==UINT64_MAX))?0:(int64_t)x/(int64_t)y;
            if(xo==233)r[d]=x*y;
            if(w&1)compare(0,(int64_t)r[d],0);
            break;
        }
        if(xo==459 || xo==491 || xo==11 || xo==75){
            uint32_t x=r[a],y=r[b];
            if(xo==459)r[d]=y?x/y:0;
            if(xo==491)r[d]=y?((int64_t)(int32_t)x/(int32_t)y):0;
            if(xo==11)r[d]=((uint64_t)x*y)>>32;
            if(xo==75)r[d]=((int64_t)(int32_t)x*(int32_t)y)>>32;
            if(w&1)compare(0,(int64_t)r[d],0);
            break;
        }
        if(xo==20 || xo==150 || xo==84 || xo==214){
            unsigned n=xo==84 || xo==214?8:4;
            uint32_t address=ra+r[b];
            uint8_t *p=map(address,n);
            if(!p)return;
            if(xo==20 || xo==84){
                cpu.reservation=address;cpu.has_reservation=n;r[d]=read_be(p,n);
            }else{
                int success=cpu.has_reservation==n && cpu.reservation==address;
                if(success)for(unsigned i=0;i<n;i++)p[n-i-1]=r[d]>>(i*8);
                cpu.cr=(cpu.cr&0x0fffffff)|(success?0x20000000:0);
                cpu.has_reservation=0;
            }
            break;
        }
        if(xo>=535 && xo<=759 && (xo&31)==23){
            unsigned update=xo&32;
            if(update && !a)goto unsupported;
            unsigned code=xo&~32u;
            unsigned n=(xo&64)?8:4;
            uint8_t *p=map(ra+r[b],n);if(!p)return;
            union {float f;uint32_t bits;} v;
            if(code==535){v.bits=read_be(p,4);cpu.fp[d].f=v.f;}
            if(code==599)cpu.fp[d].bits=read_be(p,8);
            if(code==663){v.f=cpu.fp[d].f;store_be(p,v.bits);}
            if(code==727){store_be(p,cpu.fp[d].bits>>32);store_be(p+4,cpu.fp[d].bits);}
            if(update)r[a]=(uint32_t)(ra+r[b]);
            break;
        }
        if(xo==534 || xo==790 || xo==662 || xo==918 || xo==532 || xo==660){
            unsigned n=xo==532 || xo==660?8:xo==790 || xo==918?2:4;
            uint8_t *p=map(ra+r[b],n);if(!p)return;
            if(xo==534 || xo==790 || xo==532){
                uint64_t value=0;
                for(unsigned i=0;i<n;i++)value|=(uint64_t)p[i]<<(8*i);
                r[d]=value;
            }else{
                for(unsigned i=0;i<n;i++)p[i]=r[d]>>(8*i);
            }
            break;
        }
        if(xo==983){
            uint8_t *p=map(ra+r[b],4);if(!p)return;store_be(p,cpu.fp[d].bits);break;
        }
        if(xo==83){r[d]=cpu.msr;break;}
        if(xo==178 && (w&0x10000)){
            cpu.msr=(cpu.msr&~0x8002ull)|(r[d]&0x8002);break;
        }
        if(xo==19){r[d]=cpu.cr;break;}
        if(xo==598 || xo==854 || xo==982)break; // sync/eieio, sequential execution
        if(xo==341){
            uint8_t *p=map(ra+r[b],4);if(!p)return;
            r[d]=(int32_t)read_be(p,4);break;
        }
        if(xo==183 || xo==55 || xo==119 || xo==247 || xo==53 || xo==181){
            unsigned n=xo==183||xo==55?4:xo==119||xo==247?1:8;
            uint32_t addr=ra+r[b];
            if(!a || (xo<150 && a==d))goto unsupported;
            uint8_t *p=map(addr,n);if(!p)return;
            if(xo<150)r[d]=read_be(p,n);
            else for(unsigned i=0;i<n;i++)p[n-i-1]=r[d]>>(8*i);
            r[a]=addr;break;
        }
        if(xo==23 || xo==87 || xo==279 || xo==343 || xo==151 || xo==215 ||
           xo==407 || xo==21 || xo==149){
            unsigned n=xo==21||xo==149?8:xo==87||xo==215?1:xo>=279?2:4;
            uint8_t *p=map(ra+r[b],n);
            if(!p)return;
            if(xo==149 || xo==151 || xo==215 || xo==407){
                for(unsigned i=0;i<n;i++)p[n-i-1]=r[d]>>(8*i);
            }else r[d]=xo==343?(uint64_t)(int16_t)read_be(p,2):read_be(p,n);
            break;
        }
        if(xo==824 || xo==792 || xo==24 || xo==536 || xo==26 || xo==922 ||
           xo==954 || xo==986 || xo==284 || xo==476 || xo==412 || xo==316 || xo==124 || xo==60 || xo==444 || xo==28){
            uint64_t v=r[d],t=r[b];
            unsigned n=xo==824?b:t&63;
            switch(xo){
            case 824:case 792:
                cpu.carry=(int32_t)v<0 && ((uint32_t)v&((1ull<<n)-1));
                v=(int32_t)v>>(n>31?31:n);break;
            case 24:v=(uint32_t)(v<<n);break;
            case 536:v=(uint64_t)(uint32_t)v>>n;break;
            case 26:v=(uint32_t)v?__builtin_clz((uint32_t)v):32;break;
            case 922:v=(int16_t)v;break;
            case 954:v=(int8_t)v;break;
            case 986:v=(int32_t)v;break;
            case 284:v=~(v^t);break;
            case 476:v=~(v&t);break;
            case 412:v|=~t;break;
            case 316:v^=t;break;
            case 124:v=~(v|t);break;
            case 60:v&=~t;break;
            case 444:v|=t;break;
            case 28:v&=t;break;
            }
            r[a]=v;if(w&1)compare(0,(int64_t)v,0);break;
        }
        if(xo==234 || xo==232 || xo==200){
            uint64_t x=xo==234?r[a]:~r[a],y=xo==200?0:UINT64_MAX;
            unsigned c=cpu.carry;
            uint64_t v=x+y+c;
            cpu.carry=v<x || (c && v==x);r[d]=v;
            if(w&1)compare(0,(int64_t)v,0);break;
        }
        if(xo==202 || xo==104 || xo==235 || xo==266 || xo==40 || xo==10 || xo==138 || xo==8){
            uint64_t x=r[a],y=r[b],v;
            if(xo==104)v=-x;
            else if(xo==235)v=(int32_t)(x*y);
            else if(xo==40 || xo==8){v=y-x;if(xo==8)cpu.carry=y>=x;}
            else{
                if(xo==202)y=0;
                unsigned c=(xo==202 || xo==138)?cpu.carry:0;
                v=x+y+c;
                if(xo!=266)cpu.carry=v<x || (c && v==x);
            }
            // The title tests arithmetic record results in 32-bit mode.
            r[d]=v;if(w&1)compare(0,(int32_t)v,0);break;
        }
        if(xo==647 || xo==679 || xo==231 || xo==103){
            uint32_t addr=ra+r[b];
            uint8_t *p=map(addr&~15u,16),*v=cpu.threads[cpu.active].vr[d];
            if(!p)return;
            unsigned x=addr&15;
            if(xo==647)for(unsigned i=x;i<16;i++)p[i]=v[i-x];
            if(xo==679)for(unsigned i=0;i<x;i++)p[i]=v[16-x+i];
            if(xo==231)for(unsigned i=0;i<16;i++)p[i]=v[i];
            if(xo==103)for(unsigned i=0;i<16;i++)v[i]=p[i];
            break;
        }
        if(xo==6 || xo==38){
            unsigned start=(ra+r[b])&15;
            if(xo==38)start=16-start;
            for(unsigned i=0;i<16;i++)cpu.threads[cpu.active].vr[d][i]=start+i;
            break;
        }
        if(xo==1014){
            uint8_t *p=map((ra+r[b])&~127u,128);if(!p)return;
            for(unsigned i=0;i<128;i++)p[i]=0;
            break;
        }
        if(xo==278 || xo==246 || xo==86 || xo==54)break; // coherent data cache

        if(xo==136 && !(w&1)){
            uint64_t value=r[b]-r[a]-!cpu.carry;
            cpu.carry=r[b]>r[a] || (cpu.carry && r[b]==r[a]);
            r[d]=value;break;
        }
        if((xo==339 || xo==467) && (a==8 || a==9) && !b){
            uint64_t *spr=a==8?&cpu.lr:&cpu.ctr;
            if(xo==339)r[d]=*spr;else *spr=r[d];
        }else goto unsupported;
        break;
    case 32:case 33:case 34:case 35:case 36:case 37:case 38:case 39:case 40:case 41:case 42:case 43:case 44:case 45:case 58:case 62:{
        int load=op<=35 || (op>=40 && op<=43) || op==58;
        int update=(op<=45 && (op&1)) || (op>=58 && (w&3)==1);
        if(op==58 && (w&3)==2){
            uint8_t *p=map(ra+(imm&~3),4);if(!p)return;
            r[d]=(int32_t)read_be(p,4);break;
        }
        if((op>=58 && (w&2)) || (update && (!a || (load && d==a))))goto unsupported;
        unsigned n=op>=58?8:op>=40?2:(op&3)>=2?1:4;
        uint32_t addr=ra+(op>=58?(imm&~3):imm);

        if(op==32 && addr==0x7fc86544u){r[d]=1;break;}
        if(op==36 && addr==0x7fc86110u){video.irq_data=r[d];break;}
        if(op==36 && addr==0x7fc80714u){
            if(!gpu_submit(r[d])){cpu.address=video.ip;cpu.fault=8;return;}
            *left=0;
            break;
        }
        uint8_t *p=map(addr,n);
        if(!p)return;
        if(load)r[d]=(op==42 || op==43)?(uint64_t)(int16_t)read_be(p,n):read_be(p,n);
        else if(n==4)store_be(p,r[d]);
        else if(n==8){uint64_t x=__builtin_bswap64(r[d]);__builtin_memcpy(p,&x,8);}
        else if(n==2){uint16_t x=__builtin_bswap16(r[d]);__builtin_memcpy(p,&x,2);}
        else *p=r[d];
        if(update)r[a]=addr;
        break;
    }
    default:unsupported:cpu.fault=1;return;
    }
    cpu.pc=next;cpu.retired++;
}
static void step(void){run_instructions(0);}

// miniBox x86-64 ABI (MACHINE-SPEC section on syscalls).
// Install a stable guest thread pointer using the kit's waterbox musl ABI
// (src/thread/waterbox/__set_thread_area.c). No libc runs before Init.
static uintptr_t guest_tls[16] __attribute__((aligned(16)));
ECL_EXPORT void _start(void){
    uintptr_t *context;
    __asm__ volatile("mov %%gs:0x18,%0":"=r"(context));
    guest_tls[0]=(uintptr_t)guest_tls;
    context[0]=guest_tls[0];
}
static long vfs(long nr,long fd,long buf,long len){
    asm volatile("movabs $0x35f00000080, %%r11; call *%%r11"
        :"+a"(nr),"+D"(fd),"+S"(buf),"+d"(len)
        ::"memory","cc","rcx","r8","r9","r10","r11","rbx","r12","r13","r14","r15",
          "xmm0","xmm1","xmm2","xmm3","xmm4","xmm5","xmm6","xmm7",
          "xmm8","xmm9","xmm10","xmm11","xmm12","xmm13","xmm14","xmm15");
    return nr;
}
ECL_EXPORT int Init(void){
    if(!mount_live())return 0;
#ifdef DAYTONA_VULKAN
    if(vkready && !vk_open())return 0;
#endif
    long fd=open_slot("boot");
    if(fd<0)return 0;
    long got=vfs(0,fd,(long)image,sizeof image);
    long hdr=vfs(0,fd,(long)(kernel+0x1000),0x4000);
    vfs(3,fd,0,0);
    if(hdr!=0x4000 || read_be(kernel+0x1000,4)!=0x58455832)return 0;
    uint8_t header[4096];
    if(entries[14].size!=2379776)return 0;
    for(unsigned off=0;off<16384;off+=4096){
        if(!live_read(14,off,header,4096))return 0;
        for(unsigned j=0;j<4096;j++)if(kernel[0x1000+off+j]!=header[j])return 0;
    }
    store_be(image+0x570,MODULE+0x288);
    store_be(kernel+0x288,500);
    store_be(image+0x584,MODULE+0x2a0);
    kernel[0x2a0]=1;kernel[0x2a1]=40;store_be(kernel+0x2b0,UINT32_MAX);
    store_be(image+0x614,MODULE+0x224); // No certification monitor.
    store_be(image+0x61c,MODULE+0x280); // VdGlobalXamDevice
    store_be(image+0x620,MODULE+0x284); // VdGlobalDevice
    store_be(image+0x644,MODULE);
    store_be(image+0x704,MODULE+0x220); // No debug monitor.
    store_be(image+0x65c,MODULE+0x200);
    store_be(kernel+0x200,0x20);kernel[0x204]=6;
    store_be(image+0x64c,MODULE+0x240);
    const char cmd[]="\"default.xex\"";
    for(unsigned i=0;i<sizeof cmd;i++)kernel[0x240+i]=cmd[i];
    store_be(kernel,MODULE+0x100);
    kernel[0x141]=kernel[0x341]=kernel[0x641]=1;
    store_be(kernel+0x158,HEADER);
    if(got!=sizeof image || read_be(image+0x210e98,4)!=0x7d8802a6)return 0;
    xma[28]=1;
    cpu.thread_count=1;
    init_thread(0,0x82210e98,0);
    transfer(&cpu.threads[0],0);
    return 1;
}
ECL_EXPORT const char *GetLoadError(void){return "Expected matching World LIVE package and local boot.img";}
ECL_EXPORT void SetButton(int i,int down){
    if((unsigned)i<14)cpu.buttons=(cpu.buttons&~(1u<<i))|((unsigned)!!down<<i);
}
ECL_EXPORT void SetAxis(int i,int v){if(!i)cpu.steering=v;}
static void latch_pad(void){
    unsigned b=cpu.buttons;
    unsigned mask=(b&15)|((b&0xf0)<<8)|(b&0x300)|((b&0xc00)>>6);
    uint32_t keys=(mask<<16)|((b&4096)?0xff00:0)|((b&8192)?255:0);
    uint32_t stick=(uint32_t)cpu.steering<<16;
    if(keys!=read_be(cpu.pad+4,4) || stick!=read_be(cpu.pad+8,4)){
        store_be(cpu.pad,read_be(cpu.pad,4)+1);
        store_be(cpu.pad+4,keys);store_be(cpu.pad+8,stick);
    }
}
#if STEPS == 0
static unsigned frame_phase;
// Guard both code ranges against a mismatched image or guest writes.
static uint32_t poll_signature(unsigned start,unsigned bytes){
    uint32_t h=2166136261u;
    for(unsigned i=0;i<bytes;i++)h=(h^image[start+i])*16777619u;
    return h;
}
// The display queue poll consists of six caller instructions and nine
// in the leaf. Coalesce only complete iterations at the back edge when
// all the reads and writes are already at a fixed point. No events, other
// threads or frame boundaries may be crossed by the skipped instructions.
static void idle_display_poll(void){
    if(cpu.slice>=4081 || video.irq_active || video.irq_mask || cpu.fault ||
       cpu.has_reservation || cpu.lr!=0x82130d9c || !(cpu.msr&0x8000))return;
    uint64_t until=video.next_vblank<frame_deadline?video.next_vblank:frame_deadline;
    if(until<=cpu.ticks+15)return;
    unsigned budget=4095-cpu.slice;
    if(until-cpu.ticks<=budget)budget=(unsigned)(until-cpu.ticks-1);
    unsigned skip=budget/15*15;
    if(!skip)return;
    if(poll_signature(0x130d90,24)!=0x070e27c4u || poll_signature(0x2337c0,36)!=0xd491cc06u)return;
    uint64_t *r=cpu.r;
    uint32_t obj=r[3],sp=r[4],global=r[30];
    if(global-BASE>sizeof image-4 || read_be(image+(global-BASE),4)!=obj ||
       r[3]!=obj || obj<0xa0000000 || obj>=0xc0000000 ||
       r[4]!=r[1]+112 || sp-STACK>sizeof stack-12)return;
    uint8_t *counters=gpu_ptr((obj&0x1fffffff)+0x41c8,12);
    uint8_t *result=stack+(sp-STACK);
    if(!counters || read_be(result,4)!=0)return;
    uint32_t a=read_be(counters,4),b=read_be(counters+8,4);
    if(a==b || r[10]!=a || r[11]!=(uint32_t)(a-b) ||
       read_be(result+4,4)!=a || read_be(result+8,4)!=r[11])return;
    cpu.retired+=skip;cpu.slice+=skip;cpu.ticks+=skip;
}
#endif
ECL_EXPORT void FrameAdvance(uint64_t frame){
    (void)frame;
    latch_pad();
#if STEPS == 0
    // Carry the fractional third and any overshoot by a synchronous GPU
    // submission across frames. Both counters are part of the miniBox state.
    frame_deadline+=53333333u+(frame_phase==2);
    frame_phase=(frame_phase+1)%3;
    while(cpu.ticks<frame_deadline && !cpu.fault){
#else
    for(unsigned i=0;i<STEPS && !cpu.fault;i++){
#endif
        if(cpu.threads[cpu.active].suspended && !schedule()){cpu.fault=6;break;}
        if(!video.irq_active && ++cpu.slice>=4096 && (cpu.msr&0x8000)){schedule();cpu.slice=0;}
        cpu.ticks++;
        gpu_interrupt();
#if STEPS == 0 && !defined(REFERENCE_POLL)
        run_instructions(1);
#else
        step();
#endif
#if STEPS == 0 && !defined(REFERENCE_POLL)
        if(cpu.pc==0x82130d90 && cpu.opcode==0x409affec)idle_display_poll();
#endif
    }
#ifdef DAYTONA_VULKAN
    // No pending draw or host resource dependency may cross a save point.
    if(!vk_flush())cpu.fault=12;
#endif
    audio_frame();
}


ECL_EXPORT uint32_t *GetVideoBgra(void){return pixels;}
ECL_EXPORT int GetVideoWidth(void){return WIDTH;}
ECL_EXPORT int GetVideoHeight(void){return HEIGHT;}
ECL_EXPORT int16_t *GetAudio(void){return &audio.out[0][0];}
ECL_EXPORT int GetAudioSampleCount(void){return 800;}
ECL_EXPORT int GetMemoryDomainCount(void){
#ifdef DAYTONA_PROFILE
    return 13;
#else
    return 12;
#endif
}
ECL_EXPORT const char *GetMemoryDomainName(int i){PROFILE_DOMAIN("Freq")return i==0?"CPU":i==1?"RAM":i==2?"Stack":i==3?"Kernel":i==4?"Heap":i==5?"Physical":i==6?"Pad":i==7?"Scheduler":i==8?"GPU":i==9?"Ring":i==10?"Media":i==11?"Audio":0;}
ECL_EXPORT uint8_t *GetMemoryDomainPtr(int i){PROFILE_DOMAIN((uint8_t*)freq)return i==0?(uint8_t*)&cpu:i==1?image:i==2?stack:i==3?kernel:i==4?heap:i==5?physical:i==6?cpu.pad:i==7?(uint8_t*)&cpu.active:i==8?(uint8_t*)&video:i==9?physical+(video.ring>=PHYS && video.ring-PHYS<=sizeof physical-32768?video.ring-PHYS:0):i==10?(uint8_t*)&media:i==11?(uint8_t*)&audio:0;}
ECL_EXPORT int64_t GetMemoryDomainSize(int i){PROFILE_DOMAIN(sizeof freq)return i==0?sizeof cpu:i==1?sizeof image:i==2?sizeof stack:i==3?sizeof kernel:i==4?sizeof heap:i==5?sizeof physical:i==6?sizeof cpu.pad:i==7?16:i==8?sizeof video:i==9?32768:i==10?sizeof media:i==11?sizeof audio:0;}
ECL_EXPORT int GetMemoryDomainWritable(int i){return 0;}
