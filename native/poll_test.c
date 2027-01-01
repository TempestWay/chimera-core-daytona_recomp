// SPDX-License-Identifier: GPL-3.0-or-later
// Single-frame regression fixture. Run inside miniBox with the same local
// image and package as the regular interpreter. Never used by -Interactive.
#define FrameAdvance NormalAdvance
#include "guest.c"
#undef FrameAdvance
static void simulate(unsigned cycles){
    for(unsigned i=0;i<cycles;i++){cpu.ticks++;cpu.slice++;step();}
}
static int test_scenery(void){
    const float edges[]={88.50003f,1504.50012f,88.5f,1504.5f};
    for(unsigned i=0;i<4;i++){
        float center=i&1?1504.5f:88.5f,edge=edges[i];
        if(covered(center,-4639.5f,edge)+covered(center,edge,7648.5f)!=1 ||
           covered(center,edge,-4639.5f)+covered(center,7648.5f,edge)!=1 ||
           covered(center,edge,7648.5f)!=(center>=edge))return 0;
    }
    static uint8_t data[2*16384];
    // Opaque, fully transparent and interpolated alpha blocks. Deliberately
    // cover non-aligned edges, a tile boundary and a reversed horizontal UV.
    for(unsigned i=0;i<sizeof data;i+=16){
        unsigned type=(i/16)%3;
        data[i]=type==0?255:type==1?0:127;
        data[i+1]=255;
        for(unsigned j=2;j<16;j++)data[i+j]=j<8 && type!=2?0:(i/16+47*j);
    }
    for(unsigned flip=0;flip<2;flip++){
        for(unsigned y=0;y<40;y++)for(unsigned x=0;x<320;x++)
            edram[sample_index(16,320,x,y)]=0xff800000|(y*320+x);
        scenery(data,64,160,16,3,157,0,20,0,2,160,18,flip,flip?-1:1,0,1,16,160);
        for(unsigned y=0;y<40;y++)for(unsigned x=0;x<320;x++){
            unsigned px=x/2,py=y/2;
            uint32_t expected=0xff800000|(y*320+x);
            if(px>=3 && px<157 && py>=2 && py<18){
                unsigned u=flip?159-px:px,v=py-2;
                uint32_t c=bc3(data+tiled_bc3(u/4,v/4,64),4*(v&3)+(u&3));
                if(c>>24)expected=sample_blend(c,expected,c>>24);
            }
            if(edram[sample_index(16,320,x,y)]!=expected)return 0;
        }
    }
    return 1;
}
static int test_resolve(void){
    // Tiled 1080p and linear scanout should average the same four pixels.
    uint8_t buffer[64]={0};
    buffer[0]=255;buffer[5]=255;buffer[18]=255;buffer[20]=255;
    if(scanout_box(buffer,16)!=0x404080)return 0;
    buffer[32]=0;buffer[34]=255;buffer[36]=255;
    if(scanout_box(buffer,32)!=0x404080)return 0;
    uint32_t group[82]={0};
    for(unsigned i=0;i<256;i++){
        group[0]=i*0x01010101u;group[1]=0xff00ff00;
        group[80]=i*0x89abcdefu;group[81]=0xffffffffu;
        uint32_t c=resolve_four(group);
        for(unsigned j=0;j<32;j+=8){
            unsigned sum=2;
            for(unsigned k=0;k<4;k++)sum+=(group[(k&1)+80*(k>>1)]>>j)&255;
            if(((c>>j)&255)!=sum/4)return 0;
        }
    }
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
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x36,.alpha=255,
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
        if(col!=(inside?0xffff0000u:0) || z!=(inside?0x40000055:0xffffff55))return 0;
    }
    return 1;
}
static int test_depth_export(void){
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x36,
            .alpha=255,.right=1,.bottom=1,.export_depth=1};
    MeshVertex a={.w=1,.z=0.875f,.sort_depth=0.25f,.blue=255},b=a,c=a;
    b.x=c.y=2;
    video.length[1]=18;
    uint32_t *d=edram+sample_index(32,160,0,0);
    uint32_t *o=edram+sample_index(20,160,0,0);
    d[0]=d[1]=d[80]=d[81]=0x80000055;
    o[0]=o[1]=o[80]=o[81]=0;
    mesh_triangle(&m,a,b,c);
    if(o[0]!=0xff0000ff || d[0]!=0x40000055)return 0;
    // Nearer geometric depth must still fail if the shader exports a
    // farther sort key. Keep the stencil byte and the previous color.
    a.z=b.z=c.z=0.125f;
    a.sort_depth=b.sort_depth=c.sort_depth=0.75f;
    a.blue=b.blue=c.blue=0;
    mesh_triangle(&m,a,b,c);
    return o[0]==0xff0000ff && o[1]==o[0] && o[80]==o[0] && o[81]==o[0] &&
           d[0]==0x40000055 && d[1]==d[0] && d[80]==d[0] && d[81]==d[0];
}
static int test_filter(void){
    static uint8_t tex[4096];
    Mesh m={.pitch=32,.width=2,.height=2,.texels=tex};
    for(unsigned i=0;i<4;i++){
        unsigned at=tiled16(i&1,i>>1,32);
        tex[at]=i*64;tex[at+1]=255-i*64;
    }
    // Centers, a four-way average, wrap, clamp, and mirrored edges.
    return mesh_filter(&m,0.25f,0.25f,0)==0xff00 &&
           mesh_filter(&m,0.75f,0.75f,0)==0x3fc0 &&
           mesh_filter(&m,0.5f,0.5f,0)==0x9f60 &&
           mesh_filter(&m,0,0.25f,0)==0xdf20 &&
           mesh_filter(&m,0,0.25f,2<<10)==0xff00 &&
           mesh_filter(&m,-0.25f,0.25f,1<<10)==0xff00 &&
           mesh_filter(&m,1.25f,0.25f,1<<10)==0xbf40 &&
           mesh_filter(&m,0.25f,1,2<<13)==0x7f80;
}
static int test_shadow(void){
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x32,
            .alpha=127,.right=1,.bottom=1};
    MeshVertex a={.w=1,.z=0.25f},b=a,c=a;
    b.x=c.y=2;
    video.length[1]=18;
    uint32_t *d=edram+sample_index(32,160,0,0);
    uint32_t *o=edram+sample_index(20,160,0,0);
    d[0]=0;d[1]=d[80]=d[81]=0xffffff55;
    o[0]=o[1]=0xffffffff;o[80]=0xff00ffff;o[81]=0xff0000ff;
    mesh_triangle(&m,a,b,c);
    return o[0]==0xffffffff && o[1]==0x7f808080 && o[80]==0x7f008080 &&
           o[81]==0x7f000080 && !d[0] && d[1]==0xffffff55 &&
           d[80]==d[1] && d[81]==d[1];
}
static int test_texture_alpha(void){
    uint8_t texels[]={0,128},palette[]={0,0,0,255};
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x36,.alpha=255,
            .right=1,.bottom=1,.pitch=32,.width=1,.height=1,
            .texels=texels,.palette=palette,.texture_blend=1};
    MeshVertex a={.w=1,.z=0.25f},b=a,c=a;
    b.x=c.y=2;
    video.length[1]=39;
    uint32_t *d=edram+sample_index(32,160,0,0);
    uint32_t *o=edram+sample_index(20,160,0,0);
    d[0]=d[1]=d[80]=d[81]=0xffffff55;
    o[0]=o[1]=o[80]=o[81]=0xffffffff;
    mesh_triangle(&m,a,b,c);
    texels[1]=0;
    a.z=b.z=c.z=0;
    mesh_triangle(&m,a,b,c);
    video.length[1]=18;
    return o[0]==0x807f7f7f && o[1]==o[0] && o[80]==o[0] && o[81]==o[0] &&
           d[0]==0x40000055 && d[1]==d[0] && d[80]==d[0] && d[81]==d[0];
}
static int test_tint(void){
    uint8_t texels[]={2,255},palette[]={20,40,60,255};
    Mesh m={.surf=80,.base=20,.depth=32,.msaa=2,.control=0x36,.alpha=255,
            .right=1,.bottom=1,.pitch=32,.width=1,.height=1,
            .texels=texels,.palette=palette};
    MeshVertex a={.w=1,.z=0.5f,.red=40,.green=80,.blue=120},b=a,c=a;
    b.x=c.y=2;
    video.length[1]=39;video.reg[0x47fd]=0x3f000000;
    uint32_t *d=edram+sample_index(32,160,0,0);
    uint32_t *o=edram+sample_index(20,160,0,0);
    d[0]=0;d[1]=d[80]=d[81]=0xffffff55;
    o[0]=o[1]=o[80]=o[81]=0;
    mesh_triangle(&m,a,b,c);
    video.length[1]=18;video.reg[0x47fd]=0;
    return !o[0] && o[1]==0xff02070f && o[80]==o[1] && o[81]==o[1];
}
static int test_audio_output(void){
    unsigned sizes[]={0,256,416,432,512,768,800,1024};
    for(unsigned j=0;j<sizeof sizes/sizeof sizes[0];j++){
        unsigned n=sizes[j];
        audio.head=4010;audio.count=n;
        for(unsigned i=0;i<n;i++){
            audio.queue[(4010+i)&4095][0]=1000+i;
            audio.queue[(4010+i)&4095][1]=-1000-i;
        }
        audio_frame();
        unsigned used=n<800?n:800;
        if(audio.count!=n-used || audio.head!=((4010+used)&4095))return 0;
        if(n && (audio.out[0][0]!=1000 || audio.out[799][0]!=999+used))return 0;
        for(unsigned i=0;i<800;i++){
            int value=audio.out[i][0];
            if(audio.out[i][1]!=-value || (n?value<1000 || value>=1000+(int)used:value!=0))return 0;
        }
    }
    // A single odd-index impulse must not be echoed into the gap.
    // The old stride-two cost missed this transient in both channels.
    for(unsigned i=0;i<800;i++)audio.out[i][0]=audio.out[i][1]=0;
    audio.out[31][0]=-32768;audio.out[31][1]=32767;
    audio_extend(768,800);
    for(unsigned i=0;i<800;i++){
        if(audio.out[i][0]!=(i==31?-32768:0) ||
           audio.out[i][1]!=(i==31?32767:0))return 0;
    }
    audio.count=audio.head=0;
    return 1;
}
static int test_vectors(void){
    uint8_t (*v)[16]=cpu.threads[cpu.active].vr;
    cpu.pc=BASE+0x120000;
    for(unsigned i=0;i<4;i++){
        store_be(v[1]+4*i,0xfffffffeu+i);
        store_be(v[2]+4*i,2);
        store_be(v[35]+4*i,32+i);
        store_be(v[36]+4*i,0x80000000);
    }
    // The destination aliases one input in all four instructions.
    store_be(image+0x120000,0x10211080); // vadduwm v1,v1,v2
    store_be(image+0x120004,0x188419f5); // vsrw128 v36,v36,v35
    store_be(image+0x120008,0x18a02fa5); // vupkhsh128 v37,v37
    store_be(image+0x12000c,0x18c037e5); // vupklsh128 v38,v38
    for(unsigned i=0;i<2;i++){
        store_be(v[37+i]+8*i,0x80007fff);
        store_be(v[37+i]+8*i+4,0xffff0000);
    }
    for(unsigned i=0;i<4;i++)step();
    const uint32_t samples[]={0xffff8000,32767,0xffffffff,0};
    for(unsigned i=0;i<4;i++)
        if(read_be(v[1]+4*i,4)!=i || read_be(v[36]+4*i,4)!=(0x80000000u>>i) ||
           read_be(v[37]+4*i,4)!=samples[i] || read_be(v[38]+4*i,4)!=samples[i])return 0;
    // Reverse v1, then interleave its low words with v2 in place.
    store_be(image+0x120010,0x18240bd0); // vpermwi128 v1,v1,0xe4
    store_be(image+0x120014,0x18211340); // vmrglw128 v1,v1,v2
    store_be(image+0x120018,0x1041124c); // vsplth v2,v2,1
    store_be(image+0x12001c,0x1064200a); // vaddfp v3,v4,v4
    store_be(v[4],0x3fc00000);
    for(unsigned i=0;i<4;i++)step();
    const uint32_t merged[]={1,2,0,2};
    for(unsigned i=0;i<4;i++)
        if(read_be(v[1]+4*i,4)!=merged[i] || read_be(v[2]+4*i,4)!=0x20002)return 0;
    return !cpu.fault && read_be(v[3],4)==0x40400000;
}
static int test_menu_tile(void){
    // Draw a 1x1 BGRA sprite in the second 160-line pass. Both the
    // position and the scissor must land at local y=0.
    cpu.physical_used=0x5000;
    uint32_t *r=video.reg;
    video.length[0]=39;video.length[1]=15;
    video.shader[0][11]=3;video.shader[0][14]=1;video.shader[0][17]=2;
    r[0x2000]=(2<<16)|80;r[0x2104]=15;r[0x2201]=0x1000706;
    r[0x2080]=0x7f600000;r[0x2081]=160<<16;r[0x2082]=(320<<16)|80;
    r[0x4800]=0x80400000;r[0x4801]=(PHYS+0x1000)|6;r[0x4802]=0;
    r[0x4803]=0xc14;r[0x48be]=PHYS;r[0x48b8]=PHYS+64;r[0x48ae]=PHYS+80;
    r[0x4120]=r[0x4125]=r[0x412f]=r[0x210f]=r[0x2111]=0x3f800000;
    store_be(physical+0x1000,0x112233ff);
    for(unsigned i=0;i<4;i++){
        store_be(physical+i*12,(i&2)?0x3f800000:0);
        store_be(physical+i*12+4,(i&1)?0x43210000:0x43200000);
        store_be(physical+i*12+8,0);
        store_be(physical+64+i*4,0xffffffff);
        store_be(physical+80+i*8,0);store_be(physical+84+i*8,0);
    }
    for(unsigned i=0;i<4;i++)edram[sample_index(0,160,i&1,i>>1)]=0;
    if(!sprite_strip(4))return 0;
    for(unsigned i=0;i<4;i++)
        if(edram[sample_index(0,160,i&1,i>>1)]!=0xff112233)return 0;
    // A menu background has only position and color. Ignore stale texture
    // descriptors and the previous UV stream even if unmapped.
    video.length[0]=33;video.length[1]=9;
    video.shader[0][9]=0x05f82000;video.shader[0][12]=0x05e80000;
    r[0x4801]=r[0x48ae]=0;
    for(unsigned i=0;i<4;i++)store_be(physical+64+4*i,0xffc08040);
    if(!sprite_strip(4))return 0;
    for(unsigned i=0;i<4;i++)
        if(edram[sample_index(0,160,i&1,i>>1)]!=0xff4080c0)return 0;
    // Destination alpha scales source RGB. The remaining background
    // uses inverse source alpha, and the sum saturates per channel.
    r[0x2201]=0x1000708;
    for(unsigned i=0;i<4;i++){
        store_be(physical+64+4*i,0x40ff0040);
        edram[sample_index(0,160,i&1,i>>1)]=0x800040ff;
    }
    if(!sprite_strip(4))return 0;
    for(unsigned i=0;i<4;i++)
        if(edram[sample_index(0,160,i&1,i>>1)]!=0x402030ff)return 0;
    r[0x2201]=0x1000106;
    if(!sprite_strip(4))return 0;
    if(edram[0]!=0x403030ff)return 0;
    cpu.ticks=0;
    return 1;
}
static int test_dual(void){
    uint32_t *r=video.reg;
    video.length[0]=45;video.length[1]=24;
    video.shader[0][20]=2;
    r[0x2000]=80;r[0x2080]=0;r[0x2081]=0;r[0x2082]=(2<<16)|2;
    r[0x2201]=0x1000706;
    r[0x48ae]=PHYS+80;r[0x48ac]=PHYS+112;
    for(unsigned i=0;i<4;i++){
        store_be(physical+i*12,(i&2)?0x40000000:0);
        store_be(physical+i*12+4,(i&1)?0x40000000:0);
        store_be(physical+64+4*i,0xffffffff);
        store_be(physical+112+8*i,0x3f400000);store_be(physical+116+8*i,0);
    }
    for(unsigned i=0;i<2;i++){
        unsigned off=0x1000+0x1000*i;
        r[0x4800+6*i]=0x400000;r[0x4801+6*i]=(PHYS+off)|20;
        r[0x4802+6*i]=7;r[0x4803+6*i]=0xd10;
        for(unsigned j=0;j<32;j++)physical[off+j]=0;
        if(i)off+=16;
        physical[off]=255;
        physical[off+8]=i?0:255;physical[off+9]=i?248:255;
    }
    for(unsigned i=0;i<4;i++)edram[sample_index(0,80,i&1,i>>1)]=0;
    if(!dual_strip(4))return 0;
    for(unsigned i=0;i<4;i++)if(edram[sample_index(0,80,i&1,i>>1)]!=0xff0000ff)return 0;
    r[0x48ac]=0;cpu.ticks=0;
    return !dual_strip(4);
}
static void test(void){
    if(!test_audio_output()){cpu.fault=125;return;}
    if(!test_vectors()){cpu.fault=115;return;}
    if(!test_scenery()){cpu.fault=130;return;}
    if(!test_mesh()){cpu.fault=114;return;}
    if(!test_depth_export()){cpu.fault=127;return;}
    if(!test_filter()){cpu.fault=126;return;}
    if(!test_texture_alpha()){cpu.fault=128;return;}
    if(!test_shadow() || !test_tint()){cpu.fault=120;return;}
    if(!test_resolve()){cpu.fault=110;return;}
    if(!test_menu_tile()){cpu.fault=116;return;}
    if(!test_dual()){cpu.fault=117;return;}
    // Color-only meshes may inherit unrelated texture slots from UI draws.
    // A textured mesh must reject the same descriptors.
    video.length[0]=63;video.length[1]=18;video.shader[0][11]=9;
    if(!mesh_quads(4)){cpu.fault=118;return;}
    video.length[1]=39;
    if(mesh_quads(4)){cpu.fault=119;return;}
    cpu.ticks=0;
    cpu.pc=0x82130d90;cpu.msr|=0x8000;cpu.r[30]=BASE+0x55815c;
    cpu.r[1]=STACK+4096;cpu.physical_used=0x5000;
    store_be(image+0x55815c,0xa1000000);
    store_be(physical+0x41c8,11);store_be(physical+0x41d0,18);
    video.next_vblank=5000;frame_deadline=4014;
    // Budget excludes the next interrupt tick but includes the frame end.
    if(dispatch_budget()!=4014){cpu.fault=121;return;}
    video.next_vblank=90;
    if(dispatch_budget()!=89){cpu.fault=122;return;}
    video.next_vblank=5000;cpu.slice=4094;
    if(dispatch_budget()!=1){cpu.fault=123;return;}
    cpu.slice=0;
    simulate(15);
    if(cpu.fault || cpu.pc!=0x82130d90 || cpu.r[11]!=0xfffffff9u){cpu.fault=91;return;}
    static volatile uint8_t before[sizeof cpu],after[sizeof cpu];
    uint8_t *bytes=(uint8_t*)&cpu;
    for(unsigned i=0;i<sizeof cpu;i++)before[i]=bytes[i];
    video.irq_mask=1;
    if(dispatch_budget()){cpu.fault=124;return;}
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
