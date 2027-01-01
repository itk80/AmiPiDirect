/* SPDX-License-Identifier: MPL-2.0 */
#include "disk-slot.h"
#include "emmc.h"
#define Q ((volatile unsigned *)0xffffff9068230000ull)
static unsigned limit;
unsigned direct_emmc_open(unsigned *info){
    info[0]=__builtin_bswap32(Q[13]);info[1]=limit=__builtin_bswap32(Q[1]);info[2]=info[3]=0;
    return limit;
}
static uint64_t ticks(void){
    uint64_t v;asm volatile("mrs %0,cntpct_el0":"=r"(v));return v;
}
static int request4(unsigned first,unsigned count,uint8_t *dst,unsigned op){
    unsigned size=(op>=6 && op<=8)?__builtin_bswap32(Q[SD4_CAPACITY]):limit;
    if(op==FAT4_READ || op==FAT4_WRITE)size=258048;
    if(op==NV4_READ)size=__builtin_bswap32(Q[NV4_CAP]);
    if(count>SD4_BLOCKS||!in_drive(size,first,count)||Q[0])return 0;
    Q[2]=__builtin_bswap32(first);Q[3]=__builtin_bswap32(count);
    if(op==4 || op==5 || op==7 || op==8 || op==FAT4_WRITE)for(unsigned i=0;i<count*512;i++)((volatile uint8_t*)(Q+SD4_DATA))[i]=dst[i];
    asm volatile("dmb ishst":::"memory");
    Q[0]=__builtin_bswap32(op);
    uint64_t t=ticks(),hz;asm volatile("mrs %0,cntfrq_el0":"=r"(hz));
    /* NEW_DISK clears and verifies 2 MiB before publishing the MBR.
     * Timeout leaves Q occupied. Do not reuse a possibly live request. */
    uint64_t deadline=hz*(op==9?60u:5u);
    while(Q[0]==__builtin_bswap32(op))if(ticks()-t>deadline)return 0;
    asm volatile("dmb ish":::"memory");
    int ok=Q[0]==__builtin_bswap32(2u);
    if(ok && (op==1 || op==6 || op==NV4_READ || op==FAT4_READ))for(unsigned i=0;i<count*512;i++)dst[i]=((volatile uint8_t*)(Q+SD4_DATA))[i];
    asm volatile("dmb ish":::"memory");Q[0]=0;return ok;
}

int direct_emmc_read(unsigned first,unsigned count,uint8_t *dst){
    return request4(first,count,dst,1);
}
int direct_emmc_write(unsigned first,unsigned count,uint8_t *src){
    return first>=4096 && request4(first,count,src,4);
}

#ifdef CM4_NVME
unsigned nv4_info(unsigned i){return i<5?__builtin_bswap32(Q[NV4_CAP+i]):0;}
int nv4_read(unsigned a,unsigned n,uint8_t *p){return request4(a,n,p,NV4_READ);}
#endif
#ifdef CM4_DM
int boot_io(unsigned a,unsigned n,uint8_t *p,unsigned wr){return request4(a,n,p,wr?FAT4_WRITE:FAT4_READ);}
unsigned dm_capacity(void){return __builtin_bswap32(Q[SD4_CAPACITY]);}
unsigned dm_extra(int create){
    return create?(unsigned)request4(0,1,0,9):__builtin_bswap32(Q[SD4_FREE]);
}
int dm_secondary(unsigned a,unsigned n,uint8_t *p,unsigned op){
    return op<=2 && request4(a,n,p,op+6);
}
int dm_store(unsigned a,uint8_t *p){
    return a<4096 && request4(a,1,p,5);
}
#endif
