// SPDX-License-Identifier: GPL-3.0-or-later
// Single-frame regression fixture. Run inside miniBox with the same local
// image and package as the regular interpreter. Never used by -Interactive.
#define FrameAdvance NormalAdvance
#include "guest.c"
#undef FrameAdvance
static void simulate(unsigned cycles){
    for(unsigned i=0;i<cycles;i++){cpu.ticks++;cpu.slice++;step();}
}
static void test(void){
    cpu.pc=0x82130d90;cpu.msr|=0x8000;cpu.r[30]=BASE+0x55815c;
    cpu.r[1]=STACK+4096;cpu.physical_used=0x5000;
    store_be(image+0x55815c,0xa1000000);
    store_be(physical+0x41c8,11);store_be(physical+0x41d0,18);
    video.next_vblank=5000;frame_deadline=4014;
    simulate(15);
    if(cpu.fault || cpu.pc!=0x82130d90 || cpu.r[11]!=0xfffffff9u){cpu.fault=91;return;}
    static volatile uint8_t before[sizeof cpu],after[sizeof cpu];
    uint8_t *bytes=(uint8_t*)&cpu;
    for(unsigned i=0;i<sizeof cpu;i++)before[i]=bytes[i];
    video.irq_mask=1;
    idle_display_poll();
    video.irq_mask=0;
    if(cpu.ticks!=15){cpu.fault=90;return;}
    idle_display_poll();
    if(cpu.ticks!=4005){cpu.fault=92;return;}
    for(unsigned i=0;i<sizeof cpu;i++){after[i]=bytes[i];bytes[i]=before[i];}
    simulate(3990);
    for(unsigned i=0;i<sizeof cpu;i++)if(bytes[i]!=after[i]){cpu.fault=93;return;}
    // Local identity is the same through GetXUID and GetSigninInfo.
    cpu.pc=0x824fe89c;cpu.r[3]=0;step();
    if(cpu.r[3]!=1){cpu.fault=100;return;}
    cpu.pc=0x824fe89c;cpu.r[3]=1;step();
    if(cpu.r[3]){cpu.fault=101;return;}
    cpu.pc=0x824fe86c;cpu.r[3]=0;cpu.r[4]=0;cpu.r[5]=STACK;step();
    if(cpu.r[3] || read_be(stack+12,4)!=1 || !stack[24]){cpu.fault=102;return;}
    cpu.pc=0x824fe8fc;cpu.r[3]=0;cpu.r[4]=1;cpu.r[5]=STACK+40;step();
    if(cpu.r[3] || !read_be(stack,8) || read_be(stack,8)!=read_be(stack+40,8)){cpu.fault=103;return;}
    for(unsigned i=1;i<=2;i++){
        store_be(stack,0);store_be(stack+16,42);store_be(stack+20,i);
        cpu.pc=0x824fe87c;cpu.r[3]=0xfb;cpu.r[4]=0xb0006;cpu.r[5]=0;
        cpu.r[6]=STACK;cpu.r[7]=24;step();
        if(cpu.r[3] || cpu.context_count!=1 || cpu.contexts[0].value!=i){cpu.fault=104;return;}
    }
    // Size negotiation, populated int32 records and event completion.
    store_be(stack+64,0x10040015);store_be(stack+68,0x10040027);
    store_be(stack+72,0x10040026);store_be(stack+76,0x10040003);
    store_be(stack+80,0);store_be(stack+4096+84,0);
    cpu.r[3]=cpu.r[4]=cpu.r[5]=cpu.r[6]=0;cpu.r[7]=4;
    cpu.r[8]=STACK+64;cpu.r[9]=STACK+80;cpu.r[10]=0;
    cpu.pc=0x824ff3ec;step();
    if(cpu.r[3]!=122 || read_be(stack+80,4)!=168){cpu.fault=105;return;}
    cpu.r[3]=0;cpu.r[10]=STACK+96;
    store_be(stack+4096+84,STACK+300);store_be(stack+312,80);
    cpu.handles[20].kind=4;
    cpu.pc=0x824ff3ec;step();
    if(cpu.r[3]!=997 || read_be(stack+300,4) || !cpu.handles[20].count ||
       read_be(stack+96,4)!=4 || read_be(stack+100,4)!=STACK+104 ||
       read_be(stack+240,4)!=0x10040003 || stack[248]!=1 ||
       read_be(stack+256,4)!=3){cpu.fault=106;return;}
    cpu.pc=0x824fe9cc;cpu.r[3]=1;step();
    unsigned handle=cpu.r[3];
    cpu.handles[21].kind=HANDLE_FILE;cpu.handles[21].limit=1;cpu.handles[21].count=1;
    cpu.pc=0x824fe90c;cpu.r[3]=1;step();
    if(cpu.handles[21].count!=1){cpu.fault=107;return;}
    for(unsigned i=0;i<3;i++){
        cpu.pc=0x824fe83c;cpu.r[3]=handle;cpu.r[4]=0;cpu.r[5]=STACK;cpu.r[6]=STACK+4;step();
        if(cpu.fault || cpu.r[3]!=(i<2) || read_be(stack,4)!=(i==0?10:i==1?9:0) || read_be(stack+4,4)!=(i==0)){
            cpu.fault=94+i;return;
        }
    }
}
ECL_EXPORT void FrameAdvance(uint64_t frame){if(!frame)test();}
