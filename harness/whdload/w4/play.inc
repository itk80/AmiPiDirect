/* SPDX-License-Identifier: MPL-2.0 */
#include "../../../Hardware/include/user_play.h"
#include "media.h"
#define MEDIA4 ((struct Media4*)(HI+PLAY_PA))
static uint64_t next4;
static unsigned phase4,rate4,prev4,mouse4x,mouse4y;
#ifdef W4_MODEL
extern void pump4(void);
#else
static void pump4(void){asm volatile("yield");}
#endif
static int frame4free(void){
    struct Media4 *m=MEDIA4;
    uint64_t end=GET(cntpct_el0)+GET(cntfrq_el0)/10;
    while(mget(&m->shown)!=mget(&m->posted)){
        if(user_host_told() || GET(cntpct_el0)>=end)return 0;
        pump4();
    }
    return 1;
}
static int picture4(const void *src,unsigned w,unsigned h,unsigned pitch,unsigned fmt){
    if(!src || !w || !h || w>1920 || h>1080 || fmt>PLAY_RGB565 ||
       pitch<w*(fmt==PLAY_XRGB8888?4:2))return -22;
    if(!frame4free())return -11;
    while(GET(cntpct_el0)<next4){
        if(user_host_told())return -4;
        pump4();
    }
    uint64_t now=GET(cntpct_el0),period=GET(cntfrq_el0)/50;
    next4=(now>next4+period?now:next4)+period;
    struct Media4 *m=MEDIA4;
    uint8_t *out=(void*)(HI+PLAY_SURFACE);
    for(unsigned y=0;y<h;y++){
        const uint8_t *p=(const uint8_t*)src+(uint64_t)y*pitch;
        if(fmt==PLAY_XRGB8888){
            for(unsigned x=0;x<w*4;x++)out[x]=p[x];
            out+=w*4;
        }else for(unsigned x=0;x<w;x++,p+=2){
            unsigned v=p[0]|(p[1]<<8),g=fmt==PLAY_RGB565?6:5;
            *out++=(v&31)*255/31;
            *out++=((v>>5)&((1u<<g)-1))*255/((1u<<g)-1);
            *out++=((v>>(5+g))&31)*255/31;
            *out++=0;
        }
    }
    m->width=MLE(w);m->height=MLE(h);
    mput(&m->posted,mget(&m->posted)+1);
#ifdef W4_MODEL
    pump4();
#endif
    return 0;
}
/* Keep a fractional position across callbacks. Interpolate each channel
 * independently; the hardware stream always consumes 48 kHz stereo. */
static unsigned interp4(int16_t a,int16_t b,unsigned f){
    return (uint16_t)(a+((int)b-a)*(int)(f>>1)/24000);
}
static int sound4(const void *samples,unsigned frames,unsigned rate){
    if(!samples || (rate!=44100 && rate!=48000) || frames>65536)return -22;
    struct Media4 *m=MEDIA4;
    const uint8_t *p=samples;
    unsigned head=mget(&m->head);
    /* Video is paced independently. Never block a PAL frame behind
     * an unavailable sink. Drop this callback's remainder on starvation. */
    uint64_t until=GET(cntpct_el0)+GET(cntfrq_el0)/500;
    for(unsigned i=0;i<frames;i++,p+=4){
        unsigned cur=((unsigned)p[1]<<24)|(p[0]<<16)|(p[3]<<8)|p[2];
        if(rate!=rate4){prev4=cur;phase4=0;rate4=rate;}
        while(phase4<48000){
            while(head-mget(&m->tail)>=PLAY_RING){
                if(user_host_told())return i;
                if(GET(cntpct_el0)>=until)return frames;
                pump4();
            }
            unsigned v=rate==48000?cur:(interp4(prev4>>16,cur>>16,phase4)<<16)|
                                         interp4(prev4,cur,phase4);
            m->pcm[head++%PLAY_RING]=MLE(v);
            mput(&m->head,head);
            phase4+=rate;
        }
        phase4-=48000;
        prev4=cur;
    }
    return frames;
}
static void input4(struct play_input *in){
    struct Media4 *m=MEDIA4;
    unsigned tail=mget(&m->out),head=mget(&m->in);
    while(tail!=head && in->keys<PLAY_KEYS)in->key[in->keys++]=m->keys[tail++%128];
    mput(&m->out,tail);
    unsigned x=mget(&m->x),y=mget(&m->y);
    in->x=(int16_t)(x-mouse4x);in->y=(int16_t)(y-mouse4y);
    mouse4x=x;mouse4y=y;
    in->buttons=mget(&m->buttons);
    unsigned pins=mget(&m->stick)&63;
    mput(&m->sampled,mget(&m->sampled)|pins);
    in->stick[1]=pins|(mget(&m->usbpad)&63);
}
#ifdef PLAY_INPUT2
static void input4_ext(struct play_input2 *in){
    input4(&in->first);
    in->kind[0]=PLAY_PORT_MOUSE;
    in->pad[1]=in->first.stick[1]|(mget(&MEDIA4->usbpad)&0x7c0);
    in->kind[1]=mget(&MEDIA4->usbpad)&0x8000?PLAY_PORT_CD32:PLAY_PORT_JOYSTICK;
}
#endif
static const struct user_play player4={.picture=picture4,.sound=sound4,.input=input4,
#ifdef PLAY_INPUT2
    .input2=input4_ext,
#endif
};
static void play4(int begin){
    struct Media4 *m=MEDIA4;
    if(begin){
        mput(&m->stick,(mget(&m->stick)+0x10000u)&0xffff0000u);
        mput(&m->sampled,0);
        next4=phase4=rate4=0;
        mouse4x=mget(&m->x);mouse4y=mget(&m->y);
        mput(&m->out,mget(&m->in));
        user_host_play=&player4;
        mput(&m->session,1);
    }else{
        __atomic_store_n(&m->session,0,__ATOMIC_SEQ_CST);
        user_host_play=NULL;
    }
}
