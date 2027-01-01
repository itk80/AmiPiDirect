/* SPDX-License-Identifier: MPL-2.0
 * CPU3 (BE) publishes complete frames to CPU2 (LE). The slot is not
 * reused before acknowledgement. CPU0 owns the input producer. */
#pragma once
#include <stdint.h>
#define PLAY_PA 0x68580000u
#define PLAY_SURFACE 0x52400000u
#define PLAY_RING 8192u
#define PLAY_READY 0x57344d31u
struct Media4 {
    unsigned magic,session,posted,shown,width,height,reading;
    unsigned head,tail,pcm[PLAY_RING];
    unsigned in,out,usbpad,x,y,buttons,stick;
    uint8_t keys[128];
    unsigned sampled;
};
_Static_assert(sizeof(struct Media4)<0x80000,"W4 shared area");
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define MLE(v) __builtin_bswap32(v)
#else
#define MLE(v) (v)
#endif
static inline unsigned mget(const unsigned *p){return MLE(__atomic_load_n(p,__ATOMIC_ACQUIRE));}
static inline void mput(unsigned *p,unsigned v){__atomic_store_n(p,MLE(v),__ATOMIC_RELEASE);}
static inline unsigned mnext(struct Media4 *m){
    unsigned t=mget(&m->tail);
    if(t==mget(&m->head))return 0;
    unsigned v=MLE(m->pcm[t%PLAY_RING]);
    mput(&m->tail,t+1);
    return v;
}
/* Centre a PAL/NTSC 4:3 image; pixels in the staging buffer are B,G,R,X. */
static inline int mdraw(const uint32_t *src,unsigned w,unsigned h,void *dst,const unsigned *info){
    unsigned cols=info[1],rows=info[2],pitch=info[3],b=info[4];
    if(!dst || !w || !h || w>1920 || h>1080 || cols<4 || rows<3 ||
       cols>4096 || rows>2160 || (b!=2 && b!=4) || pitch% b || pitch<cols*b || pitch>32768)return 0;
    unsigned dw=cols<rows*4/3?cols:rows*4/3,dh=dw*3/4;
    unsigned left=(cols-dw)/2,top=(rows-dh)/2;
    uint32_t step=(w<<16)/dw;
    for(unsigned y=0;y<rows;y++){
#ifdef PUMP30
        PUMP30(y);
#endif
        uint8_t *d=(uint8_t*)dst+y*pitch;
        const uint32_t *row=y-top<dh?src+(y-top)*h/dh*w:0;
        for(unsigned x=0;x<cols;x++){
            unsigned c=row && x-left<dw?MLE(row[((x-left)*step)>>16]):0;
            if(b==4)((uint32_t*)d)[x]=MLE(c);
            else {
                uint16_t rgb=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
                rgb=__builtin_bswap16(rgb);
#endif
                ((uint16_t*)d)[x]=rgb;
            }
        }
    }
    return 1;
}
static inline int mpresent(struct Media4 *m,const uint32_t *src,void *dst,const unsigned *info){
    __atomic_store_n(&m->reading,MLE(1u),__ATOMIC_SEQ_CST);
    unsigned post=mget(&m->posted);
    if(!__atomic_load_n(&m->session,__ATOMIC_SEQ_CST) || post==mget(&m->shown)){
        mput(&m->reading,0);return 0;
    }
    int ok=mdraw(src,MLE(m->width),MLE(m->height),dst,info);
    mput(&m->shown,post);mput(&m->reading,0);
    return ok;
}
/* High half tags a game. Reject an old bus transaction after a restart.
 * CPU0 publishes current pins and the OR of all samples in one store.
 * CPU3 separately records the physical bits that PUAE polled. */
static inline void mstick(struct Media4 *m,unsigned before,unsigned pins){
    unsigned after=(before&0xffffff00u)|((pins&63)*0x101u);
    unsigned expected=MLE(before);
    __atomic_compare_exchange_n(&m->stick,&expected,MLE(after),0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
}
static inline unsigned mjoy(unsigned joy,unsigned pra,unsigned pot){
    unsigned changes=joy^(joy>>1);
    return ((changes>>8)&1)|((changes&1)<<1)|((joy>>7)&4)|((joy&2)<<2)|
           (!(pra&128)<<4)|(!(pot&0x4000)<<5);
}
static inline int minput(struct Media4 *m,unsigned op,const volatile uint8_t *p,unsigned n){
    if(!mget(&m->session))return 0;
    if(op==1 && n && n<=1024){
        unsigned h=mget(&m->in);
        if(h-mget(&m->out)>=128)return 0;
        m->keys[h%128]=*p;
        mput(&m->in,h+1);
        return 1;
    }
    if(op==2 && n==3){
        mput(&m->x,mget(&m->x)+(int8_t)p[0]);
        mput(&m->y,mget(&m->y)+(int8_t)p[1]);
        mput(&m->buttons,p[2]&7);return 1;
    }
    return 0;
}
