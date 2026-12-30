// SPDX-License-Identifier: GPL-3.0-or-later
// STFS layout and checksum adapted from springah/daytona_recomp (BSD-3-Clause).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <emulibc.h>
#include <waterbox_slots.h>
#include "font.h"

enum { PACKAGE=240058368, BLOCK=4096, MAX_FILES=192, W=960, H=540 };
typedef struct {
    char path[192];
    uint32_t size, start;
    int directory, verified;
} Entry;
static Entry files[MAX_FILES];
static int count, selected, checked;
static uint8_t used[PACKAGE/BLOCK];
static const struct {const char *name; uint32_t size; uint64_t head, all;} known[]={
#include "table.h"
};
static char error[256];
static uint8_t *xex;
static size_t xex_size;
extern int verify_xex(const uint8_t *, size_t);

static uint32_t le24(const uint8_t *p) {return p[0]|p[1]<<8|p[2]<<16;}
static uint32_t be24(const uint8_t *p) {return p[2]|p[1]<<8|p[0]<<16;}
static uint32_t be32(const uint8_t *p) {return (uint32_t)p[0]<<24|be24(p+1);}

static int index_files(const uint8_t *pkg) {
    if(memcmp(pkg,"LIVE",4) || be32(pkg+0x360)!=0x58410b1d) return 0;
    for(;count<MAX_FILES;count++) {
        const uint8_t *raw=pkg+0xc000+count*64;
        unsigned len=raw[40]&63, parent=(raw[50]<<8)|raw[51];
        if(!len) break;
        if(len>40 || (parent!=65535 && (parent>=count || !files[parent].directory))) return 0;
        for(unsigned i=0;i<len;i++)
            if(raw[i]<32 || raw[i]>126 || raw[i]=='/' || raw[i]=='\\') return 0;
        Entry *e=files+count;
        int n=snprintf(e->path,sizeof e->path,"%s%s%.*s",parent==65535?"":files[parent].path,
                       parent==65535?"":"/",(int)len,(const char*)raw);
        if(n<0 || (size_t)n>=sizeof e->path) return 0;
        for(int j=0;j<count;j++) if(!strcasecmp(e->path,files[j].path)) return 0;
        e->directory=raw[40]&128;
        e->size=be32(raw+52);
        e->start=le24(raw+47);
        if(e->size>PACKAGE || (e->directory && e->size)) return 0;
    }
    return count==175;
}

// The first three logical blocks hold the directory for this LIVE release.
static int unpack(const uint8_t *pkg, Entry *e, uint8_t *out) {
    uint32_t b=e->start;
    for(uint32_t pos=0;pos<e->size;pos+=BLOCK) {
        if(b<3 || b>=sizeof used || used[b]) return 0;
        used[b]=1;
        uint32_t group=b/170, level=group/170;
        uint32_t phys=b+12+group+(group!=0)+(level?level+1:0);
        if(phys>=PACKAGE/BLOCK) return 0;
        uint32_t n=e->size-pos;
        memcpy(out+pos,pkg+phys*BLOCK,n<BLOCK?n:BLOCK);
        uint32_t hash=phys-1-b%170;
        b=be24(pkg+hash*BLOCK+(b%170)*24+21);
    }
    return 1;
}

static uint64_t checksum(const uint8_t *p,size_t size) {
    uint64_t h=size;
    for(size_t i=0;i<size;i+=8) {
        uint64_t word=0;
        memcpy(&word,p+i,size-i<8?size-i:8);
        h=(h^word)*0x9E3779B97F4A7C15ull;
        h^=h>>32;
    }
    return h;
}

static int validate(const uint8_t *pkg) {
    strcpy(error,"Expected Daytona USA LIVE 58410B1D (World)");
    if(!index_files(pkg)) return 0;
    for(int i=0;i<count;i++) {
        Entry *e=files+i;
        if(e->directory) continue;
        snprintf(error,sizeof error,"Cannot read or verify %s",e->path);
        uint8_t *data=malloc(e->size+1);
        if(!data || !unpack(pkg,e,data)) {free(data);return 0;}
        if(!strcasecmp(e->path,"default.xex")) {
            if(!verify_xex(data,e->size)) {free(data);return 0;}
            xex=data;
            xex_size=e->size;
            e->verified=1;
            selected=i;
            continue;
        }
        for(size_t j=0;j<sizeof known/sizeof *known;j++) {
            if(strcasecmp(e->path,known[j].name)) continue;
            if(e->size!=known[j].size || checksum(data,e->size)!=known[j].all) {free(data);return 0;}
            e->verified=1;
            checked++;
            break;
        }
        free(data);
    }
    strcpy(error,"Missing executable or media files");
    return xex && checked==sizeof known/sizeof *known;
}

ECL_EXPORT const char *GetLoadError(void) {return error;}
ECL_EXPORT int Init(void) {
    char name[1024]="rom";
    strcpy(error,"Select the original 240058368 byte XBLA package");
    if(wbx_slot_count("xbla") && !wbx_slot_name("xbla",0,name,sizeof name)) return 0;
    FILE *f=fopen(name,"rb");
    if(!f) return 0;
    uint8_t *pkg=malloc(PACKAGE);
    int ok=pkg && fread(pkg,1,PACKAGE,f)==PACKAGE && fgetc(f)==EOF;
    fclose(f);
    if(ok) ok=validate(pkg);
    free(pkg);
    if(ok) error[0]=0;
    return ok;
}

static uint32_t screen[H][W],pad,prev;
enum { RING=8192 };
static struct {
    uint32_t seq,polls,cursor,buttons,reserved[12];
    int16_t audio[RING][2];
    uint32_t image[360][640],end;
} av;
_Static_assert(sizeof av==954436,"bridge layout");
static struct {
    uint32_t magic,tick,buttons;
    int32_t steer;
    uint32_t video,audio,peak,polls;
} control;
static uint32_t read_pos;
static int16_t mix[1600];
ECL_EXPORT void SetAxis(int i,int v) {if(i==0) control.steer=v;}

static int playback(void) {
    control.magic=0x44545931;
    control.tick++;
    control.buttons=pad;
    control.polls=av.polls;
    control.peak=0;
    memset(mix,0,sizeof mix);
    uint32_t available=av.cursor-read_pos;
    if(available>4000) read_pos=av.cursor-2400;
    if(av.cursor-read_pos>=800) {
        for(int i=0;i<800;i++) {
            for(int c=0;c<2;c++) {
                int s=av.audio[read_pos%RING][c];
                mix[2*i+c]=s;
                if((unsigned)abs(s)>control.peak) control.peak=abs(s);
            }
            read_pos++;
        }
        control.audio=read_pos;
    }
    if(av.seq && av.end==av.seq && av.seq!=control.video) {
        for(int y=0;y<H;y++) for(int x=0;x<W;x++)
            screen[y][x]=av.image[y*2/3][x*2/3];
        control.video=av.seq;
    }
    return control.video!=0;
}
static void rect(int x,int y,int w,int h,uint32_t color) {
    for(int j=y;j<y+h;j++) for(int i=x;i<x+w;i++) screen[j][i]=color;
}
static void line(int x,int y,const char *s,uint32_t color) {
    while(*s && x<=W-12) {
        unsigned c=(unsigned char)*s++-32;
        if(c<95) for(int j=0;j<24;j++) for(int i=0;i<12;i++)
            if(font[(c*24+j)*12+i]) screen[y+j][x+i]=color;
        x+=12;
    }
}
ECL_EXPORT void SetButton(int i,int down) {
    if((unsigned)i>=14) return;
    if(down) pad|=1u<<i; else pad&=~(1u<<i);
}
ECL_EXPORT void FrameAdvance(uint64_t frame) {
    if(playback()) return;
    unsigned press=pad&~prev;
    prev=pad;
    selected=(selected+count+!!(press&2)-!!(press&1)+10*(!!(press&8)-!!(press&4)))%count;
    char buf[128];
    rect(0,0,W,H,0xff101925);
    rect(0,0,W,6,0xffef6543);
    line(32,24,"DAYTONA USA    /    XBLA 58410B1D",0xffffffff);
    line(704,24,"PACKAGE INSPECTOR",0xffef9670);
    snprintf(buf,sizeof buf,"LIVE   /   %d entries     XEX verified     %d media checks passed",count,checked);
    line(32,60,buf,0xff62dfc0);
    for(int j=0;j<10;j++) {
        int i=selected/10*10+j, y=110+j*32;
        if(i>=count) break;
        Entry *e=files+i;
        if(i==selected) rect(21,y-3,918,30,0xff214b68);
        snprintf(buf,sizeof buf,"%03d  %-51.51s %10u  %s",i,e->path,e->size,
                 e->directory?"DIR":e->verified?"OK":"READ");
        line(32,y,buf,i==selected?0xffffffff:0xffb3c7d9);
    }
    line(32,452,"UP / DOWN   Select       LEFT / RIGHT   Page",0xff85c7ed);
    line(32,494,"Waiting for ReXGlue    /    Launch with Play.ps1 and bridge.lua",0xffef9670);
}
ECL_EXPORT uint32_t *GetVideoBgra(void){return screen[0];}
ECL_EXPORT int GetVideoWidth(void){return W;}
ECL_EXPORT int GetVideoHeight(void){return H;}
ECL_EXPORT int16_t *GetAudio(void){return mix;}
ECL_EXPORT int GetAudioSampleCount(void){return 800;}
// Stored inside miniBox so a normal Chimera state retains the actual race data.
static uint8_t race[1024*1024];
ECL_EXPORT int GetMemoryDomainCount(void){return 4;}
ECL_EXPORT const char *GetMemoryDomainName(int i){return i==0?"XEX":i==1?"AV":i==2?"Pad":i==3?"Race":NULL;}
ECL_EXPORT uint8_t *GetMemoryDomainPtr(int i){return i==0?xex:i==1?(uint8_t*)&av:i==2?(uint8_t*)&control:i==3?race:NULL;}
ECL_EXPORT int64_t GetMemoryDomainSize(int i){return i==0?xex_size:i==1?sizeof av:i==2?sizeof control:i==3?sizeof race:0;}
ECL_EXPORT int GetMemoryDomainWritable(int i){return i==1 || i==3;}
