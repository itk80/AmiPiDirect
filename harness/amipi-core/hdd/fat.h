/* SPDX-License-Identifier: MPL-2.0
 * Maker's FAT slice, separate from the RDB. Never pass the unit tag to SD. */
#pragma once
enum { FAT_FIRST=2048, FAT_COUNT=258048 };
#define FAT_TAG 0x80000000u
static inline int fat_bounds(unsigned a,unsigned n){
    return n && n<=128 && a<FAT_COUNT && n<=FAT_COUNT-a;
}
static inline int fat_transfer(unsigned a,unsigned n,uint8_t *p,unsigned wr,
                              int (*io)(unsigned,unsigned,uint8_t*,int)){
    if(!p || !fat_bounds(a,n))return 0;
    return io(FAT_FIRST+a,n,p,wr);
}
