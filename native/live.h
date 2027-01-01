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
    unsigned size,first,dir,parent;
    char name[41];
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
        entries[i].parent=parent;
        for(unsigned j=0;j<n;j++){
            entries[i].name[j]=raw[j];
            path[k++]=lower_ascii(raw[j]);
        }
        entries[i].name[n]=0;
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
    int directory=media.last[len-1]=='/';
    while(len>start && media.last[len-1]=='/')len--;
    for(unsigned i=len;i<sizeof media.last;i++)media.last[i]=0;
    media.queries++;
    unsigned root=read_be(attr,4),id=root>>2;
    if(!start && !(root&3) && id<512 && cpu.handles[id].kind==HANDLE_FILE){
        unsigned dir=cpu.handles[id].limit;
        if(!entries[dir].dir)return -1;
        unsigned n=0;
        while(entries[dir].path[n])n++;
        if(n+1+len>=sizeof media.last)return -1;
        for(unsigned j=len+1;j;j--)media.last[n+j]=media.last[j-1];
        for(unsigned j=0;j<n;j++)media.last[j]=entries[dir].path[j];
        media.last[n]='/';
    }
    while(media.last[start]=='/')start++;
    for(int i=0;i<FILES;i++){
        unsigned j=0;
        while(entries[i].path[j] && entries[i].path[j]==media.last[start+j])j++;
        if(!entries[i].path[j] && !media.last[start+j] && (!directory || entries[i].dir))return i;
    }
    return -1;
}
static void file_attributes(uint8_t *p,unsigned f){
    for(unsigned i=0;i<56;i++)p[i]=0;
    store_be(p+36,(entries[f].size+4095)&~4095u);
    store_be(p+44,entries[f].size);
    store_be(p+48,entries[f].dir?16:128);
}
// Pattern and next entry are local to an open directory and saved by miniBox.
static char filters[512][256];
static int matches_name(const char *pattern,const char *name){
    const char *star=0,*retry=0;
    while(*name){
        if(*pattern=='*'){star=++pattern;retry=name;}
        else if(*pattern=='?' || *pattern==lower_ascii(*name)){pattern++;name++;}
        else if(star){pattern=star;name=++retry;}
        else return 0;
    }
    while(*pattern=='*')pattern++;
    return !*pattern;
}
static int directory_next(void){
    uint64_t *r=cpu.r;
    unsigned id=(uint32_t)r[3]>>2;
    if(id>=512 || (r[3]&3) || cpu.handles[id].kind!=HANDLE_FILE || r[4] || r[5])return 0;
    uint8_t *io=map(r[7],8),*restart=map(r[1]+84,4);
    if(!io || !restart)return 1;
    unsigned parent=cpu.handles[id].limit,*cursor=&cpu.handles[id].owner;
    char *pattern=filters[id];
    if(!*pattern || read_be(restart,4)){
        *cursor=0;
        pattern[0]='*';pattern[1]=0;
        if(r[10]){
            uint8_t *str=map(r[10],8);if(!str)return 1;
            unsigned n=read_be(str,2);
            if(n>255)return 0;
            if(n){
                uint8_t *s=map(read_be(str+4,4),n);if(!s)return 1;
                for(unsigned j=0;j<n;j++)pattern[j]=lower_ascii(s[j]);
                pattern[n]=0;
            }
        }
    }
    unsigned done=0,status=*cursor?0x80000006:0xc000000f;
    for(unsigned i=*cursor;i<FILES;i++){
        if(entries[i].parent!=parent || !matches_name(pattern,entries[i].name))continue;
        unsigned n=0;
        while(entries[i].name[n])n++;
        if(r[9]<64+n){status=0x80000005;break;}
        uint8_t *p=map(r[8],64+n);if(!p)return 1;
        store_be(p,0);store_be(p+4,i);
        file_attributes(p+8,i);
        store_be(p+60,n);
        for(unsigned j=0;j<n;j++)p[64+j]=entries[i].name[j];
        *cursor=i+1;status=0;done=64+n;break;
    }
    store_be(io,status);store_be(io+4,done);
    r[3]=status;cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
static int file_call(uint32_t pc){
    if(pc==0x824feddc)return directory_next();
    uint64_t *r=cpu.r;
    if(pc==0x824fedcc){
        unsigned id=(uint32_t)r[3]>>2,cls=r[7];
        if(id>=512 || (r[3]&3) || cpu.handles[id].kind!=HANDLE_FILE || (cls!=1 && cls!=3))return 0;
        unsigned n=cls==1?17:24;
        uint8_t *io=map(r[4],8);
        if(!io)return 1;
        if(r[6]<n){r[3]=0xc0000004;n=0;}
        else{
            uint8_t *out=map(r[5],n);if(!out)return 1;
            for(unsigned i=0;i<n;i++)out[i]=0;
            if(cls==3){
                store_be(out+4,BLOCKS);store_be(out+16,8);store_be(out+20,512);
            }
            r[3]=0;
        }
        store_be(io,r[3]);store_be(io+4,n);
        cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
    }
    if(pc==0x824fecac || pc==0x824fec4c){ // NtCreateFile / NtOpenFile
        uint8_t *out=map(r[3],4),*io=map(r[6],8);
        if(!out || !io)return 1;
        int f=lookup(r[5]);if(cpu.fault)return 1;
        unsigned id=1;
        while(id<512 && cpu.handles[id].kind)id++;
        uint32_t status=f<0?0xc0000034:id==512?0xc000009a:
            (r[4]&0x40000006u)?0xc0000022:0;
        if(!status){
            cpu.handles[id].kind=HANDLE_FILE;cpu.handles[id].limit=f;
            cpu.handles[id].count=1;cpu.handles[id].owner=0;
            filters[id][0]=0;
            media.opens++;
        }
        store_be(out,status?0:id*4);store_be(io,status);store_be(io+4,status?0:1);
        r[3]=status;
    }else if(pc==0x824fedfc || pc==0x824fedbc || pc==0x824fec3c){
        unsigned id=(uint32_t)r[3]/4;
        if(id>=512 || (r[3]&3) || cpu.handles[id].kind!=HANDLE_FILE)return 0;
        unsigned f=cpu.handles[id].limit,len=entries[f].size;
        uint32_t *pos=&cpu.handles[id].owner;
        unsigned reading=pc==0x824fedfc;
        uint8_t *io=map(reading?r[7]:r[4],8);if(!io)return 1;
        unsigned done=0,status=0;
        if(reading){ // NtReadFile, synchronous completion
            unsigned ev=(uint32_t)r[4]/4;
            if(r[5] || (r[4] && ((r[4]&3) || ev>=512 ||
                (cpu.handles[ev].kind!=3 && cpu.handles[ev].kind!=4))))return 0;
            uint64_t offset=*pos;
            if(r[10]){
                uint8_t *p=map(r[10],8);if(!p)return 1;
                offset=read_be(p,8);if(offset==UINT64_MAX-1)offset=*pos;
            }
            unsigned n=r[9];
            if(offset>=len && n)status=0xc0000011;
            else if(n){
                if(n>len-offset)n=len-offset;
                uint8_t *buf=map(r[8],n);if(!buf)return 1;
                if(!live_read(f,offset,buf,n))status=0xc0000185;
                else{done=n;*pos=offset+n;media.reads++;media.bytes+=n;}
            }
            if(ev)cpu.handles[ev].count=1;
        }else{
            unsigned cls=r[7],set=pc==0x824fec3c;
            if(cls!=14 && ((cls!=5 && cls!=6 && cls!=27 && cls!=34) || set))return 0;
            // XCTD compression belongs to individual files, independent of the STFS chain.
            unsigned n=(cls==14 || cls==6)?8:cls==27?4:cls==34?56:24;
            if((uint32_t)r[6]<n)status=0xc0000004;
            else{
                uint8_t *buf=map(r[5],n);if(!buf)return 1;
                if(set){
                    if(read_be(buf,4))status=0xc000000d;
                    else *pos=read_be(buf+4,4);
                }else{
                    for(unsigned i=0;i<n;i++)buf[i]=0;
                    if(cls==14)store_be(buf+4,*pos);
                    else if(cls==6)store_be(buf+4,f+1); // stable file index
                    else if(cls==27 && len>=4){
                        uint8_t magic[4];
                        if(!live_read(f,0,magic,4))return 0;
                        store_be(buf,read_be(magic,4)==0x0ff512ed);
                    }
                    else if(cls==34)file_attributes(buf,f);
                    else if(cls==5){
                        store_be(buf+4,(len+4095)&~4095u);
                        store_be(buf+12,len);store_be(buf+16,1);buf[21]=!!entries[f].dir;
                    }
                    done=n;
                }
            }
        }
        store_be(io,status);store_be(io+4,done);r[3]=status;
    }else if(pc==0x824fedac){
        int f=lookup(r[3]);if(cpu.fault)return 1;
        if(f<0)r[3]=0xc0000034;
        else{
            uint8_t *p=map(r[4],56);if(!p)return 1;
            file_attributes(p,f);
            r[3]=0;
        }
    }else return 0;
    cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
