/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
static inline int nv4_class(unsigned id,unsigned classcode){
    return id && id!=~0u && classcode==0x010802;
}
static inline int nv4_bar(unsigned size,unsigned high){
    return high==~0u && size>=8192 && size<=0x1000000 && !(size&(size-1));
}
static inline int nv4_range(unsigned size,unsigned first,unsigned count,unsigned op){
    return op==1 && count && count<=8 && count<=size && first<=size-count;
}

/* N6 SFS2 root stores absolute byte bounds relative to the RDB window.
 * Match the original CM5 layout only. Never publish duplicate boot RDBs. */
#include "../nvme/block.h"
enum { NV4_BASE=262144, NV4_DATA=20971520, NV4_SPAN=1953033u*512 };
static inline unsigned nv4_be(const uint8_t *p){
    return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|(p[2]<<8)|p[3];
}
static inline int nv4_clone(const struct block0 *disk){
    uint8_t b[512];
    if(disk->blocks!=1000215216 || disk->bytes!=512 ||
       !read0(disk,0,1,b,sizeof b) || b[510]!=85 || b[511]!=170)return 0;
    unsigned match=0;
    for(unsigned i=446;i<510;i+=16){
        if(!b[i+4])continue;
        unsigned a=__builtin_bswap32(nv4_be(b+i+8)),n=__builtin_bswap32(nv4_be(b+i+12));
        if(b[i+4]==0x76 && a==NV4_BASE && n==NV4_DATA)match++;
        else if(a>=NV4_BASE || n>NV4_BASE-a)return 0;
    }
    if(match!=1 || !read0(disk,NV4_BASE,1,b,sizeof b) || nv4_be(b)!=0x5244534b ||
       !read0(disk,NV4_BASE+NV4_DATA,1,b,sizeof b))return 0;
    return nv4_be(b)==0x53465302 && nv4_be(b+32)==NV4_DATA/8388608 &&
        nv4_be(b+36)==(NV4_DATA*512u) && nv4_be(b+40)==NV4_SPAN/8388608 &&
        nv4_be(b+44)==(NV4_SPAN*512u) && nv4_be(b+48)==NV4_SPAN-NV4_DATA && nv4_be(b+52)==512;
}
static inline int nv4_fetch(const struct block0 *disk,unsigned size,unsigned first,unsigned n,uint8_t *out){
    if(!nv4_range(size,first,n,1))return 0;
    if(size==NV4_SPAN && disk->blocks==1000215216){
        while(first<4096 && n){
            for(unsigned i=0;i<512;i++)*out++=0;
            first++;n--;
        }
        first+=NV4_BASE;
    }
    return !n || read0(disk,first,n,out,4096);
}
