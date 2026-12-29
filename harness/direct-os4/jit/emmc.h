/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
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
