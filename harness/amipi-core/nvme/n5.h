/* SPDX-License-Identifier: MPL-2.0
 * N5 is deliberately restricted to the verified N3 system slice.
 * Keep the partition table, FAT, RDB and receipt outside the write window. */
#pragma once
#include "port.h"
#ifdef DIRECT_CARD
#include "../../direct-os4/jit/emmc.h"
enum { START5=0x40000, RESERVED5=4096 };
/* CPU0 and the BE worker each validate the MBR in their own image. */
static unsigned length5;
#define LENGTH5 length5
#define SOURCE5 (START5+LENGTH5)
#else
enum { START5=0x40000, LENGTH5=0x1400000, RESERVED5=4096, SOURCE5=0x1d20000 };
#endif
#ifdef N6
enum { SPAN5=((1000215215u-START5)/512)*512 };
#else
#define SPAN5 LENGTH5
#endif
static inline int writable5(unsigned a,unsigned n){
    return SPAN5 && n && n<=128 && a>=START5+RESERVED5 && a<=START5+SPAN5-n &&
        (a>=START5+LENGTH5 || n<=START5+LENGTH5-a);
}
static inline unsigned le5(const uint8_t *p){
    return p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);
}
static inline int slice5(const uint8_t *b){
    if(b[510]!=85 || b[511]!=170)return 0;
#ifdef DIRECT_CARD
    /* Only the explicitly labelled mkcard NVMe layout. No legacy clone fallback. */
    if(get3(b+432)!=0x41444e56 || get3(b+436)!=0x4d453031 ||
       b[450]!=12 || le5(b+454)!=2048 || le5(b+458)!=126*2048 ||
       b[466]!=0x76 || b[482] || b[498] ||
       !direct_mbr(b,0xffffffffu,le5(b+474)))return 0;
    length5=le5(b+474);
#endif
    unsigned match=0;
    for(unsigned i=446;i<510;i+=16){
        unsigned a=le5(b+i+8),n=le5(b+i+12);
        if(!b[i+4])continue;
        if(!a || !n || a>=SOURCE5 || n>SOURCE5-a)return 0;
        if(b[i+4]==0x76 && a==START5 && n==LENGTH5)match++;
        else if(a<START5+SPAN5 && a+n>START5)return 0;
    }
    return match==1;
}
