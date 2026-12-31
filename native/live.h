// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only block mapping for World LIVE 58410B1D. Layout from the package
// reader in guest.c. All accesses go through the project's miniBox VFS.
#define JSMN_STATIC
#include <jsmn.h>
static long vfs(long nr,long fd,long buf,long len);
enum { PACKAGE_BYTES=240058368, BLOCKS=PACKAGE_BYTES/4096, FILES=175 };
static struct {
    unsigned queries,opens,reads,bytes;
    char last[256];
} media;
static struct {
    char path[256];
    unsigned size,first,dir;
} entries[FILES];
static unsigned pages[BLOCKS];
static uint8_t used[BLOCKS];
static long live_fd;
static int live_at(unsigned pos,void *p,unsigned n){
    return n<=PACKAGE_BYTES && pos<=PACKAGE_BYTES-n &&
        vfs(8,live_fd,pos,0)==pos && vfs(0,live_fd,(long)p,n)==n;
}
static int open_slot(const char *id){
    char json[4096];
    long fd=vfs(2,(long)"slots",0,0);
    if(fd<0)return -1;
    long len=vfs(0,fd,(long)json,sizeof json);
    vfs(3,fd,0,0);
    if(len<=0 || len>=sizeof json)return -1;
    jsmn_parser parser;jsmntok_t tok[32];
    jsmn_init(&parser);
    int count=jsmn_parse(&parser,json,len,tok,32);
    for(int i=1;i+2<count;i++){
        if(tok[i].type!=JSMN_STRING || tok[i+1].type!=JSMN_ARRAY ||
           tok[i+2].type!=JSMN_STRING || tok[i].end-tok[i].start!=4)continue;
        int j=0;
        while(j<4 && json[tok[i].start+j]==id[j])j++;
        if(j!=4)continue;
        json[tok[i+2].end]=0;
        return vfs(2,(long)(json+tok[i+2].start),0,0);
    }
    return -1;
}
static char lower_ascii(unsigned char c){return c>='A' && c<='Z'?c+32:c;}
static int mount_live(void){
    uint8_t header[4096],table[12288],hash[4096];
    live_fd=open_slot("xbla");
    if(live_fd<0 || vfs(8,live_fd,0,2)!=PACKAGE_BYTES ||
       !live_at(0,header,sizeof header) || read_be(header,4)!=0x4c495645 ||
       read_be(header+0x360,4)!=0x58410b1d || !live_at(0xc000,table,sizeof table))return 0;
    unsigned total=0,cached=0;
    for(unsigned i=0;i<FILES;i++){
        uint8_t *raw=table+64*i;
        unsigned n=raw[40]&63,parent=read_be(raw+50,2),k=0;
        if(!n || n>40)return 0;
        char *path=entries[i].path;
        if(parent!=65535){
            if(parent>=i || !entries[parent].dir)return 0;
            while(entries[parent].path[k]){path[k]=entries[parent].path[k];k++;}
            if(k+n+2>256)return 0;
            path[k++]='/';
        }
        for(unsigned j=0;j<n;j++)path[k++]=lower_ascii(raw[j]);
        path[k]=0;
        entries[i].dir=raw[40]&128;
        entries[i].size=read_be(raw+52,4);
        entries[i].first=total;
        unsigned b=raw[47]|raw[48]<<8|raw[49]<<16;
        if(entries[i].size>PACKAGE_BYTES)return 0;
        for(unsigned pos=0;pos<entries[i].size;pos+=4096){
            if(b<3 || b>=BLOCKS || used[b] || total>=BLOCKS)return 0;
            used[b]=1;
            unsigned group=b/170,level=group/170;
            unsigned phys=b+12+group+(group!=0)+(level?level+1:0);
            if(phys>=BLOCKS)return 0;
            pages[total++]=phys;
            unsigned block=phys-1-b%170;
            if(cached!=block){
                if(!live_at(block*4096,hash,4096))return 0;
                cached=block;
            }
            b=read_be(hash+(b%170)*24+21,3);
        }
    }
    return 1;
}
static int live_read(unsigned file,unsigned off,uint8_t *dest,unsigned len){
    if(file>=FILES || off>entries[file].size || len>entries[file].size-off)return 0;
    while(len){
        unsigned index=entries[file].first+off/4096,within=off&4095;
        unsigned count=4096-within;
        if(count>len)count=len;
        if(!live_at(pages[index]*4096+within,dest,count))return 0;
        dest+=count;off+=count;len-=count;
    }
    return 1;
}
static int lookup(unsigned attrs){
    uint8_t *attr=map(attrs,8);if(!attr)return -1;
    uint8_t *name=map(read_be(attr+4,4),8);if(!name)return -1;
    unsigned len=read_be(name,2);
    if(!len || len>=sizeof media.last)return -1;
    uint8_t *s=map(read_be(name+4,4),len);if(!s)return -1;
    unsigned start=0;
    for(unsigned i=0;i<len;i++){
        media.last[i]=s[i]=='\\'?'/':lower_ascii(s[i]);
        if(s[i]==':')start=i+1;
    }
    media.last[len]=0;media.queries++;
    while(media.last[start]=='/')start++;
    for(int i=0;i<FILES;i++){
        unsigned j=0;
        while(entries[i].path[j] && entries[i].path[j]==media.last[start+j])j++;
        if(!entries[i].path[j] && !media.last[start+j])return i;
    }
    return -1;
}
static int file_call(uint32_t pc){
    uint64_t *r=cpu.r;
    if(pc==0x824fedac){
        int f=lookup(r[3]);if(cpu.fault)return 1;
        if(f<0)r[3]=0xc0000034;
        else{
            uint8_t *p=map(r[4],56);if(!p)return 1;
            for(unsigned i=0;i<56;i++)p[i]=0;
            store_be(p+36,(entries[f].size+4095)&~4095u);
            store_be(p+44,entries[f].size);
            store_be(p+48,entries[f].dir?16:128);
            r[3]=0;
        }
    }else return 0;
    cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
