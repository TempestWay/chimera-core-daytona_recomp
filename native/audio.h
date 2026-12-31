// SPDX-License-Identifier: GPL-3.0-or-later
// XAudio driver packets are 256 big-endian samples per channel, planar 5.1.
static struct {
    uint32_t callback,submitted,head,count;
    int16_t queue[4096][2],out[800][2];
} audio;
static int16_t pcm(float v){
    if(v!=v)return 0;
    if(v>=1)return 32767;
    if(v<=-1)return -32768;
    return (int16_t)(v*32768);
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
        audio.callback=read_be(p,4);store_be(kernel+0xc00,read_be(p+4,4));
        store_be(out,0x41550000);
    }else if(pc==0x824ff4ec && r[3]==0x41550000){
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
        }
        audio.submitted++;
    }else return 0;
    r[3]=0;cpu.pc=cpu.lr&~3u;cpu.retired++;return 1;
}
static void audio_frame(void){
    for(unsigned i=0;i<800;i++){
        for(unsigned c=0;c<2;c++)audio.out[i][c]=audio.count?audio.queue[audio.head][c]:0;
        if(audio.count){audio.head=(audio.head+1)&4095;audio.count--;}
    }
}
