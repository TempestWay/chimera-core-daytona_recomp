// SPDX-License-Identifier: GPL-3.0-or-later
// Single-frame regression fixture. Run inside miniBox with the same local
// image and package as the regular interpreter. Never used by -Interactive.
#define FrameAdvance NormalAdvance
#include "guest.c"
#undef FrameAdvance
static void simulate(unsigned cycles){
    for(unsigned i=0;i<cycles;i++){cpu.ticks++;cpu.slice++;step();}
}
static int test_resolve(void){
    // Cover clipped rows and both channel orders across 32- and 80-pixel
    // tile boundaries. Compare every lane against the scalar calculation.
    const unsigned width=1920;
    for(unsigned y=0;y<34;y++){
        for(unsigned x=0;x<width;x++)edram[sample_index(0,width,x,y)]=(x+width*y)*0x1234567u;
        for(unsigned swap=0;swap<2;swap++){
            unsigned first=y%4,end=width-(y%3);
            resolve_row(physical,0,width,y,first,end,swap);
            for(unsigned x=0;x<width;x++){
                uint32_t c=edram[sample_index(0,width,x,y)];
                if(x<first || x>=end)c=0;
                uint8_t *p=physical+tiled32(x,y,width);
                if(p[0]!=(uint8_t)(swap?c>>16:c) || p[1]!=(uint8_t)(c>>8) ||
                   p[2]!=(uint8_t)(swap?c:c>>16) || p[3]!=(uint8_t)(c>>24))return 0;
            }
        }
    }
    return 1;
}
static int test_mesh(void){
    static uint8_t seen[64*64];
    for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x++){
        unsigned p=tiled16(x,y,64);
        if((p&1) || p>=sizeof seen*2 || seen[p/2])return 0;
        seen[p/2]=1;
    }
    // Intersect the top-left corner with a scissor rectangle and
    // verify all four samples. A farther surface must fail depth.
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x36,
            .left=1,.top=1,.right=5,.bottom=5};
    MeshVertex a={.x=0,.y=0,.z=0.25f,.w=1,.red=255};
    MeshVertex b=a,c=a;b.x=8;c.y=8;
    video.length[1]=18;
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++){
        edram[sample_index(20,160,x,y)]=0;
        edram[sample_index(32,160,x,y)]=0xffffff55;
    }
    mesh_triangle(&m,a,b,c);
    a.z=b.z=c.z=0.75f;a.red=b.red=c.red=0;
    mesh_triangle(&m,a,b,c);
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++){
        unsigned px=x/2,py=y/2;
        int inside=px>=1 && py>=1 && px<5 && py<5 && px+py<=7;
        uint32_t col=edram[sample_index(20,160,x,y)],z=edram[sample_index(32,160,x,y)];
        if(col!=(inside?0xff0000ffu:0) || z!=(inside?0x40000055:0xffffff55))return 0;
    }
    return 1;
}
static void test(void){
    if(!test_mesh()){cpu.fault=114;return;}
    if(!test_resolve()){cpu.fault=110;return;}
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
    // A profile without verified entitlements must return a zero mask.
    store_be(stack+100,0xffffffffu);
    cpu.pc=0x824fea6c;cpu.r[3]=STACK+100;cpu.r[4]=0;step();
    if(cpu.r[3] || read_be(stack+100,4)){cpu.fault=108;return;}
    cpu.pc=0x824fea8c;cpu.r[3]=1;cpu.r[4]=0;step();
    if(cpu.r[3]!=1167){cpu.fault=109;return;}
    cpu.pc=0x824fe8ec;cpu.r[3]=0;cpu.r[4]=0;cpu.r[5]=0x20000;
    cpu.r[6]=0x10000;cpu.r[7]=1;cpu.r[8]=STACK+300;
    cpu.handles[20].count=0;store_be(stack+300,997);step();
    if(cpu.r[3]!=997 || read_be(stack+300,4) || !cpu.handles[20].count ||
       cpu.gamer_tile[2]!=0x20000 || cpu.gamer_tile[3]!=0x10000){cpu.fault=111;return;}
    cpu.pc=0x824fea7c;cpu.r[3]=0;cpu.r[4]=0;cpu.r[7]=2;
    cpu.r[8]=STACK+100;cpu.r[9]=STACK+104;step();
    if(cpu.r[3] || read_be(stack+100,4)!=0x268){cpu.fault=112;return;}
    cpu.pc=0x824feaac;cpu.r[3]=read_be(stack+104,4);
    cpu.r[7]=STACK+100;cpu.r[8]=0;step();
    if(cpu.r[3]!=259 || read_be(stack+100,4)){cpu.fault=113;return;}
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
