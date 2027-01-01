// SPDX-License-Identifier: GPL-3.0-or-later
// Deterministic guest scheduling. A thread never runs on a Windows worker.
static unsigned thread_base(unsigned i){return i?0x5000+i*4096:0;}
static void init_thread(unsigned i,uint32_t start,uint32_t flags){
    unsigned base=thread_base(i),low=STACK+i*STACK_SIZE;
    uint8_t *t=kernel+base+0x400,*pcr=t+0x400;
    store_be(pcr,MODULE+base+0xb00);store_be(pcr+0x34,MODULE+base+0x800);
    store_be(pcr+0x70,low+STACK_SIZE);store_be(pcr+0x74,low);
    store_be(pcr+0x100,MODULE+base+0x400);store_be(pcr+0x2a8,MODULE+base+0x900);
    store_be(t+0x5c,low+STACK_SIZE);store_be(t+0x60,low);
    store_be(t+0x68,MODULE+base+0xb00);t[0x73]=1;t[0xbc]=flags&1;
    store_be(t+0x14c,i+1);store_be(t+0x150,start);store_be(t+0x16c,flags);
    Thread *th=&cpu.threads[i];
    th->affinity=flags>>24?flags>>24:1;
    th->suspended=flags&1;th->pc=start;th->msr=0x8000;
    th->r[13]=MODULE+base+0x800;th->r[1]=low+STACK_SIZE-256;
}
static void transfer(Thread *ctx,int save){
#define FIELD(f) do{if(save)ctx->f=cpu.f;else cpu.f=ctx->f;}while(0)
    FIELD(pc);FIELD(lr);FIELD(ctr);FIELD(cr);FIELD(carry);FIELD(msr);FIELD(fpscr);
    for(unsigned i=0;i<32;i++){FIELD(r[i]);FIELD(fp[i]);}
#undef FIELD
}
static int event_ready(Thread *t){
    int selected=-1;
    for(unsigned i=0;i<t->event_count;i++){
        uint8_t *p=map(t->events[i],8);
        if(!p || p[0]>1){cpu.fault=7;return -1;}
        if(read_be(p+4,4)){
            if(t->any)return i;
            selected=0;
        }else if(!t->any)return -1;
    }
    return selected;
}
static uint64_t deadline(uint64_t time){
    if(!time)return cpu.ticks;
    if(time>>63){
        uint64_t delta=0-time;
        return delta>(UINT64_MAX-cpu.ticks)/320?UINT64_MAX:cpu.ticks+delta*320;
    }
    uint64_t epoch=125911584000000000ull;
    return time<=epoch?cpu.ticks:time-epoch>UINT64_MAX/320?UINT64_MAX:(time-epoch)*320;
}
static int schedule(void){
    uint64_t soon=UINT64_MAX;
    for(unsigned n=1;n<=cpu.thread_count;n++){
        unsigned next=(cpu.active+n)%cpu.thread_count;
        if(cpu.threads[next].suspended || cpu.threads[next].finished)continue;
        uint64_t wake=cpu.threads[next].wake;
        if(wake>cpu.ticks){if(wake<soon)soon=wake;continue;}
        Thread *t=&cpu.threads[next];
        if(t->event_count && t->deadline!=0 && t->deadline<=cpu.ticks && next==cpu.active)return 1;
        if(t->event_count && event_ready(t)<0 && (!t->deadline || t->deadline>cpu.ticks)){
            if(t->deadline && t->deadline<soon)soon=t->deadline;
            continue;
        }
        unsigned id=t->wait;
        if(id){
            unsigned kind=cpu.handles[id].kind;
            int blocked=kind==5?!cpu.threads[cpu.handles[id].limit].finished:
                        kind==1?!!cpu.handles[id].count:!cpu.handles[id].count;
            if(blocked && (!t->deadline || t->deadline>cpu.ticks)){
                if(t->deadline && t->deadline<soon)soon=t->deadline;
                continue;
            }
            t->wait=0;
            if(next==cpu.active)return 1;
        }
        if(next==cpu.active && cpu.slice>=4096)return 1;
        if(next==cpu.active)continue;
        transfer(&cpu.threads[cpu.active],1);
        cpu.active=next;
        transfer(&cpu.threads[next],0);
        cpu.has_reservation=0;cpu.slice=0;cpu.switches++;
        return 1;
    }
    if(soon!=UINT64_MAX){
        cpu.ticks=soon;
        if(cpu.threads[cpu.active].wake==soon || cpu.threads[cpu.active].deadline==soon)return 1;
        return schedule();
    }
    return 0;
}
static int thread_call(uint32_t pc){
    uint64_t *r=cpu.r;
    if(pc==0x824fee1c){
        uint8_t *interval=map(r[5],8);if(!interval)return 1;
        int64_t delta=read_be(interval,8);
        if(delta>0)return 0;
        cpu.threads[cpu.active].wake=cpu.ticks-(uint64_t)delta*320;
        cpu.pc=cpu.lr&~3u;cpu.retired++;r[3]=0;
        schedule();return 1;
    }
    if(pc==0x824ff0dc || pc==0x824ff0ec){
        uint8_t *p=map(r[3],8);
        if(!p)return 1;
        if(p[0]>1)return 0;
        r[3]=read_be(p+4,4);
        store_be(p+4,pc==0x824ff0dc);
    }else if(pc==0x824ff4cc || pc==0x824ff0fc){
        Thread *t=&cpu.threads[cpu.active];
        int single=pc==0x824ff0fc;
        uint32_t n=single?1:r[3],timeout=single?r[7]:r[9];
        if(!n || n>16 || (!single && r[5]>1))return 0;
        uint8_t *list=single?0:map(r[4],4*n);
        if(!single && !list)return 1;
        t->any=single || r[5];t->event_count=n;
        for(unsigned i=0;i<n;i++)t->events[i]=single?r[3]:read_be(list+4*i,4);
        int idx=event_ready(t);
        if(cpu.fault)return 1;
        if(idx<0){
            if(!timeout){
                if(!schedule())cpu.fault=6;
                return 1;
            }
            uint8_t *tm=map(timeout,8);
            if(!tm)return 1;
            if(!t->deadline)t->deadline=deadline(read_be(tm,8));
            if(t->deadline>cpu.ticks){
                if(!schedule())cpu.fault=6;
                return 1;
            }
            r[3]=0x102;
        }else{
            for(unsigned i=0;i<n;i++){
                uint8_t *ev=map(t->events[i],8);
                if(ev && ev[0]==1 && (!t->any || idx==(int)i))store_be(ev+4,0);
            }
            r[3]=idx;
        }
        t->event_count=0;t->deadline=0;
    }else if(pc==0x824fee2c){
        if(cpu.thread_count==THREADS || r[4]>STACK_SIZE)return 0;
        unsigned id=1;
        while(id<512 && cpu.handles[id].kind)++id;
        if(id==512)return 0;
        uint8_t *out=map(r[3],4),*tid=r[5]?map(r[5],4):0;
        if(!out || (r[5] && !tid))return 1;
        unsigned i=cpu.thread_count++;
        init_thread(i,r[7],r[9]);
        Thread *t=&cpu.threads[i];
        if(r[6]){t->pc=r[6];t->r[3]=r[7];t->r[4]=r[8];}
        else t->r[3]=r[8];
        cpu.handles[id].kind=5;cpu.handles[id].limit=i;
        store_be(out,id*4);if(tid)store_be(tid,i+1);
        r[3]=0;
    }else if(pc==0x824feb8c || pc==0x824feb5c || pc==0x824febac){
        unsigned id=(uint32_t)r[3]>>2;
        int current=(uint32_t)r[3]==0xfffffffeu;
        if(!current && (id>=512 || cpu.handles[id].kind!=5))return 0;
        unsigned i=current?cpu.active:cpu.handles[id].limit,base=thread_base(i);
        Thread *t=&cpu.threads[i];
        if(pc==0x824feb8c){
            uint8_t *out=map(r[5],4);if(!out)return 1;
            store_be(out,MODULE+base+0x400);t->refs++;
        }else{
            if(r[4]){uint8_t *p=map(r[4],4);if(!p)return 1;store_be(p,t->suspended);}
            if(pc==0x824febac)t->suspended++;
            else if(t->suspended)t->suspended--;
            kernel[base+0x4bc]=t->suspended;
        }
        r[3]=0;
    }else if(pc==0x824feb6c || pc==0x824feb7c || pc==0x824feb9c || pc==0x824febcc){
        unsigned i=0;
        while(i<cpu.thread_count && (uint32_t)r[3]!=MODULE+thread_base(i)+0x400)++i;
        if(i==cpu.thread_count)return 0;
        Thread *t=&cpu.threads[i];
        if(pc==0x824febcc){
            if(!r[4])r[3]=0xc000000d;
            else{
                if(r[5]){uint8_t *p=map(r[5],4);if(!p)return 1;store_be(p,t->affinity);}
                t->affinity=r[4];r[3]=0;
            }
        }else if(pc==0x824feb6c){if(!t->refs)return 0;t->refs--;}
        else{
            r[3]=(uint32_t)t->priority;
            if(pc==0x824feb7c){t->priority=(int32_t)r[4];kernel[thread_base(i)+0x470]=r[4];}
        }
    }else if(pc==0x824fecbc){
        cpu.threads[cpu.active].finished=1;
        // Publish exit status before signaling the guest dispatcher header.
        store_be(kernel+thread_base(cpu.active)+0x540,r[3]);
        store_be(kernel+thread_base(cpu.active)+0x404,1);
        cpu.retired++;if(!schedule())cpu.fault=5;return 1;
    }else return 0;
    cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
