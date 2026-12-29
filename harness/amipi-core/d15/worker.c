/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
void worker_start(void){
    volatile unsigned *progress=(void*)0x68201040;
    *progress=1;
    extern int el1_test(void);
    int rc=el1_test();
    *progress=rc?rc:2;
#ifndef C2_IRQ_TEST
    if(!rc)asm volatile("dsb sy; isb; br %0"::"r"(0x50000000ul):"memory");
#endif
}
