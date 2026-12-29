/* SPDX-License-Identifier: MPL-2.0
 * Diagnostic only. Secondaries drop to EL1, acknowledge once and park.
 * CPU0 uses the non-cacheable identity map of the first-stage diagnostic. */
#include "board.h"
#include "../d20/map.h"
volatile uint64_t core_ready[4];
extern char _start[];

static int start_2711(const uint8_t *dtb){
    struct board2711 board;
    if(!parse2711(dtb,0x200000,&board)){report("FDT FAIL");return 0;}
    value("GICD",board.gicd);
    value("GICC",board.gicc);
    unsigned type=IO(board.gicd+4);
    value("GIC TYPE",type);
    if(type==0xffffffff || ((type>>5)&7)<3)return 0;
    if((uintptr_t)screen.base<0x3c000000)board.ram=0;
    report(board.ram?"RAM MAP OK":"RAM MAP BLOCK");
    for(unsigned i=1;i<4;i++){
        uintptr_t addr=board.slot[i];
        if(*(volatile uint64_t*)addr)return 0;
        *(volatile uint64_t*)addr=(uintptr_t)_start;
        asm volatile("dsb sy; sev":::"memory");
        uint64_t begin=GET(cntpct_el0);
        while(!core_ready[i])
            if(GET(cntpct_el0)-begin>GET(cntfrq_el0)/2)return 0;
        value("EL1 CPU",core_ready[i]);
        if(core_ready[i]!=(0x400u|i))return 0;
    }
#ifdef C2_QEMU_DTB
    if(board.ram){
        /* Test the high bank from both CPU0 and the future PPC core. */
        const unsigned high=direct_pa(0x44800000);
        if(high<0x40000000 || high>=HIGH_LIMIT)return 0;
        uint32_t saved=IO(high);
        IO(0x68201040)=0;
        IO(high)=0x603e;
        asm volatile("dsb sy":::"memory");
        core_ready[0]=high;
        uint64_t begin=GET(cntpct_el0);
        while(IO(high)!=0x603f)
            if(GET(cntpct_el0)-begin>GET(cntfrq_el0)/2)return 0;
        IO(high)=saved;
        report("CPU1 HIGH OK");
        while(IO(0x68201040)<2)
            if(GET(cntpct_el0)-begin>GET(cntfrq_el0)/2)return 0;
        value("WORKER",IO(0x68201040));
        if(IO(0x68201040)!=2)return 0;
        report("CPU1 IRQ OK");
    }
#endif
    report("SMP PASS");
    return 1;
}
