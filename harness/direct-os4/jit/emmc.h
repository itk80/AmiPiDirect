/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
/* Bit 31 is reserved for the boot volume. Card Maker aligns to whole MiB. */
static inline int direct_area(unsigned start,unsigned length){
    return start==262144u && length>4096 && length<0x80000000u && !(length&2047u);
}
static inline unsigned direct_le32(const uint8_t *p){
    return p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);
}
/* Reject overlapping slices before enabling writes, even for custom sizes. */
static inline int direct_mbr(const uint8_t *b,uint64_t total,unsigned length){
    if(!direct_area(262144,length) || total<262144u+length ||
       b[510]!=85 || b[511]!=170 || b[450]!=12 || direct_le32(b+454)!=2048 ||
       direct_le32(b+458)!=258048 || b[466]!=0x76 ||
       direct_le32(b+470)!=262144 || direct_le32(b+474)!=length)return 0;
    for(unsigned i=478;i<510;i+=16){
        if(!b[i+4])continue;
        unsigned start=direct_le32(b+i+8),count=direct_le32(b+i+12);
        if(!count || start<262144u+length || start>=total || count>total-start)return 0;
    }
    return 1;
}
static inline unsigned valid_rdb(const uint8_t *p){
    if(p[0]!='R'||p[1]!='D'||p[2]!='S'||p[3]!='K')return 0;
    unsigned n=0,sum=0;
    for(unsigned i=0;i<128;i++,p+=4){
        uint32_t v=((uint32_t)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
        if(i==1){n=v;if(n<16||n>128)return 0;}
        if(i==4 && v!=512)return 0;
        sum+=v;
        if(i+1==n)return sum==0;
    }
    return 0;
}
#ifdef D56
#if defined(D57) || defined(N7)
#define DIRECT_MAX 128u
#else
#define DIRECT_MAX 64u
#endif
extern unsigned d56_ticks[7];
static inline unsigned d56_now(void){
    uint64_t t;
    __asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(t)::"memory");
    return (unsigned)t;
}
#else
#define DIRECT_MAX 8u
#endif
static inline int in_drive(unsigned sectors,unsigned first,unsigned n){
    return n && n<=DIRECT_MAX && n<=sectors && first<=sectors-n;
}
