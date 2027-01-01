/* SPDX-License-Identifier: MPL-2.0
 * D20 CM5. Identity HPT / loader, last MiB reserved for exception vectors.
 * Keep the 2 MiB Chip RAM, DMA, CPU stacks, translated code and scanout private.
 * Payload staging is reclaimable only after verification and relocation. */
#pragma once
#include <stdint.h>
#if D20 != 512 && D20 != 960 && D20 != 1584
#error unsupported memory profile
#endif
#define PPC_LIMIT (0x44000000u+((D20-1u)<<20))
static const struct { unsigned start,mb; } banks[]={
    {0x44000000,127},{0x4c200000,62},{0x40000000,64},
    {0x5c000000,64},{0x64000000,64},
#if defined(D22) || defined(CM4_MESA)
    {0x69000000,304},{0x05400000,876},{0x56c00000,20},{0x50600000,2}
#else
    {0x69000000,306},{0x04000000,896}
#endif
};
static inline unsigned direct_pa(unsigned a){
    if(a<0x44000000 || a>=PPC_LIMIT)return 0;
    a-=0x44000000;
    for(unsigned i=0;i<sizeof banks/sizeof banks[0];i++){
        unsigned n=banks[i].mb<<20;
        if(a<n)return banks[i].start+a;
        a-=n;
    }
    return 0;
}
static inline int direct_frame(unsigned pa){
    if(pa&4095)return 0;
    unsigned a=0x44000000;
    for(unsigned i=0;i<sizeof banks/sizeof banks[0];i++){
        unsigned n=banks[i].mb<<20,off=pa-banks[i].start;
        if(off<n)return a+off>=0x44800000 && a+off<PPC_LIMIT;
        a+=n;
    }
    return 0;
}
/* Range adapter for the existing GL server. Its 2 MiB ring must be
 * contiguous in the ARM physical view as well as in guest RAM. */
static inline uint64_t direct_span(unsigned a,unsigned bytes){
    if(!bytes || a<0x44800000 || a>=PPC_LIMIT || bytes>PPC_LIMIT-a)return 0;
    unsigned base=direct_pa(a),off=a-0x44000000;
    for(unsigned i=0;i<sizeof banks/sizeof banks[0];i++){
        unsigned n=banks[i].mb<<20;
        if(off<n)return bytes<=n-off?base:0;
        off-=n;
    }
    return 0;
}
