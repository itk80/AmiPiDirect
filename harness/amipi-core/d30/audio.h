/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include "../../../Hardware/Audio/pi5_pcm.h"
#include "../../../Hardware/Audio/pi5_paula.h"
#define AUDIO_PA 0x68500000u
#define EVENTS 2048u
struct Change30 {unsigned a,v,n;};
struct Audio30 {
    unsigned in,out,drop,stat[PA5_END],irq[4],cmd;
    struct Change30 changes[EVENTS];
};
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define LE30(x) __builtin_bswap32(x)
#else
#define LE30(x) (x)
#endif
static inline unsigned get30(unsigned *p){return LE30(__atomic_load_n(p,__ATOMIC_ACQUIRE));}
static inline void set30(unsigned *p,unsigned v){__atomic_store_n(p,LE30(v),__ATOMIC_RELEASE);}
static inline void observe30(struct Audio30 *s,unsigned a,unsigned v,unsigned n){
    if(a!=0xbfe001 && (a<0xdff096 || a>=0xdff0e0 || a==0xdff09a ||
       (a==0xdff09c && !(v&0x780))))return;
    unsigned h=get30(&s->in);
    if(h-get30(&s->out)>=EVENTS){set30(&s->drop,get30(&s->drop)+1);return;}
    s->changes[h%EVENTS]=(struct Change30){LE30(a),LE30(v),LE30(n)};
    set30(&s->in,h+1);
}
static inline unsigned port30(struct Audio30 *s,unsigned off,unsigned v,int wr,unsigned *sel){
    if(off==0xec)return wr?0:PA5_ID;
    if(off==0xdc)return wr?0:PCM_ID;
    if(off==0xe0){
        if(wr && (v==PCM_STOP || v==PA5_ON))set30(&s->cmd,v);
        return get30(&s->stat[PC_PHASE]);
    }
    if(off!=0xe8)return 0;
    if(wr)*sel=v;
    if(*sel==PA5_DROP)return get30(&s->drop);
    return *sel<PA5_END?get30(&s->stat[*sel]):0;
}
static inline unsigned irqs30(struct Audio30 *s,unsigned last[4]){
    unsigned r=0;
    for(unsigned i=0;i<4;i++){
        unsigned x=get30(&s->irq[i]);
        if(x!=last[i]){last[i]=x;r|=128u<<i;}
    }
    return r;
}
