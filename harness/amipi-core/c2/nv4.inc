/* SPDX-License-Identifier: MPL-2.0
 * BCM2711 direct-attached NVMe. Register layout and sequencing adapted
 * from AmigaPPC fork/emu68/src/usb/usb_pcie.c (MPL-2.0).
 * Class check before touching endpoint configuration. Only the dedicated NVBOOT profile enables writes.
 */
#include "nv4.h"
#define BAR1 0x601000000ull
#define DMA1 0ull
#define BAR_BYTES1 nv4_bytes
#define bcm2712_cntfrq() GET(cntfrq_el0)
#define fence() asm volatile("dsb sy":::"memory")
static unsigned nv4_bytes;
#include "../nvme/block.h"
static struct block0 nv4_media;
#include "../nvme/read.inc"
#undef bcm2712_cntfrq

#define RC4(off) IO(0xfd500000ull+(off))
static void nv4_field(unsigned off,unsigned mask,unsigned value){
    RC4(off)=(RC4(off)&~mask)|value;
    (void)RC4(off);
}
static void nv4_delay(unsigned us){
    uint64_t start=counter();
    while(counter()-start<GET(cntfrq_el0)*us/1000000)asm volatile("yield");
}
static unsigned nv4_start(volatile unsigned *diag){
    /* Outbound 601000000..601ffffff -> 01000000..01ffffff.
       Inbound 4 MiB identity aperture includes only low boot and DMA RAM. */
    if((uintptr_t)&pool1<0x200000 || (uintptr_t)(&pool1+1)>0x400000)return 0;
    diag[0]=1;
    if((RC4(0x4068)&0xb0)!=0xb0){
        nv4_field(0x9210,3,3);nv4_delay(200);
        nv4_field(0x9210,2,0);nv4_field(0x4204,1u<<27,0);nv4_delay(200);
        nv4_field(0xb8,15,2);nv4_field(0xdc,15,2);nv4_field(0xbc,3,0);
        nv4_field(0x9210,1,0);nv4_delay(100000);
        for(unsigned i=0;i<100 && (RC4(0x4068)&0xb0)!=0xb0;i++)nv4_delay(5000);
    }
    diag[1]=RC4(0x4068);
    if((diag[1]&0xb0)!=0xb0){report("NV4 NO LINK");return 0;}
    RC4(0x18)=0x10100;RC4(0x9000)=0x100000;fence();
    diag[2]=RC4(0x8000);diag[3]=RC4(0x8008)>>8;
    diag[0]=2;
    if(!nv4_class(diag[2],diag[3])){report("NV4 NOT NVME");return 0;}
    RC4(0x8004)=0x400;fence();
    if((RC4(0x8010)&7)!=4)return 0;
    unsigned lo=RC4(0x8010),hi=RC4(0x8014);
    RC4(0x8010)=~0u;RC4(0x8014)=~0u;fence();
    nv4_bytes=0u-(RC4(0x8010)&~15u);
    unsigned high=RC4(0x8014);
    RC4(0x8010)=lo;RC4(0x8014)=hi;
    if(!nv4_bar(nv4_bytes,high))return 0;
    diag[0]=3;
    nv4_field(0x4008,0xf8303000,(7u<<27)|0x3000);
    RC4(0x4034)=7;RC4(0x4038)=0;
    nv4_field(0x402c,31,0);nv4_field(0x403c,31,0);
    RC4(0x4044)=0;RC4(0x4310)=~0u;RC4(0x4308)=~0u;
    nv4_field(0x188,12,0);
    RC4(0x400c)=0x1000000;RC4(0x4010)=0;
    RC4(0x4070)=0x01f00100;RC4(0x4080)=6;RC4(0x4084)=6;
    RC4(0x20)=0x01f00100;RC4(4)=0x406;
    RC4(0x8010)=0x1000000;RC4(0x8014)=0;fence();
    if((RC4(0x8010)&~15u)!=0x1000000 || RC4(0x8014))return 0;
    RC4(0x8004)=0x402;fence();
    if((RC4(0x8004)&6)!=2)return 0;
    diag[0]=4;
    IO(BAR1+20)=0;
    if(ready1(0)){
        RC4(0x8004)=0x406;fence();
        diag[0]=5;
        if(probe1() && nv4_media.bytes==512 && nv4_media.blocks<=0xffffffffu){
            diag[0]=6;
            if(nv4_clone(&nv4_media)){diag[0]=7;return NV4_SPAN;}
            if(failed1)return 0;
            return nv4_media.blocks;
        }
    }
    IO(BAR1+20)=0;ready1(0);RC4(0x8004)=0x400;fence();
    return 0;
}
#undef RC4
#undef fence
#undef BAR_BYTES1
#undef BAR1
#undef DMA1
