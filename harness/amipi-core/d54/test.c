/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <string.h>
#include "persistent.c"
static uint8_t card[DIRECT_MAX*512];
static unsigned writes,fault;
void loader_log(const char *msg,unsigned v){(void)msg;(void)v;}
unsigned loader_open42(unsigned *info){return info[1];}
int __real_direct_emmc_read(unsigned a,unsigned n,uint8_t *p){
    (void)a;memcpy(p,card,512*n);
    if(fault==3)p[512*n-1]^=1;
    return fault!=2;
}
int __real_direct_emmc_write(unsigned a,unsigned n,uint8_t *p){
    (void)a;writes++;memcpy(card,p,512*n);return fault!=1;
}
#ifdef D57
#include "verify57.h"
int direct_verify57(unsigned a,unsigned n,uint8_t *p){
    if(fault==2)return 0;
    if(fault==3)card[n*512-1]^=1;
    unsigned diff=0;
    for(unsigned i=0;i<512*n;i+=4){
        uint32_t word;
        memcpy(&word,card+i,4);
        diff|=diff57(p+i,word);
    }
    return !diff;
}
#endif
int main(void){
    unsigned info[]={0x40000,0x1400000,0,0};
    uint8_t data[DIRECT_MAX*512];
    for(unsigned i=0;i<sizeof data;i++)data[i]=(uint8_t)(i^93);
#ifdef DIRECT_CARD
    info[1]=0x800000;
    assert(__wrap_direct_emmc_open(info)==0x800000);
    assert(!__wrap_direct_emmc_write(0x800000,1,data));
    info[1]=0x800001;
    assert(!__wrap_direct_emmc_open(info));
    info[1]=0x1400000;
#endif
    assert(!__wrap_direct_emmc_write(4096,1,data));
    for(unsigned i=0;i<3;i++){
        info[i]^=1;assert(!__wrap_direct_emmc_open(info));info[i]^=1;
    }
    assert(__wrap_direct_emmc_open(info));
    assert(!__wrap_direct_emmc_write(4095,2,data));
    assert(!__wrap_direct_emmc_write(~0u,2,data));
    assert(!__wrap_direct_emmc_write(4096,0,data));
    assert(!__wrap_direct_emmc_write(4096,DIRECT_MAX+1,data));
    assert(!__wrap_direct_emmc_write(sectors-7,8,data));
    assert(!writes && __wrap_direct_emmc_write(4096,1,data));
    assert(__wrap_direct_emmc_write(sectors-DIRECT_MAX,DIRECT_MAX,data));
    assert(!memcmp(data,card,sizeof data));
    for(fault=1;fault<=3;fault++){
        assert(__wrap_direct_emmc_open(info));
        assert(!__wrap_direct_emmc_write(4096,DIRECT_MAX,data));
        assert(!__wrap_direct_emmc_write(4096,1,data));
        assert(writes==2+fault);
    }
}
