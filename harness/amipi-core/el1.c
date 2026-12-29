/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include "platform.h"
#define GET(reg) ({uint64_t x; asm volatile("mrs %0," #reg : "=r"(x)); x;})
#define SET(reg,v) asm volatile("msr " #reg ",%0"::"r"((uint64_t)(v)):"memory")
#define IO(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define XN (3ull<<53)
#ifndef CORE_DISPLAY
static __attribute__((aligned(4096))) uint64_t l1[512], io[512], ram[512] __attribute__((aligned(4096)));
#endif
static volatile unsigned faults, interrupts;
extern char vectors[], probe_read[], probe_write[];
extern void probes(void);

int on_abort(void)
{
    uint64_t esr=GET(esr_el1), pc=GET(elr_el1), far=GET(far_el1);
    if (esr>>26 != 0x25) return 1;
    if (faults==0 && pc==(uintptr_t)probe_read && far==0x20000000 && (esr&127)==6)
        faults=1;
    else if (faults==1 && pc==(uintptr_t)probe_write && far==0x40000000 && (esr&127)==78)
        faults=2;
    else return 1;
    SET(elr_el1,pc+4);
    return 0;
}

int on_irq(void)
{
    unsigned iar=IO(GICC_PA+12);
    if ((iar&1023)!=30) return 1;
    SET(cntp_ctl_el0,0);
    asm volatile("isb");
    IO(GICC_PA+16)=iar;
    interrupts++;
    return 0;
}

int el1_test(void)
{
    if (GET(CurrentEL)!=4 || GET(sctlr_el1)&1) return 10;
    SET(vbar_el1,vectors);
#ifndef CORE_DISPLAY
    l1[0]=(uintptr_t)io|3;
    l1[1]=(uintptr_t)ram|3;
    io[64]=0x08000405|XN;
    io[72]=0x09000405|XN;
    for (unsigned i=0;i<CORE_RAM_MB/2;i++)
        ram[i]=(0x40000701ull+(i<<21)) | (i?XN:128);
    SET(mair_el1,0x04ff);
    SET(tcr_el1,0x993519);
    SET(ttbr0_el1,l1);
    asm volatile("dsb sy; isb; tlbi vmalle1; dsb sy; isb":::"memory");
    SET(sctlr_el1,GET(sctlr_el1)|0x1005);
    asm volatile("isb":::"memory");
    probes();
    if (faults!=2) return 11;
#endif
    IO(GICD_PA+0x41c)=0x80808080;
    IO(GICD_PA+0x100)=1u<<30;
    IO(GICD_PA)=1;
    IO(GICC_PA+4)=255;
    IO(GICC_PA)=1;
    uint64_t freq=GET(cntfrq_el0);
    if (freq<1000) return 12;
    for (unsigned i=1;i<=2;i++) {
        uint64_t start=GET(cntpct_el0);
        SET(cntp_cval_el0,start+freq/1000);
        SET(cntp_ctl_el0,1);
        asm volatile("isb; msr daifclr,#2":::"memory");
        while (interrupts<i && GET(cntpct_el0)-start<freq/20) {}
        asm volatile("msr daifset,#2":::"memory");
        if (interrupts!=i || GET(cntpct_el0)-start<freq/1000) return 13;
    }
    return 0;
}
