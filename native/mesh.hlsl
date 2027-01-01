// SPDX-License-Identifier: GPL-3.0-or-later
// One thread owns the four eDRAM samples of a pixel. Lists are in draw order.
RWByteAddressBuffer data : register(u0);
uint coord(float f,uint size,uint mode){
    if(mode!=2){
        int i=(int)floor(f);f-=i;
        if((mode&1)&&(i&1))f=1-f;
    }
    return min((uint)(saturate(f)*size),size-1);
}
uint tiled(uint x,uint y,uint pitch,uint bytes){
    uint tile=(y/32)*(pitch/32)+x/32;
    uint lane=((x&7)+(y&14)*4)*bytes;
    uint sub=(lane&15)+((lane&~15u)*2)+(y%2)*16;
    return (bytes==2?(tile/2)*4096+(tile&1)*1024:tile*4096)+(y&16)*128+
        (sub&448)*4+(((x/8)+(y&8)/4)&3)*64+(sub&63);
}
int neighbor(int i,int size,uint mode){
    if(mode==2)return clamp(i,0,size-1);
    int period=(mode&1)?2*size:size;
    i%=period;
    if(i<0)i+=period;
    return i<size?i:period-1-i;
}
uint samplePair(uint base,uint u,uint v,uint pitch){
    uint addr=base+tiled(u,v,pitch,2);
    return (data.Load(addr&~3u)>>((addr&2)*8))&65535;
}
uint linearPair(float2 uv,uint4 tex,uint pitch,uint mode){
    precise float2 pos=uv*float2(tex.zw)-0.5;
    int2 p=int2(floor(pos));
    uint2 f=uint2((pos-p)*256+0.5);
    uint2 sum=0;
    [unroll] for(uint j=0;j<2;j++)[unroll] for(uint i=0;i<2;i++){
        uint u=neighbor(p.x+int(i),tex.z,(mode>>10)&7);
        uint v=neighbor(p.y+int(j),tex.w,(mode>>13)&7);
        uint q=samplePair(tex.x,u,v,pitch);
        sum+=uint2(q&255,q>>8)*(i?f.x:256-f.x)*(j?f.y:256-f.y);
    }
    sum=(sum+32768)>>16;
    return sum.x|(sum.y<<8);
}
uint at(uint base,uint pitch,uint x,uint y){
    return (((base+(y/16)*((pitch+79)/80)+x/80)&2047)*1280+(y%16)*80+x%80)*4;
}
uint4 blendSamples(uint3 rgb,uint4 bg,uint alpha){
    uint4 result=alpha<<24;
    for(uint k=0;k<3;k++)
        result|=((rgb[k]*alpha+((bg>>(8*k))&255)*(255-alpha)+127)/255)<<(8*k);
    return result;
}
[numthreads(16,16,1)]
void main(uint3 id:SV_DispatchThreadID,uint3 tile:SV_GroupID){
    uint node=data.Load(10485760+4*(tile.y*120+tile.x));
    uint background=data.Load(10518400);
    bool compact=background!=0;
    uint4 localDepth=0xffffff00,foreground=0;
    if(compact){
        uint tileIndex=(id.y/8)*48+id.x/40;
        uint src=tileIndex*320+(id.y%8)*40+id.x%40;
        foreground=data.Load(background+src*4);
    }
    while(node){
        uint t=data.Load(node);node=data.Load(node+4);
        uint4 rect=data.Load4(t+120);
        if(any(id.xy<rect.xy)||any(id.xy>=rect.zw))continue;
        float4 a=asfloat(data.Load4(t)),b=asfloat(data.Load4(t+40)),c=asfloat(data.Load4(t+80));
        precise float2 d=b.xy-a.xy,e=c.xy-a.xy,p=float2(id.xy)+0.5-a.xy;
        precise float inv=asfloat(data.Load(t+136));
        precise float wb=(p.x*e.y-p.y*e.x)*inv,wc=(p.y*d.x-p.x*d.y)*inv,wa=1-wb-wc;
        // Rotated 4x coverage. Shade once, using the covered centroid
        // when the pixel center is outside a small or thin triangle.
        const float4 dx=float4(-1,3,-3,1)*0.125;
        const float4 dy=float4(-3,-1,1,3)*0.125;
        precise float4 sb=wb+(dx*e.y-dy*e.x)*inv;
        precise float4 sc=wc+(dy*d.x-dx*d.y)*inv;
        precise float4 sa=1-sb-sc;
        bool4 covered=min(sa,min(sb,sc))>=0;
        if(!any(covered))continue;
        if(min(wa,min(wb,wc))<0){
            float4 mask=covered?1.0:0.0;
            float count=dot(mask,float4(1,1,1,1));
            wb=dot(sb,mask)/count;
            wc=dot(sc,mask)/count;
            wa=1-wb-wc;
        }
        precise float dep=wa*a.z+wb*b.z+wc*c.z,iw=wa*a.w+wb*b.w+wc*c.w;
        if(iw<=0||dep<0||dep>1)continue;
        uint flags=data.Load(t+184);
        precise float3 w=float3(wa,wb,wc)*(float3(a.w,b.w,c.w)/iw);
        if(flags&4){
            precise float3 key=asfloat(data.Load3(t+188));
            dep=saturate(w.x*key.x+w.y*key.y+w.z*key.z);
        }
        uint z=dep>=1?0xffffff:(uint)(dep*16777215.0+0.5);
        uint4 info=data.Load4(t+140);
        uint x=id.x*2,y=id.y*2;
        uint za=at(info.y,info.z,x,y),outpos=at(info.x,info.z,x,y);
        uint4 old=localDepth;
        if(!compact)old=uint4(data.Load2(za),data.Load2(za+320));
        uint4 zz=old>>8;
        uint f=(info.w>>4)&7;
        bool4 pass=true;
        if(info.w&2){
            if(f==0)pass=false;
            if(f==1)pass=z<zz;
            if(f==2)pass=z==zz;
            if(f==3)pass=z<=zz;
            if(f==4)pass=z>zz;
            if(f==5)pass=z!=zz;
            if(f==6)pass=z>=zz;
        }
        pass=pass & covered;
        if(!any(pass))continue;
        precise float3 color=w.x*asfloat(data.Load3(t+28))+w.y*asfloat(data.Load3(t+68))+w.z*asfloat(data.Load3(t+108));

        uint alpha=flags>>8;
        uint4 tex=data.Load4(t+156);
        if(tex.x){
            precise float3 uv=w.x*asfloat(data.Load3(t+16))+w.y*asfloat(data.Load3(t+56))+w.z*asfloat(data.Load3(t+96));
            uint mode=data.Load(t+176);
            uint pitch=data.Load(t+172),q;
            if(flags&2)q=linearPair(uv.xy,tex,pitch,mode);
            else{
                uint u=coord(uv.x,tex.z,(mode>>10)&7),v=coord(uv.y,tex.w,(mode>>13)&7);
                q=samplePair(tex.x,u,v,pitch);
            }
            if(q<256)continue;
            if(flags&8)alpha=q>>8;
            uint row=min((uint)(saturate(uv.z)*1024),1023);
            uint pal=data.Load(tex.y+tiled((q&255)>>2,row,64,4));
            uint3 cols=(uint3(pal,pal>>8,pal>>16)&255)+(q&255);
            color=(flags&1)?float3((cols+1)>>1):float3(cols)*color*asfloat(data.Load(t+180));
        }
        uint3 rgb=(uint3)clamp(color.bgr+0.5,0,255);
        uint px=rgb.x|(rgb.y<<8)|(rgb.z<<16)|0xff000000;
        if(compact){
            uint4 shaded=px;
            if(alpha!=255)shaded=blendSamples(rgb,foreground,alpha);
            foreground=pass?shaded:foreground;
            if(info.w&4)localDepth=pass?(z<<8):localDepth;
            continue;
        }
        uint4 dst=px;

        if(alpha!=255 || !all(pass)){
            uint4 bg=uint4(data.Load2(outpos),data.Load2(outpos+320));
            if(alpha!=255)dst=blendSamples(rgb,bg,alpha);
            dst=pass?dst:bg;
        }
        data.Store2(outpos,dst.xy);data.Store2(outpos+320,dst.zw);
        if(info.w&4){
            uint4 nz=pass?((z<<8)|(old&255)):old;
            data.Store2(za,nz.xy);data.Store2(za+320,nz.zw);
        }
    }
    if(compact){
        // Match resolve_four() on the full eDRAM path.
        uint4 rb=foreground&0xff00ff,ga=(foreground>>8)&0xff00ff;
        uint lo=(rb.x+rb.y+rb.z+rb.w+0x20002)>>2;
        uint hi=(ga.x+ga.y+ga.z+ga.w+0x20002)>>2;
        uint bgra=((hi&0xff00ff)<<8)|((lo&255)<<16)|((lo>>16)&255);
        data.Store(tiled(id.x,id.y,1920,4),bgra);
    }
}
