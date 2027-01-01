/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#define HIGH 0xffffff9000000000ull
extern void *__real_tlsf_init_with_memory(void *,uintptr_t);
void *__wrap_tlsf_init_with_memory(void *p,uintptr_t bytes){
    if((uintptr_t)p!=HIGH+0x58000000 || bytes!=0x4000000)__builtin_trap();
    return __real_tlsf_init_with_memory(p,0x2800000);
}
extern void __real_tick(unsigned);
#ifdef RTG_STATS
/* Where the guest is at each timer interrupt (1000 a second), for the port of host.c */
extern int ppc_locate(const void *,uint32_t *);
unsigned stat_ring[65536],stat_n;
#if defined(CM4_RUN) && CM4_PEER
#include "../c2/e6.h"
#endif
#endif
void __wrap_tick(unsigned ignored){
    (void)ignored;
#ifdef RTG_STATS
    {
        uint64_t at;uint32_t pc;
        asm volatile("mrs %0,elr_el1":"=r"(at));
        stat_ring[stat_n++&65535]=ppc_locate((const void *)at,&pc)==1?pc:(uint32_t)at|1;  /* odd: not in a block */
#if defined(CM4_RUN) && CM4_PEER
        e6_sample((volatile unsigned *)(HIGH+E6_BASE),stat_n,stat_ring[(stat_n-1)&65535]);
#endif
    }
#endif
    /* X18 holds r12. Mark the asynchronous sample unavailable. */
    __real_tick(0xffffffffu);
}
#ifdef CM5
extern void loader_log(const char *,unsigned);
extern void __real_StartupPPC(void);
void __wrap_StartupPPC(void){
#if N5 && D54
    loader_log("N5 NVMe verified RW, blocks",PPC_MAX_BLOCKS);
#elif D54
    loader_log("D54 SD/eMMC verified RW, blocks",PPC_MAX_BLOCKS);
#else
    loader_log("D42 own COW active, PC unavailable, blocks",PPC_MAX_BLOCKS);
#endif
    __real_StartupPPC();
}
#endif
