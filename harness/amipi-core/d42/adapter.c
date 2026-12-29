/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#define HIGH 0xffffff9000000000ull
extern void *__real_tlsf_init_with_memory(void *,uintptr_t);
void *__wrap_tlsf_init_with_memory(void *p,uintptr_t bytes){
    if((uintptr_t)p!=HIGH+0x58000000 || bytes!=0x4000000)__builtin_trap();
    return __real_tlsf_init_with_memory(p,0x2800000);
}
extern void __real_tick(unsigned);
void __wrap_tick(unsigned ignored){
    (void)ignored;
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
