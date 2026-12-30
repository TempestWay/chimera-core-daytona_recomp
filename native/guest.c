// SPDX-License-Identifier: GPL-3.0-or-later
// Development target. One PPC instruction per debugger step, no video source.
#include <stdint.h>
#include <emulibc.h>
#define BASE 0x82000000u
#define STACK 0x70000000u
static uint8_t image[0x1460000], stack[0x100000];
#define HEAP 0x10000000u
static uint8_t heap[0x400000];
#define MODULE 0x30006000u
#define HEADER (MODULE+0x1000)
static uint8_t kernel[0x5000];
static struct {
    uint32_t pc, fault, opcode, address;
    uint64_t retired, lr, ctr, r[32];
    uint32_t cr, buttons, carry;
    int32_t steering;
    uint32_t reserved;
    uint8_t committed[sizeof heap/4096];
} cpu;
static uint8_t *map(uint32_t a,unsigned n){
    if(a-BASE<=sizeof image-n)return image+(a-BASE);
    if(a-STACK<=sizeof stack-n)return stack+(a-STACK);
    if(a-MODULE<=sizeof kernel-n)return kernel+(a-MODULE);
    unsigned off=a-HEAP;
    if(off<=sizeof heap-n && cpu.committed[off/4096] && cpu.committed[(off+n-1)/4096])
        return heap+off;
    cpu.fault=2;cpu.address=a;return 0;
}
static uint64_t read_be(uint8_t *p,unsigned n){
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
static void step(void){
    uint32_t pc=cpu.pc,next=pc+4;
    if(pc<0x82120000 || pc>=0x824ff72c || (pc&3)){cpu.fault=3;return;}
    uint32_t w=cpu.opcode=read_be(image+(pc-BASE),4);
    unsigned op=w>>26,d=w>>21&31,a=w>>16&31,b=w>>11&31,xo=w>>1&1023;
    uint64_t *r=cpu.r,ra=a?r[a]:0;
    int64_t imm=(int16_t)w;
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
            uint32_t base=(cpu.reserved+65535)&~65535u;
            if(base>sizeof heap-len)goto unsupported;
            start=HEAP+base;cpu.reserved=base+len;
        }else if((flags&0x3000)!=0x1000 || (start&4095) || len>cpu.reserved ||
                 start-HEAP>cpu.reserved-len)goto unsupported;
        if(flags&0x1000)
            for(unsigned i=0;i<len;i+=4096)cpu.committed[(start-HEAP+i)/4096]=1;
        store_be(addr,start);store_be(size,len);
        r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    if(pc==0x824fed3c){ // KeGetCurrentProcessType, title thread
        r[3]=1;cpu.pc=cpu.lr&~3u;cpu.retired++;return;
    }
    switch(op){
    case 10:case 11:{
        if(d&1)goto unsupported; // 32-bit compare only
        int64_t x=(uint32_t)r[a],y=(uint16_t)w;
        if(op==11){x=(int32_t)r[a];y=imm;}
        compare(d>>2,x,y);
        break;
    }
    case 19:
        if(xo!=16)goto unsupported;
        // fall through
    case 16:{
        if(!(d&4))cpu.ctr--;
        int ctr_ok=(d&4)||((cpu.ctr!=0)!=!!(d&2));
        int cr_ok=(d&16)||(((cpu.cr>>(31-a))&1)==!!(d&8));
        if(ctr_ok && cr_ok)next=op==19?(cpu.lr&~3u):((w&2)?0:pc)+(imm&~3);
        if(w&1)cpu.lr=pc+4;
        break;
    }
    case 8:
        cpu.carry=(uint64_t)imm>=r[a];r[d]=imm-r[a];break;
    case 12:case 13:
        cpu.carry=r[a]>UINT64_MAX-(uint64_t)imm;
        r[d]=r[a]+imm;
        if(op==13)compare(0,(int64_t)r[d],0);
        break;
    case 14:r[d]=ra+imm;break;
    case 15:r[d]=ra+imm*65536;break;
    case 24:r[a]=r[d]|(uint16_t)w;break;
    case 25:r[a]=r[d]|(w<<16);break;
    case 18:
        next=((w&2)?0:pc)+((int32_t)(w<<6)>>6 & ~3);
        if(w&1)cpu.lr=pc+4;
        break;
    case 21:{
        unsigned mb=w>>6&31,me=w>>1&31;
        uint32_t lo=~0u>>mb,hi=~0u<<(31-me);
        uint32_t val=r[d];
        r[a]=((val<<b)|(val>>((32-b)&31)))&(mb<=me?(lo&hi):(lo|hi));
        if(w&1)compare(0,r[a],0);
        break;
    }
    case 28:r[a]=r[d]&(uint16_t)w;compare(0,r[a],0);break;
    case 31:
        if((xo==0 || xo==32) && !(d&1)){
            if(xo==0) compare(d>>2,(int32_t)r[a],(int32_t)r[b]);
            else compare(d>>2,(uint32_t)r[a],(uint32_t)r[b]);
            break;
        }
        if(xo==278 || xo==246)break; // dcbt / dcbtst, cache hints
        if(xo==40 && !(w&1)){r[d]=r[b]-r[a];break;}
        if(xo==136 && !(w&1)){
            uint64_t value=r[b]-r[a]-!cpu.carry;
            cpu.carry=r[b]>r[a] || (cpu.carry && r[b]==r[a]);
            r[d]=value;break;
        }
        if(xo==266 && !(w&1)){r[d]=r[a]+r[b];break;}
        if(xo==28 && !(w&1)){r[a]=r[d]&r[b];break;}
        if(xo==444 && !(w&1)) r[a]=r[d]|r[b];
        else if((xo==339 || xo==467) && (a==8 || a==9) && !b){
            uint64_t *spr=a==8?&cpu.lr:&cpu.ctr;
            if(xo==339)r[d]=*spr;else *spr=r[d];
        }else goto unsupported;
        break;
    case 32:case 33:case 34:case 35:case 36:case 37:case 38:case 39:case 40:case 44:case 58:case 62:{
        int load=op<=35 || op==40 || op==58;
        int update=op==33 || op==35 || op==37 || op==39 || (op>=58 && (w&3)==1);
        if((op>=58 && (w&2)) || (update && (!a || (load && d==a))))goto unsupported;
        unsigned n=op>=58?8:(op&3)>=2?1:op>=40?2:4;
        uint32_t addr=ra+(op>=58?(imm&~3):imm);
        uint8_t *p=map(addr,n);
        if(!p)return;
        if(load)r[d]=read_be(p,n);
        else for(unsigned i=0;i<n;i++)p[n-i-1]=r[d]>>(8*i);
        if(update)r[a]=addr;
        break;
    }
    default:unsupported:cpu.fault=1;return;
    }
    cpu.pc=next;cpu.retired++;
}

// miniBox x86-64 ABI (MACHINE-SPEC section on syscalls).
ECL_EXPORT void _start(void){}
static long vfs(long nr,long fd,long buf,long len){
    asm volatile("movabs $0x35f00000080, %%r11; call *%%r11"
        :"+a"(nr),"+D"(fd),"+S"(buf),"+d"(len)
        ::"memory","cc","rcx","r8","r9","r10","r11","rbx","r12","r13","r14","r15",
          "xmm0","xmm1","xmm2","xmm3","xmm4","xmm5","xmm6","xmm7",
          "xmm8","xmm9","xmm10","xmm11","xmm12","xmm13","xmm14","xmm15");
    return nr;
}
ECL_EXPORT int Init(void){
    long fd=vfs(2,(long)"rom",0,0);
    if(fd<0)return 0;
    long got=vfs(0,fd,(long)image,sizeof image);
    long hdr=vfs(0,fd,(long)(kernel+0x1000),0x4000);
    vfs(3,fd,0,0);
    if(hdr!=0x4000 || read_be(kernel+0x1000,4)!=0x58455832)return 0;
    store_be(image+0x644,MODULE);
    store_be(kernel,MODULE+0x100);
    store_be(kernel+0x158,HEADER);
    if(got!=sizeof image || read_be(image+0x210e98,4)!=0x7d8802a6)return 0;
    cpu.pc=0x82210e98;cpu.r[1]=STACK+sizeof stack-256;
    return 1;
}
ECL_EXPORT const char *GetLoadError(void){return "Expected local World CPU test image";}
ECL_EXPORT void SetButton(int i,int down){
    if((unsigned)i<14)cpu.buttons=(cpu.buttons&~(1u<<i))|((unsigned)!!down<<i);
}
ECL_EXPORT void SetAxis(int i,int v){if(!i)cpu.steering=v;}
ECL_EXPORT void FrameAdvance(uint64_t frame){(void)frame;if(!cpu.fault)step();}
static uint32_t blank[64*64];
static int16_t silence[1600];
ECL_EXPORT uint32_t *GetVideoBgra(void){return blank;}
ECL_EXPORT int GetVideoWidth(void){return 64;}
ECL_EXPORT int GetVideoHeight(void){return 64;}
ECL_EXPORT int16_t *GetAudio(void){return silence;}
ECL_EXPORT int GetAudioSampleCount(void){return 800;}
ECL_EXPORT int GetMemoryDomainCount(void){return 5;}
ECL_EXPORT const char *GetMemoryDomainName(int i){return i==0?"CPU":i==1?"RAM":i==2?"Stack":i==3?"Kernel":i==4?"Heap":0;}
ECL_EXPORT uint8_t *GetMemoryDomainPtr(int i){return i==0?(uint8_t*)&cpu:i==1?image:i==2?stack:i==3?kernel:i==4?heap:0;}
ECL_EXPORT int64_t GetMemoryDomainSize(int i){return i==0?sizeof cpu:i==1?sizeof image:i==2?sizeof stack:i==3?sizeof kernel:i==4?sizeof heap:0;}
ECL_EXPORT int GetMemoryDomainWritable(int i){return 0;}
