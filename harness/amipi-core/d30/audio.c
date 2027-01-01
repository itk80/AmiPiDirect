/* SPDX-License-Identifier: MPL-2.0
 * CPU2 little endian. Reuse the CM5 PCM state machine with identity MMIO.
 * Unlike a physical bus mirror, Paula reads the real Direct Chip pages. */
#include "audio.h"
#ifdef DIRECT_W4
#include "../../whdload/w4/media.h"
#endif
#include "../../../Hardware/Audio/paula_model.h"
#ifdef D39
#include "../d39/quad.h"
#elif defined(D35)
#include "../d35/stereo.h"
#endif
#define PI5_PCM_TEST 1
static uint64_t now(void){uint64_t t;asm volatile("mrs %0,cntpct_el0":"=r"(t));return t/54;}
static int mapped(void){extern uint64_t l1[];return (l1[65]&0xffffffffffull)==0x1040000405ull;}
static unsigned rd(unsigned r){
    unsigned v=*(volatile unsigned*)(0x107c700000ull+r);
    asm volatile("dmb oshld":::"memory");return v;
}
static void wr(unsigned r,unsigned v){
    asm volatile("dmb oshst":::"memory");
    *(volatile unsigned*)(0x107c700000ull+r)=v;
    asm volatile("dsb oshst":::"memory");
}
#include "../../../Hardware/Audio/pi5_pcm.c"
void *PPCMMUHostAddress(uint32_t a,int w){(void)a;(void)w;return 0;}
static struct PaulaModel pa;
static struct Audio30 *const s=(void*)AUDIO_PA;
void init30(void){
    *s=(struct Audio30){0};
    paulaInit(&pa,(void*)0x4c000000,PAULA_CHIP_BYTES,PAULA_PAL_HZ);
}
void service30(void){
    static uint64_t start_us,next,retry,playing;
    static unsigned active,left30,right30,pl,pr,writes30,tries;
    uint64_t us=now();
    if(!start_us)start_us=us;
#ifdef CM5_HVS
    volatile unsigned *dbg=(void*)0x68201e00ul;
    static uint64_t last;
    static unsigned gap,path;
    if(last && report[PC_PHASE]==PCM_PLAYING && us-last>gap){gap=us-last;path=dbg[21];}
    last=us;
#endif
    unsigned op=__atomic_exchange_n(&s->cmd,0,__ATOMIC_ACQ_REL);
    if(op==PCM_STOP){active=2;command=PCM_STOP;}
    if(op==PA5_ON){active=0;tries=0;retry=0;}
    if(!active && us>=retry && us-start_us>500000 && !owned){command=PCM_PROBE;active=1;}
    unsigned pos=get30(&s->out);
    for(unsigned i=0;i<64 && pos!=get30(&s->in);i++){
        struct Change30 c=s->changes[pos++%EVENTS];
        paulaWrite(&pa,pa.frame_time,c.a,c.v,c.n);
        if(c.a>=0xdff0a0)writes30++;
    }
    set30(&s->out,pos);
    uint64_t due=(us-start_us)*48/1000;
    for(unsigned i=0;i<32 && pa.frames<due;i++){
        int16_t pcm[2];paulaFrame(&pa,pcm);
#ifdef D39
        tap39(&stereo35,&pa);
#elif defined(D35)
        tap35(&stereo35,pcm);
#endif
        if(pa.intreq&0x780){
            for(unsigned k=0;k<4;k++)if(pa.intreq&(128u<<k))set30(s->irq+k,s->irq[k]+1);
            pa.intreq&=~0x780u;
        }
        if(active!=1 || report[PC_PHASE]<PCM_READY || report[PC_PHASE]>PCM_PLAYING || pending()>=PCM_SIZE)continue;
#ifdef DIRECT_W4
        struct Media4 *m=(void*)PLAY_PA;
        if(mget(&m->session)){
            unsigned pair=mnext(m);
            pcm[0]=pair>>16;pcm[1]=pair;
        }else mput(&m->tail,mget(&m->head));
#endif
        data[head++%PCM_SIZE]=(unsigned)(uint16_t)pcm[0]<<16|(uint16_t)pcm[1];
        unsigned l=pcm[0]<0?-pcm[0]:pcm[0],r=pcm[1]<0?-pcm[1]:pcm[1];
        left30+=!!l;right30+=!!r;
        if(l>pl)pl=l;
        if(r>pr)pr=r;
    }
    if(active==1 && report[PC_PHASE]==PCM_READY && pending()>=2048)command=PCM_START;
    pi5PcmService();
    if(us<next)return;
    next=us+1000;
    for(unsigned i=0;i<PC_WORDS;i++)set30(&s->stat[i],report[i]);
    s->stat[PC_PENDING]=pending();
    s->stat[PA5_OWNER]=active==1;
    s->stat[PA5_WRITES]=pa.writes;s->stat[PA5_AUDIO]=writes30;
    s->stat[PA5_DMACON]=pa.dmacon;s->stat[PA5_LEFT]=left30;s->stat[PA5_RIGHT]=right30;
    s->stat[PA5_PEAK_L]=pl;s->stat[PA5_PEAK_R]=pr;
    unsigned words=0;
    for(unsigned i=0;i<4;i++)words+=pa.channel[i].words;
    s->stat[PA5_WORDS]=words;
    /* A burst of FIFO faults must not exhaust recovery for this boot.
     * Only probe after the previous HDMI configuration has been restored. */
    if(active==1 && report[PC_PHASE]==PCM_PLAYING){
        if(!playing)playing=us;
        if(us-playing>=2000000)tries=0;
    }else playing=0;
    if(active==1 && !owned && report[PC_PHASE]==PCM_FAULT && report[PC_REASON]==PCM_FIFO){
        active=0;
        retry=us+(50000ull<<tries);
        if(tries<5)tries++;
#ifdef CM5_HVS
        unsigned ix=dbg[15]++;
        if(ix<5){
            unsigned j=22+ix*6;
            dbg[j]=us-start_us;dbg[j+1]=report[PC_XRUN];dbg[j+2]=report[PC_FRAMES];
            dbg[j+3]=gap;dbg[j+4]=path;dbg[j+5]=dbg[0];
        }
        gap=path=0;
#endif
    }
}
