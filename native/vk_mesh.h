// SPDX-License-Identifier: GPL-3.0-or-later
#include "vk_pipeline.h"
enum { VK_TILES=120*68 };
static uint32_t tails[VK_TILES],vk_used,groups_x,groups_y;
static struct {const void *ptr;unsigned size,offset;} textures[2048];
static unsigned texture_count,standard_tile;
_Static_assert(sizeof edram+sizeof tails==10518400,"shader mode offset");
static uint32_t *vk_word(unsigned pos){return (uint32_t*)(mapped+pos);}
static unsigned upload(const uint8_t *src,unsigned size){
    for(unsigned i=0;i<texture_count;i++)
        if(textures[i].ptr==src && textures[i].size==size)return textures[i].offset;
    if(size>VK_BYTES-vk_used || texture_count==2048)return 0;
    unsigned start=vk_used;
    memcpy(mapped+start,src,size);vk_used+=size;
    textures[texture_count++]=(typeof(textures[0])){src,size,start};
    return start;
}
static int vk_submit_mesh(unsigned rows){
    if(!vk_used)return 1;
    *vk_word(sizeof edram+sizeof tails)=rows?vk_used:0;
    vk_used+=rows*1920*4;
    int ok=vk_submit(vk_used,rows?120:groups_x,rows?rows/16:groups_y,rows!=0);
    vk_used=0;texture_count=0;groups_x=groups_y=0;
    return ok;
}
static int vk_flush(void){
    return !vk_used || (vk_submit_mesh(0) && vk_read(sizeof edram));
}
static int vk_flat_depth(unsigned rows){
    if(!vk_used || !standard_tile || groups_y>rows/16 || rows*1920*4>VK_BYTES-vk_used)return 0;
    const uint32_t *z=edram+960*1280;
    uint32_t changed=0;
    // The low byte is stencil. Mesh draws compare only depth and
    // both planes are unconditionally cleared after this resolve.
    for(unsigned i=0;i<1920*rows*4;i++)changed|=~z[i];
    if(changed>>8)return 0;
    // Preserve destination color for source-alpha blending. Pack identical
    // 2x2 samples in tile order. Retain the full path for mixed coverage.
    typedef uint32_t Four __attribute__((vector_size(16)));
    Four diff={0};
    uint8_t *dst=mapped+vk_used;
    for(unsigned i=0;i<1920*rows*4;i+=160){
        for(unsigned j=0;j<80;j+=8){
            const uint32_t *q=edram+i+j;
            Four a,b,c,d;
            __builtin_memcpy(&a,q,16);__builtin_memcpy(&b,q+4,16);
            __builtin_memcpy(&c,q+80,16);__builtin_memcpy(&d,q+84,16);
            Four even=__builtin_shufflevector(a,b,0,2,4,6);
            Four odd=__builtin_shufflevector(a,b,1,3,5,7);
            diff|=(even^odd)|(a^c)|(b^d);
            __builtin_memcpy(dst,&even,16);dst+=16;
        }
    }
    return !(diff[0]|diff[1]|diff[2]|diff[3]);
}
static int vk_triangle(const Mesh *m,MeshVertex a,MeshVertex b,MeshVertex c,
                       unsigned l,unsigned t,unsigned r,unsigned end,float scale,int white){
    if(!vk_used){
        if(!vk_open())return 0;
        memset(mapped+sizeof edram,0,sizeof tails);
        memset(tails,0,sizeof tails);
        vk_used=sizeof edram+sizeof tails+4;
        standard_tile=1;
    }
    if(m->base || m->depth!=960 || m->surf!=1920 || end>160)standard_tile=0;
    unsigned tex=0,pal=0;
    if(video.length[1]==39){
        tex=upload(m->texels,(m->pitch*m->rows*2+4095)&~4095u);
        pal=upload(m->palette,64*1024*4);
        if(!tex || !pal)return 0;
    }
    unsigned x0=l/16,y0=t/16,x1=(r+15)/16,y1=(end+15)/16;
    if(200+8*(x1-x0)*(y1-y0)>VK_BYTES-vk_used)return 0;
    unsigned pos=vk_used;vk_used+=200;
    _Static_assert(sizeof(MeshVertex)==44,"vertex stride");
    memcpy(mapped+pos,&a,40);memcpy(mapped+pos+40,&b,40);memcpy(mapped+pos+80,&c,40);
    float depth[3]={a.sort_depth,b.sort_depth,c.sort_depth};
    memcpy(mapped+pos+188,depth,sizeof depth);
    unsigned flags=(m->alpha<<8)|white|(m->export_depth<<2);
    if(((video.reg[0x4803]>>19)&15)==5)flags|=2;
    if(m->texture_blend)flags|=8;
    uint32_t info[]={l,t,r,end,0,m->base,m->depth,m->surf*2,m->control,
        tex,pal,m->width,m->height,m->pitch,video.reg[0x4800],0,flags};
    memcpy(info+4,&scale,4);
    float k=component(video.reg[0x47fd])/255.f;
    memcpy(info+15,&k,4);
    memcpy(mapped+pos+120,info,sizeof info);
    if(x1>groups_x)groups_x=x1;
    if(y1>groups_y)groups_y=y1;
    for(unsigned y=y0;y<y1;y++)for(unsigned x=x0;x<x1;x++){
        unsigned id=y*120+x,prev=tails[id];
        *vk_word(prev?prev:sizeof edram+id*4)=vk_used;
        *vk_word(vk_used)=pos;*vk_word(vk_used+4)=0;
        tails[id]=vk_used+4;vk_used+=8;
    }
    return 1;
}
