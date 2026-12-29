/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
enum { CH35=2, DMA35=3, IRQ35=0x180, CHIP35=0x1e0000, FR35=512, SLOT35=2*FR35, PER35=148, N35=8 };
struct frame35 { uint8_t side[2][FR35]; unsigned signal; };
struct stream35 {
    unsigned in,out,drop,phase,count,n,trail;
    int sum[2];
    struct frame35 q[N35];
};
extern struct stream35 stereo35;
/* CPU2 never waits for the physical bus. Average adjacent PCM samples
 * and use a fractional phase to follow PAL AUDxPER without clock drift. */
static inline void tap35(struct stream35 *s,const int16_t pcm[2]){
    s->sum[0]+=pcm[0];s->sum[1]+=pcm[1];s->n++;
    s->phase+=3546895;
    if(s->phase<48000*PER35)return;
    s->phase-=48000*PER35;
    unsigned h=__atomic_load_n(&s->in,__ATOMIC_RELAXED);
    if(h-__atomic_load_n(&s->out,__ATOMIC_ACQUIRE)<N35){
        struct frame35 *b=&s->q[h%N35];
        if(!s->count)b->signal=0;
        for(unsigned k=0;k<2;k++){
            int v=s->sum[k]/(int)(256*s->n);
            b->side[k][s->count]=(uint8_t)v;
            if(v)b->signal|=1u<<k;
        }
        if(++s->count==FR35){
            s->count=0;
            /* Keep quiet gaps intact while running, but do not enqueue
             * idle startup silence before CPU0 has finished the RAM probe. */
            if(b->signal)s->trail=4;
            if(s->trail){
                if(!b->signal)s->trail--;
                __atomic_store_n(&s->in,h+1,__ATOMIC_RELEASE);
            }
        }
    }else __atomic_fetch_add(&s->drop,1,__ATOMIC_RELAXED);
    s->n=0;s->sum[0]=s->sum[1]=0;
}
static inline bool ram35(unsigned a){
    return !(a&1) && a>=CHIP35 && a<CHIP35+4*SLOT35;
}
static inline bool allow35(unsigned a,unsigned v){
    if(v>65535)return false;
    if(ram35(a))return true;
    if(a==0xdff096)return v==0x8203 || v==3 || v==0x203;
    if(a==0xdff09c)return v==0x180;
    if(a<0xdff0a0 || a>=0xdff0c0)return false;
    switch(a&15){
    case 0:return v==CHIP35>>16;
    case 2:return v<4*SLOT35 &&
        v%SLOT35==((a&16)?FR35:0);
    case 4:return v==FR35/2;
    case 6:return v==PER35;
    case 8:return v==0 || v==32;
    default:return false;
    }
}
