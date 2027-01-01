/* SPDX-License-Identifier: MPL-2.0
 * D54: CPU1 synchronous writes, restricted to the D53 eMMC layout.
 * No retry or RAM fallback on a failed or uncertain write. */
#include "emmc.h"
#if defined(N6) || (defined(DIRECT_CARD) && defined(N5))
#include "../nvme/n5.h"
#define EXPECTED54 SPAN5
#else
#define EXPECTED54 0x1400000
#endif
extern unsigned loader_open42(unsigned *);
extern int __real_direct_emmc_read(unsigned,unsigned,uint8_t *);
extern int __real_direct_emmc_write(unsigned,unsigned,uint8_t *);
extern void loader_log(const char *,unsigned);
static unsigned sectors, writable, verified;
#ifdef D56
/* Media, readback, compare, submit, peak, commands, sectors (mod 2^32). */
unsigned d56_ticks[7];
#endif
#ifdef D57
extern int direct_verify57(unsigned,unsigned,uint8_t *);
#else
static uint8_t check_data[DIRECT_MAX*512] __attribute__((aligned(64)));
#endif

unsigned __wrap_direct_emmc_open(unsigned *info){
    writable=0;
    sectors=loader_open42(info);
#ifdef DIRECT_CARD
    int approved=direct_area(info[0],sectors);
#else
    int approved=sectors==EXPECTED54;
#endif
    if(!approved || info[0]!=0x40000 || info[1]!=sectors || info[2]){
        loader_log("D54 LAYOUT FAIL",sectors);
        return 0;
    }
    writable=1;
    return sectors;
}
int __wrap_direct_emmc_read(unsigned first,unsigned n,uint8_t *p){
    /* loader_open42 itself reads through this wrapper. */
    return __real_direct_emmc_read(first,n,p);
}
int __wrap_direct_emmc_write(unsigned first,unsigned n,uint8_t *p){
    /* The first 4096 sectors contain the RDB and reserved space. */
    if(!writable || first<4096 || !in_drive(sectors,first,n))return 0;
#ifdef D56
    unsigned a=d56_now();
    if(!__real_direct_emmc_write(first,n,p))goto fail;
    unsigned b=d56_now();
#ifdef D57
    if(!direct_verify57(first,n,p))goto fail;
    unsigned c=d56_now();
#else
    if(!__real_direct_emmc_read(first,n,check_data))goto fail;
    unsigned c=d56_now();
    for(unsigned i=0;i<512*n;i+=8){
        uint64_t x,y;
        __builtin_memcpy(&x,p+i,8);
        __builtin_memcpy(&y,check_data+i,8);
        if(x!=y)goto fail;
    }
#endif
#ifdef D58
    __atomic_fetch_add(&d56_ticks[0],b-a,__ATOMIC_RELAXED);
    __atomic_fetch_add(&d56_ticks[1],c-b,__ATOMIC_RELAXED);
    __atomic_fetch_add(&d56_ticks[5],1,__ATOMIC_RELAXED);
    __atomic_fetch_add(&d56_ticks[6],n,__ATOMIC_RELAXED);
#else
    d56_ticks[0]+=b-a;
    d56_ticks[1]+=c-b;
#ifndef D57
    d56_ticks[2]+=d56_now()-c;
#endif
    d56_ticks[5]++;
    d56_ticks[6]+=n;
#endif
#else
    if(!__real_direct_emmc_write(first,n,p) ||
       !__real_direct_emmc_read(first,n,check_data))goto fail;
    for(unsigned i=0;i<512*n;i++)if(check_data[i]!=p[i])goto fail;
#endif
    if(!verified++)loader_log("D54 VERIFIED LBA",first);
    return 1;
fail:
    writable=0;
    loader_log("D54 WRITE FAIL LBA",first);
    return 0;
}

#if defined(DIRECT_CARD) && defined(D58) && !defined(N5)
/* Only the validated journal replay reaches this entry, on an idle APSD.
 * Readback is performed by dm_command_run after each sector. */
int dm_store(unsigned a,uint8_t *p){
    if(!writable || a>=4096 || !p)return 0;
    if(__real_direct_emmc_write(a,1,p))return 1;
    writable=0;
    return 0;
}
#endif
