/* SPDX-License-Identifier: MPL-2.0
 * CPU1. Retain the Direct storage ABI without linking an SD controller. */
#include "n5.h"
#ifdef N6
#include "rdb6.h"
#endif
#ifndef TEST5
static uint64_t now_us(void){
    uint64_t t,hz;
    __asm__ volatile("mrs %0,cntvct_el0":"=r"(t));
    __asm__ volatile("mrs %0,cntfrq_el0":"=r"(hz));
    return (t/hz)*1000000+(t%hz)*1000000/hz;
}
#include "client.inc"
#endif
unsigned direct_emmc_open(unsigned *info){
#ifndef DIRECT_CARD
    struct source3 s={SOURCE5,START5,LENGTH5,0,io3,loader_log};
#endif
    selected3=0;
    info[0]=info[1]=info[3]=0;info[2]=1;
    loader_log("N5 NVME ONLY",SOURCE5);
#ifndef DIRECT_CARD
    if(!eligible3(&s)){loader_log("N5 receipt rejected",0);return 0;}
#endif
    if(!io3(READ3,0,1,dst3)||!slice5(dst3)){loader_log("N5 MBR rejected",0);return 0;}
    if(!io3(READ3,START5,16,dst3))return 0;
#ifdef N6
    uint8_t freeblock[512];
    if(!io3(READ3,START5+166,1,freeblock)||!prepare6(dst3,freeblock)){
        loader_log("N6 RDB layout mismatch",0);return 0;
    }
    loader_log("N6 NV0 sectors",SPAN5-LENGTH5);
#endif
    for(unsigned i=0;i<16;i++)if(valid_rdb(dst3+i*512)){
        info[0]=START5;info[1]=SPAN5;info[2]=0;
        selected3=1;
        return SPAN5;
    }
    loader_log("N5 RDB rejected",0);return 0;
}
int direct_emmc_read(unsigned first,unsigned n,uint8_t *dst){
    if(!selected3 || !in_drive(SPAN5,first,n)||!io3(READ3,START5+first,n,dst))return 0;
#ifdef N6
    present6(first,n,dst);
#endif
    return 1;
}
int direct_emmc_write(unsigned first,unsigned n,uint8_t *src){
    return selected3 && in_drive(SPAN5,first,n) && writable5(START5+first,n)
        && io3(WRITE3,START5+first,n,src)
#ifndef N8
        && io3(FLUSH3,0,0,0)
#endif
        ;
}
