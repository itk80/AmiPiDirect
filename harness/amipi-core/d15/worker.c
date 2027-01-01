/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
void worker_start(void){
#ifdef CM4_RUN
    /* CPU1 still runs with caches off. Do not mix this store with
       CPU2's cached RTG epoch in the same line. */
    extern volatile uint32_t worker_ack[4];
    volatile unsigned *progress=&worker_ack[0];
#else
    volatile unsigned *progress=(void*)0x68201040;
#endif
    *progress=1;
    extern int el1_test(void);
    int rc=el1_test();
    *progress=rc?rc:2;
#ifndef C2_IRQ_TEST
    if(!rc)asm volatile("dsb sy; isb; br %0"::"r"(0x50000000ul):"memory");
#endif
}
