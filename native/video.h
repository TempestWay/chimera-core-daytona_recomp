// SPDX-License-Identifier: GPL-3.0-or-later
// Xenos startup commands. A submission stops on an unimplemented operation.
enum { WIDTH=960, HEIGHT=540 };
static uint32_t pixels[WIDTH*HEIGHT];
static struct {
    uint32_t pfp,me,shutdown,arg,mode,callback,context;
    uint32_t ring,ring_log2,writeback,block_log2,identifier,gating;
    uint32_t read,write,packets,ip,header,args[5],me_config[18],reg[0x5003];
    uint32_t shader[2][16384],length[2];
    uint32_t bins[4];
    unsigned rectangles;
    uint8_t vertices[84];
    uint32_t pending,interrupts,vblank,irq_active,irq_data,skip,processed;
    uint64_t next_vblank;
    Thread interrupted;
    uint8_t irq_mask,saved_cpu,padding[2];
    // Keep the last eight multisample resolves in the read-only GPU domain.
    uint32_t resolve_count,resolve_info[8][6];
    uint32_t swaps,front,colors;
} video;
static int video_call(uint32_t pc){
    uint64_t *r=cpu.r;
    switch(pc){
    case 0x824ff14c:{
        // Scaling is done by present(), so no Xenos scaler microcode is needed.
        uint8_t *args=map(r[1]+100,12);if(!args)return 1;
        unsigned words=read_be(args+8,4);
        if(!words || words>4096 || r[3] || r[5] || r[4]!=r[7])return 0;
        uint8_t *cmd=map(read_be(args,4),words*4);if(!cmd)return 1;
        for(unsigned i=0;i<words;i++)store_be(cmd+i*4,0x80000000u);
        r[3]=words;break;
    }
    case 0x824fef7c:{
        uint8_t *out=map(r[3],256),*fetch=map(r[4],24),*base=map(r[8],4);
        if(!out || !fetch || !base)return 1;
        uint32_t addr=read_be(base,4),dims=read_be(fetch+8,4);
        if(addr<0xa0000000 || addr!=(read_be(fetch+4,4)&~4095u))return 0;
        unsigned phys=(addr&0x1fffffff)+(addr>=0xe0000000?4096:0);
        store_be(out,0x54800);
        for(unsigned i=0;i<6;i++)store_be(out+4+i*4,read_be(fetch+i*4,4));
        store_be(out+8,phys|(read_be(fetch+4,4)&4095));
        store_be(out+28,0xc0036400);store_be(out+32,0x53574150);
        store_be(out+36,phys);store_be(out+40,1+(dims&8191));store_be(out+44,1+((dims>>13)&8191));
        for(unsigned i=48;i<256;i+=4)store_be(out+i,0x80000000);
        break;
    }
    case 0x824ff09c:
        video.shutdown=r[4];video.arg=r[5];video.pfp=r[6];video.me=r[7];r[3]=1;break;
    case 0x824ff0ac:r[3]=1;break;
    case 0x824ff08c:
        video.callback=r[3];video.context=r[4];
        video.next_vblank=cpu.ticks+53333333;break;
    case 0x824fefdc:video.ring=r[3];video.ring_log2=r[4];break;
    case 0x824fefcc:video.writeback=r[3];video.block_log2=r[4];break;
    case 0x824feffc:video.identifier=r[3];break;
    case 0x824ff06c:video.mode=r[3];r[3]=0;break;
    case 0x824fef2c:video.gating=r[3];r[3]=0;break;
    case 0x824ff07c:case 0x824ff13c:case 0x824ff16c:case 0x824ff17c:r[3]=0;break;
    case 0x824ff05c:{
        uint8_t *p=map(r[3],88);if(!p)return 1;
        for(unsigned i=0;i<88;i++)p[i]=0;
        store_be(p,1280u<<16|720);store_be(p+16,1280);store_be(p+20,720);
        store_be(p+24,1280);store_be(p+28,720);
        store_be(p+32,1);store_be(p+48,1);
        store_be(p+64,320u<<16|180);store_be(p+68,320u<<16|180);
        store_be(p+72,1280u<<16|720);store_be(p+76,0x42700000);
        store_be(p+84,1280);break;
    }
    case 0x824ff00c:{
        uint8_t *p=map(r[3],4),*q=map(r[4],4);if(!p||!q)return 1;
        store_be(p,2);store_be(q,0x400e38e4);break;
    }
    case 0x824fef8c:{
        uint8_t *p=map(r[3],148),*q=map(r[4],4);if(!p||!q)return 1;
        for(unsigned i=0;i<148;i++)p[i]=0;
        store_be(p,0xbeef0000);store_be(q,0xbeef0001);break;
    }
    default:return 0;
    }
    cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
static uint8_t *gpu_ptr(unsigned addr,unsigned bytes){
    unsigned off=addr-PHYS;
    if(bytes>cpu.physical_used || off>cpu.physical_used-bytes)return 0;
    return physical+off;
}
static unsigned tiled32(unsigned x,unsigned y,unsigned pitch){
    unsigned tile=(y/32)*(pitch/32)+x/32;
    unsigned lane=(x&7)*4+(y&14)*16;
    unsigned sub=(lane&15)+((lane&~15u)*2)+(y%2)*16;
    return tile*4096+(y&16)*128+(sub&448)*4+(((x/8)+(y&8)/4)&3)*64+(sub&63);
}
// Average a 2x2 block before decimating the 1080p scanout. Even x and y
// keep both pairs within a tile, with the odd row 16 bytes farther on.
static uint32_t scanout_box(const uint8_t *p,unsigned stride){
    uint32_t a,b,c,d;
    __builtin_memcpy(&a,p,4);__builtin_memcpy(&b,p+4,4);
    __builtin_memcpy(&c,p+stride,4);__builtin_memcpy(&d,p+stride+4,4);
    unsigned mask=0xff00ff;
    unsigned rb=(a&mask)+(b&mask)+(c&mask)+(d&mask)+0x20002;
    unsigned g=(a&0xff00)+(b&0xff00)+(c&0xff00)+(d&0xff00)+0x200;
    return ((rb>>2)&mask)|((g>>2)&0xff00);
}
static int present(unsigned address,unsigned w,unsigned h){
    uint32_t *fetch=video.reg+0x4800;
    unsigned pitch=((fetch[0]>>22)&511)*32;
    if(!w || !h || w>pitch || w>1920 || h>1080 || (fetch[1]&255)!=6)return 0;
    uint8_t *src=gpu_ptr(address,pitch*((h+31)&~31u)*4);
    if(!src)return 0;
    unsigned colors=0;
    for(unsigned y=0;y<HEIGHT;y++)for(unsigned x=0;x<WIDTH;x++){
        unsigned u=x*w/WIDTH,v=y*h/HEIGHT;
        unsigned off=(fetch[0]>>31)?tiled32(u,v,pitch):4*(v*pitch+u);
        uint8_t *p=src+off;
        // The scanout surface stores blue in the least significant byte.
        uint32_t rgb=(p[2]<<16)|(p[1]<<8)|p[0];
        if(w==2*WIDTH && h==2*HEIGHT)rgb=scanout_box(p,(fetch[0]>>31)?16:4*pitch);
        pixels[y*WIDTH+x]=0xff000000|rgb;
        colors|=rgb;
    }
    video.front=address;video.colors=colors;video.swaps++;
    return 1;
}
// 2048 tiles of 80 x 16 samples at 32 bits per sample.
#ifdef DAYTONA_VULKAN
#include "vk_libc/stdlib.h"
#define edram (*(uint32_t (*)[2048*1280])mapped)
#else
static uint32_t edram[2048*1280];
#endif
static unsigned sample_index(unsigned base,unsigned pitch,unsigned x,unsigned y){
    unsigned tile=base+(y/16)*((pitch+79)/80)+x/80;
    return (tile&2047)*1280+(y%16)*80+x%80;
}
static int rectangle(void){
    const uint32_t *regs=video.reg;
    unsigned pitch=regs[0x2000]&16383,base=regs[0x2001]&2047;
    unsigned depth=(regs[0x2208]&7)==5,msaa=(regs[0x2000]>>16)&3;
    if(!pitch || msaa>2)return 0;
    int both=!depth && regs[0x2200]==0x76 && !(regs[0x2002]&65536);
    if(depth){
        if(regs[0x2200]!=0x8777 || (regs[0x2002]&65536))return 0;
        base=regs[0x2002]&2047;
    }else if((regs[0x2001]&0xf0000) || (!both && (regs[0x2200]&7)) || (regs[0x2104]&15)!=15)return 0;
    // Pass-through position (float3) and constant vertex color (float4).
    if(video.length[0]!=27 || video.length[1]!=9 ||
       ((video.shader[0][10]>>16)&63)!=57 || ((video.shader[0][13]>>16)&63)!=38 ||
       (video.shader[0][11]&255)!=7)return 0;
    uint8_t *p=gpu_ptr(regs[0x4800]&~3u,84);
    if(!p)return 0;
    unsigned lo[2]={pitch,8192},hi[2]={0,0},color=0,zvalue=0;
    for(unsigned j=0;j<3;j++){
        unsigned rgba=0;
        for(unsigned i=0;i<7;i++){
            union {float f;uint32_t u;} v;
            v.u=read_be(p+28*j+i*4,4);
            if(i<2){
                if(!(v.f>=0 && v.f<=8192))return 0;
                unsigned coord=v.f;
                if(coord<lo[i])lo[i]=coord;
                if(coord>hi[i])hi[i]=coord;
            }else if(i==2 && (depth || both)){
                unsigned z=!(v.f>0)?0:v.f>=1?0xffffff:(unsigned)(16777215*v.f+0.5f);
                if(j && zvalue!=z<<8)return 0;
                zvalue=z<<8;
                if(depth)rgba=zvalue|(regs[0x210d]&255);
            }else if(i>=3 && !depth){
                unsigned c=!(v.f>0)?0:v.f>=1?255:(unsigned)(255*v.f+0.5f);
                rgba|=c<<((i-3)*8);
            }
        }
        if(j && rgba!=color)return 0;
        color=rgba;
    }
    if(hi[0]>pitch)return 0;
    unsigned sx=msaa==2?2:1,sy=msaa?2:1;
    pitch*=sx;lo[0]*=sx;hi[0]*=sx;lo[1]*=sy;hi[1]*=sy;
    for(unsigned y=lo[1];y<hi[1];y++)for(unsigned x=lo[0];x<hi[0];){
        unsigned n=80-x%80;
        if(n>hi[0]-x)n=hi[0]-x;
        uint32_t *dst=edram+sample_index(base,pitch,x,y);
        for(unsigned i=0;i<n;i++)dst[i]=color;
        if(both){
            uint32_t *z=edram+sample_index(regs[0x2002]&2047,pitch,x,y);
            for(unsigned i=0;i<n;i++)z[i]=zvalue|(z[i]&255);
        }
        x+=n;
    }
    // Synchronous software GPU. Charge a fixed guest cycle per sample
    // so a stream of full-surface draws cannot run at zero virtual cost.
    cpu.ticks+=(uint64_t)(hi[0]-lo[0])*(hi[1]-lo[1]);
    video.rectangles++;return 1;
}
// Full-screen textured quad with position, white diffuse color and normalized
// UVs. Accept only the one-to-one tiled 8888 blit with no depth or blending.
static int texture_blit(void){
    const uint32_t *r=video.reg,*tex=r+0x4800;
    unsigned w=1+(tex[2]&8191),h=1+((tex[2]>>13)&8191);
    unsigned pitch=((tex[0]>>22)&511)*32;
    if(video.length[0]!=39 || video.length[1]!=15 ||
       !(tex[0]>>31) || (tex[1]&255)!=6 || (tex[3]&4095)!=0xc14 ||
       w>1920 || h>1080 || w>pitch || w!=(r[0x2000]&0x3ffff) ||
       (r[0x2001]&0xf0000) || (r[0x2200]&7) || (r[0x2104]&15)!=15 ||
       r[0x4120]!=0x40000000 || r[0x4125]!=0x40000000 ||
       r[0x412c]!=0xbf800000 || r[0x412d]!=0xbf800000)return 0;
    uint8_t *src=gpu_ptr(tex[1]&~4095u,pitch*((h+31)&~31u)*4);
    uint8_t *pos=gpu_ptr(r[0x48be]&~3u,48),*color=gpu_ptr(r[0x48b8]&~3u,16);
    uint8_t *uv=gpu_ptr(r[0x48ae]&~3u,32);
    if(!src || !pos || !color || !uv)return 0;
    for(unsigned i=0;i<4;i++){
        if(read_be(pos+12*i,4)!=(i>=2?0x3f800000:0) ||
           read_be(pos+12*i+4,4)!=((i==0 || i==3)?0x3f800000:0) ||
           read_be(color+i*4,4)!=0xffffffffu)return 0;
        union {unsigned u;float f;} u,v;
        u.u=read_be(uv+8*i,4);v.u=read_be(uv+8*i+4,4);
        if(!(u.f>=0 && v.f>=0 && u.f*w>= (i>=2?w-1:0) && u.f*w<(i>=2?w:1)
             && v.f*h>= (i==1 || i==2?h-1:0) && v.f*h<(i==1 || i==2?h:1)))return 0;
    }
    typedef uint32_t Four __attribute__((vector_size(16)));
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;){
        const uint8_t *p=src+tiled32(x,y,pitch);
        uint32_t *dst=edram+sample_index(r[0x2001]&2047,w,x,y);
        if(x+4<=w){
            Four c;
            __builtin_memcpy(&c,p,16);
            c=(c&0xff00ff00u)|((c&255u)<<16)|((c>>16)&255u);
            __builtin_memcpy(dst,&c,16);
            x+=4;
        }else{
            *dst=p[2]|p[1]<<8|p[0]<<16|(uint32_t)p[3]<<24;
            x++;
        }
    }
    cpu.ticks+=w*h;
    return 1;
}
static float component(uint32_t bits){
    union {uint32_t u;float f;} v={bits};return v.f;
}
static unsigned tiled_bc3(unsigned x,unsigned y,unsigned blocks){
    unsigned tile=(y/32)*(blocks/32)+x/32;
    unsigned lane=(x&7)+4*(y&14),bank=((x/8)+(y&8)/4)&3;
    return tile*16384+(lane/16)*4096+(y&16)*128+((lane&14)<<7)
        +bank*64+(lane&1)*32+(y&1)*16;
}
// Decode a BC3 texel. The two independent index streams are little endian.
static uint32_t bc3(const uint8_t *block,unsigned i){
    unsigned ai=(block[2+i*3/8]|block[3+i*3/8]<<8)>>(i*3%8)&7;
    unsigned a0=block[0],a1=block[1],alpha;
    if(ai<2)alpha=block[ai];
    else if(a0>a1)alpha=((8-ai)*a0+(ai-1)*a1)/7;
    else if(ai<6)alpha=((6-ai)*a0+(ai-1)*a1)/5;
    else alpha=ai==7?255:0;
    if(!alpha)return 0;
    unsigned ci=block[12+i/4]>>(2*(i%4))&3;
    unsigned c0=block[8]|block[9]<<8,c1=block[10]|block[11]<<8;
    uint32_t result=alpha<<24;
    for(unsigned k=0;k<3;k++){
        unsigned shift=k==0?11:k==1?5:0,mask=k==1?63:31;
        unsigned p=((c0>>shift)&mask)*255/mask,q=((c1>>shift)&mask)*255/mask;
        unsigned c=ci==0?p:ci==1?q:ci==2?(2*p+q)/3:(p+2*q)/3;
        result|=c<<(8*k);
    }
    return result;
}
static uint32_t sample_blend(uint32_t src,uint32_t dst,unsigned a){
    uint32_t out=a<<24;
    for(unsigned k=0;k<24;k+=8)
        out|=((((src>>k)&255)*a+((dst>>k)&255)*(255-a)+127)/255)<<k;
    return out;
}
// Test shared edges in screen space. A long quad can round the final
// normalized coordinate to 1 even when the sample is inside. The adjacent
// quad then rejects that same sample, leaving a seam in the background.
static inline int covered(float center,float a,float b){
    return a<b?(center>=a && center<b):(center>=b && center<a);
}
// Axis-aligned, white-tinted BC3 backgrounds use one texel for all four
// MSAA samples. Compute horizontal coordinates once and decode the four
// 565 palette entries once per block along each scanline.
static void scenery(const uint8_t *src,unsigned blocks,unsigned w,unsigned h,
                     unsigned left,unsigned right,unsigned top,unsigned end,
                     float x0,float y0,float x1,float y1,float u0,float du,float v0,float dv,
                     unsigned base,unsigned pitch){
    float ax=x1-x0,by=y1-y0;
    uint16_t xs[1920];
    for(unsigned i=left;i<right;i++){
        float f=(i+0.5f-x0)/ax,s=u0+f*du;
        xs[i]=!covered(i+0.5f,x0,x1)?65535:s<=0?0:s>=1?w-1:(unsigned)(s*w);
    }
    for(unsigned j=top;j<end;j++){
        float f=(j+0.5f-y0)/by;
        if(!covered(j+0.5f,y0,y1))continue;
        float t=v0+f*dv;
        unsigned ty=t<=0?0:t>=1?h-1:(unsigned)(t*h),block_y=ty/4;
        unsigned prev=~0u,colors[4],indices=0;
        const uint8_t *alpha=0;
        for(unsigned i=left;i<right;){
            unsigned stop=i+40-i%40;
            if(stop>right)stop=right;
            uint32_t *q=edram+sample_index(base,pitch*2,i*2,j*2);
            for(;i<stop;i++,q+=2){
                unsigned tx=xs[i];
                if(tx==65535)continue;
                unsigned bx=tx/4;
                if(prev!=bx){
                    prev=bx;
                    const uint8_t *p=src+tiled_bc3(bx,block_y,blocks);
                    alpha=p[0]==255 && p[1]==255 && !(p[2]|p[3]|p[4]|p[5]|p[6]|p[7])?0:p;
                    if(!alpha){
                        unsigned a=p[8]|p[9]<<8,b=p[10]|p[11]<<8;
                        for(unsigned k=0;k<4;k++)colors[k]=0xff000000;
                        for(unsigned k=0;k<3;k++){
                            unsigned shift=k==0?11:k==1?5:0,mask=k==1?63:31;
                            unsigned x=((a>>shift)&mask)*255/mask,y=((b>>shift)&mask)*255/mask;
                            colors[0]|=x<<(8*k);colors[1]|=y<<(8*k);
                            colors[2]|=((2*x+y)/3)<<(8*k);colors[3]|=((x+2*y)/3)<<(8*k);
                        }
                        indices=p[12+(ty&3)];
                    }
                }
                uint32_t c=alpha?bc3(alpha,4*(ty&3)+(tx&3)):colors[(indices>>(2*(tx&3)))&3];
                unsigned opacity=c>>24;
                if(opacity==255)q[0]=q[1]=q[80]=q[81]=c;
                else if(opacity){
                    q[0]=sample_blend(c,q[0],opacity);q[1]=sample_blend(c,q[1],opacity);
                    q[80]=sample_blend(c,q[80],opacity);q[81]=sample_blend(c,q[81],opacity);
                }
            }
        }
    }
}
// Translate scissor edges into the same eDRAM tile as the vertices.
static int clip_edge(int edge,int offset){return edge+offset>0?edge+offset:0;}
// Orthographic triangle strips with separate position, color and UV streams.
static int sprite_strip(unsigned vertices){
    if(vertices<4 || (vertices-4)%6)return 0;
    const uint32_t *r=video.reg,*tex=r+0x4800;
    unsigned w=1+(tex[2]&8191),h=1+((tex[2]>>13)&8191);
    unsigned pitch=((tex[0]>>22)&511)*32,screen=r[0x2000]&16383;
    int tiled=tex[0]>>31;
    unsigned msaa=(r[0x2000]>>16)&3;
    unsigned sx=msaa==2?2:1,sy=msaa?2:1;
    int ox=msaa?((int32_t)(r[0x2080]<<17)>>17):0;
    int oy=msaa?((int32_t)(r[0x2080]<<1)>>17):0;
    int bgra=(tex[1]&255)==6 && (tex[3]&4095)==0xc14;
    int compressed=(tex[1]&255)==20 && (tex[3]&4095)==0xd10;
    int solid=video.length[0]==33 && video.length[1]==9 &&
              video.shader[0][9]==0x05f82000 && video.shader[0][12]==0x05e80000;
    if((!solid && (video.length[0]!=39 || video.length[1]!=15 ||
       (!bgra && !compressed) || w>pitch)) || !screen ||
       msaa>2 || (r[0x2201]!=0x1000706 && r[0x2201]!=0x1000708 && r[0x2201]!=0x1000106) || (r[0x2200]&3) ||
       (r[0x2104]&15)!=15 || screen>1920)return 0;
    unsigned blocks=tiled?((pitch+127)/128)*32:pitch/4;
    unsigned rows=tiled?((h+127)/128)*32:(h+3)/4;
    unsigned bytes=bgra?pitch*(tiled?((h+31)&~31u):h)*4:blocks*rows*16;
    uint8_t *src=solid?0:gpu_ptr(tex[1]&~4095u,bytes);
    unsigned ps=(video.shader[0][11]&255)*4,cs=(video.shader[0][14]&255)*4;
    unsigned ts=solid?0:(video.shader[0][17]&255)*4;
    uint8_t *pos=gpu_ptr(r[0x48be]&~3u,(vertices-1)*ps+12),*color=gpu_ptr(r[0x48b8]&~3u,(vertices-1)*cs+4);
    uint8_t *uv=solid?0:gpu_ptr(r[0x48ae]&~3u,(vertices-1)*ts+8);
    if(!pos || !color || (!solid && (!src || !uv)))return 0;
    // Adjacent quads are linked by two repeated vertices.
    for(unsigned first=0;first<vertices;first+=6){
        if(first){pos+=6*ps;color+=6*cs;if(!solid)uv+=6*ts;}
        float x[4],y[4],u[4],v[4];
        uint32_t tint=read_be(color,4);
        for(unsigned i=0;i<4;i++){
            float a=component(read_be(pos+i*ps,4)),b=component(read_be(pos+i*ps+4,4));
            float z=component(read_be(pos+i*ps+8,4));
            float d=z*component(r[0x412b])+component(r[0x412f]);
            if(!(d>0))return 0;
            x[i]=(a*component(r[0x4120])+component(r[0x412c]))/d*component(r[0x210f])+component(r[0x2110]);
            y[i]=(b*component(r[0x4125])+component(r[0x412d]))/d*component(r[0x2111])+component(r[0x2112]);
            x[i]+=ox;y[i]+=oy;
            u[i]=solid?0:component(read_be(uv+i*ts,4));v[i]=solid?0:component(read_be(uv+i*ts+4,4));
            if(!(u[i]>=-1 && u[i]<=2 && v[i]>=-1 && v[i]<=2) || read_be(color+i*cs,4)!=tint)return 0;
        }
        // Invert the screen-space basis of an affine quad. The two
        // edges may point left/up, and rotated sprites need not have
        // exactly equal coordinates after the guest's matrix multiply.
        float ax=x[2]-x[0],ay=y[2]-y[0],bx=x[1]-x[0],by=y[1]-y[0];
        float det=ax*by-ay*bx;
        if(!__builtin_isfinite(det) ||
           !(__builtin_fabsf(x[3]-x[1]-ax)<0.01f &&
             __builtin_fabsf(y[3]-y[1]-ay)<0.01f))return 0;
        if(det==0)continue;
        unsigned bottom=clip_edge((r[0x2082]>>16)&16383,oy);
        if(bottom>1080)return 0;
        if(!(tint>>24))continue;
        float xmin=x[0],xmax=x[0],ymin=y[0],ymax=y[0];
        for(unsigned i=1;i<4;i++){
            if(x[i]<xmin)xmin=x[i];
            if(x[i]>xmax)xmax=x[i];
            if(y[i]<ymin)ymin=y[i];
            if(y[i]>ymax)ymax=y[i];
        }
        unsigned left=xmin<=0?0:xmin>=screen?screen:(unsigned)xmin;
        unsigned top=ymin<=0?0:ymin>=bottom?bottom:(unsigned)ymin;
        unsigned right=xmax>=screen?screen:xmax<=0?0:(unsigned)xmax+1;
        unsigned end=ymax>=bottom?bottom:ymax<=0?0:(unsigned)ymax+1;
        if(msaa){
            unsigned clipx=clip_edge(r[0x2081]&16383,ox),clipy=clip_edge((r[0x2081]>>16)&16383,oy);
            unsigned maxx=clip_edge(r[0x2082]&16383,ox);
            if(left<clipx)left=clipx;
            if(top<clipy)top=clipy;
            if(right>maxx)right=maxx;
            if(left>=right || top>=end)continue;
        }
        cpu.ticks+=(right-left)*(end-top)*sx*sy;
        if(msaa==2 && tiled && compressed && !solid && tint==0xffffffff &&
           r[0x2201]==0x1000706 && ay==0 && bx==0 && u[0]==u[1] && v[0]==v[2]){
            scenery(src,blocks,w,h,left,right,top,end,x[0],y[0],x[2],y[1],
                    u[0],u[2]-u[0],v[0],v[1]-v[0],r[0x2001]&2047,screen);
            continue;
        }
        for(unsigned j=top;j<end;j++){
            float dy=j+0.5f-y[0];
            for(unsigned i=left;i<right;i++){
                float dx=i+0.5f-x[0];
                float fx=ay==0 && bx==0?dx/ax:(dx*by-dy*bx)/det;
                float fy=ay==0 && bx==0?dy/by:(dy*ax-dx*ay)/det;
                if(!(fx>=0 && fx<1 && fy>=0 && fy<1))continue;
                float s=u[0]+fx*(u[2]-u[0])+fy*(u[1]-u[0]);
                float t=v[0]+fx*(v[2]-v[0])+fy*(v[1]-v[0]);
                unsigned tx=s<=0?0:s>=1?w-1:(unsigned)(s*w),ty=t<=0?0:t>=1?h-1:(unsigned)(t*h);
                unsigned bx=tx/4,by=ty/4,off=16*(by*blocks+bx);
                if(tiled)off=tiled_bc3(bx,by,blocks);
                uint32_t c;
                if(solid)c=0xffffffffu;
                else if(bgra){
                    uint8_t *p=src+(tiled?tiled32(tx,ty,pitch):4*(ty*pitch+tx));
                    c=p[2]|(p[1]<<8)|(p[0]<<16)|((uint32_t)p[3]<<24);
                }else c=bc3(src+off,4*(ty&3)+(tx&3));
                unsigned alpha=((c>>24)*(tint>>24)+127)/255;
                int dst_alpha=r[0x2201]==0x1000708;
                if(!alpha && !dst_alpha)continue;
                // Shade once per pixel and blend against each covered sample.
                for(unsigned dy=0;dy<sy;dy++)for(unsigned dx=0;dx<sx;dx++){
                    unsigned at=sample_index(r[0x2001]&2047,screen*sx,i*sx+dx,j*sy+dy);
                    if(r[0x2201]==0x1000706 && alpha==255 && tint==0xffffffffu){edram[at]=c;continue;}
                    unsigned factor=dst_alpha?edram[at]>>24:alpha;
                    uint32_t out=alpha<<24;
                    for(unsigned k=0;k<3;k++){
                        unsigned f=(((c>>(k*8))&255)*((tint>>(16-k*8))&255)+127)/255;
                        unsigned bg=(edram[at]>>(k*8))&255;
                        unsigned dst=r[0x2201]==0x1000106?255:255-alpha;
                        unsigned c8=(factor*f+dst*bg+127)/255;
                        out|=(c8>255?255:c8)<<(k*8);
                    }
                    edram[at]=out;
                }
            }
        }
    }
    return 1;
}
// Four consecutive pixels at x divisible by four are contiguous in both
// the 80-sample eDRAM tiles and the 32-pixel Xenos destination tiles.
static void resolve_row(uint8_t *dst,unsigned base,unsigned pitch,unsigned y,
                        unsigned begin,unsigned end,int swap){
    typedef uint32_t FourPixels __attribute__((vector_size(16)));
    const FourPixels rb={0xff00ff,0xff00ff,0xff00ff,0xff00ff};
    for(unsigned x=begin;x<end;){
        uint32_t *src=edram+sample_index(base,pitch,x,y);
        uint8_t *p=dst+tiled32(x,y,pitch);
        if(!(x&3) && end-x>=4){
            FourPixels v;
            __builtin_memcpy(&v,src,16);
            if(swap)v=(v&~rb)|((v&rb)<<16)|((v&rb)>>16);
            __builtin_memcpy(p,&v,16);
            x+=4;
        }else{
            uint32_t c=*src;
            p[0]=swap?c>>16:c;p[1]=c>>8;p[2]=swap?c:c>>16;p[3]=c>>24;
            x++;
        }
    }
}
static inline uint32_t resolve_four(const uint32_t *q){
    // The four samples fit in one 80x16 tile. Pair alternate channels
    // so that their sums cannot carry into another lane.
    const uint32_t mask=0xff00ff;
    uint32_t low=(q[0]&mask)+(q[1]&mask)+(q[80]&mask)+(q[81]&mask);
    uint32_t high=((q[0]>>8)&mask)+((q[1]>>8)&mask)+((q[80]>>8)&mask)+((q[81]>>8)&mask);
    return (((low+0x20002)>>2)&mask)|((((high+0x20002)>>2)&mask)<<8);
}
#include "mesh.h"
static int resolve_color(void){
    const uint32_t *r=video.reg;
    unsigned control=r[0x2318],info=r[0x231b],pitch=r[0x231a]&16383;
    unsigned height=(r[0x231a]>>16)&16383,width=r[0x2000]&16383;
    unsigned base=r[0x2001]&2047;
    unsigned msaa=(r[0x2000]>>16)&3;
    int tiled_pass=(control==0x100360 || control==0x100060) && msaa==2;
    if((control!=0x100000 && !tiled_pass) || (info&~0x1000000u)!=0x300 || !pitch ||
       (pitch&31) || !height || height>1080 || width!=pitch || width>1920 ||
       (msaa && !tiled_pass))return 0;
    uint8_t *dst=gpu_ptr(r[0x2319],pitch*((height+31)&~31u)*4);
    if(!dst)return 0;
    uint8_t *v=gpu_ptr(r[0x4800]&~3u,24);
    if(!v)return 0;
    unsigned x0=width,y0=height,x1=0,y1=0;
    for(unsigned i=0;i<3;i++){
        union {uint32_t u;float f;} x,y;
        x.u=read_be(v+i*8,4);y.u=read_be(v+i*8+4,4);
        if(!(x.f>=0 && y.f>=0 && x.f<=width && y.f<=height))return 0;
        if(x.f<x0)x0=x.f;
        if(x.f>x1)x1=x.f;
        if(y.f<y0)y0=y.f;
        if(y.f>y1)y1=y.f;
    }
    if(tiled_pass){
        int offset=(int32_t)(r[0x2080]<<1)>>17;
        if((r[0x2080]&0x7fff) || (int)y0+offset<0 || (int)y1+offset>(int)height)return 0;
        uint32_t *log=video.resolve_info[video.resolve_count++&7];
        log[0]=r[0x2319];log[1]=y0;log[2]=y1;log[3]=offset;
        log[4]=r[0x2081];log[5]=r[0x2082];
        y0+=offset;y1+=offset;
    }
    cpu.ticks+=(uint64_t)(x1-x0)*(y1-y0)*(tiled_pass?4:1);
#ifdef DAYTONA_VULKAN
    // A complete resolve clears both planes. When the depth plane is
    // clear and all color samples agree, send one background per pixel.
    if(control==0x100360 && info==0x1000300 && base==0 &&
       (r[0x2002]&2047)==960 && width==1920 && !x0 && x1==1920 && !y0 &&
       (y1==160 || y1==128) && vk_flat_depth(y1)){
        if(!vk_submit_mesh(y1) || !vk_read(1920*y1*4))return 0;
        memcpy(dst,edram,1920*y1*4);
        for(unsigned i=0;i<1920*y1*4;i++){
            edram[i]=r[0x231e];edram[i+960*1280]=r[0x231d];
        }
        return 1;
    }
    if(!vk_flush())return 0;
#endif
    if(!tiled_pass){
        for(unsigned y=y0;y<y1;y++)resolve_row(dst,base,width,y,x0,x1,info>>24);
        return 1;
    }
    for(unsigned y=y0;y<y1;y++)for(unsigned x=x0;x<x1;x++){
        uint32_t *q=edram+sample_index(base,width*2,2*x,2*y);
        if(!(x&3) && x1-x>=4){
            typedef uint16_t Eight __attribute__((vector_size(16)));
            typedef uint8_t Bytes __attribute__((vector_size(8)));

            uint32_t *z=edram+sample_index(r[0x2002]&2047,width*2,2*x,2*y);
            uint8_t *p=dst+tiled32(x,y,pitch);
            for(unsigned i=0;i<8;i+=4){
                Bytes a,b,d,e;
                __builtin_memcpy(&a,q+i,8);__builtin_memcpy(&b,q+i+2,8);
                __builtin_memcpy(&d,q+i+80,8);__builtin_memcpy(&e,q+i+82,8);
                Eight ab=__builtin_convertvector(a,Eight)+__builtin_convertvector(d,Eight);
                Eight de=__builtin_convertvector(b,Eight)+__builtin_convertvector(e,Eight);
                Eight lo=__builtin_shufflevector(ab,de,0,1,2,3,8,9,10,11);
                Eight hi=__builtin_shufflevector(ab,de,4,5,6,7,12,13,14,15);
                Bytes v=__builtin_convertvector((lo+hi+2)>>2,Bytes);
                if(info>>24)v=__builtin_shufflevector(v,v,2,1,0,3,6,5,4,7);
                __builtin_memcpy(p+2*i,&v,8);
            }
            if(control&256)for(int i=0;i<8;i++)q[i]=q[i+80]=r[0x231e];
            if(control&512)for(int i=0;i<8;i++)z[i]=z[i+80]=r[0x231d];
            x+=3;continue;
        }
        uint32_t c=resolve_four(q);
        if(control&256)q[0]=q[1]=q[80]=q[81]=r[0x231e];
        if(control&512){
            uint32_t *z=edram+sample_index(r[0x2002]&2047,width*2,2*x,2*y);
            z[0]=z[1]=z[80]=z[81]=r[0x231d];
        }
        uint8_t *p=dst+tiled32(x,y,pitch);
        p[0]=(info>>24)?c>>16:c;p[1]=c>>8;p[2]=(info>>24)?c:c>>16;p[3]=c>>24;
    }
    return 1;
}
static int gpu_store(uint32_t addr,uint32_t v){
    uint8_t *p=gpu_ptr(addr&~3u,4);if(!p)return 0;
    switch(addr&3){
    case 0:v=__builtin_bswap32(v);break;
    case 1:v=(v>>16)|(v<<16);break;
    case 3:v=((v&0xff00ff00)>>8)|((v&0xff00ff)<<8);break;
    }
    store_be(p,v);return 1;
}
static int gpu_reg(unsigned idx,uint32_t value){
    video.reg[idx]=value;
    unsigned slot=idx-0x578;
    if(slot<8 && (video.reg[0x1dc]&(1u<<slot)))
        return gpu_store((video.reg[0x1dd]+4*slot)|2,value);
    return 1;
}

#include "dual.h"
static uint32_t commands[16384];
static int gpu_stream(uint32_t base,unsigned words,unsigned depth,unsigned *budget){
    if(depth>4 || words>*budget || (base&3))return 0;
    *budget-=words;
    uint8_t *src=depth?gpu_ptr(base,words*4):0;
    if(depth && !src)return 0;
#define WORD(i) (depth?(uint32_t)read_be(src+(i)*4,4):commands[(i)])
    unsigned cursor=0;
    while(cursor<words){
        video.ip=base+cursor*4;
        unsigned h=video.header=WORD(cursor++),type=h>>30,n=1+((h>>16)&16383);
        if(type==2 || !h)continue;
        if(type==1)n=2;
        if(n>words-cursor)return 0;
        for(unsigned i=0;i<5;i++)video.args[i]=i<n?WORD(cursor+i):0;
        uint32_t *a=video.args;
        int indirect=type==3 && (((h>>8)&127)==0x37 || ((h>>8)&127)==0x3f);
        if(!indirect && video.processed<video.skip){video.processed++;cursor+=n;continue;}
        if(type==0){
            unsigned idx=h&32767;
            for(unsigned i=0;i<n;i++){
                if(idx>=0x5003)return 0;
                if(!gpu_reg(idx,WORD(cursor+i)))return 0;
                if(!(h&32768))idx++;
            }
        }else if(type==1){
            if(!gpu_reg(h&2047,a[0]) || !gpu_reg((h>>11)&2047,a[1]))return 0;
        }else{
            if((h&1) && !(video.bins[0]&video.bins[2]) && !(video.bins[1]&video.bins[3])){
                // Resume counts stream positions, including predicated-out
                // packets. The bin mask may already differ when a wait resumes.
                if(!indirect)video.processed++;
                cursor+=n;continue;
            }
            if(((h>>8)&127)==0x36){
                uint8_t *v=gpu_ptr(video.reg[0x4800]&~3u,84);
                if(v)for(unsigned i=0;i<84;i++)video.vertices[i]=v[i];
            }
            switch((h>>8)&127){
            case 0x54:video.irq_mask|=a[0]&63;break;
            case 0x60:case 0x61:case 0x62:case 0x63:
                if(n!=1)return 0;
                video.bins[(h>>8)&3]=a[0];break;
            case 0x64:
                if(n!=4 || a[0]!=0x53574150 || !present(a[1],a[2],a[3]))return 0;
                break;
            case 0x48:
                if(n!=18)return 0;
                for(unsigned i=0;i<18;i++)video.me_config[i]=WORD(cursor+i);
                break;
            case 0x10:case 0x26:case 0x3b:case 0x5d:break;
            case 0x37:case 0x3f:{
                unsigned addr=a[0],len=a[1]&0xfffff;
                if(n!=2 || !gpu_stream(addr,len,depth+1,budget))return 0;
                break;
            }
            case 0x2f:{
                static const unsigned offsets[]={0x4000,0x4800,0x4900,0x4908,0x2000};
                static const unsigned sizes[]={2048,192,8,32,2048};
                unsigned kind=(a[1]>>16)&255,first=a[1]&2047,len=a[2]&4095;
                if(n!=3 || kind>=5 || first+len>sizes[kind] || (a[0]&3))return 0;
                uint8_t *p=gpu_ptr(a[0]&0x3fffffff,len*4);
                if(!p)return 0;
                for(unsigned i=0;i<len;i++)
                    if(!gpu_reg(offsets[kind]+first+i,read_be(p+4*i,4)))return 0;
                break;
            }
            case 0x2d:case 0x55:case 0x56:{
                unsigned start=a[0]&0xffff;
                if(((h>>8)&127)==0x2d){
                    static const unsigned offsets[]={0x4000,0x4800,0x4900,0x4908,0x2000};
                    unsigned kind=(a[0]>>16)&255;if(kind>=5)return 0;
                    start=offsets[kind]+(a[0]&2047);
                }
                if(start+n-1>0x5003)return 0;
                for(unsigned i=1;i<n;i++)if(!gpu_reg(start+i-1,WORD(cursor+i)))return 0;
                break;
            }
            case 0x36:case 0x22:{
                unsigned pos=((h>>8)&127)==0x22;
                if(n<=pos)return 0;
                unsigned draw=a[pos],mode=video.reg[0x2208]&7;
#ifdef DAYTONA_VULKAN
                // A four-vertex blit shares the mesh opcode but reads and
                // writes eDRAM on the CPU. Only defer real mesh draws.
                int mesh=mode==4 && (draw&65535)==0x8d && video.length[0]==63;
                if(!mesh && !(mode==6 && draw==0x30088) && !vk_flush())return 0;
#endif
                // No surface, zero color write masks, depth and stencil disabled.
                // Restrict this to the single-point startup draw without memory exports.
                if(mode==4 && (draw&65535)==0x86 &&
                   (sprite_strip(draw>>16) || dual_strip(draw>>16)))break;
                if(mode==4 && draw==0x4008d && texture_blit())break;
                if(mode==4 && (draw&65535)==0x8d && mesh_quads(draw>>16))break;
                if(mode==6 && draw==0x30088 && resolve_color())break;
                if((mode==4 || mode==5) && draw==0x30088 && rectangle())break;
                if(mode && (mode!=4 || draw!=0x10081 ||
                   video.reg[0x2104] || video.reg[0x2200]))return 0;
                break;
            }
            case 0x21:{
                if(n!=3)return 0;
                unsigned idx=a[0]&8191;
                uint32_t mask=a[0]>>31?video.reg[a[1]&8191]:a[1];
                uint32_t bits=a[0]&0x40000000?video.reg[a[2]&8191]:a[2];
                if(!gpu_reg(idx,(video.reg[idx]&mask)|bits))return 0;
                break;
            }
            case 0x3e:
                if(n!=2 || a[0]>=0x5003 || !gpu_store(a[1],video.reg[a[0]]))return 0;
                break;
            case 0x46:
                if(n!=1)return 0;
                video.reg[0x21f9]=a[0]&63;break;
            case 0x27:case 0x2b:{
                unsigned stage=a[0]&3,len=a[1],immediate=((h>>8)&127)==0x2b;
                if(stage>1 || len>16384 || n!=(immediate?len+2:2))return 0;
                uint8_t *p=immediate?0:gpu_ptr(a[0]&~3u,len*4);
                if(!immediate && !p)return 0;
                for(unsigned i=0;i<len;i++)video.shader[stage][i]=immediate?WORD(cursor+2+i):read_be(p+4*i,4);
                video.length[stage]=len;break;
            }
            case 0x45:case 0x3c:{
                int conditional=((h>>8)&127)==0x45;
                if(n!=5+conditional)return 0;
                uint32_t value;
                if(a[0]&16){
                    uint8_t *p=gpu_ptr(a[1]&~3u,4);
                    if(!p || (a[1]&3)!=2)return 0;
                    value=read_be(p,4);
                }else{
                    if(a[1]>=0x5003)return 0;
                    value=video.reg[a[1]];
                }
                // The interpreter shares one backing store for GPU and CPU.
                if(!(a[0]&16) && a[1]==0xa31)value=video.reg[0xa31]&=0x7fffffff;
                unsigned val=value&a[3],ref=a[2];
                int match[]={0,val<ref,val<=ref,val==ref,val!=ref,val>=ref,val>ref,1};
                if(conditional){
                    if(!match[a[0]&7])break;
                    uint32_t data=WORD(cursor+5);
                    if(a[0]&256){if(!gpu_store(a[4],data))return 0;}
                    else if(a[4]>=0x5003 || !gpu_reg(a[4],data))return 0;
                }else if(!match[a[0]&7]){video.pending=1;video.skip=video.processed;return 0;}
                break;
            }
            case 0x3d:
                for(unsigned i=1;i<n;i++)if(!gpu_store(a[0]+4*(i-1),WORD(cursor+i)))return 0;
                break;
            case 0x5a:{
                // Bound the whole viewport in 8-pixel units. The scissor only
                // describes one eDRAM pass and would cull subsequent bins.
                if(n!=2 || (a[1]&3)!=1)return 0;
                uint8_t *dst=gpu_ptr(a[1]&~3u,12);if(!dst)return 0;
                unsigned lo=0,hi=(1080u<<16)|1920;
                for(unsigned k=0;k<2;k++){
                    unsigned first=(lo>>(16*k))&16383,last=(hi>>(16*k))&16383;
                    store_be(dst+4*k,((first/8)<<16)|((last+7)/8));
                }
                store_be(dst+8,1);
                video.reg[0x21f9]=a[0]&63;
                break;
            }
            case 0x58:
                if(n!=3 || !gpu_store(a[1],a[0]>>31?video.vblank:a[2]))return 0;
                video.reg[0x21f9]=a[0]&63;
                break;
            default:return 0;
            }
        }
        if(!indirect){video.packets++;video.processed++;}
        cursor+=n;
    }
#undef WORD
    return 1;
}
static int gpu_submit(unsigned index){
    video.pending=video.processed=0;video.write=index;
    if(video.ring_log2>13)return 0;
    unsigned size=2u<<video.ring_log2;
    uint8_t *p=gpu_ptr(video.ring,4*size);
    if(!p || index>=size || video.read>=size)return 0;
    unsigned n=(index-video.read)&(size-1),budget=1<<20;
    for(unsigned i=0;i<n;i++)commands[i]=read_be(p+4*((video.read+i)&(size-1)),4);
    int complete=gpu_stream(video.ring+4*video.read,n,0,&budget);
#ifdef DAYTONA_VULKAN
    // The guest can submit a single tile in several ring writes. Mesh
    // vertices, descriptors and texture bytes are already private copies.
    // Forget source addresses before the CPU can modify the next batch.
    // Leave room for the following write and never carry nonstandard tiles.
    texture_count=0;
    if(vk_used && (!standard_tile || vk_used>VK_BYTES/2) && !vk_flush())return 0;
#endif
    if(!complete)return video.pending;
    if(video.writeback){
        uint8_t *out=gpu_ptr(video.writeback,4);if(!out)return 0;
        store_be(out,index);
    }
    video.skip=0;video.read=index;return 1;
}
static void gpu_interrupt(void){
    if(!video.callback || video.irq_active || (!video.irq_mask && cpu.ticks<video.next_vblank) ||
       !(cpu.msr&0x8000) || kernel[thread_base(cpu.active)+0x818])return;
    unsigned source=!!video.irq_mask;
    uint8_t *processor=kernel+thread_base(cpu.active)+0x90c;
    video.saved_cpu=*processor;
    if(source){
        *processor=__builtin_ctz(video.irq_mask);
        video.irq_mask&=video.irq_mask-1;
    }else{
        video.next_vblank+=53333333+(video.vblank%3==2);video.vblank++;
    }
    transfer(&video.interrupted,1);
    for(unsigned i=0;i<128;i++)for(unsigned j=0;j<16;j++)
        video.interrupted.vr[i][j]=cpu.threads[cpu.active].vr[i][j];
    video.irq_active=cpu.active+1;
    // Preserve leaf temporaries and saved LR below the interrupted stack pointer.
    // Use a separate frame below the guest ABI red zone, aligned to 16 bytes.
    cpu.r[1]=(cpu.r[1]-512)&~15ull;
    cpu.pc=video.callback;cpu.lr=0x7ffe0100;
    cpu.r[3]=source;cpu.r[4]=video.context;cpu.has_reservation=0;
}
static void finish_irq(void){
    kernel[thread_base(cpu.active)+0x90c]=video.saved_cpu;
    transfer(&video.interrupted,0);
    for(unsigned i=0;i<128;i++)for(unsigned j=0;j<16;j++)
        cpu.threads[cpu.active].vr[i][j]=video.interrupted.vr[i][j];
    video.irq_active=0;video.interrupts++;
    if(video.pending && !gpu_submit(video.write)){cpu.address=video.ip;cpu.fault=8;}
}
