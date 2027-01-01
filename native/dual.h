// SPDX-License-Identifier: GPL-3.0-or-later
// Two-coordinate UI strips. Approximate the mask shader with nearest
// sampling and modulation of the second texture by the first.
typedef struct {uint8_t *data;unsigned w,h,pitch,tiled,cx,cy;} DualTexture;
typedef struct {float x,y,u,v,s,t;uint32_t color;} DualPoint;
static int dual_texture(DualTexture *m,const uint32_t *r){
    if((r[1]&255)!=20 || (r[3]&4095)!=0xd10)return 0;
    m->w=(r[2]&8191)+1;m->h=((r[2]>>13)&8191)+1;
    m->pitch=((r[0]>>22)&511)*8;
    if(m->w>4*m->pitch)return 0;
    m->tiled=r[0]>>31;m->cx=(r[0]>>10)&7;m->cy=(r[0]>>13)&7;
    unsigned rows=(m->h+3)/4;
    if(m->tiled){m->pitch=(m->pitch+31)&~31u;rows=(rows+31)&~31u;}
    m->data=gpu_ptr(r[1]&~4095u,m->pitch*rows*16);
    return m->data!=0;
}
static uint32_t dual_sample(const DualTexture *m,float u,float v){
    unsigned x=tex_coord(u,m->w,m->cx),y=tex_coord(v,m->h,m->cy);
    unsigned bx=x/4,by=y/4,off=16*(by*m->pitch+bx);
    if(m->tiled){
        unsigned tile=(by/32)*(m->pitch/32)+bx/32;
        unsigned lane=(bx&7)+4*(by&14),bank=((bx/8)+(by&8)/4)&3;
        off=tile*16384+(lane/16)*4096+(by&16)*128+((lane&14)<<7)
            +bank*64+(lane&1)*32+(by&1)*16;
    }
    return bc3(m->data+off,4*(y&3)+(x&3));
}
static int dual_strip(unsigned n){
    const uint32_t *r=video.reg,*sh=video.shader[0];
    if(n<3 || video.length[0]!=45 || video.length[1]!=24 ||
       (r[0x2000]&0x30000) || r[0x2201]!=0x1000706 || (r[0x2200]&3) ||
       (r[0x2104]&15)!=15)return 0;
    DualTexture m[2];
    if(!dual_texture(m,r+0x4800) || !dual_texture(m+1,r+0x4806))return 0;
    unsigned pitch=r[0x2000]&16383,base=r[0x2001]&2047;
    int left=r[0x2081]&16383,top=(r[0x2081]>>16)&16383;
    int right=r[0x2082]&16383,bottom=(r[0x2082]>>16)&16383;
    if(!pitch || pitch>1920 || right>(int)pitch || bottom>1080)return 0;
    unsigned slot[]={0x48be,0x48b8,0x48ae,0x48ac},size[]={12,4,8,8},stride[4];
    uint8_t *stream[4];
    for(unsigned j=0;j<4;j++){
        stride[j]=(sh[11+3*j]&255)*4;
        stream[j]=gpu_ptr(r[slot[j]]&~3u,(n-1)*stride[j]+size[j]);
        if(!stream[j])return 0;
    }
    DualPoint q[3];unsigned valid=0;
    for(unsigned i=0;i<n;i++){
        DualPoint *p=q+i%3;
        uint8_t *pos=stream[0]+i*stride[0];
        float d=component(read_be(pos+8,4))*component(r[0x412b])+component(r[0x412f]);
        if(!(d>0)){valid=0;continue;}
        p->x=(component(read_be(pos,4))*component(r[0x4120])+component(r[0x412c]))/d*component(r[0x210f])+component(r[0x2110]);
        p->y=(component(read_be(pos+4,4))*component(r[0x4125])+component(r[0x412d]))/d*component(r[0x2111])+component(r[0x2112]);
        p->color=read_be(stream[1]+i*stride[1],4);
        p->u=component(read_be(stream[2]+i*stride[2],4));
        p->v=component(read_be(stream[2]+i*stride[2]+4,4));
        p->s=component(read_be(stream[3]+i*stride[3],4));
        p->t=component(read_be(stream[3]+i*stride[3]+4,4));
        if(!__builtin_isfinite(p->x+p->y+p->u+p->v+p->s+p->t)){valid=0;continue;}
        if(++valid<3)continue;
        DualPoint *a=q+(i-2)%3,*b=q+(i-1)%3;
        float dx=b->x-a->x,dy=b->y-a->y,ex=p->x-a->x,ey=p->y-a->y;
        float det=dx*ey-dy*ex;
        if(!__builtin_isfinite(det) || __builtin_fabsf(det)<0.00001f)continue;
        int x0=right,x1=left,y0=bottom,y1=top;
        for(unsigned j=0;j<3;j++){
            int x=mesh_bound(q[j].x,left,right),y=mesh_bound(q[j].y,top,bottom);
            if(x<x0)x0=x;
            if(y<y0)y0=y;
            if(x>=x1)x1=x+(x<right);
            if(y>=y1)y1=y+(y<bottom);
        }
        if(x0>=x1 || y0>=y1)continue;
        cpu.ticks+=(x1-x0)*(y1-y0);
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
            float px=x+0.5f-a->x,py=y+0.5f-a->y;
            float wb=(px*ey-py*ex)/det,wc=(py*dx-px*dy)/det,wa=1-wb-wc;
            if(!(wa>=0 && wb>=0 && wc>=0) || (wa==0 && i+1<n))continue;
#define MIX(k) (wa*a->k+wb*b->k+wc*p->k)
            uint32_t mask=dual_sample(m,MIX(u),MIX(v)),c=dual_sample(m+1,MIX(s),MIX(t));
#undef MIX
            unsigned at=sample_index(base,pitch,x,y),bg=edram[at],out=0,alpha=0;
            for(int k=3;k>=0;k--){
                unsigned shift=k==3?24:16-k*8;
                unsigned tint=mesh_bound(wa*((a->color>>shift)&255)+wb*((b->color>>shift)&255)+wc*((p->color>>shift)&255)+0.5f,0,255);
                unsigned f=(((mask>>(8*k))&255)*((c>>(8*k))&255)*tint+32512)/65025;
                if(k==3){alpha=f;if(!alpha)break;out=alpha<<24;}
                else out|=((alpha*f+(255-alpha)*((bg>>(8*k))&255)+127)/255)<<(8*k);
            }
            if(alpha)edram[at]=out;
        }
    }
    return 1;
}
