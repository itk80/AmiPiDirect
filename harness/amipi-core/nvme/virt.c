/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#define IO(a) (*(volatile uint32_t*)(uintptr_t)(a))
#define BAR1 0x10000000ull
#define DMA1 0ull
#define BAR_BYTES1 0x4000
#define fence() asm volatile("dsb sy":::"memory")
static uint64_t counter(void){uint64_t t;asm volatile("mrs %0,cntpct_el0":"=r"(t));return t;}
static uint64_t bcm2712_cntfrq(void){uint64_t t;asm volatile("mrs %0,cntfrq_el0":"=r"(t));return t;}
static void report(const char *s){while(*s)IO(0x9000000)=*s++;IO(0x9000000)=10;}
#define N2_WRITE 1
#define N2_VIRT 1
#include "read.inc"
#ifdef CM5_DATA
static int trial3(void){
    static struct port3 p;
    p.op=WRITE3;
    put3(p.count,1);
    unsigned bad[]={0,4096,NV4_DATA-1,NV4_SPAN,~0u};
    for(unsigned i=0;i<5;i++){
        put3(p.first,bad[i]);
        if(serve3(&p))return 0;
    }
    put3(p.first,NV4_SPAN-1);put3(p.count,2);
    if(serve3(&p))return 0;
    put3(p.first,NV4_SPAN-128);put3(p.count,128);
    for(unsigned i=0;i<65536;i++)p.data[i]=i*31+1;
    if(!serve3(&p))return 0;
    p.op=READ3;
    for(unsigned i=0;i<65536;i++)p.data[i]=0;
    if(!serve3(&p))return 0;
    for(unsigned i=0;i<65536;i++)if(p.data[i]!=(uint8_t)(i*31+1))return 0;
    return 1;
}
#elif defined(N3)
#include "virt3.inc"
#endif
asm(".section .text.boot,\"ax\"\n.global _start\n_start: mov x0,#0x44000000\nmov sp,x0\nb test1\n.text");
void test1(void){
    uintptr_t ep=0x3f008000;
    IO(ep+16)=BAR1;IO(ep+20)=0;
    *(volatile uint16_t*)(ep+4)=6;

#ifdef N3
    report(probe1()&&trial3()?"N3 PASS":"N3 FAIL");
#else
    report(probe1()?"N1 PASS":"N1 FAIL");
#endif
    register long x0 asm("x0")=0x18,x1 asm("x1");
    uint64_t exit_arg[]={0x20026,0};
    x1=(long)exit_arg;
    asm volatile("hlt #0xf000"::"r"(x0),"r"(x1):"memory");
    for(;;){}
}
#ifdef DIRECT_CARD
/* Match the target's strict alignment when the MMU is disabled in virt. */
void *memcpy(void *dst,const void *src,__SIZE_TYPE__ count){
    for(__SIZE_TYPE__ i=0;i<count;i++)((uint8_t*)dst)[i]=((const uint8_t*)src)[i];
    return dst;
}
#endif
