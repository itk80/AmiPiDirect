/* SPDX-License-Identifier: MPL-2.0
 * Adapter for the release's 54.57 heap layout. Direct's ELF loader places
 * text at card+8MiB+128, data at card+16MiB+512KiB. No disk modifications. */
#pragma once
#include "../../../Hardware/boards/os4_heaps.h"
static inline uint32_t heap_be32(uint32_t x){
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return x;
#else
    return __builtin_bswap32(x);
#endif
}
static inline unsigned heap_offset(unsigned addr){
    return addr-0x40800000+(addr<0x41000000?128:0);
}
static int direct_heaps(uint8_t *image){
    const unsigned words=sizeof os4_word/sizeof *os4_word;
    const unsigned checks=sizeof os4_check/sizeof *os4_check;
    uint32_t sum=0x811c9dc5;
    for(unsigned i=0;i<checks+words;i++){
        unsigned a=i<checks?os4_check[i]:os4_word[i-checks].addr;
        unsigned off=heap_offset(a);
        if(off>0x900000-4 || off%4)return 0;
        uint32_t v=heap_be32(*(uint32_t*)(image+off));
        /* Normalize the relocated high halves before the stock check. */
        if(off==0xf8 || off==0x1c0 || off==0x2494)v-=0x400;
        for(int k=24;k>=0;k-=8)sum=(sum^((v>>k)&255))*16777619u;
    }
    if(sum!=OS4_SUM)return 0;
    for(unsigned i=0;i<words;i++)
        *(uint32_t*)(image+heap_offset(os4_word[i].addr))=heap_be32(os4_word[i].value);
    return 1;
}
