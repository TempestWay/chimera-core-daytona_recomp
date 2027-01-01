// SPDX-License-Identifier: GPL-3.0-or-later
// Model 2 quad batches submitted by the XBLA renderer. Positions arrive
// in view space. The second texture maps intensity and material to RGB.
typedef struct {float x,y,z,w,u,v,row,red,green,blue,sort_depth;} MeshVertex;
typedef struct {
    unsigned pitch,rows,width,height,surf,base,depth,msaa,control,alpha,export_depth,texture_blend;
    int left,top,right,bottom;
    uint8_t *texels,*palette;
} Mesh;
static unsigned tiled16(unsigned x,unsigned y,unsigned pitch){
    unsigned tile=(y/32)*(pitch/32)+x/32;
    unsigned lane=(x&7)*2+(y&14)*8;
    unsigned sub=(lane&15)+((lane&~15u)*2)+(y%2)*16;
    // Neighboring 16-bit tiles share a 4 KiB page. Tile parity
    // selects the 1 KiB bank and y bit 4 selects the page half.
    return (tile/2)*4096+(tile&1)*1024+(y&16)*128+(sub&448)*4+(((x/8)+(y&8)/4)&3)*64+(sub&63);
}
static int mesh_bound(float f,int low,int high){
    return !(f>low)?low:f>=high?high:(int)f;
}
static unsigned tex_coord(float f,unsigned size,unsigned clamp){
    if(clamp==2)return mesh_bound(f*size,0,size-1);
    // Wrap and mirror in normalized coordinates.
    if(!(f>-65536 && f<65536))return 0;
    int n=(int)f;
    n-=f<n;
    f-=n;
    if((clamp&1) && (n&1))f=1-f;
    return mesh_bound(f*size,0,size-1);
}
// Xenos normalized coordinates address texel centers at (i + 0.5) / size.
// Keep the weights in 8-bit fractions in both renderers. Accumulate
// the intensity and alpha separately and round only once.
static unsigned mesh_neighbor(int i,int size,unsigned mode){
    if(mode==2)return i<0?0:i>=size?size-1:i;
    int period=(mode&1)?2*size:size;
    i%=period;
    if(i<0)i+=period;
    return i<size?i:period-1-i;
}
static unsigned mesh_filter(const Mesh *m,float s,float t,unsigned mode){
    if(!(s>-65536 && s<65536 && t>-65536 && t<65536))return 0;
    float x=s*m->width-0.5f,y=t*m->height-0.5f;
    int ix=(int)x,iy=(int)y;
    ix-=x<ix;iy-=y<iy;
    unsigned fx=(unsigned)((x-ix)*256+0.5f),fy=(unsigned)((y-iy)*256+0.5f);
    unsigned values[2]={0,0};
    for(unsigned j=0;j<2;j++)for(unsigned i=0;i<2;i++){
        unsigned u=mesh_neighbor(ix+(int)i,m->width,(mode>>10)&7);
        unsigned v=mesh_neighbor(iy+(int)j,m->height,(mode>>13)&7);
        unsigned k=(i?fx:256-fx)*(j?fy:256-fy);
        const uint8_t *q=m->texels+tiled16(u,v,m->pitch);
        values[0]+=k*q[0];values[1]+=k*q[1];
    }
    return ((values[0]+32768)>>16)|(((values[1]+32768)>>16)<<8);
}
#ifdef DAYTONA_VULKAN
#include "vk_mesh.h"
#endif
static uint32_t mesh_blend(uint32_t src,uint32_t dst,unsigned a){
    uint32_t out=a<<24;
    for(unsigned k=0;k<24;k+=8)
        out|=((((src>>k)&255)*a+((dst>>k)&255)*(255-a)+127)/255)<<k;
    return out;
}
static void mesh_triangle(const Mesh *m,MeshVertex a,MeshVertex b,MeshVertex c){
    float dx=b.x-a.x,dy=b.y-a.y,ex=c.x-a.x,ey=c.y-a.y;
    float det=dx*ey-dy*ex;
    if(!__builtin_isfinite(det) || __builtin_fabsf(det)<0.00001f)return;
    float x0=a.x,x1=a.x,y0=a.y,y1=a.y;
    if(b.x<x0)x0=b.x;if(b.x>x1)x1=b.x;
    if(c.x<x0)x0=c.x;if(c.x>x1)x1=c.x;
    if(b.y<y0)y0=b.y;if(b.y>y1)y1=b.y;
    if(c.y<y0)y0=c.y;if(c.y>y1)y1=c.y;
    int l=mesh_bound(x0,m->left,m->right),r=mesh_bound(x1+1,m->left,m->right);
    int t=mesh_bound(y0,m->top,m->bottom),end=mesh_bound(y1+1,m->top,m->bottom);
    if(l>=r || t>=end)return;
    float scale=1/det;
    unsigned sx=m->msaa==2?2:1,sy=m->msaa?2:1,pitch=m->surf*sx;
    const uint32_t *reg=video.reg;
    float k=component(reg[0x47fd]);
    int white=k==0.5f && a.red==255 && a.green==255 && a.blue==255 &&
        b.red==255 && b.green==255 && b.blue==255 &&
        c.red==255 && c.green==255 && c.blue==255;
#ifdef DAYTONA_VULKAN
    if(vkready && m->msaa==2){
        if(!vk_triangle(m,a,b,c,l,t,r,end,scale,white))cpu.fault=12;
        return;
    }
    if(!vk_flush()){cpu.fault=12;return;}
#endif
    for(int y=t;y<end;y++)for(int x=l;x<r;x++){
        float px=x+0.5f-a.x,py=y+0.5f-a.y;
        float wb=(px*ey-py*ex)*scale,wc=(py*dx-px*dy)*scale,wa=1-wb-wc;
        if(!(wa>=0 && wb>=0 && wc>=0))continue;
        float inv=wa*a.w+wb*b.w+wc*c.w;
        if(!(inv>0))continue;
        float depth=wa*a.z+wb*b.z+wc*c.z;
        if(!(depth>=0 && depth<=1))continue;
        if(m->export_depth){
            depth=wa*(a.w/inv)*a.sort_depth+wb*(b.w/inv)*b.sort_depth+wc*(c.w/inv)*c.sort_depth;
            depth=!(depth>0)?0:depth>=1?1:depth;
        }
        unsigned z=depth>=1?0xffffff:(unsigned)(depth*16777215.0f+0.5f);
        // Fast path for the common LESS_EQUAL pass. A 2x2 sample group
        // always fits in one eDRAM tile. Test depth before texture reads.
        uint32_t *depth4=0;
        if(m->alpha==255 && m->msaa==2 && (m->control&0x76)==0x36){
            uint32_t *p=edram+sample_index(m->depth,pitch,2*x,2*y);
            if(p[0]==p[1] && p[0]==p[80] && p[0]==p[81]){
                if(z>(p[0]>>8))continue;
                depth4=p;
            }
        }
        wa*=a.w/inv;wb*=b.w/inv;wc*=c.w/inv;
        unsigned alpha=m->alpha;
        uint32_t rgb;
        if(video.length[1]==18){
            unsigned red=mesh_bound(wa*a.red+wb*b.red+wc*c.red+0.5f,0,255);
            unsigned green=mesh_bound(wa*a.green+wb*b.green+wc*c.green+0.5f,0,255);
            unsigned blue=mesh_bound(wa*a.blue+wb*b.blue+wc*c.blue+0.5f,0,255);
            rgb=red|(green<<8)|(blue<<16)|0xff000000u;
        }else{
            float s=wa*a.u+wb*b.u+wc*c.u,t=wa*a.v+wb*b.v+wc*c.v;
            unsigned mode=reg[0x4800],pair;
            if(((reg[0x4803]>>19)&15)==5){
                pair=mesh_filter(m,s,t,mode);
            }else{
                unsigned u=tex_coord(s,m->width,(mode>>10)&7);
                unsigned v=tex_coord(t,m->height,(mode>>13)&7);
                const uint8_t *q=m->texels+tiled16(u,v,m->pitch);
                pair=q[0]|(q[1]<<8);
            }
            if(pair<256)continue;
            if(m->texture_blend)alpha=pair>>8;
            unsigned intensity=pair&255;
            unsigned row=mesh_bound((wa*a.row+wb*b.row+wc*c.row)*1024,0,1023);
            uint8_t *color=m->palette+tiled32(intensity>>2,row,64);
            // Texture 0 replicates intensity in RGB. Combine with the
            // palette fetch before applying the interpolated vertex tint.
            if(white){
                unsigned n=intensity+1;
                rgb=((color[0]+n)>>1)|(((color[1]+n)>>1)<<8)|
                    (((color[2]+n)>>1)<<16)|0xff000000u;
            }else{
                float scale=k/255.0f;
                unsigned red=mesh_bound((color[0]+intensity)*(wa*a.red+wb*b.red+wc*c.red)*scale+0.5f,0,255);
                unsigned green=mesh_bound((color[1]+intensity)*(wa*a.green+wb*b.green+wc*c.green)*scale+0.5f,0,255);
                unsigned blue=mesh_bound((color[2]+intensity)*(wa*a.blue+wb*b.blue+wc*c.blue)*scale+0.5f,0,255);
                rgb=red|(green<<8)|(blue<<16)|0xff000000u;
            }
        }
        // Color fetch is a big-endian packed BGRA word. Palette samples
        // use the same BGR channel order, so swizzle the combined result.
        rgb=(rgb&0xff00ff00u)|((rgb&255)<<16)|((rgb>>16)&255);
        if(depth4 && alpha==255){
            uint32_t *out=edram+sample_index(m->base,pitch,2*x,2*y);
            depth4[0]=depth4[1]=depth4[80]=depth4[81]=(z<<8)|(depth4[0]&255);
            out[0]=out[1]=out[80]=out[81]=rgb;
            continue;
        }
        for(unsigned j=0;j<sy;j++)for(unsigned i=0;i<sx;i++){
            unsigned at=sample_index(m->depth,pitch,sx*x+i,sy*y+j);
            unsigned old=edram[at]>>8;
            if(m->control&2){
                int pass[]={0,z<old,z==old,z<=old,z>old,z!=old,z>=old,1};
                if(!pass[(m->control>>4)&7])continue;
            }
            if(m->control&4)edram[at]=(z<<8)|(edram[at]&255);
            uint32_t *out=edram+sample_index(m->base,pitch,sx*x+i,sy*y+j);
            *out=alpha==255?rgb:mesh_blend(rgb,*out,alpha);
        }
    }
}
static MeshVertex mesh_lerp(MeshVertex a,MeshVertex b,float k){
#define LERP(field) a.field+k*(b.field-a.field)
    MeshVertex v={LERP(x),LERP(y),LERP(z),LERP(w),LERP(u),LERP(v),LERP(row),LERP(red),LERP(green),LERP(blue),LERP(sort_depth)};
#undef LERP
    return v;
}
static int mesh_quads(unsigned count){
    const uint32_t *r=video.reg,*tex=r+0x4800;
    // The color-only pixel shader never reads either texture descriptor.
    int textured=video.length[1]==39;
    if(!count || (count&3) || video.length[0]!=63 || (!textured && video.length[1]!=18) ||
       (textured && ((tex[1]&255)!=10 || !(tex[0]>>31) || (tex[7]&255)!=6 ||
       (tex[8]&0x3ffffff)!=0x7fe03f || ((tex[6]>>22)&511)!=2)) ||
       (video.shader[0][11]&255)!=9 || (r[0x2104]&15)!=15)return 0;
    Mesh m={0};
    // This shader exports depth via interpolator 2.x. The vertex program
    // blends the batch sort key with clip W, scales it and adds a pass bias.
    // Keep clip Z separate for polygon clipping and viewport rejection.
    m.export_depth=video.shader[0][57]==0xc8018002 && video.shader[0][58]==0x006c6cb1 &&
        video.shader[0][59]==0x8b000000 && video.shader[1][textured?27:9]==0x1610803d;
    m.texture_blend=textured && r[0x2201]==0x1000706;
    m.surf=r[0x2000]&16383;m.msaa=(r[0x2000]>>16)&3;
    m.base=r[0x2001]&2047;m.depth=r[0x2002]&2047;m.control=r[0x2200];
    m.width=(tex[2]&8191)+1;m.height=((tex[2]>>13)&8191)+1;
    m.pitch=((tex[0]>>22)&511)*32;m.rows=(m.height+31)&~31u;
    m.left=r[0x2081]&16383;m.top=(r[0x2081]>>16)&16383;
    m.right=r[0x2082]&16383;m.bottom=(r[0x2082]>>16)&16383;
    if((textured && m.width>m.pitch) || m.surf>1920 || m.msaa>2 || m.right>(int)m.surf ||
       m.bottom>1080 || !m.surf)return 0;
    if(textured){
        m.texels=gpu_ptr(tex[1]&~4095u,(m.pitch*m.rows*2+4095)&~4095u);
        m.palette=gpu_ptr(tex[7]&~4095u,64*1024*4);
        if(!m.texels || !m.palette)return 0;
    }
    unsigned first=r[0x2102]&0xffffff;
    uint32_t address=r[0x48be]&~3u;
    if(first>(UINT32_MAX-address)/36)return 0;
    uint8_t *p=gpu_ptr(address+first*36,count*36);
    if(!p)return 0;
    int ox=(int32_t)(r[0x2080]<<17)>>17,oy=(int32_t)(r[0x2080]<<1)>>17;
    m.left=clip_edge(m.left,ox);m.right=clip_edge(m.right,ox);
    m.top=clip_edge(m.top,oy);m.bottom=clip_edge(m.bottom,oy);
    if(m.right>(int)m.surf || m.bottom>1080)return 0;
    for(unsigned f=0;f<count;f+=4){
        MeshVertex in[4],out[8];
        // The untextured shadow pass uses SRC_ALPHA / INV_SRC_ALPHA
        // with constant alpha across all four vertices.
        m.alpha=255;
        if(!textured && r[0x2201]==0x1000706 && p[12]==p[48] &&
           p[12]==p[84] && p[12]==p[120])m.alpha=p[12];
        for(unsigned i=0;i<4;i++,p+=36){
            float x=component(read_be(p,4)),y=component(read_be(p+4,4)),z=component(read_be(p+8,4));
            float clip[4];
            for(unsigned k=0;k<4;k++)clip[k]=x*component(r[0x4120+k])+y*component(r[0x4124+k])+
                z*component(r[0x4128+k])+component(r[0x412c+k]);
            float key=component(read_be(p+16,4));
            float sort=key+(clip[3]-key)*component(r[0x4002]);
            float exported=sort*component(r[0x4000])+component(r[0x4001]);
            in[i]=(MeshVertex){clip[0],clip[1],clip[2],clip[3],component(read_be(p+20,4)),
                               component(read_be(p+24,4)),component(read_be(p+32,4)),p[13],p[14],p[15],exported};
        }
        unsigned n=0;
        for(unsigned i=0;i<4;i++){
            MeshVertex a=in[(i+3)&3],b=in[i];
            if((a.z>=0)!=(b.z>=0))out[n++]=mesh_lerp(a,b,a.z/(a.z-b.z));
            if(b.z>=0)out[n++]=b;
        }
        for(unsigned i=0;i<n;i++){
            MeshVertex *q=out+i;
            if(!(q->w>0)){n=0;break;}
            q->w=1/q->w;
            q->x=q->x*q->w*component(r[0x210f])+component(r[0x2110])+ox;
            q->y=q->y*q->w*component(r[0x2111])+component(r[0x2112])+oy;
            q->z=q->z*q->w*component(r[0x2113])+component(r[0x2114]);
        }
        for(unsigned i=2;i<n;i++)mesh_triangle(&m,out[0],out[i-1],out[i]);
    }
    cpu.ticks+=count;
    return 1;
}
