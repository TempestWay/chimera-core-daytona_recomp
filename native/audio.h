// SPDX-License-Identifier: GPL-3.0-or-later
// XAudio driver packets are 256 big-endian samples per channel, planar 5.1.
static struct {
    uint32_t callback,submitted,head,count;
    uint32_t worker,calls,nonzero,phase;
    int16_t queue[4096][2],out[800][2];
} audio;
static int16_t pcm(float v){
    if(v!=v)return 0;
    if(v>=1)return 32767;
    if(v<=-1)return -32768;
    return (int16_t)(v*32768);
}
// A guest thread invokes the driver's callback with a pointer to its context.
// One 256-sample packet at 48 kHz lasts 17,066,666 and 2/3 guest cycles.
static void audio_return(void){
    Thread *t=&cpu.threads[cpu.active];
    audio.calls++;
    if(!audio.callback)t->suspended=1;
    else{
        cpu.r[3]=MODULE+0xc00;
        cpu.pc=audio.callback;cpu.lr=0x7ffe0200;
        audio.phase+=2;
        t->wake=cpu.ticks+17066666+(audio.phase>=3);
        audio.phase%=3;
        if(audio.count>4096-256)t->suspended=1;
    }
    if(!schedule())cpu.fault=6;
}
static int audio_call(uint32_t pc){
    uint64_t *r=cpu.r;
    if(pc==0x824ff50c || pc==0x824ff48c){
        uint8_t *p=map(pc==0x824ff50c?r[3]:r[4],4);
        if(!p)return 1;
        store_be(p,pc==0x824ff50c?0x10001:0x3f800000);
    }else if(pc==0x824ff4fc){
        uint8_t *p=map(r[3],8),*out=map(r[4],4);
        if(!p || !out)return 1;
        if(audio.callback || !read_be(p,4))return 0;
        if(!audio.worker){
            if(cpu.thread_count==THREADS)return 0;
            audio.worker=cpu.thread_count++;
        }
        init_thread(audio.worker,read_be(p,4),0);
        Thread *t=&cpu.threads[audio.worker];
        t->lr=0x7ffe0200;t->r[3]=MODULE+0xc00;t->wake=0;
        audio.callback=read_be(p,4);store_be(kernel+0xc00,read_be(p+4,4));
        store_be(out,0x41550000);
    }else if(pc==0x824ff4ec && r[3]==0x41550000){
        if(audio.worker)cpu.threads[audio.worker].suspended=1;
        audio.callback=audio.head=audio.count=0;
    }else if(pc==0x824ff4dc && r[3]==0x41550000 && audio.callback){
        uint8_t *p=map(r[4],6144);if(!p)return 1;
        if(audio.count>4096-256)return 0;
        for(unsigned i=0;i<256;i++){
            union {float f;uint32_t u;} sample[6];
            for(unsigned c=0;c<6;c++)sample[c].u=read_be(p+1024*c+4*i,4);
            int16_t *dst=audio.queue[(audio.head+audio.count++)&4095];
            float common=0.70710678f*sample[2].f+0.5f*sample[3].f;
            for(unsigned c=0;c<2;c++)
                dst[c]=pcm(0.5f*(sample[c].f+common+0.70710678f*sample[4+c].f));
            if(dst[0] || dst[1])audio.nonzero++;
        }
        audio.submitted++;
    }else return 0;
    r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
// Conceal short packet underruns only at scanout. Splice matching stereo
// windows with a shared offset so neither guest timing nor pitch is scaled.
// Keep both ends of the packet intact for continuity between frames.
static void audio_extend(unsigned have,unsigned target){
    const unsigned overlap=64;
    unsigned gap=target-have,best=gap;
    // Rolling squared difference visits *every* alignment and sample.
    // Sampling every other value misses transients confined to odd indices.
    uint64_t cost=UINT64_MAX,sum=0,errors[64];
    for(unsigned i=gap;i<have;i++){
        unsigned slot=(i-gap)%overlap;
        if(i-gap>=overlap)sum-=errors[slot];
        int64_t l=audio.out[i][0]-audio.out[i-gap][0];
        int64_t r=audio.out[i][1]-audio.out[i-gap][1];
        errors[slot]=l*l+r*r;
        sum+=errors[slot];
        if(i+1>=gap+overlap && sum<cost){best=i+1-overlap;cost=sum;}
    }
    for(unsigned i=target;i-->best;){
        for(unsigned c=0;c<2;c++){
            int value=audio.out[i-gap][c];
            unsigned t=i-best;
            if(t<overlap){
                // Cubic crossfade with zero slope at both endpoints.
                int64_t mix=t*t*(192-2*t);
                value=(audio.out[i][c]*(262144-mix)+value*mix)/262144;
            }
            audio.out[i][c]=value;
        }
    }
}
static void audio_frame(void){
    unsigned have=audio.count;
    if(audio.callback && audio.worker)cpu.threads[audio.worker].suspended=0;
    for(unsigned i=0;i<800;i++){
        for(unsigned c=0;c<2;c++)audio.out[i][c]=audio.count?audio.queue[audio.head][c]:0;
        if(audio.count){audio.head=(audio.head+1)&4095;audio.count--;}
    }
    if(have>=256 && have<800){
        if(have<432){audio_extend(have,448);have=448;}
        audio_extend(have,800);
    }
}
