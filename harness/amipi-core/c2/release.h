/* SPDX-License-Identifier: MPL-2.0
 * D15 only. Preserve validated slots before the RAM payload can replace
 * the DTB. CPU0 maps the first 2 MiB WB and the DMA pool non-cacheable.
 */
#pragma once
#include "board.h"
#if !defined(D18) || (!defined(D22) && !defined(CM4_RUN)) || D20 != 1584
#error BCM2711 Direct requires the four-core 1584 MiB profile
#endif
static struct board2711 boot_board;
volatile uint32_t worker_ack[4] __attribute__((section(".dma"),aligned(64)));
static bool slots_ready;

static int prepare_slots(const uint8_t *dtb,unsigned available){
    slots_ready=parse2711(dtb,available,&boot_board) && boot_board.ram;
    return slots_ready;
}

static int release_workers(uintptr_t entry){
    if(!slots_ready || !entry || (entry&3))return 0;
    slots_ready=false;
    for(unsigned i=1;i<=3;i++){
        if(*(volatile uint64_t*)boot_board.slot[i])return 0;
        worker_ack[i]=0;
    }
    asm volatile("dsb sy":::"memory");
    /* No fallback to a second scanout owner after a late response. */
    static const unsigned order[]={2,3,1};
    for(unsigned j=0;j<3;j++){
        unsigned i=order[j];
        uintptr_t addr=boot_board.slot[i];
        *(volatile uint64_t*)addr=entry;
        asm volatile("dc cvac,%0; dsb sy; sev"::"r"(addr):"memory");
        uint64_t begin=counter(),limit=GET(cntfrq_el0)/2;
        while(worker_ack[i]!=i)
            if(counter()-begin>=limit)return 0;
        if(i==2){
            while(!IO(0x6820104c))
                if(counter()-begin>=limit)return 0;
            report("SCAN CPU2");
        }
        if(i==3)report("CPU3 WAIT");
    }
    return 1;
}
