/* SPDX-License-Identifier: MPL-2.0
 * QEMU only. Run D15 launch with a one-byte Mesa fixture and an ARM
 * handoff probe in place of the guest. No networking, disk or GPU. */
#include <stdbool.h>
#include <stdint.h>
#include "../platform.h"
#include "ppc_platform.h"
#define PI5_BLACKBOX 1
#include "ramblack.h"
#include "../d14_fdt.h"
#define GET(r) ({uint64_t x;asm volatile("mrs %0," #r:"=r"(x));x;})
#define IO(a) (*(volatile uint32_t*)(uintptr_t)(a))
static uint64_t counter(void){return GET(cntpct_el0);}
static struct {void *base;unsigned width,height,pitch,bytes;} screen;
static void report(const char *s){
    while(*s)IO(UART_PA)=*s++;
    IO(UART_PA)='\n';
}
static void w32(uint8_t *p,unsigned n){(void)p;(void)n;}
#include "../d15/load.inc"
void gpu_clock(void){}
void scan_start(void){
    if(pi5_cpu(GET(mpidr_el1))==2 && bb_cpu()==2)IO(0x6820104c)=1;
    for(;;)asm volatile("wfe");
}
void diagnostic(uintptr_t dtb,uintptr_t base,unsigned el,unsigned act){
    (void)base;(void)el;(void)act;
    if(!compatible((void*)dtb,0x200000,SOC_NAME))return;
    if(pi5_cpu(0x302)!=2 || direct_cpu_id(0x307)!=7)return;
    screen.base=(void*)0x3c100000;
    prepare_direct(0x300000);
    if(!accepting)return;
    launch();
    if(!started)return;
    uint64_t start=counter();
    while(IO(0x68201040)!=2 && counter()-start<GET(cntfrq_el0)){}
    if(IO(0x68201040)!=2 || IO(0x68201068))return;
    IO(0x68201064)=1;
    asm volatile("dsb sy":::"memory");
    start=counter();
    while(IO(0x68201068)!=3 && counter()-start<GET(cntfrq_el0)){}
    if(IO(0x68201068)==3 && !release_workers((uintptr_t)worker))
        report("DIRECT SPIN PASS");
}
