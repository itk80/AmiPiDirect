/* SPDX-License-Identifier: MPL-2.0
 * D6 pinned 8 MiB PPC32 hash table, BE entries. No cached TLB pointers.
 * The caller restricts physical reads and writes to Classic card RAM.
 */
#pragma once
#include <stdint.h>
static inline uint32_t dma32(const uint8_t *p)
{
    return ((uint32_t)p[0]<<24) | (p[1]<<16) | (p[2]<<8) | p[3];
}

static inline uint32_t dma_page(uint32_t sdr, uint32_t sr, uint32_t va,
                               void (*group)(uint32_t,uint8_t *))
{
    if (sdr!=0x4400007f || sr&0x80000000) return 0;
    uint32_t vsid=sr & 0xffffff;
    uint32_t hash=vsid^((va>>12)&65535);
    uint32_t key=0x80000000u|(vsid<<7)|((va>>22)&63);
    for (unsigned h=0;h<2;h++) {
        uint8_t bytes[64];
        group(0x44000000u+((hash&0x1ffff)<<6),bytes);
        for (unsigned i=0;i<64;i+=8) {
            if (dma32(bytes+i)!=key) continue;
            uint32_t pte=dma32(bytes+i+4);
            uint32_t base=pte&0xfffff000;
#ifdef D20
            if (base<0x44800000 || !(base=direct_pa(base)) || (pte&3)==3) return 0;
#else
            if (base<0x44800000 || base>=0x4bf00000 || (pte&3)==3) return 0;
#endif
            return base|(va&4095);
        }
        hash=~hash;
        key|=64;
    }
    return 0;
}
