/* SPDX-License-Identifier: MPL-2.0
 * D39. Keep the four independent voices before the stereo filter.
 * A per-block volume retains small samples on the 14-bit AHI channels. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "../../../Hardware/Audio/paula_model.h"
enum { CHIP35=0x1e0000, FR35=512, SLOT35=4*FR35, PER35=148, N35=8,
       CH35=4, DMA35=15, IRQ35=0x780 };
struct frame35 { int16_t side[CH35][FR35]; unsigned signal,gain[CH35]; };
struct stream35 {
    unsigned in,out,drop,phase,count,n,trail;
    int sum[CH35];
    struct frame35 q[N35];
};
extern struct stream35 stereo35;
static inline void tap39(struct stream35 *s,const struct PaulaModel *m){
    for(unsigned k=0;k<4;k++){
        if((m->output_mask&1u<<k)&&!((m->adkcon|(m->adkcon>>4))&1u<<k))
            s->sum[k]+=m->channel[k].sample*(int)m->channel[k].volume;
    }
    s->n++;
    s->phase+=3546895;
    if(s->phase<48000*PER35)return;
    s->phase-=48000*PER35;
    unsigned h=__atomic_load_n(&s->in,__ATOMIC_RELAXED);
    if(h-__atomic_load_n(&s->out,__ATOMIC_ACQUIRE)<N35){
        struct frame35 *b=&s->q[h%N35];
        if(!s->count)b->signal=0;
        for(unsigned k=0;k<4;k++){
            int v=s->sum[k]/(int)s->n;
            unsigned gain=v<0?(unsigned)(127-v)/128:(unsigned)(126+v)/127;
            b->side[k][s->count]=v;
            if(!s->count||gain>b->gain[k])b->gain[k]=gain;
            if(v)b->signal|=1u<<k;
        }
        if(++s->count==FR35){
            s->count=0;
            if(b->signal)s->trail=4;
            if(s->trail){
                if(!b->signal)s->trail--;
                __atomic_store_n(&s->in,h+1,__ATOMIC_RELEASE);
            }
        }
    }else __atomic_fetch_add(&s->drop,1,__ATOMIC_RELAXED);
    for(unsigned k=0;k<4;k++)s->sum[k]=0;
    s->n=0;
}
static inline bool ram35(unsigned a){
    return !(a&1) && a>=CHIP35 && a<CHIP35+4*SLOT35;
}
static inline bool allow35(unsigned a,unsigned v){
    if(v>65535)return false;
    if(ram35(a))return true;
    if(a==0xdff096)return v==0x1e0||v==0x820f||v==15||v==0x20f;
    if(a==0xdff09c)return v==IRQ35;
    if(a<0xdff0a0||a>=0xdff0e0)return false;
    switch(a&15){
    case 0:return v==CHIP35>>16;
    case 2:return v<4*SLOT35 && v%SLOT35==((a-0xdff0a0)>>4)*FR35;
    case 4:return v==FR35/2;
    case 6:return v==PER35;
    case 8:return v<=64;
    default:return false;
    }
}
