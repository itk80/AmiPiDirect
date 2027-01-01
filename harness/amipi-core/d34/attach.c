/* SPDX-License-Identifier: MPL-2.0
 * D32b CPU1 adapter. Run exactly once during disk_init before InitPPC.
 * The guest is not running. Only the eMMC read primitive is used. */
#include <stdint.h>
#include "../d20/map.h"
#if defined(DIRECT_CARD) && !defined(N0)
#include "../../direct-os4/jit/emmc.h"
#endif
#include "../d20/heaps.h"
#define MAP34(addr) ((void*)(0xffffff9000000000ull+(addr)))
extern int loader34(unsigned,uint8_t *,uint8_t *);
extern unsigned __real_direct_emmc_open(unsigned *);
void loader_log(const char *msg,unsigned v){
    volatile unsigned *index=MAP34(0x68210000);
    volatile char *log=MAP34(0x68210004);
    unsigned i=*index;
    if(i>0xff00)return;
    while(*msg&&i<0xffe0)log[i++]=*msg++;
    log[i++]=' ';
    for(int k=28;k>=0;k-=4)log[i++]="0123456789abcdef"[(v>>k)&15];
    log[i++]='\n';
    __atomic_store_n(index,i,__ATOMIC_RELEASE);
}
unsigned __wrap_direct_emmc_open(unsigned *info){
    unsigned n=__real_direct_emmc_open(info);
#ifdef N0
    if(!n)return 0; /* D42 sparse COW, 32-bit APSD capacity */
#elif defined(DIRECT_CARD)
    /* The RDB can span a grown Work volume beyond the legacy 16 GiB. */
    if(!direct_area(info[0],n) || info[1]!=n || info[2])return 0;
#else
    if(!n||n>0x2000000)return 0;
#endif
    uint8_t *ram=MAP34(0x44800000);
#if defined(N3) && !defined(N3_CLONE) && !defined(N5)
    int rc=0; /* Choose first. Only the clone image preloads the source. */
#else
    int rc=loader34(n,ram,MAP34(0x69000000));
#endif
#ifdef N5
    int nv=1;
#elif defined(N3)
    extern int select3(void);
    extern void fallback3(void);
    int nv=0;
    if(!rc && select3()){
        rc=loader34(n,ram,MAP34(0x69000000));
        if(rc){
            loader_log("N4 NVMe rejected",rc);
            fallback3();
            for(unsigned i=0;i<0x1800000;i++)ram[i]=0;
            rc=loader34(n,ram,MAP34(0x69000000));
        }else nv=1;
    }
#ifndef N3_CLONE
    else rc=loader34(n,ram,MAP34(0x69000000));
#endif
#endif
    if(rc){loader_log("LOADER FAIL",rc);return 0;}
    uint32_t *boot=MAP34(0x45080530);
    uint32_t end=0;
    for(unsigned i=13;i<=17;i++)end+=boot[i];
    if(end!=0x4bf00000||!direct_heaps(ram)){loader_log("HEAP FAIL",end);return 0;}
    boot[17]+=PPC_LIMIT-end;
    asm volatile("dsb ish":::"memory");
#ifdef N3
    if(nv){
        extern unsigned sectors3(void);
        loader_log("NVME loader sectors",sectors3());
        if(!sectors3())return 0;
        loader_log("NVME OS4 READY",PPC_LIMIT);
    }
    else
#endif
    loader_log("EMMC OS4 READY",PPC_LIMIT);
    return n;
}
